/*
 * tex_update - P10-S33: what a full-texture UpdateTexture costs through the driver.
 *
 * Creates one W x H RGBA8 texture, then updates the whole thing N times, timing each
 * call. The driver's per-texel uncached-EDRAM path measured 28.0 ms for 320x200; the
 * band/block fast path should land near the memcpy cost.
 *
 *   make W=320 H=200 FMT=3        # 8888 (the Wolf3D case)
 *   make W=480 H=272 FMT=3
 *   make W=320 H=200 FMT=0        # 5650 pack path
 */

#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "raylib.h"
#if defined(PSP_PROFILE_SELF)
#include "psp_selfreport.h"
#endif

PSP_MODULE_INFO("tex_update", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef W
    #define W 320
#endif
#ifndef H
    #define H 200
#endif
#ifndef FMT
    #define FMT 3
#endif
#ifndef ITER
    #define ITER 200
#endif
#ifndef PACKED
    #define PACKED 0
#endif

static unsigned long long Now(void)
{
    return (unsigned long long)sceKernelGetSystemTimeWide();
}

static int cmp(const void *a, const void *b)
{
    unsigned long long x = *(const unsigned long long *)a, y = *(const unsigned long long *)b;
    return (x < y)? -1 : (x > y)? 1 : 0;
}

int main(void)
{
    InitWindow(480, 272, "tex update");
#if defined(PSP_PROFILE_SELF)
    PSP_PROFILE_SELF_REPORT("tex_update");
#endif
    SetTargetFPS(0);
    PSP_SetTextureFormat(FMT);

#if PACKED
    unsigned short *pixels = (unsigned short *)malloc((size_t)W*H*2);
    for (int i = 0; i < W*H; i++)
        pixels[i] = (unsigned short)((i & 0x1F) | (((i >> 3) & 0x3F) << 5) | (((i >> 6) & 0x1F) << 11));
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Image img = { pixels, W, H, 1, PIXELFORMAT_UNCOMPRESSED_R5G6B5 };
#else
    unsigned char *pixels = (unsigned char *)malloc((size_t)W*H*4);
    for (int i = 0; i < W*H; i++)
    {
        pixels[i*4 + 0] = (unsigned char)(i & 0xFF);
        pixels[i*4 + 1] = (unsigned char)((i >> 3) & 0xFF);
        pixels[i*4 + 2] = (unsigned char)((i >> 6) & 0xFF);
        pixels[i*4 + 3] = 255;
    }

    Image img = { pixels, W, H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
#endif
    Texture2D tex = LoadTextureFromImage(img);

    unsigned long long *times = (unsigned long long *)malloc(sizeof(unsigned long long)*ITER);

    for (int i = 0; i < ITER; i++)
    {
        pixels[i & 0x3FF] ^= 0x5A;         // make the update observable
        unsigned long long t0 = Now();
        UpdateTexture(tex, pixels);
        times[i] = Now() - t0;
    }

    qsort(times, ITER, sizeof(unsigned long long), cmp);

    TraceLog(LOG_INFO, "UPDATE %dx%d fmt=%d n=%d med=%lluus p95=%lluus min=%lluus max=%lluus",
             W, H, FMT, ITER, times[ITER/2], times[(ITER*95)/100], times[0], times[ITER-1]);

    free(times);
    UnloadTexture(tex);
    free(pixels);
    TraceLog(LOG_INFO, "UPDATE DONE");
    CloseWindow();
    sceKernelSleepThread();
    return 0;
}
