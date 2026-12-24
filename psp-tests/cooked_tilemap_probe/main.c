/*
 * cooked_tilemap_probe - P15-S4 (sprint 142) T3.
 * Cooked PSPA1 v1 kind 4 tilemap vs a reference draw of the same tile IDs.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "raylib.h"

PSP_MODULE_INFO("cooked_tilemap_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define MAP_W 6
#define MAP_H 4
#define TILE 16
#define COLS 4

static unsigned char ref_layer(int layer, int x, int y)
{
    if (layer == 0)
    {
        if ((x == 1) && (y == 1)) return 0;
        return (unsigned char)(1 + ((x * 2 + y * 3) % 8));
    }
    if ((x == 5) && (y == 3)) return 5;
    if ((x == 0) && (y == 3)) return 8;
    return 0;
}

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static unsigned int drawReference(Texture2D ts)
{
    for (int f = 0; f < 2; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            for (int l = 0; l < 2; l++)
            {
                for (int y = 0; y < MAP_H; y++)
                {
                    for (int x = 0; x < MAP_W; x++)
                    {
                        int id = ref_layer(l, x, y);
                        if (!id) continue;
                        int idx = id - 1;
                        Rectangle src = { (float)((idx % COLS) * TILE), (float)((idx / COLS) * TILE),
                                          (float)TILE, (float)TILE };
                        DrawTextureRec(ts, src, (Vector2){ (float)(x * TILE), (float)(y * TILE) }, WHITE);
                    }
                }
            }
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (img.data) UnloadImage(img);
    return h;
}

static unsigned int drawCooked(PspTileMap m, Texture2D ts)
{
    for (int f = 0; f < 2; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            PSP_DrawCookedTileMap(m, ts, 0, 0);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (img.data) UnloadImage(img);
    return h;
}

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "cooked tilemap probe");
    SetTargetFPS(0);
    int ok = 1;

    Texture2D ts = PSP_LoadTextureCooked("host0:/p15s4/tileset.pspa");
    printf("PROBE ts id=%u %dx%d %s\n", ts.id, ts.width, ts.height,
           (ts.id && ts.width == 64 && ts.height == 32)? "PASS" : "FAIL");
    ok &= (ts.id != 0) && (ts.width == 64) && (ts.height == 32);

    PspTileMap m = PSP_LoadCookedTileMap("host0:/p15s4/map.tmj.pspa");
    int mOk = (m.tiles != NULL) && (m.mapWidth == MAP_W) && (m.mapHeight == MAP_H) &&
              (m.tileWidth == TILE) && (m.tileHeight == TILE) && (m.layerCount == 2) &&
              (m.tilesetColumns == COLS) && (m.tilesetFirstGid == 1) &&
              (strcmp(m.tilesetName, "tiles") == 0);
    if (m.tiles)
    {
        for (int l = 0; l < 2 && mOk; l++)
            for (int y = 0; y < MAP_H && mOk; y++)
                for (int x = 0; x < MAP_W && mOk; x++)
                    if (m.tiles[l * MAP_W * MAP_H + y * MAP_W + x] != ref_layer(l, x, y)) mOk = 0;
    }
    printf("PROBE map id=%p %dx%d tile=%dx%d layers=%d cols=%d name=%s %s\n",
           (void *)m.tiles, m.mapWidth, m.mapHeight, m.tileWidth, m.tileHeight,
           m.layerCount, m.tilesetColumns, m.tilesetName, mOk? "PASS" : "FAIL");
    ok &= mOk;

    unsigned int href = drawReference(ts);
    unsigned int hcook = m.tiles? drawCooked(m, ts) : 0;
    int dOk = (hcook != 0) && (hcook == href);
    printf("PROBE draw ref=%08x cooked=%08x match=%d %s\n", href, hcook, hcook == href, dOk? "PASS" : "FAIL");
    ok &= dOk;

    PspTileMap bad = PSP_LoadCookedTileMap("host0:/p15s4/bad_tilemap_magic.pspa");
    PspTileMap bad2 = PSP_LoadCookedTileMap("host0:/p15s4/bad_tilemap_trunc.pspa");
    int cOk = (bad.tiles == NULL) && (bad.mapWidth == 0) && (bad2.tiles == NULL);
    printf("PROBE invalid magic=%p trunc=%p %s\n", (void *)bad.tiles, (void *)bad2.tiles, cOk? "PASS" : "FAIL");
    ok &= cOk;

    SetTraceLogLevel(LOG_WARNING);
    int h0 = heapUsed();
    int eOk = 1;
    for (int i = 0; i < 50; i++)
    {
        PspTileMap t = PSP_LoadCookedTileMap("host0:/p15s4/map.tmj.pspa");
        if (!t.tiles) eOk = 0;
        PSP_UnloadCookedTileMap(t);
    }
    int d = heapUsed() - h0;
    int fOk = eOk && (d <= 512) && (d >= -512);
    printf("PROBE cycles=50 heapDelta=%d %s\n", d, fOk? "PASS" : "FAIL");
    ok &= fOk;

    long long t0 = sceKernelGetSystemTimeWide();
    for (int i = 0; i < 5; i++)
    {
        PspTileMap t = PSP_LoadCookedTileMap("host0:/p15s4/map.tmj.pspa");
        PSP_UnloadCookedTileMap(t);
    }
    long long us = (sceKernelGetSystemTimeWide() - t0) / 5;
    printf("PROBE load cooked=%lldus bytes=%d\n", us,
           m.tiles? (int)(2 * MAP_W * MAP_H * sizeof(unsigned short)) : 0);
    SetTraceLogLevel(LOG_INFO);

    if (m.tiles)
    {
        for (int f = 0; f < 2; f++)
        {
            BeginDrawing();
                ClearBackground((Color){ 10, 20, 30, 255 });
                PSP_DrawCookedTileMap(m, ts, 16, 16);
            EndDrawing();
        }
    }
    /* keep final-frame tilemap/tileset resident until the host resets the module */
    printf("COOKED_TILEMAP_PROBE %s\n", ok? "PASS" : "FAIL");
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
