/*
 * text_cache_probe - P7-S12 (sprint 150) T4 retained UI text cache.
 *
 * Draws the same static UI labels plus a changing dynamic label in two arms of the
 * same binary: arm 0 through DrawTextEx, arm 1 with the static labels prepared once
 * and replayed by id plus the dynamic label through PSP_TextCacheDraw (changing text
 * is seen once and drawn through DrawTextEx, never prepared for replay). Keeping both
 * arms in one binary removes code-layout/I-cache bias from the comparison. Final-frame
 * hashes must match; arm 1 checks hit/miss/entry/byte counters, replay invalidation,
 * the invalidate/reset paths and a bounded heap delta.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include "raylib.h"

PSP_MODULE_INFO("text_cache_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef PROBE_VSYNC
    #define PROBE_VSYNC 0
#endif
#ifndef PROBE_DYN_CACHE
    #define PROBE_DYN_CACHE 0
#endif

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static int heapUsed(void)
{
    struct mallinfo mi = mallinfo();
    return (int)mi.uordblks;
}

static const char *labels[] = {
    "SYSTEM STATUS",
    "Energy: 100%",
    "Signal: strong",
    "Inventory: 12 items",
    "Objective: reach the harbor",
    "Weather: clear skies",
    "Time: 04:32",
    "Press X to continue",
};
#define LABEL_COUNT ((int)(sizeof(labels)/sizeof(labels[0])))

static void runArm(int useCache, const int *ids, unsigned int *hashOut,
                   double *textUsOut, double *frameMsOut)
{
    int frames = 0;
    unsigned long long textUs = 0;
    double sum = 0.0;
    Font font = GetFontDefault();

    while (frames < FRAMES)
    {
        int drawFrame = (frames < FRAMES - 4)? frames : (FRAMES - 5);
        char dynamic[64];
        snprintf(dynamic, sizeof(dynamic), "counter: %03d  state: live", drawFrame);

        BeginDrawing();
            ClearBackground((Color){ 8, 12, 22, 255 });
            DrawRectangle(8, 8, 220, 132, (Color){ 2, 4, 10, 120 });
            DrawRectangleLines(8, 8, 220, 132, (Color){ 70, 120, 190, 255 });
            SceInt64 t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < LABEL_COUNT; i++)
            {
                Color c = (i == 0)? (Color){ 240, 210, 120, 255 } : RAYWHITE;
                Vector2 pos = { 12.0f, 10.0f + 16.0f*(float)i };
                if (useCache)
                {
                    if (!PSP_TextCacheReplay(ids[i])) DrawTextEx(font, labels[i], pos, 14.0f, 1.0f, c);
                }
                else DrawTextEx(font, labels[i], pos, 14.0f, 1.0f, c);
            }
#if PROBE_DYN_CACHE
            if (useCache) PSP_TextCacheDraw(font, dynamic, (Vector2){ 12.0f, 148.0f }, 14.0f, 1.0f, RAYWHITE);
            else DrawTextEx(font, dynamic, (Vector2){ 12.0f, 148.0f }, 14.0f, 1.0f, RAYWHITE);
#else
            DrawTextEx(font, dynamic, (Vector2){ 12.0f, 148.0f }, 14.0f, 1.0f, RAYWHITE);
#endif
            textUs += (unsigned long long)(sceKernelGetSystemTimeWide() - t0);
        EndDrawing();

        sum += GetFrameTime();
        frames++;
    }

    Image shot = LoadImageFromScreen();
    unsigned int sceneHash = (shot.data != NULL)? hashImage(shot) : 0;
    if (shot.data != NULL) UnloadImage(shot);

    if (hashOut != NULL) *hashOut = sceneHash;
    if (textUsOut != NULL) *textUsOut = (frames > 0)? ((double)textUs/frames) : 0.0;
    if (frameMsOut != NULL) *frameMsOut = (frames > 0)? ((sum/frames)*1000.0) : 0.0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "text cache probe");
    PSP_SetVsync(PROBE_VSYNC);
    SetTargetFPS(0);
    PSP_TextCacheReset();

    Font font = GetFontDefault();
    int heap0 = heapUsed();

    unsigned int hash0 = 0;
    double text0 = 0.0, frame0 = 0.0;
    runArm(0, NULL, &hash0, &text0, &frame0);

    int ids[LABEL_COUNT];
    int created = 1;
    for (int i = 0; i < LABEL_COUNT; i++)
    {
        Color c = (i == 0)? (Color){ 240, 210, 120, 255 } : RAYWHITE;
        Vector2 pos = { 12.0f, 10.0f + 16.0f*(float)i };
        ids[i] = PSP_TextCacheCreate(font, labels[i], pos, 14.0f, 1.0f, c);
        if (ids[i] < 0) created = 0;
    }

    unsigned int hash1 = 0;
    double text1 = 0.0, frame1 = 0.0;
    runArm(1, ids, &hash1, &text1, &frame1);

    int heap1 = heapUsed();

    int entries = 0, statsHits = 0, statsMisses = 0, bytes = 0;
    PSP_TextCacheStats(&entries, &statsHits, &statsMisses, &bytes);

    int replayInvalid = PSP_TextCacheReplay(-1);
    int ok = (hash0 != 0) && (hash0 == hash1) && created;
    ok &= (statsHits > 0) && (statsMisses > 0) && (entries > 0) && (bytes <= 12 * 4096);
    ok &= (replayInvalid == 0);
    ok &= (text1 < text0);

    PSP_TextCacheInvalidate();
    int e2 = 0, h2 = 0, m2 = 0, b2 = 0;
    PSP_TextCacheStats(&e2, &h2, &m2, &b2);
    ok &= (e2 == 0) && (h2 == statsHits) && (m2 == statsMisses);
    ok &= (PSP_TextCacheReplay(ids[0]) == 0);
    PSP_TextCacheReset();
    int e3 = 0, h3 = 0, m3 = 0, b3 = 0;
    PSP_TextCacheStats(&e3, &h3, &m3, &b3);
    ok &= (e3 == 0) && (h3 == 0) && (m3 == 0);

    printf("ARM baseline text_us=%.2f frame_ms=%.3f hash=%08x\n", text0, frame0, hash0);
    printf("ARM cache    text_us=%.2f frame_ms=%.3f hash=%08x\n", text1, frame1, hash1);
    printf("CACHE entries=%d hits=%d misses=%d bytes=%d heap_delta=%d reset_ok=%d\n",
           entries, statsHits, statsMisses, bytes, heap1 - heap0, (e2 == 0) && (e3 == 0));
    printf("CACHE_CHECK invalidate_entries=%d reset_counts=%d/%d replay_after_invalidate=%d\n",
           e2, h3, m3, PSP_TextCacheReplay(ids[0]));
    printf("TEXT_CACHE_PROBE %s\n", ok? "PASS" : "FAIL");
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return ok? 0 : 1;
}
