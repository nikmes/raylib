#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "raylib.h"
#include "platforms/rlpsp_2d.h"
PSP_MODULE_INFO("psp_batch_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static int imageDiffPixels(Image a, Image b)
{
    if ((a.width != b.width) || (a.height != b.height) || (a.data == NULL) || (b.data == NULL)) return -1;
    int bpp = GetPixelDataSize(1, 1, a.format);
    int n = 0;
    for (int i = 0; i < a.width*a.height; i++)
        if (memcmp((const unsigned char *)a.data + (size_t)i*bpp,
                   (const unsigned char *)b.data + (size_t)i*bpp, (size_t)bpp) != 0) n++;
    return n;
}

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
    // P18-S1: public bulk wrappers (PSP_DrawTextureBatch / PSP_DrawSolidRects) parity + timing.
    {
        const int MP = 2050;
        Rectangle *pdst = (Rectangle *)malloc(sizeof(Rectangle)*MP);
        Rectangle *psrc = (Rectangle *)malloc(sizeof(Rectangle)*MP);
        Color *ptint = (Color *)malloc(sizeof(Color)*MP);
        for (int i = 0; i < MP; i++)
        {
            pdst[i] = (Rectangle){ (float)((i*17)%432), (float)((i*23)%232), 16.0f, 16.0f };
            psrc[i] = (Rectangle){ 0.0f, 0.0f, 16.0f, 16.0f };
            ptint[i] = (Color){ (unsigned char)(60 + (i*13)%180), (unsigned char)(80 + (i*29)%150),
                                (unsigned char)(100 + (i*7)%140), 255 };
        }

        // Texture batch parity (chunk boundary > 2048 sprites).
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        for (int i = 0; i < MP; i++)
            DrawTexturePro(tr, psrc[i], pdst[i], (Vector2){0,0}, 0.0f, ptint[i]);
        EndDrawing(); }
        Image refTex = LoadImageFromScreen();
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        PSP_DrawTextureBatch(tr, psrc, pdst, ptint, MP, WHITE);
        EndDrawing(); }
        Image gotTex = LoadImageFromScreen();
        int lastTexDiff = imageDiffPixels(refTex, gotTex);
        int texParity = (lastTexDiff == 0);
        UnloadImage(refTex); UnloadImage(gotTex);

        // Solid rect batch parity, per-rect colours and chunk boundary.
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        for (int i = 0; i < MP; i++)
            DrawRectanglePro(pdst[i], (Vector2){0,0}, 0.0f, ptint[i]);
        EndDrawing(); }
        Image refRect = LoadImageFromScreen();
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        PSP_DrawSolidRects(pdst, ptint, MP, WHITE);
        EndDrawing(); }
        Image gotRect = LoadImageFromScreen();
        int lastRectDiff = imageDiffPixels(refRect, gotRect);
        int rectParity = (lastRectDiff == 0);
        UnloadImage(refRect); UnloadImage(gotRect);

        // Mixed order parity: ordinary rect -> bulk sprite -> bulk solid -> ordinary sprite.
        Rectangle md[8]; Color mc[8];
        for (int i = 0; i < 8; i++) { md[i] = (Rectangle){ 20.0f + i*24.0f, 40.0f + (i&1)*16.0f, 24.0f, 24.0f };
            mc[i] = (Color){ 200, (unsigned char)(80+i*20), 60, 255 }; }
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        DrawRectangle(4, 4, 40, 40, RED);
        for (int i = 0; i < 8; i++) DrawTexturePro(tr, (Rectangle){0,0,32,32}, md[i], (Vector2){0,0}, 0.0f, WHITE);
        for (int i = 0; i < 8; i++) DrawRectanglePro(md[i], (Vector2){0,0}, 0.0f, mc[i]);
        DrawTexturePro(tg, (Rectangle){0,0,32,32}, (Rectangle){300,200,32,32}, (Vector2){0,0}, 0.0f, WHITE);
        EndDrawing(); }
        Image refMix = LoadImageFromScreen();
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
        DrawRectangle(4, 4, 40, 40, RED);
        PSP_DrawTextureBatch(tr, NULL, md, NULL, 8, WHITE);
        PSP_DrawSolidRects(md, mc, 8, WHITE);
        DrawTexturePro(tg, (Rectangle){0,0,32,32}, (Rectangle){300,200,32,32}, (Vector2){0,0}, 0.0f, WHITE);
        EndDrawing(); }
        Image gotMix = LoadImageFromScreen();
        int lastMixDiff = imageDiffPixels(refMix, gotMix);
        int mixParity = (lastMixDiff == 0);
        UnloadImage(refMix); UnloadImage(gotMix);

        // Timing: 7,000 sprites and 7,000 solid rects, per-call vs public bulk.
        Rectangle *tdst = (Rectangle *)malloc(sizeof(Rectangle)*7000);
        Color *tcol = (Color *)malloc(sizeof(Color)*7000);
        for (int i = 0; i < 7000; i++)
        {
            tdst[i] = (Rectangle){ (float)((i*17)%448), (float)((i*29)%240), 16.0f, 16.0f };
            tcol[i] = (Color){ 180, (unsigned char)(120 + (i*11)%100), 100, 255 };
        }
        const int TF = 20;

        double t0 = GetTime();
        for (int f = 0; f < TF; f++) {
            BeginDrawing(); ClearBackground(BLACK);
            for (int i = 0; i < 7000; i++)
                DrawTexturePro(tr, (Rectangle){0,0,16,16}, tdst[i], (Vector2){0,0}, 0.0f, WHITE);
            EndDrawing();
        }
        double texCallMs = (GetTime() - t0)*1000.0/TF;
        t0 = GetTime();
        for (int f = 0; f < TF; f++) {
            BeginDrawing(); ClearBackground(BLACK);
            PSP_DrawTextureBatch(tr, NULL, tdst, NULL, 7000, WHITE);
            EndDrawing();
        }
        double texBulkMs = (GetTime() - t0)*1000.0/TF;
        t0 = GetTime();
        for (int f = 0; f < TF; f++) {
            BeginDrawing(); ClearBackground(BLACK);
            for (int i = 0; i < 7000; i++)
                DrawRectanglePro(tdst[i], (Vector2){0,0}, 0.0f, tcol[i]);
            EndDrawing();
        }
        double rectCallMs = (GetTime() - t0)*1000.0/TF;
        t0 = GetTime();
        for (int f = 0; f < TF; f++) {
            BeginDrawing(); ClearBackground(BLACK);
            PSP_DrawSolidRects(tdst, tcol, 7000, WHITE);
            EndDrawing();
        }
        double rectBulkMs = (GetTime() - t0)*1000.0/TF;

        TraceLog(LOG_INFO, "P18PROBE texParity=%s(%d) rectParity=%s(%d) mixParity=%s(%d) texCallMs=%.3f texBulkMs=%.3f rectCallMs=%.3f rectBulkMs=%.3f",
                 texParity? "PASS" : "FAIL", lastTexDiff, rectParity? "PASS" : "FAIL", lastRectDiff,
                 mixParity? "PASS" : "FAIL", lastMixDiff,
                 texCallMs, texBulkMs, rectCallMs, rectBulkMs);

        // P18-S3 T3: explicit >slot-cap parity (chunked fallback path) at 7,000.
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
            for (int i = 0; i < 7000; i++)
                DrawTexturePro(tr, (Rectangle){ 0.0f, 0.0f, (float)tr.width, (float)tr.height },
                               tdst[i], (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
            EndDrawing(); }
        Image refBigTex = LoadImageFromScreen();
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
            PSP_DrawTextureBatch(tr, NULL, tdst, NULL, 7000, WHITE);
            EndDrawing(); }
        Image gotBigTex = LoadImageFromScreen();
        int bigTexDiff = imageDiffPixels(refBigTex, gotBigTex);
        UnloadImage(refBigTex); UnloadImage(gotBigTex);

        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
            for (int i = 0; i < 7000; i++)
                DrawRectanglePro(tdst[i], (Vector2){ 0.0f, 0.0f }, 0.0f, tcol[i]);
            EndDrawing(); }
        Image refBigRect = LoadImageFromScreen();
        for (int pass = 0; pass < 2; pass++) { BeginDrawing(); ClearBackground(BLACK);
            PSP_DrawSolidRects(tdst, tcol, 7000, WHITE);
            EndDrawing(); }
        Image gotBigRect = LoadImageFromScreen();
        int bigRectDiff = imageDiffPixels(refBigRect, gotBigRect);
        UnloadImage(refBigRect); UnloadImage(gotBigRect);

        TraceLog(LOG_INFO, "P18PROBE7000 texParity=%s(%d) rectParity=%s(%d)",
                 (bigTexDiff == 0)? "PASS" : "FAIL", bigTexDiff,
                 (bigRectDiff == 0)? "PASS" : "FAIL", bigRectDiff);

        free(pdst); free(psrc); free(ptint); free(tdst); free(tcol);
    }

    // P18-S1 T3: raw trig cost, libm pair vs PSP_SinCos (one call per pair).
    {
        const int TN = 20000;
        volatile float acc = 0.0f;
        double t0 = GetTime();
        for (int i = 0; i < TN; i++)
        {
            float a = (float)i*0.001f;
            acc += sinf(a) + cosf(a);
        }
        double trigLibmUs = (GetTime() - t0)*1e6/TN;
        t0 = GetTime();
        for (int i = 0; i < TN; i++)
        {
            float a = (float)i*0.001f, s, c;
            PSP_SinCos(a, &s, &c);
            acc += s + c;
        }
        double trigPspUs = (GetTime() - t0)*1e6/TN;
        TraceLog(LOG_INFO, "P18PROBE trigLibmUs=%.3f trigPspSinCosUs=%.3f acc=%f",
                 trigLibmUs, trigPspUs, (double)acc);
    }

    // P18-S1 T3: shape-loop trig workload. One primitive class (lines) and enough sides
    // per polygon that trig selection dominates the frame; keeps the batch to one run so
    // per-shape mode switches do not hide the difference.
    {
        const int SF = 60;
        volatile int sink = 0;
        double t0 = GetTime();
        for (int f = 0; f < SF; f++)
        {
            BeginDrawing(); ClearBackground(BLACK);
            for (int i = 0; i < 8; i++)
            {
                float rot = (float)f*0.9f + (float)i*11.0f;
                DrawPolyLines((Vector2){ 40.0f + (float)i*56.0f, 136.0f }, 256, 20.0f, rot,
                              (Color){ 220, 190, 120, 255 });
            }
            sink += f;
            EndDrawing();
        }
        double shapeHeavyMs = (GetTime() - t0)*1000.0/SF;
        TraceLog(LOG_INFO, "P18PROBE shapeHeavyMs=%.3f sink=%d", shapeHeavyMs, (int)sink);
    }

    free(big);
    UnloadTexture(tr); UnloadTexture(tg);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
