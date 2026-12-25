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
#include <pspthreadman.h>
#include <stdio.h>
#include <string.h>

#include <stdlib.h>
#include "raylib.h"
#include "psp_profile.h"
#include "psp_selfreport.h"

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
#ifndef LOAD_THREAD
    #define LOAD_THREAD 0
#endif
#ifndef RAW_ASSET
    #define RAW_ASSET 0
#endif
#ifndef LOAD_ARENA
    #define LOAD_ARENA 0
#endif
#ifndef LOAD_ARENA_KB
    #define LOAD_ARENA_KB 64
#endif

#if LOAD_ARENA
#include "platforms/rlpsp_mem.h"
static unsigned char loadArenaBacking[LOAD_ARENA_KB * 1024] __attribute__((aligned(64)));
static RlpspArena loadArena;
#endif
#ifndef THREAD_PRIO
    #define THREAD_PRIO 0x20
#endif

#if LOAD_THREAD
// T5: read and decode on a worker with a reserved stack; the render thread only uploads.
// Ownership: the worker writes png/ttf/img/font and sets done; the main thread touches
// them only after sceKernelWaitThreadEnd. No GL call leaves the main thread.
typedef struct LoadJob {
    unsigned char *png; int pngSize;
    Image img;
    unsigned char *ttf; int ttfSize;
    Font font;
    volatile int done;
} LoadJob;

static int LoaderThread(SceSize args, void *argp)
{
    (void)args;
    // StartThread copies the argument block; argp points at the copy, which holds &job.
    LoadJob *job = *(LoadJob **)argp;

    job->png = LoadFileData(LOAD_DIR "/logo.png", &job->pngSize);
    if (job->png != NULL) job->img = LoadImageFromMemory(".png", job->png, job->pngSize);
    job->ttf = LoadFileData(LOAD_DIR "/pixantiqua.ttf", &job->ttfSize);
    if (job->ttf != NULL) job->font = LoadFontFromMemory(".ttf", job->ttf, job->ttfSize, 32, NULL, 0);
    job->done = 1;
    return 0;
}
#endif

int main(void)
{
    InitWindow(480, 272, "load path");
    PSP_PROFILE_SELF_REPORT("load_path");
    PSP_SetVsync(LOAD_VSYNC);
    SetTargetFPS(0);

    long long us;
    unsigned long long t0;

    int pngSize = 0;
    int ttfSize = 0;
    Texture2D tex = { 0 };
    Font font = { 0 };

#if LOAD_THREAD
    static LoadJob job;
    unsigned long long start = (unsigned long long)sceKernelGetSystemTimeWide();
    SceUID thid = sceKernelCreateThread("loader", LoaderThread, THREAD_PRIO, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    SceKernelThreadInfo self;
    memset(&self, 0, sizeof(self));
    self.size = sizeof(self);
    sceKernelReferThreadStatus(sceKernelGetThreadId(), &self);
    TraceLog(LOG_INFO, "LOAD thread create=%d prio=%d mainprio=%d", thid, THREAD_PRIO, self.currentPriority);
    LoadJob *jobp = &job;
    if (thid >= 0) sceKernelStartThread(thid, sizeof(jobp), &jobp);

    unsigned long long worstGap = 0;
    int over20ms = 0;
    int spin = 0;
    while ((thid >= 0) && !job.done && (spin < 600))
    {
        unsigned long long f0 = (unsigned long long)sceKernelGetSystemTimeWide();
        BeginDrawing();
            ClearBackground((Color){ 10, 14, 28, 255 });
            DrawText("loading", 14, 14, 20, RAYWHITE);
        EndDrawing();
        unsigned long long gap = (unsigned long long)sceKernelGetSystemTimeWide() - f0;
        if (gap > worstGap) worstGap = gap;
        if (gap > 20000) over20ms++;
        spin++;
    }
    if (thid >= 0) sceKernelWaitThreadEnd(thid, NULL);
    unsigned long long loadUs = (unsigned long long)sceKernelGetSystemTimeWide() - start;

    pngSize = job.pngSize; ttfSize = job.ttfSize;
    Image img = job.img; font = job.font;

    t0 = PSP_PROF_T0();
    tex = LoadTextureFromImage(img);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("upload_png", us);

    // P10-S42 T0: a second identical upload. If it is steady-state, the first carries a
    // one-time cost (list wait, heap/VRAM first touch) rather than a per-texel one.
    t0 = PSP_PROF_T0();
    Texture2D tex2 = LoadTextureFromImage(img);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("upload_png2", us);
    UnloadTexture(tex2);

    TraceLog(LOG_INFO, "LOAD thread frames=%d worst_gap_us=%llu over20ms=%d total_us=%llu",
             spin, worstGap, over20ms, loadUs);
    if (thid >= 0) sceKernelDeleteThread(thid);
#else
    unsigned long long blockStart = (unsigned long long)sceKernelGetSystemTimeWide();
#if LOAD_ARENA
    if (!rlpspArenaInit(&loadArena, loadArenaBacking, sizeof(loadArenaBacking)))
        TraceLog(LOG_ERROR, "LOAD arena init failed");
    rlpspMemSetLoadArena(&loadArena);
#endif
#if RAW_ASSET
    t0 = PSP_PROF_T0();
    Image img = LoadImageRaw(LOAD_DIR "/logo.raw", 256, 256, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 0);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("read_raw", us);
    unsigned char *png = NULL;
#else
    t0 = PSP_PROF_T0();
    unsigned char *png = LoadFileData(LOAD_DIR "/logo.png", &pngSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("read_png", us);

    t0 = PSP_PROF_T0();
    Image img = LoadImageFromMemory(".png", png, pngSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("decode_png", us);
#endif

    t0 = PSP_PROF_T0();
    tex = LoadTextureFromImage(img);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("upload_png", us);

    t0 = PSP_PROF_T0();
    Texture2D tex2 = LoadTextureFromImage(img);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("upload_png2", us);
    UnloadTexture(tex2);

    UnloadImage(img);
    UnloadFileData(png);

    t0 = PSP_PROF_T0();
    unsigned char *ttf = LoadFileData(LOAD_DIR "/pixantiqua.ttf", &ttfSize);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("read_ttf", us);

    // P10-S45: split the atlas zone. LoadFontFromMemory = rasterise + pack + upload;
    // the first two are timed separately so a future change knows which one it is buying.
    int splitGlyphs = 0;

    t0 = PSP_PROF_T0();
    GlyphInfo *fdata = LoadFontData(ttf, ttfSize, 32, NULL, 0, FONT_DEFAULT, &splitGlyphs);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("font_raster", us);

    if ((fdata != NULL) && (splitGlyphs > 0))
    {
        t0 = PSP_PROF_T0();
        Rectangle *recs = NULL;
        Image fatlas = GenImageFontAtlas(fdata, &recs, splitGlyphs, 32, 4, 0);
        us = PSP_PROF_SINCE(t0);
        PSP_PROF_LOAD("font_pack", us);

        UnloadImage(fatlas);
        UnloadFontData(fdata, splitGlyphs);
        if (recs != NULL) RL_FREE(recs);
    }

    t0 = PSP_PROF_T0();
    font = LoadFontFromMemory(".ttf", ttf, ttfSize, 32, NULL, 0);
    us = PSP_PROF_SINCE(t0);
    PSP_PROF_LOAD("font_atlas", us);

    UnloadFileData(ttf);
    TraceLog(LOG_INFO, "LOAD blocking main_stall_us=%llu",
             (unsigned long long)sceKernelGetSystemTimeWide() - blockStart);
#if LOAD_ARENA
    rlpspMemSetLoadArena(NULL);
    {
        RlpspMemStats mst;
        rlpspMemGetStats(&mst);
        TraceLog(LOG_INFO, "LOAD arena used=%u peak=%u overflows=%u resets=%u arena_frees=%u",
                 (unsigned)rlpspArenaUsed(&loadArena), (unsigned)rlpspArenaPeak(&loadArena),
                 rlpspArenaOverflows(&loadArena), loadArena.resets, mst.arenaFrees);
        rlpspArenaReset(&loadArena);
        TraceLog(LOG_INFO, "LOAD arena after_reset used=%u peak=%u resets=%u",
                 (unsigned)rlpspArenaUsed(&loadArena), (unsigned)rlpspArenaPeak(&loadArena),
                 loadArena.resets);
    }
#endif
#endif

    // P10-S44 F1: a zone that times a failed load is not a measurement. On a lane without
    // these files the upload zone read 141 us and was mistaken for a fast upload for weeks.
    if ((tex.id == 0) || (img.width == 0) || (img.height == 0) ||
        (font.texture.id == 0) || (font.glyphCount == 0))
    {
        TraceLog(LOG_ERROR, "LOAD FAIL assets missing under %s", LOAD_DIR);
        TraceLog(LOG_ERROR, "LOAD FAIL need logo.png and pixantiqua.ttf in the lane root");
        TraceLog(LOG_ERROR, "LOAD FAIL png=%dx%d tex=%u glyphs=%d - zones above are NO-OPS",
                 img.width, img.height, tex.id, font.glyphCount);
        TraceLog(LOG_INFO, "DONE load_path FAILED");
        sceKernelSleepThread();
        return 1;
    }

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
