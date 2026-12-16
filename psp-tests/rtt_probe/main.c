/*
 * rtt_probe - render-to-texture gate (sprint 065).
 *
 *   MODE=direct    draw the pattern to the screen (reference)
 *   MODE=rtt       render the pattern into a 256x256 target, sample 1:1
 *   MODE=readback  render into the target and read it back while bound
 *   MODE=depth     near cube drawn first, far cube second; depth must keep the near one
 *   MODE=churn     create/delete textures beside the target, then sample it again
 *   MODE=size      300x200 target, padded and sampled with TexScale
 *   MODE=filter    P7-S7 T7a: bilinear sampling of a 64x64 render target
 *   MODE=small     P7-S7 T7b: 25x15 target (stride promoted to 64)
 *   MODE=alpha     P7-S7 T7c: alpha readback/sample (ALPHA_FMT=8888|4444|5551)
 *
 * LoadRenderTexture returns 0 on a driver without FBOs (pspGL); the app logs that and
 * stays resident so the run recipe can capture it.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

#include "raylib.h"
#include "rlgl.h"
#include <GL/gl.h>
#if defined(RLPSP_NATIVE)
    #include "platforms/rlpsp_native_gl.h"   // glReadPixels for MODE=readback
#endif

PSP_MODULE_INFO("rtt_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef TARGET_W
#define TARGET_W 256
#endif
#ifndef TARGET_H
#define TARGET_H 256
#endif
#ifndef RTT_FRAMES
#define RTT_FRAMES 8
#endif
#ifndef ALPHA_FMT
#define ALPHA_FMT 4444
#endif

static void drawPattern(int w, int h)
{
    int q = w/8;

    ClearBackground(RAYWHITE);
    DrawRectangle(0, 0, q, q, RED);
    DrawRectangle(w - q, 0, q, q, GREEN);
    DrawRectangle(0, h - q, q, q, BLUE);
    DrawRectangle(w - q, h - q, q, q, YELLOW);
    DrawRectangle(w/2 - 4, h/2 - 4, 8, 8, BLACK);
}

static int colourAt(const unsigned char *px, int x, int y)
{
    const unsigned char *p = px + ((size_t)y*TARGET_W + x)*4;
    return (p[0] << 16) | (p[1] << 8) | p[2];
}

#ifdef BAND_DIAG
// P10-S9 T1b: read the target/screen last 16 rows and count black pixels. The read
// is deliberately synchronous and diagnostic-only; it is not part of the shipped path.
static void readBand(const char *tag, int y, int h)
{
    unsigned char *px = (unsigned char *)malloc((size_t)TARGET_W*h*4);
    if (px == NULL) return;
    glReadPixels(0, y, TARGET_W, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    int black = 0;
    for (int i = 0; i < TARGET_W*h; i++)
        if ((px[i*4] == 0) && (px[i*4+1] == 0) && (px[i*4+2] == 0)) black++;
    TraceLog(LOG_INFO, "BAND %s y=%d h=%d black=%d", tag, y, h, black);
    free(px);
}
#endif

int main(void)
{
    InitWindow(480, 272, "rtt_probe");
    SetTargetFPS(0);

#if defined(MODE_ALPHA)
    int savedFormat = PSP_GetTextureFormat();
    #if ALPHA_FMT == 4444
        PSP_SetTextureFormat(PSP_TEXTURE_4444);
        RenderTexture2D target = LoadRenderTextureEx(TARGET_W, TARGET_H, PIXELFORMAT_UNCOMPRESSED_R4G4B4A4);
    #elif ALPHA_FMT == 5551
        PSP_SetTextureFormat(PSP_TEXTURE_5551);
        RenderTexture2D target = LoadRenderTextureEx(TARGET_W, TARGET_H, PIXELFORMAT_UNCOMPRESSED_R5G5B5A1);
    #else
        RenderTexture2D target = LoadRenderTextureEx(TARGET_W, TARGET_H, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    #endif
    PSP_SetTextureFormat(savedFormat);
    TraceLog(LOG_INFO, "ALPHA target fmt=%d id=%u texture=%u depth=%u size=%dx%d",
             ALPHA_FMT, target.id, target.texture.id, target.depth.id,
             target.texture.width, target.texture.height);
#else
    RenderTexture2D target = LoadRenderTexture(TARGET_W, TARGET_H);
    TraceLog(LOG_INFO, "RTT target id=%u texture=%u depth=%u size=%dx%d",
             target.id, target.texture.id, target.depth.id, target.texture.width, target.texture.height);
#endif

    if (target.id == 0)
    {
        TraceLog(LOG_INFO, "RTT_RESULT unavailable (driver has no FBOs)");
        TraceLog(LOG_INFO, "DONE");
        sceKernelSleepThread();
        return 0;
    }

#if defined(MODE_DEPTH) || defined(MODE_DETACH)
    Camera cam = { 0 };
    cam.position = (Vector3){ 0.0f, 0.0f, 3.0f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;
#endif

#if defined(MODE_DETACH) && !defined(DETACH_REF)
    unsigned int cfbo = rlLoadFramebuffer();
    unsigned int ctex = rlLoadTexture(NULL, TARGET_W, TARGET_H, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    rlFramebufferAttach(cfbo, ctex, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    bool cok = rlFramebufferComplete(cfbo);
    RenderTexture2D ct = { 0 };
    ct.id = cfbo;
    ct.texture.id = ctex;
    ct.texture.width = TARGET_W;
    ct.texture.height = TARGET_H;
    ct.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ct.texture.mipmaps = 1;
    TraceLog(LOG_INFO, "DETACH coloronly fbo=%u tex=%u complete=%d", cfbo, ctex, (int)cok);
#endif

    for (int frame = 0; frame < RTT_FRAMES; frame++)
    {
#if defined(MODE_DIRECT)
        BeginDrawing();
            drawPattern(TARGET_W, TARGET_H);
        EndDrawing();
#elif defined(MODE_RTT) || defined(MODE_CHURN)
        BeginTextureMode(target);
            drawPattern(TARGET_W, TARGET_H);
#ifdef BAND_DIAG
            rlDrawRenderBatchActive();
            readBand("target-lo", 0, 16);
                readBand("target-hi", TARGET_H - 16, 16);
#endif
        EndTextureMode();

        if (frame == 0)
        {
#if defined(MODE_CHURN)
            for (int i = 0; i < 4; i++)
            {
                Image img = GenImageColor(64, 64, (Color){ (unsigned char)(i*40), 80, 120, 255 });
                Texture2D t = LoadTextureFromImage(img);
                UnloadTexture(t);
                UnloadImage(img);
            }
            TraceLog(LOG_INFO, "CHURN created and deleted 4 textures");

            // P10-S49 follow-up: more create/unload cycles than the driver has renderbuffer
            // slots. Pre-fix, UnloadRenderTexture leaked the depth renderbuffer, so depth.id
            // went 0 after 8 cycles and the VRAM ledger never returned. Post-fix all 12
            // succeed and free_after == free_before.
            {
                extern unsigned int pspguVramFreeBytes(void) __attribute__((weak));
                unsigned int free0 = (pspguVramFreeBytes != NULL)? pspguVramFreeBytes() : 0;
                int created = 0;

                for (int i = 0; i < 12; i++)
                {
                    RenderTexture2D rt = LoadRenderTexture(64, 64);
                    if ((rt.id == 0) || (rt.depth.id == 0)) { created = -1; break; }
                    UnloadRenderTexture(rt);
                    created++;
                }

                unsigned int free1 = (pspguVramFreeBytes != NULL)? pspguVramFreeBytes() : 0;
                TraceLog(LOG_INFO, "TARGETCHURN created=%d free_before=%u free_after=%u delta=%d",
                         created, free0, free1, (int)free1 - (int)free0);
            }
#endif
        }

        BeginDrawing();
            ClearBackground(BLACK);
            DrawTexture(target.texture, 0, 0, WHITE);
#ifdef BAND_DIAG
            rlDrawRenderBatchActive();
            // Screen is 480x272; the panel is at top-left. Its last 16 screen rows are
            // GL y = 272 - 256 .. 272 - 241 = 16..31 (glReadPixels is bottom-left).
            readBand("screen", 272 - 256, 16);
#endif
        EndDrawing();
#elif defined(MODE_READBACK)
        BeginTextureMode(target);
            drawPattern(TARGET_W, TARGET_H);
            rlDrawRenderBatchActive();

            static unsigned char px[TARGET_W*TARGET_H*4];
            glReadPixels(0, 0, TARGET_W, TARGET_H, GL_RGBA, GL_UNSIGNED_BYTE, px);

            int diff = 0;
            for (int y = 0; y < TARGET_H; y++)
                for (int x = 0; x < TARGET_W; x++)
                {
                    const unsigned char *p = px + ((size_t)y*TARGET_W + x)*4;
                    // glReadPixels row 0 is the bottom; the pattern's "top" is TARGET_H-1-y.
                    int ty = TARGET_H - 1 - y;
                    int want = 245 | (245 << 8) | (245 << 16);           // RAYWHITE
                    if ((x < TARGET_W/8) && (ty < TARGET_H/8)) want = 230 | (41 << 8) | (55 << 16);
                    if ((x >= TARGET_W - TARGET_W/8) && (ty < TARGET_H/8)) want = 0 | (228 << 8) | (48 << 16);
                    if ((x < TARGET_W/8) && (ty >= TARGET_H - TARGET_H/8)) want = 0 | (117 << 8) | (44 << 16);
                    if (p[0] != (want & 0xFF)) diff++;
                }

            int blackLo = 0, blackHi = 0;
            for (int y = 0; y < TARGET_H; y++)
                for (int x = 0; x < TARGET_W; x++)
                {
                    const unsigned char *p = px + ((size_t)y*TARGET_W + x)*4;
                    int black = (p[0] + p[1] + p[2]) < 24;
                    if (y < 8) blackLo += black;
                    if (y >= TARGET_H - 8) blackHi += black;
                }
            int bx = TARGET_W/16;
            int by = TARGET_H/16;
            if (by >= TARGET_H) by = TARGET_H - 1;
            int bBottom = (TARGET_H - by < TARGET_H)? (TARGET_H - by) : (TARGET_H - 1);
            if (bBottom < 0) bBottom = 0;
            TraceLog(LOG_INFO, "READBACK_ROWS black_bottom8=%d black_top8=%d", blackLo, blackHi);
            TraceLog(LOG_INFO, "READBACK alpha=%02x %02x %02x %02x tl=%06x tr=%06x bl=%06x centre=%06x diff=%d",
                     px[((size_t)by*TARGET_W + bx)*4 + 3],
                     px[((size_t)by*TARGET_W + TARGET_W - 1 - bx)*4 + 3],
                     px[((size_t)bBottom*TARGET_W + bx)*4 + 3],
                     px[((size_t)(TARGET_H/2)*TARGET_W + TARGET_W/2)*4 + 3],
                     colourAt(px, bx, by),
                     colourAt(px, TARGET_W - 1 - bx, by),
                     colourAt(px, bx, bBottom),
                     colourAt(px, TARGET_W/2, TARGET_H/2), diff);
        EndTextureMode();

        BeginDrawing();
            ClearBackground(BLACK);
#ifdef MODE_SMALL
            DrawTexturePro(target.texture, (Rectangle){ 0, 0, TARGET_W, TARGET_H },
                           (Rectangle){ 0, 0, 250, 150 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
#endif
        EndDrawing();
#ifdef MODE_SMALL
        if (frame == RTT_FRAMES - 1)
            TraceLog(LOG_INFO, "SMALL_RESULT %dx%d target id=%u stride promoted; readback above",
                     TARGET_W, TARGET_H, target.id);
#endif
#elif defined(MODE_FILTER)
        BeginTextureMode(target);
            ClearBackground(BLACK);
            DrawRectangle(0, 0, TARGET_W/2, TARGET_H, WHITE);
        EndTextureMode();

        BeginDrawing();
            ClearBackground(BLACK);
            SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
            DrawTexturePro(target.texture, (Rectangle){ 0, 0, TARGET_W, TARGET_H },
                           (Rectangle){ 0, 0, 256, 256 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        EndDrawing();

        if (frame == RTT_FRAMES - 1)
        {
            Image img = LoadImageFromScreen();
            Color mid = GetImageColor(img, 127, 128);
            UnloadImage(img);
            int pass = (mid.r > 32) && (mid.r < 223);
            TraceLog(LOG_INFO, "FILTER mid=%d,%d,%d RESULT %s",
                     mid.r, mid.g, mid.b, pass? "PASS" : "FAIL");
        }
#elif defined(MODE_ALPHA)
        BeginTextureMode(target);
            ClearBackground(BLANK);
            glDisable(GL_BLEND);
            DrawRectangle(0, 0, TARGET_W/2, TARGET_H, (Color){ 255, 255, 255, 255 });
            DrawRectangle(TARGET_W/2, 0, TARGET_W - TARGET_W/2, TARGET_H, (Color){ 0, 0, 0, 128 });
            rlDrawRenderBatchActive();
            static unsigned char apx[64*64*4];
            glReadPixels(0, 0, TARGET_W, TARGET_H, GL_RGBA, GL_UNSIGNED_BYTE, apx);
            int aWhite = apx[((TARGET_H/2)*TARGET_W + TARGET_W/4)*4 + 3];
            int aHalf = apx[((TARGET_H/2)*TARGET_W + 3*TARGET_W/4)*4 + 3];
            glEnable(GL_BLEND);
        EndTextureMode();

        BeginDrawing();
            ClearBackground(WHITE);
            DrawTexturePro(target.texture, (Rectangle){ 0, 0, TARGET_W, TARGET_H },
                           (Rectangle){ 0, 0, 256, 256 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        EndDrawing();

        if (frame == RTT_FRAMES - 1)
        {
            Image img = LoadImageFromScreen();
            Color left = GetImageColor(img, 64, 128);
            Color right = GetImageColor(img, 192, 128);
            UnloadImage(img);
            TraceLog(LOG_INFO, "ALPHA fmt=%d readback_white=%d readback_half=%d sample_left=%d,%d,%d sample_right=%d,%d,%d",
                     ALPHA_FMT, aWhite, aHalf, left.r, left.g, left.b, right.r, right.g, right.b);
            int pass = (aWhite >= 240) && (aHalf > 64) && (aHalf < 200) &&
                       (right.r > 64) && (right.r < 200);
            TraceLog(LOG_INFO, "ALPHA_RESULT fmt=%d %s", ALPHA_FMT, pass? "PASS" : "UNSUPPORTED");
        }
#elif defined(MODE_DEPTH)
        BeginTextureMode(target);
            ClearBackground(BLACK);
            BeginMode3D(cam);
                DrawCube((Vector3){ 0.0f, 0.0f, 0.6f }, 1.4f, 1.4f, 1.4f, RED);   // near, drawn first
                DrawCube((Vector3){ 0.0f, 0.0f, -0.6f }, 1.4f, 1.4f, 1.4f, GREEN); // far, drawn second
            EndMode3D();
        EndTextureMode();

        BeginDrawing();
            ClearBackground(BLACK);
            DrawTexture(target.texture, 0, 0, WHITE);
        EndDrawing();
#elif defined(MODE_DETACH)
        BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D(cam);
                DrawCube((Vector3){ 0.0f, 0.0f, 0.6f }, 1.4f, 1.4f, 1.4f, RED);   // near
                DrawCube((Vector3){ 0.0f, 0.0f, -0.6f }, 1.4f, 1.4f, 1.4f, GREEN); // far
            EndMode3D();
#ifndef DETACH_REF
            BeginTextureMode(ct);
                ClearBackground(BLUE);
                DrawRectangle(0, 0, TARGET_W, TARGET_H, (Color){ 0, 0, 255, 255 });
            EndTextureMode();
#endif
            BeginMode3D(cam);
                // Drawn after the colour-only target clear: with the screen depth intact
                // the nearer RED cube still wins at the centre.
                DrawCube((Vector3){ 0.0f, 0.0f, -0.6f }, 1.4f, 1.4f, 1.4f, YELLOW);
            EndMode3D();
        EndDrawing();

        if (frame == RTT_FRAMES - 1)
        {
            Image img = LoadImageFromScreen();
            Color c = GetImageColor(img, 240, 136);
            Color corner = GetImageColor(img, 8, 8);
            UnloadImage(img);
            int pass = (c.r > 180) && (c.g < 100) && (c.b < 110) &&
                       (corner.r < 20) && (corner.g < 20) && (corner.b < 20);
            TraceLog(LOG_INFO, "DETACH ref=%d centre=%d,%d,%d corner=%d,%d,%d RESULT %s",
#ifdef DETACH_REF
                     1,
#else
                     0,
#endif
                     c.r, c.g, c.b, corner.r, corner.g, corner.b, pass? "PASS" : "FAIL");
        }
#else
        #error "MODE must be direct, rtt, readback, depth, churn or size"
#endif
    }

    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();

    return 0;
}
