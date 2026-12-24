#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "raylib.h"
#include "platforms/rlpsp_2d.h"
PSP_MODULE_INFO("psp_batch_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "psp batch probe");
    SetTargetFPS(0);
    PSP_SetVsync(0);
    Image ir = GenImageColor(32, 32, RED);
    Image ig = GenImageColor(32, 32, GREEN);
    Texture2D tr = LoadTextureFromImage(ir);
    Texture2D tg = LoadTextureFromImage(ig);
    UnloadImage(ir); UnloadImage(ig);

    Rectangle dst[8] = {
        {20,20,32,32}, {70,20,32,32}, {120,20,32,32}, {170,20,32,32},
        {220,40,32,32}, {270,40,32,32}, {320,60,32,32}, {370,60,32,32}
    };
    Color tints[8] = { WHITE, WHITE, WHITE, WHITE, WHITE, WHITE, WHITE, WHITE };

    for (int pass = 0; pass < 2; pass++) {
    BeginDrawing(); ClearBackground(BLACK);
    for (int i = 0; i < 8; i++)
        DrawTexturePro((i & 1)? tg : tr, (Rectangle){0,0,32,32}, dst[i], (Vector2){0,0}, 0.0f, tints[i]);
    EndDrawing();
    }
    Image a = LoadImageFromScreen();
    PspBatchConfig cfg = { 0 };

    for (int pass = 0; pass < 2; pass++) {
    BeginDrawing(); ClearBackground(BLACK);
    PspBatch *b = PspBatchBegin(&cfg);
    PspBatchSpriteRun runG = { tg, NULL, &dst[1], NULL, 4, WHITE };
    PspBatchSpriteRun runR = { tr, NULL, &dst[0], NULL, 4, WHITE };
    for (int i = 0; i < 4; i++) { dst[2*i+1].x = dst[2*i+1].x; }
    Rectangle dG[4] = { dst[1], dst[3], dst[5], dst[7] };
    Rectangle dR[4] = { dst[0], dst[2], dst[4], dst[6] };
    runG.dst = dG; runR.dst = dR; runG.count = runR.count = 4;
    PspBatchAddSprites(b, &runG);
    PspBatchAddSprites(b, &runR);
    PspBatchEnd(b);
    EndDrawing();
    }
    Image c = LoadImageFromScreen();
    int same = (a.width == c.width) && (a.height == c.height) &&
               (memcmp(a.data, c.data, (size_t)GetPixelDataSize(a.width, a.height, a.format)) == 0);
    TraceLog(LOG_INFO, "BATCHPROBE parity=%s", same? "PASS" : "FAIL");
    UnloadImage(a); UnloadImage(c);

    int N = 7000;
    Rectangle *big = (Rectangle *)malloc(sizeof(Rectangle)*N);
    for (int i = 0; i < N; i++) big[i] = (Rectangle){ (float)((i*17)%448), (float)((i*29)%240), 16, 16 };
    double t0 = GetTime();
    for (int f = 0; f < 20; f++)
    {
        BeginDrawing(); ClearBackground(BLACK);
        rlpspDrawTextureQuadsEx(tr, NULL, big, NULL, N, WHITE);
        EndDrawing();
    }
    double tBulk = (GetTime() - t0)*1000.0/20.0;
    t0 = GetTime();
    for (int f = 0; f < 20; f++)
    {
        BeginDrawing(); ClearBackground(BLACK);
        PspBatch *pb = PspBatchBegin(&cfg);
        PspBatchSpriteRun all = { tr, NULL, big, NULL, N, WHITE };
        PspBatchAddSprites(pb, &all);
        PspBatchEnd(pb);
        EndDrawing();
    }
    double tBatch = (GetTime() - t0)*1000.0/20.0;
    t0 = GetTime();
    for (int f = 0; f < 20; f++)
    {
        BeginDrawing(); ClearBackground(BLACK);
        PspBatch *pb = PspBatchBegin(&cfg);
        PspBatchSpriteRun all = { tr, NULL, big, NULL, N, WHITE };
        PspBatchAddSprites(pb, &all);
        PspBatchEnd(pb);
        EndDrawing();
    }
    double tBatch2 = (GetTime() - t0)*1000.0/20.0;
    t0 = GetTime();
    for (int f = 0; f < 20; f++)
    {
        BeginDrawing(); ClearBackground(BLACK);
        rlpspDrawTextureQuadsEx(tr, NULL, big, NULL, N, WHITE);
        EndDrawing();
    }
    double tBulk2 = (GetTime() - t0)*1000.0/20.0;
    TraceLog(LOG_INFO, "BATCHPROBE 7000 bulk_ms=%.3f batch_ms=%.3f batch2_ms=%.3f bulk2_ms=%.3f",
             tBulk, tBatch, tBatch2, tBulk2);
    free(big);
    UnloadTexture(tr); UnloadTexture(tg);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
