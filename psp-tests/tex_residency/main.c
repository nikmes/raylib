/*
 * tex_residency - P10-S35 (109) T4: palette + levels are VRAM objects with the same
 * eviction rule as texels, and a reload reproduces the image exactly.
 *
 * Loads 8 cooked 256x256 T8 textures, draws each (forcing evictions with a VRAM
 * floor build), then draws texture 0 again and compares its pixel hash with the first
 * draw. Prints the residency counters from the driver.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("tex_residency", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define N 8
#define SCR_W 480
#define SCR_H 272

static unsigned int draw_hash(Texture2D tex)
{
    BeginDrawing();
        ClearBackground((Color){ 0, 0, 0, 255 });
        DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                       (Rectangle){ 0, 0, SCR_W, SCR_H }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        rlDrawRenderBatchActive();
        unsigned char *px = rlReadScreenPixels(SCR_W, SCR_H);
        unsigned int h = 2166136261u;
        for (int i = 0; i < SCR_W * SCR_H * 4; i++) { h ^= px[i]; h *= 16777619u; }
        MemFree(px);
    EndDrawing();
    return h;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(SCR_W, SCR_H, "tex_residency");
    SetTargetFPS(0);

    Texture2D tex[N];
    char path[64];
    for (int i = 0; i < N; i++)
    {
        snprintf(path, sizeof(path), "host0:/tex%d.psptck", i);
        tex[i] = PSP_LoadTextureCooked(path);
        if (tex[i].id == 0) printf("load %d failed\n", i);
    }

    unsigned int first = 0;
    for (int i = 0; i < N; i++)
    {
        unsigned int h = draw_hash(tex[i]);
        if (i == 0) first = h;
        int res = 0, ev = 0, rel = 0, fail = 0;
        PSP_GetResidencyStats(&res, &ev, &rel, &fail);
        printf("draw tex%d hash=%08x resident=%d evict=%d reload=%d fail=%d\n", i, h, res, ev, rel, fail);
    }

    {
        unsigned int again = draw_hash(tex[0]);
        int res = 0, ev = 0, rel = 0, fail = 0;
        PSP_GetResidencyStats(&res, &ev, &rel, &fail);
        printf("reload tex0 hash=%08x first=%08x match=%d resident=%d evict=%d reload=%d fail=%d\n",
               again, first, again == first, res, ev, rel, fail);
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
