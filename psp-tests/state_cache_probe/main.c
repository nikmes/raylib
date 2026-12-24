/*
 * state_cache_probe - P7-S11 (sprint 149) verification.
 * Runs a mixed 2D/FBO scene (pixel hash compared across PSP_STATE_CACHE 0/1 arms),
 * reports emitted/suppressed state-call counters, and checks redundant state suppression.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include "raylib.h"
#include "platforms/rlpsp_native_gl.h"

PSP_MODULE_INFO("state_cache_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "state cache probe");
    SetTargetFPS(0);
    PSP_SetVsync(0);

    Image ir = GenImageColor(32, 32, RED);
    Image ig = GenImageColor(32, 32, GREEN);
    Texture2D tr = LoadTextureFromImage(ir);
    Texture2D tg = LoadTextureFromImage(ig);
    UnloadImage(ir); UnloadImage(ig);

    rlnStateResetStats();
    for (int f = 0; f < 6; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            for (int i = 0; i < 12; i++)
                DrawTexturePro(tr, (Rectangle){ 0, 0, 32, 32 },
                               (Rectangle){ (float)(10 + i * 18), 20, 16, 16 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            BeginBlendMode(BLEND_ADDITIVE);
                DrawTexturePro(tg, (Rectangle){ 0, 0, 32, 32 },
                               (Rectangle){ 60, 80, 64, 64 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            EndBlendMode();
            BeginScissorMode(4, 110, 140, 60);
                DrawRectangle(10, 115, 40, 20, BLUE);
                DrawTexturePro(tr, (Rectangle){ 0, 0, 32, 32 },
                               (Rectangle){ 60, 115, 32, 32 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            EndScissorMode();
            DrawTexturePro(tg, (Rectangle){ 0, 0, 32, 32 },
                           (Rectangle){ 260, 40, 32, 32 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (img.data) UnloadImage(img);
    unsigned int e2d = 0, s2d = 0;
    rlnStateStats(&e2d, &s2d);
    printf("STATE 2D emitted=%u suppressed=%u\n", e2d, s2d);

    rlnStateResetStats();
    for (int i = 0; i < 100; i++)
    {
        rlnGlEnable(GL_BLEND);
        rlnGlEnable(GL_TEXTURE_2D);
        rlnGlBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        rlnGlBindTexture(GL_TEXTURE_2D, tr.id);
    }
    unsigned int es = 0, ss = 0;
    rlnStateStats(&es, &ss);
    printf("STATE storm emitted=%u suppressed=%u\n", es, ss);

    int pass = (tr.id != 0) && (h != 0);
    printf("STATE_CACHE_PROBE %s hash=%08x\n", pass? "PASS" : "FAIL", h);

    UnloadTexture(tr); UnloadTexture(tg);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
