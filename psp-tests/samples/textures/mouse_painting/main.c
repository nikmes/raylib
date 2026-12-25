/*******************************************************************************************
*
*   raylib [textures] example - mouse painting (PSP port, P13-S10)
*
*   Ported from examples/textures/textures_mouse_painting.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The 800x450 canvas target cannot fit (pad 1024x512); it is created at
*   320x180 in 5650 (pad 512x256: colour 262,144 B + depth 278,528 B; attach
*   peak 802,816 B fits the verified budget) and displayed at the upstream
*   800x450 virtual size with a POSITIVE source height. Brush radius and paint
*   coordinates are scaled by 0.4 into the canvas; the palette, save button and
*   panel keep the upstream virtual coordinates. Nub mouse plus a deterministic
*   paint/clear/colour/erase/save frame schedule so the headless capture draws.
*   Save path: raylib's LoadImageFromTexture is blank on PSP (G7 open), so the
*   canvas is read back while bound with the low-level glReadPixels (rtt_probe
*   MODE=readback path), flipped top-down, and written with ExportImage to
*   host0:/my_amazing_texture_painting.png (GetApplicationDirectory is empty on
*   PSP). Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#if defined(RLPSP_NATIVE)
    #include "platforms/rlpsp_native_gl.h"   // glReadPixels for the save path
#endif
void rlDrawRenderBatchActive(void);     // rlgl.h: flush the pending batch before readback
#include "psp_input.h"

#define MAX_COLORS_COUNT    23          // Number of colors available
#define CANVAS_W 320
#define CANVAS_H 180
#define CANVAS_SCALE 0.4f               // 320/800 (and 180/450)

PSP_MODULE_INFO("mouse_painting", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

// Read the canvas target back while bound (rows are bottom-up in GL) and save
// it as a PNG with the upstream file name at the host0: root.
static bool SaveCanvas(RenderTexture2D target)
{
    const int w = target.texture.width;
    const int h = target.texture.height;
    unsigned char *px = (unsigned char *)MemAlloc((unsigned int)(w*h*4));

    BeginTextureMode(target);
        rlDrawRenderBatchActive();
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    EndTextureMode();

    Image image = { 0 };
    image.data = px;
    image.width = w;
    image.height = h;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    ImageFlipVertical(&image);
    bool ok = ExportImage(image, "host0:/my_amazing_texture_painting.png");
    MemFree(px);
    return ok;
}

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    const int screenWidth = 800;    // upstream virtual frame
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [textures] example - mouse painting");

    // Colors to choose from
    Color colors[MAX_COLORS_COUNT] = {
        RAYWHITE, YELLOW, GOLD, ORANGE, PINK, RED, MAROON, GREEN, LIME, DARKGREEN,
        SKYBLUE, BLUE, DARKBLUE, PURPLE, VIOLET, DARKPURPLE, BEIGE, BROWN, DARKBROWN,
        LIGHTGRAY, GRAY, DARKGRAY, BLACK };

    // Define colorsRecs data (for every rectangle)
    Rectangle colorsRecs[MAX_COLORS_COUNT] = { 0 };

    for (int i = 0; i < MAX_COLORS_COUNT; i++)
    {
        colorsRecs[i].x = 10 + 30.0f*i + 2*i;
        colorsRecs[i].y = 10;
        colorsRecs[i].width = 30;
        colorsRecs[i].height = 30;
    }

    int colorSelected = 0;
    int colorSelectedPrev = colorSelected;
    int colorMouseHover = -1;
    float brushSize = 20.0f;
    bool mouseWasPressed = false;

    Rectangle btnSaveRec = { 750, 10, 40, 30 };
    bool btnSaveMouseHover = false;
    bool showSaveMessage = false;
    int saveMessageCounter = 0;

    // Canvas target at 0.4x: 320x180 in 5650 with depth (pad 512x256)
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D target = LoadRenderTextureEx(CANVAS_W, CANVAS_H, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "RT mouse_painting_canvas %ix%i id=%u tex=%u depth=%u (5650)",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    // Clear render texture before entering the game loop
    BeginTextureMode(target);
        ClearBackground(colors[0]);
    EndTextureMode();

    SetTargetFPS(120);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Nub mouse + pad buttons, with a deterministic schedule for the capture
        Vector2 mousePos = PspMousePosition();
        bool leftDown = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        bool leftPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        bool leftReleased = IsGamepadButtonReleased(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        bool rightDown = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        bool rightReleased = IsGamepadButtonReleased(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        bool keyRight = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
        bool keyLeft = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
        bool keyClear = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
        bool keySave = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);

        // Schedule:
        //   0..39   hover palette swatch 5 (RED), press at 20 -> select RED
        //   50..170 paint a red wavy diagonal stroke
        //   180     clear (KEY_C)
        //   190..219 hover swatch 9 (LIME), press at 200 -> select LIME
        //   230..290 paint a lime wavy diagonal stroke
        //   300     KEY_RIGHT -> SKYBLUE
        //   310..335 right-button erase stripe
        //   340     KEY_LEFT -> back to LIME
        //   350     KEY_S -> save (240-frame "IMAGE SAVED!" overlay ends at 590)
        //   591..599 painting visible again with the brush preview circle
        if (frame < 40) { mousePos = (Vector2){ 175.0f, 25.0f }; if (frame == 20) leftPressed = true; }
        else if (frame < 180)
        {
            if (frame >= 50)
            {
                const float u = (float)(frame - 50)/120.0f;
                leftDown = true;
                mousePos = (Vector2){ 150.0f + u*500.0f, 100.0f + u*260.0f + sinf(u*6.2831853f*2.0f)*30.0f };
            }
        }
        else if (frame == 180) { keyClear = true; mousePos = (Vector2){ 400.0f, 225.0f }; }
        else if (frame < 230) { mousePos = (Vector2){ 313.0f, 25.0f }; if (frame == 200) leftPressed = true; }
        else if (frame < 300)
        {
            const float u = (float)(frame - 230)/59.0f;
            leftDown = true;
            mousePos = (Vector2){ 660.0f - u*480.0f, 110.0f + u*240.0f + sinf(u*6.2831853f)*40.0f };
        }
        else if (frame == 300) { keyRight = true; mousePos = (Vector2){ 400.0f, 225.0f }; }
        else if (frame < 340)
        {
            const float u = (float)(frame - 310)/25.0f;
            if (u < 0.0f) { mousePos = (Vector2){ 450.0f, 110.0f }; }
            else
            {
                rightDown = true;
                mousePos = (Vector2){ 450.0f, 110.0f + u*240.0f };
            }
        }
        else if (frame == 340) { keyLeft = true; mousePos = (Vector2){ 700.0f, 400.0f }; }
        else if (frame == 350) { keySave = true; mousePos = (Vector2){ 700.0f, 400.0f }; }
        else { mousePos = (Vector2){ 700.0f, 400.0f }; }

        // Update
        // Move between colors with keys
        if (keyRight) colorSelected++;
        else if (keyLeft) colorSelected--;

        if (colorSelected >= MAX_COLORS_COUNT) colorSelected = MAX_COLORS_COUNT - 1;
        else if (colorSelected < 0) colorSelected = 0;

        // Choose color with mouse
        for (int i = 0; i < MAX_COLORS_COUNT; i++)
        {
            if (CheckCollisionPointRec(mousePos, colorsRecs[i]))
            {
                colorMouseHover = i;
                break;
            }
            else colorMouseHover = -1;
        }

        if ((colorMouseHover >= 0) && leftPressed)
        {
            colorSelected = colorMouseHover;
            colorSelectedPrev = colorSelected;
        }

        // Change brush size (wheel step; PspMouseWheel schedules +1 at frame 90)
        brushSize += PspMouseWheel()*5;
        if (brushSize < 2) brushSize = 2;
        if (brushSize > 50) brushSize = 50;

        if (keyClear)
        {
            // Clear render texture to clear color
            BeginTextureMode(target);
                ClearBackground(colors[0]);
            EndTextureMode();
        }

        if (leftDown || leftPressed)
        {
            // Paint circle into render texture (scaled into the 0.4x canvas)
            BeginTextureMode(target);
                if (mousePos.y > 50) DrawCircle((int)(mousePos.x*CANVAS_SCALE), (int)(mousePos.y*CANVAS_SCALE), brushSize*CANVAS_SCALE, colors[colorSelected]);
            EndTextureMode();
        }

        if (rightDown)
        {
            if (!mouseWasPressed)
            {
                colorSelectedPrev = colorSelected;
                colorSelected = 0;
            }

            mouseWasPressed = true;

            // Erase circle from render texture
            BeginTextureMode(target);
                if (mousePos.y > 50) DrawCircle((int)(mousePos.x*CANVAS_SCALE), (int)(mousePos.y*CANVAS_SCALE), brushSize*CANVAS_SCALE, colors[0]);
            EndTextureMode();
        }
        else if (rightReleased && mouseWasPressed)
        {
            colorSelected = colorSelectedPrev;
            mouseWasPressed = false;
        }

        // Check mouse hover save button
        if (CheckCollisionPointRec(mousePos, btnSaveRec)) btnSaveMouseHover = true;
        else btnSaveMouseHover = false;

        // Image saving logic (save button release or KEY_S)
        if ((btnSaveMouseHover && leftReleased) || keySave)
        {
            bool saved = SaveCanvas(target);
            TraceLog(LOG_INFO, "SAVE host0:/my_amazing_texture_painting.png %s", saved? "OK" : "FAIL");
            showSaveMessage = true;
        }

        if (showSaveMessage)
        {
            // On saving, show a full screen message for 2 seconds
            saveMessageCounter++;
            if (saveMessageCounter > 240)
            {
                showSaveMessage = false;
                saveMessageCounter = 0;
            }
        }

        // Draw
        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                // Canvas displayed at the upstream 800x450 virtual size (positive height)
                DrawTexturePro(target.texture,
                    (Rectangle){ 0, 0, (float)target.texture.width, (float)target.texture.height },
                    (Rectangle){ 0, 0, (float)screenWidth, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

                // Draw drawing circle for reference
                if (mousePos.y > 50)
                {
                    if (rightDown) DrawCircleLines((int)mousePos.x, (int)mousePos.y, brushSize, GRAY);
                    else DrawCircle((int)mousePos.x, (int)mousePos.y, brushSize, colors[colorSelected]);
                }

                // Draw top panel
                DrawRectangle(0, 0, screenWidth, 50, RAYWHITE);
                DrawLine(0, 50, screenWidth, 50, LIGHTGRAY);

                // Draw color selection rectangles
                for (int i = 0; i < MAX_COLORS_COUNT; i++) DrawRectangleRec(colorsRecs[i], colors[i]);
                DrawRectangleLines(10, 10, 30, 30, LIGHTGRAY);

                if (colorMouseHover >= 0) DrawRectangleRec(colorsRecs[colorMouseHover], Fade(WHITE, 0.6f));

                DrawRectangleLinesEx((Rectangle){ colorsRecs[colorSelected].x - 2, colorsRecs[colorSelected].y - 2,
                                     colorsRecs[colorSelected].width + 4, colorsRecs[colorSelected].height + 4 }, 2, BLACK);

                // Draw save image button
                DrawRectangleLinesEx(btnSaveRec, 2, btnSaveMouseHover ? RED : BLACK);
                DrawText("SAVE!", 755, 20, 10, btnSaveMouseHover ? RED : BLACK);

                // Draw save image message
                if (showSaveMessage)
                {
                    DrawRectangle(0, 0, screenWidth, screenHeight, Fade(RAYWHITE, 0.8f));
                    DrawRectangle(0, 150, screenWidth, 80, BLACK);
                    DrawText("IMAGE SAVED!", 150, 180, 20, RAYWHITE);
                }
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i mouse %.0f,%.0f color %i brush %.1f fps %i",
                                            frame + 1, mousePos.x, mousePos.y, colorSelected, brushSize, GetFPS());
    }

    UnloadRenderTexture(target);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
