/*******************************************************************************************
*
*   load_path - the one-shot costs of getting an asset onto the PSP, measured separately
*   from the steady frame (sprint 052 T5).
*
*   Each row is bracketed by the profile clock: read (LoadFileData, the memory-stick open
*   and read), decode (LoadImageFromMemory), upload (LoadTextureFromImage), font read, font
*   atlas (LoadFontFromMemory). No decode happens inside the frame loop, so the steady
*   ZONE/FRAME rows are the draw cost with the assets already resident.
*
*   Assets are read from host0:/loadpath/. Run it through PSPLink with usbhostfs_pc serving
*   a root that contains that directory.
*
********************************************************************************************/

#include <pspkernel.h>
#include <stdio.h>

#include "raylib.h"
#include "psp_profile.h"

PSP_MODULE_INFO("load_path", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef LOAD_FRAMES
    #define LOAD_FRAMES 120
#endif
#ifndef LOAD_VSYNC
    #define LOAD_VSYNC 1
#endif
#ifndef LOAD_DIR
    #define LOAD_DIR "host0:/loadpath"
#endif

int main(void)
{
    InitWindow(480, 272, "load path");
    PSP_SetVsync(LOAD_VSYNC);
    SetTargetFPS(0);

    long long us;
    unsigned long long t0;

    int pngSize = 0;
    t0 = PSP_PROF_T0();
    unsigned char *png = LoadFileData(LOAD_DIR "/logo.png", &pngSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("read_png", us);

    t0 = PSP_PROF_T0();
    Image img = LoadImageFromMemory(".png", png, pngSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("decode_png", us);

    t0 = PSP_PROF_T0();
    Texture2D tex = LoadTextureFromImage(img);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("upload_png", us);

    UnloadImage(img);
    UnloadFileData(png);

    int ttfSize = 0;
    t0 = PSP_PROF_T0();
    unsigned char *ttf = LoadFileData(LOAD_DIR "/pixantiqua.ttf", &ttfSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("read_ttf", us);

    t0 = PSP_PROF_T0();
    Font font = LoadFontFromMemory(".ttf", ttf, ttfSize, 32, NULL, 0);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("font_atlas", us);

    UnloadFileData(ttf);
    TraceLog(LOG_INFO, "LOADED png=%dx%d ttf=%d bytes glyphs=%d",
             tex.width, tex.height, ttfSize, font.glyphCount);

    int frames = 0;
    char hud[24] = "0 frames";
    while (!WindowShouldClose())
    {
        PSP_PROF_FRAME_START();

        PSP_PROF_BEGIN(PSP_ZONE_UPDATE);
        float x = (float)(frames % 300) - 100.0f;   // moves, so the zone covers real work
        if ((frames % 60) == 0) snprintf(hud, sizeof(hud), "%d frames", frames);
        PSP_PROF_END(PSP_ZONE_UPDATE);

        PSP_PROF_BEGIN(PSP_ZONE_DRAW);
        BeginDrawing();
            ClearBackground((Color){ 10, 14, 28, 255 });
            DrawTexture(tex, (int)x, 60, RAYWHITE);
            DrawTextEx(font, "load_path: read, decode, upload", (Vector2){ 14.0f, 14.0f }, 20.0f, 2.0f, RAYWHITE);
            DrawText(hud, 14, 220, 20, (Color){ 120, 220, 160, 255 });
        EndDrawing();
        PSP_PROF_END(PSP_ZONE_DRAW);

        PSP_PROF_FRAME_END();

        frames++;
        if (frames >= LOAD_FRAMES) break;
    }

    PSP_PROF_DUMP("LOADPATH");
    TraceLog(LOG_INFO, "DONE frames %d", frames);
    sceKernelSleepThread();

    return 0;
}
