/*******************************************************************************************
*
*   raylib [text] example - 3d drawing (PSP port, P13-S14)
*
*   Ported from examples/text/text_3d_drawing.c.
*   G9 shader-policy rewrite: the alpha_discard.fs shader is dropped. The 3D
*   glyph quads (default font atlas, 128x128) are alpha-blended with the depth
*   test disabled and the batch flushed while disabled (libraylib does not
*   export a depth-mask call); the cube is GenMeshCube + DrawMesh and its wires
*   are world-space lines. The upstream rlPushMatrix/rlRotatef text-plane
*   transforms are baked into the quad vertices (native rl* transforms do not
*   touch batched vertices). The camera uses a manual fixed 1/60 orbit
*   (CAMERA_ORBITAL reads wall-clock GetFrameTime; CAMERA_FREE is not static on
*   PSP). time = frame/60, RNG seeded, typed chars/keys from frame schedules
*   (GetCharPressed is always 0 on PSP), dropped-font branch inert, no DrawFPS.
*   480x272 screen; 2D info HUD in the upstream 800x450 virtual frame (0.6).
*   Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <stddef.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "psp_input.h"

PSP_MODULE_INFO("text_3d_drawing", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define LETTER_BOUNDRY_SIZE     0.25f
#define TEXT_MAX_LAYERS         32
#define LETTER_BOUNDRY_COLOR    VIOLET

static bool SHOW_LETTER_BOUNDRY = false;
static bool SHOW_TEXT_BOUNDRY = false;

typedef struct WaveTextConfig {
    Vector3 waveRange;
    Vector3 waveSpeed;
    Vector3 waveOffset;
} WaveTextConfig;

static void DrawTextCodepoint3D(Font font, int codepoint, Vector3 position, float fontSize, bool backface, Color tint, Matrix rot);
static void DrawText3D(Font font, const char *text, Vector3 position, float fontSize, float fontSpacing, float lineSpacing, bool backface, Color tint, Matrix rot);
static void DrawTextWave3D(Font font, const char *text, Vector3 position, float fontSize, float fontSpacing, float lineSpacing, bool backface, WaveTextConfig *config, float time, Color tint, Matrix rot);
static Vector3 MeasureTextWave3D(Font font, const char *text, float fontSize, float fontSpacing, float lineSpacing);
static Color GenerateRandomColor(float s, float v);
static void DrawCubeWires3D(Vector3 center, float w, float h, float d, Color color);
static void DrawCubeWiresRotated(Vector3 position, Vector3 size, Matrix rot, Color color);

int main(void)
{
    InitWindow(480, 272, "raylib [text] example - 3d drawing");

    bool multicolor = false;
    Camera3D camera = { 0 };
    camera.position = (Vector3){ -10.0f, 15.0f, -10.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Vector3 cubePosition = { 0.0f, 1.0f, 0.0f };
    Vector3 cubeSize = { 2.0f, 2.0f, 2.0f };

    Mesh meshCube = GenMeshCube(cubeSize.x, cubeSize.y, cubeSize.z);
    Material matCube = LoadMaterialDefault();
    matCube.maps[MATERIAL_MAP_DIFFUSE].color = RED;

    Font font = GetFontDefault();
    float fontSize = 0.8f;
    float fontSpacing = 0.05f;
    float lineSpacing = -0.1f;

    char text[64] = "Hello ~~World~~ in 3D!";
    Vector3 tbox = { 0 };
    int layers = 1;
    int quads = 0;
    float layerDistance = 0.01f;

    WaveTextConfig wcfg;
    wcfg.waveSpeed.x = wcfg.waveSpeed.y = 3.0f; wcfg.waveSpeed.z = 0.5f;
    wcfg.waveOffset.x = wcfg.waveOffset.y = wcfg.waveOffset.z = 0.35f;
    wcfg.waveRange.x = wcfg.waveRange.y = wcfg.waveRange.z = 0.45f;

    Color light = MAROON;
    Color dark = RED;

    Color multi[TEXT_MAX_LAYERS] = { 0 };

    // Baked text-plane rotations: upstream rlRotatef(90,1,0,0) * rlRotatef(90,0,0,-1)
    const Matrix rotText = MatrixMultiply(MatrixRotateX(90.0f*DEG2RAD), MatrixRotateZ(-90.0f*DEG2RAD));
    const Matrix rotOpt = MatrixRotateY(180.0f*DEG2RAD);

    SetRandomSeed(0x5EED);
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Manual orbit at CAMERA_ORBITAL_SPEED (0.5 rad/s), fixed 1/60
        Vector3 camOffset = Vector3Subtract(camera.position, camera.target);
        camOffset = Vector3Transform(camOffset, MatrixRotate((Vector3){ 0.0f, 1.0f, 0.0f }, 0.5f/60.0f));
        camera.position = Vector3Add(camera.target, camOffset);

        // Handle clicking the cube (LEFT press: pad CROSS or the psp_input schedule at frame 60)
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            Ray ray = GetScreenToWorldRay(GetMousePosition(), camera);
            RayCollision collision = GetRayCollisionBox(ray,
                            (BoundingBox){(Vector3){ cubePosition.x - cubeSize.x/2, cubePosition.y - cubeSize.y/2, cubePosition.z - cubeSize.z/2 },
                                          (Vector3){ cubePosition.x + cubeSize.x/2, cubePosition.y + cubeSize.y/2, cubePosition.z + cubeSize.z/2 }});
            if (collision.hit)
            {
                light = GenerateRandomColor(0.5f, 0.78f);
                dark = GenerateRandomColor(0.4f, 0.58f);
            }
        }

        // Text layers
        if (IsKeyPressed(KEY_HOME) || (frame == 460)) { if (layers > 1) --layers; }
        else if (IsKeyPressed(KEY_END) || (frame == 300) || (frame == 360)) { if (layers < TEXT_MAX_LAYERS) ++layers; }

        // Text size / spacing / line spacing
        if (IsKeyPressed(KEY_LEFT) || (frame == 80)) fontSize -= 0.5f;
        else if (IsKeyPressed(KEY_RIGHT) || (frame == 140) || (frame == 470)) fontSize += 0.5f;
        else if (IsKeyPressed(KEY_UP) || (frame == 200)) fontSpacing -= 0.1f;
        else if (IsKeyPressed(KEY_DOWN) || (frame == 240)) fontSpacing += 0.1f;
        else if (IsKeyPressed(KEY_TAB) || (frame == 420))
        {
            multicolor = !multicolor;
            if (multicolor)
            {
                for (int i = 0; i < TEXT_MAX_LAYERS; i++)
                {
                    multi[i] = GenerateRandomColor(0.5f, 0.8f);
                    multi[i].a = GetRandomValue(0, 255);
                }
            }
        }

        // Text input (GetCharPressed is always 0 on PSP: scheduled characters/keys)
        int ch = GetCharPressed();
        if ((ch == 0) && (frame == 270)) ch = '!';
        if (IsKeyPressed(KEY_BACKSPACE) || (frame == 220))
        {
            int len = TextLength(text);
            if (len > 0) text[len - 1] = '\0';
        }
        else if (IsKeyPressed(KEY_ENTER) || (frame == 250))
        {
            int len = TextLength(text);
            if (len < (int)sizeof(text) - 1)
            {
                text[len] = '\n';
                text[len+1] = '\0';
            }
        }
        else if (ch != 0)
        {
            int len = TextLength(text);
            if (len < (int)sizeof(text) - 1)
            {
                text[len] = (char)ch;
                text[len+1] = '\0';
            }
        }

        tbox = MeasureTextWave3D(font, text, fontSize, fontSpacing, lineSpacing);
        quads = 0;
        float time = (float)frame/60.0f;

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode3D(camera);
                matCube.maps[MATERIAL_MAP_DIFFUSE].color = dark;
                DrawMesh(meshCube, matCube, MatrixTranslate(cubePosition.x, cubePosition.y, cubePosition.z));
                DrawCubeWires3D(cubePosition, 2.1f, 2.1f, 2.1f, light);
                DrawGrid(10, 2.0f);
                rlDrawRenderBatchActive();      // flush the cube/grid under depth test

                // G9 rewrite: alpha blend instead of the alpha-discard shader; depth test off
                // for the 3D text and the batch flushed while disabled (no depth-mask API).
                rlDisableDepthTest();
                rlSetTexture(font.texture.id);

                // Draw the 3D text above the red cube
                for (int i = 0; i < layers; i++)
                {
                    Color clr = light;
                    if (multicolor) clr = multi[i];
                    DrawTextWave3D(font, text, (Vector3){ -tbox.x/2.0f, layerDistance*i, -4.5f }, fontSize, fontSpacing, lineSpacing, true, &wcfg, time, clr, rotText);
                }
                if (SHOW_TEXT_BOUNDRY) DrawCubeWiresRotated((Vector3){ 0.0f, 0.0f, -4.5f + tbox.z/2 }, tbox, rotText, dark);

                bool slb = SHOW_LETTER_BOUNDRY;
                SHOW_LETTER_BOUNDRY = false;

                // Draw 3D options (use default font)
                char *opt = (char *)TextFormat("< SIZE: %2.1f >", fontSize);
                quads += TextLength(opt);
                Vector2 m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                Vector3 pos = { -m.x/2.0f, 0.01f, 2.0f };
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, BLUE, rotOpt);
                pos.z += 0.5f + m.y;

                opt = (char *)TextFormat("< SPACING: %2.1f >", fontSpacing);
                quads += TextLength(opt);
                m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, BLUE, rotOpt);
                pos.z += 0.5f + m.y;

                opt = (char *)TextFormat("< LINE: %2.1f >", lineSpacing);
                quads += TextLength(opt);
                m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, BLUE, rotOpt);
                pos.z += 0.5f + m.y;

                opt = (char *)TextFormat("< LBOX: %3s >", slb? "ON" : "OFF");
                quads += TextLength(opt);
                m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, RED, rotOpt);
                pos.z += 0.5f + m.y;

                opt = (char *)TextFormat("< TBOX: %3s >", SHOW_TEXT_BOUNDRY? "ON" : "OFF");
                quads += TextLength(opt);
                m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, RED, rotOpt);
                pos.z += 0.5f + m.y;

                opt = (char *)TextFormat("< LAYER DISTANCE: %.3f >", layerDistance);
                quads += TextLength(opt);
                m = MeasureTextEx(GetFontDefault(), opt, 0.8f, 0.1f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.8f, 0.1f, 0.0f, false, DARKPURPLE, rotOpt);

                // Draw 3D info text (use default font)
                opt = "All the text displayed here is in 3D";
                quads += 36;
                m = MeasureTextEx(GetFontDefault(), opt, 1.0f, 0.05f);
                pos = (Vector3){ -m.x/2.0f, 0.01f, 2.0f };
                DrawText3D(GetFontDefault(), opt, pos, 1.0f, 0.05f, 0.0f, false, DARKBLUE, rotOpt);
                pos.z += 1.5f + m.y;

                opt = "press [Left]/[Right] to change the font size";
                quads += 44;
                m = MeasureTextEx(GetFontDefault(), opt, 0.6f, 0.05f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.6f, 0.05f, 0.0f, false, DARKBLUE, rotOpt);
                pos.z += 0.5f + m.y;

                opt = "press [Up]/[Down] to change the font spacing";
                quads += 44;
                m = MeasureTextEx(GetFontDefault(), opt, 0.6f, 0.05f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.6f, 0.05f, 0.0f, false, DARKBLUE, rotOpt);
                pos.z += 0.5f + m.y;

                opt = "press [Tab] to toggle multicolor mode";
                quads += 37;
                m = MeasureTextEx(GetFontDefault(), opt, 0.6f, 0.05f);
                pos.x = -m.x/2.0f;
                DrawText3D(GetFontDefault(), opt, pos, 0.6f, 0.05f, 0.0f, false, DARKBLUE, rotOpt);

                rlDrawRenderBatchActive();      // flush the text quads while depth test is off
                rlEnableDepthTest();
                rlSetTexture(0);
                SHOW_LETTER_BOUNDRY = slb;
            EndMode3D();

            // Draw 2D info text & stats (upstream 800x450 virtual frame)
            BeginMode2D(PspSceneCamera());
                DrawText("Drag & drop a font file to change the font!\nType something, see what happens!\n\n"
                "Press [F3] to toggle the camera", 10, 35, 10, BLACK);

                quads += TextLength(text)*2*layers;
                char *tmp = (char *)TextFormat("%2i layer(s) | %4i quads (%4i verts)", layers, quads, quads*4);
                int width = MeasureText(tmp, 10);
                DrawText(tmp, 800 - 20 - width, 10, 10, DARKGREEN);

                tmp = "[Home]/[End] to add/remove 3D text layers";
                width = MeasureText(tmp, 10);
                DrawText(tmp, 800 - 20 - width, 25, 10, DARKGRAY);

                tmp = "[Tab] to toggle multicolor mode";
                width = MeasureText(tmp, 10);
                DrawText(tmp, 800 - 20 - width, 40, 10, DARKGRAY);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i layers %i quads %i size %.1f fps %i",
                                            frame + 1, layers, quads, fontSize, GetFPS());
    }

    UnloadMesh(meshCube);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

static void DrawCubeWires3D(Vector3 center, float w, float h, float d, Color color)
{
    const float x = w/2.0f, y = h/2.0f, z = d/2.0f;
    Vector3 c[8] = {
        { center.x - x, center.y - y, center.z - z }, { center.x + x, center.y - y, center.z - z },
        { center.x + x, center.y + y, center.z - z }, { center.x - x, center.y + y, center.z - z },
        { center.x - x, center.y - y, center.z + z }, { center.x + x, center.y - y, center.z + z },
        { center.x + x, center.y + y, center.z + z }, { center.x - x, center.y + y, center.z + z }
    };
    DrawLine3D(c[0], c[1], color); DrawLine3D(c[1], c[2], color);
    DrawLine3D(c[2], c[3], color); DrawLine3D(c[3], c[0], color);
    DrawLine3D(c[4], c[5], color); DrawLine3D(c[5], c[6], color);
    DrawLine3D(c[6], c[7], color); DrawLine3D(c[7], c[4], color);
    DrawLine3D(c[0], c[4], color); DrawLine3D(c[1], c[5], color);
    DrawLine3D(c[2], c[6], color); DrawLine3D(c[3], c[7], color);
}

static void DrawCubeWiresRotated(Vector3 position, Vector3 size, Matrix rot, Color color)
{
    const float x = size.x/2.0f, y = size.y/2.0f, z = size.z/2.0f;
    Vector3 l[8] = {
        { -x, -y, -z }, { x, -y, -z }, { x, y, -z }, { -x, y, -z },
        { -x, -y, z },  { x, -y, z },  { x, y, z },  { -x, y, z }
    };
    Vector3 c[8];
    for (int i = 0; i < 8; i++) c[i] = Vector3Transform(Vector3Add(position, l[i]), rot);
    DrawLine3D(c[0], c[1], color); DrawLine3D(c[1], c[2], color);
    DrawLine3D(c[2], c[3], color); DrawLine3D(c[3], c[0], color);
    DrawLine3D(c[4], c[5], color); DrawLine3D(c[5], c[6], color);
    DrawLine3D(c[6], c[7], color); DrawLine3D(c[7], c[4], color);
    DrawLine3D(c[0], c[4], color); DrawLine3D(c[1], c[5], color);
    DrawLine3D(c[2], c[6], color); DrawLine3D(c[3], c[7], color);
}

static void DrawTextCodepoint3D(Font font, int codepoint, Vector3 position, float fontSize, bool backface, Color tint, Matrix rot)
{
    int index = GetGlyphIndex(font, codepoint);
    float scale = fontSize/(float)font.baseSize;

    position.x += (float)(font.glyphs[index].offsetX - font.glyphPadding)*scale;
    position.z += (float)(font.glyphs[index].offsetY - font.glyphPadding)*scale;

    Rectangle srcRec = { font.recs[index].x - (float)font.glyphPadding, font.recs[index].y - (float)font.glyphPadding,
                         font.recs[index].width + 2.0f*font.glyphPadding, font.recs[index].height + 2.0f*font.glyphPadding };

    float width = (float)(font.recs[index].width + 2.0f*font.glyphPadding)*scale;
    float height = (float)(font.recs[index].height + 2.0f*font.glyphPadding)*scale;

    if (font.texture.id > 0)
    {
        const float tx = srcRec.x/font.texture.width;
        const float ty = srcRec.y/font.texture.height;
        const float tw = (srcRec.x+srcRec.width)/font.texture.width;
        const float th = (srcRec.y+srcRec.height)/font.texture.height;

        Vector3 bl = Vector3Transform(position, rot);
        Vector3 br = Vector3Transform(Vector3Add(position, (Vector3){ width, 0.0f, 0.0f }), rot);
        Vector3 tr2 = Vector3Transform(Vector3Add(position, (Vector3){ width, 0.0f, height }), rot);
        Vector3 tl = Vector3Transform(Vector3Add(position, (Vector3){ 0.0f, 0.0f, height }), rot);

        if (SHOW_LETTER_BOUNDRY)
            DrawCubeWiresRotated(Vector3Add(position, (Vector3){ width/2.0f, 0.0f, height/2.0f }), (Vector3){ width, LETTER_BOUNDRY_SIZE, height }, rot, LETTER_BOUNDRY_COLOR);

        rlBegin(RL_QUADS);
            rlColor4ub(tint.r, tint.g, tint.b, tint.a);

            rlNormal3f(0.0f, 1.0f, 0.0f);
            rlTexCoord2f(tx, ty); rlVertex3f(bl.x, bl.y, bl.z);
            rlTexCoord2f(tx, th); rlVertex3f(tl.x, tl.y, tl.z);
            rlTexCoord2f(tw, th); rlVertex3f(tr2.x, tr2.y, tr2.z);
            rlTexCoord2f(tw, ty); rlVertex3f(br.x, br.y, br.z);

            if (backface)
            {
                rlNormal3f(0.0f, -1.0f, 0.0f);
                rlTexCoord2f(tx, ty); rlVertex3f(bl.x, bl.y, bl.z);
                rlTexCoord2f(tw, ty); rlVertex3f(br.x, br.y, br.z);
                rlTexCoord2f(tw, th); rlVertex3f(tr2.x, tr2.y, tr2.z);
                rlTexCoord2f(tx, th); rlVertex3f(tl.x, tl.y, tl.z);
            }
        rlEnd();
    }
}

static void DrawText3D(Font font, const char *text, Vector3 position, float fontSize, float fontSpacing, float lineSpacing, bool backface, Color tint, Matrix rot)
{
    int length = TextLength(text);
    float textOffsetY = 0.0f;
    float textOffsetX = 0.0f;
    float scale = fontSize/(float)font.baseSize;

    for (int i = 0; i < length;)
    {
        int codepointByteCount = 0;
        int codepoint = GetCodepoint(&text[i], &codepointByteCount);
        int index = GetGlyphIndex(font, codepoint);
        if (codepoint == 0x3f) codepointByteCount = 1;

        if (codepoint == '\n')
        {
            textOffsetY += fontSize + lineSpacing;
            textOffsetX = 0.0f;
        }
        else
        {
            if ((codepoint != ' ') && (codepoint != '\t'))
            {
                DrawTextCodepoint3D(font, codepoint, (Vector3){ position.x + textOffsetX, position.y, position.z + textOffsetY }, fontSize, backface, tint, rot);
            }
            if (font.glyphs[index].advanceX == 0) textOffsetX += (float)font.recs[index].width*scale + fontSpacing;
            else textOffsetX += (float)font.glyphs[index].advanceX*scale + fontSpacing;
        }
        i += codepointByteCount;
    }
}

static void DrawTextWave3D(Font font, const char *text, Vector3 position, float fontSize, float fontSpacing, float lineSpacing, bool backface, WaveTextConfig *config, float time, Color tint, Matrix rot)
{
    int length = TextLength(text);
    float textOffsetY = 0.0f;
    float textOffsetX = 0.0f;
    float scale = fontSize/(float)font.baseSize;
    bool wave = false;

    for (int i = 0, k = 0; i < length; ++k)
    {
        int codepointByteCount = 0;
        int codepoint = GetCodepoint(&text[i], &codepointByteCount);
        int index = GetGlyphIndex(font, codepoint);
        if (codepoint == 0x3f) codepointByteCount = 1;

        if (codepoint == '\n')
        {
            textOffsetY += fontSize + lineSpacing;
            textOffsetX = 0.0f;
            k = 0;
        }
        else if (codepoint == '~')
        {
            if (GetCodepoint(&text[i+1], &codepointByteCount) == '~')
            {
                codepointByteCount += 1;
                wave = !wave;
            }
        }
        else
        {
            if ((codepoint != ' ') && (codepoint != '\t'))
            {
                Vector3 pos = position;
                if (wave)
                {
                    pos.x += sinf(time*config->waveSpeed.x-k*config->waveOffset.x)*config->waveRange.x;
                    pos.y += sinf(time*config->waveSpeed.y-k*config->waveOffset.y)*config->waveRange.y;
                    pos.z += sinf(time*config->waveSpeed.z-k*config->waveOffset.z)*config->waveRange.z;
                }
                DrawTextCodepoint3D(font, codepoint, (Vector3){ pos.x + textOffsetX, pos.y, pos.z + textOffsetY }, fontSize, backface, tint, rot);
            }
            if (font.glyphs[index].advanceX == 0) textOffsetX += (float)font.recs[index].width*scale + fontSpacing;
            else textOffsetX += (float)font.glyphs[index].advanceX*scale + fontSpacing;
        }
        i += codepointByteCount;
    }
}

static Vector3 MeasureTextWave3D(Font font, const char *text, float fontSize, float fontSpacing, float lineSpacing)
{
    int len = TextLength(text);
    int tempLen = 0;
    int lenCounter = 0;
    float tempTextWidth = 0.0f;
    float scale = fontSize/(float)font.baseSize;
    float textHeight = scale;
    float textWidth = 0.0f;
    int letter = 0;
    int index = 0;

    for (int i = 0; i < len; i++)
    {
        int next = 0;
        letter = GetCodepoint(&text[i], &next);
        index = GetGlyphIndex(font, letter);
        if (letter == 0x3f) next = 1;
        i += next - 1;

        if (letter != '\n')
        {
            if (letter == '~' && GetCodepoint(&text[i+1], &next) == '~')
            {
                i++;
            }
            else
            {
                lenCounter++;
                if (font.glyphs[index].advanceX != 0) textWidth += font.glyphs[index].advanceX*scale;
                else textWidth += (font.recs[index].width + font.glyphs[index].offsetX)*scale;
            }
        }
        else
        {
            if (tempTextWidth < textWidth) tempTextWidth = textWidth;
            lenCounter = 0;
            textWidth = 0.0f;
            textHeight += fontSize + lineSpacing;
        }
        if (tempLen < lenCounter) tempLen = lenCounter;
    }

    if (tempTextWidth < textWidth) tempTextWidth = textWidth;

    Vector3 vec = { 0 };
    vec.x = tempTextWidth + (float)((tempLen - 1)*fontSpacing);
    vec.y = 0.25f;
    vec.z = textHeight;
    return vec;
}

static Color GenerateRandomColor(float s, float v)
{
    const float Phi = 0.618033988749895f;
    float h = (float)GetRandomValue(0, 360);
    h = fmodf((h + h*Phi), 360.0f);
    return ColorFromHSV(h, s, v);
}
