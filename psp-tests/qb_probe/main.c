/* Minimal repro: one rlpspDrawTextureQuads call with N sprites, nothing else. */
#include "raylib.h"
#include "rlpsp_2d.h"
#include <pspkernel.h>

PSP_MODULE_INFO("qb_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef N
    #define N 1
#endif

int main(void)
{
    InitWindow(480, 272, "qb");
    Image img = GenImageColor(32, 32, (Color){ 200, 120, 60, 255 });
    Texture2D tex = LoadTextureFromImage(img);
    Rectangle src = { 0, 0, 32, 32 };
    static Rectangle dst[N];

    for (int i = 0; i < N; i++) dst[i] = (Rectangle){ (float)(10 + i*8), 20.0f, 32.0f, 32.0f };

    TraceLog(LOG_INFO, "QB begin N=%d tex=%d %dx%d", N, tex.id, tex.width, tex.height);

    BeginDrawing();
        ClearBackground(BLACK);
        rlpspDrawTextureQuadsEx(tex, (src ? &src : NULL), dst, NULL, N, (Color){ 255, 255, 255, 255 });
        DrawRectangle(0, 0, 8, 8, RED);          // proves the frame reached the GE
    EndDrawing();

    TraceLog(LOG_INFO, "QB after first draw");
    BeginDrawing();
        ClearBackground(BLACK);
        rlpspDrawTextureQuadsEx(tex, (src ? &src : NULL), dst, NULL, N, (Color){ 255, 255, 255, 255 });
    EndDrawing();

    TraceLog(LOG_INFO, "QB ok");
    sceKernelSleepThread();
    return 0;
}
