/*
 * font_lazy_probe - P18-S2 (sprint 166) default-font lazy load probe.
 *
 * Records heap use around InitWindow, after frames that draw only shapes (no text),
 * then after an explicit GetFontDefault() and a first DrawText. The PSPGU VRAM log
 * lines show whether the 64 KiB font texture was uploaded before it was needed.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <malloc.h>
#include "raylib.h"

PSP_MODULE_INFO("font_lazy_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static int heapUsed(void)
{
    struct mallinfo mi = mallinfo();
    return (int)mi.uordblks;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int h0 = heapUsed();
    unsigned long long t0 = (unsigned long long)sceKernelGetSystemTimeWide();
    InitWindow(480, 272, "font lazy probe");
    unsigned long long t1 = (unsigned long long)sceKernelGetSystemTimeWide();
    PSP_SetVsync(0);
    SetTargetFPS(0);
    int h1 = heapUsed();
    TraceLog(LOG_INFO, "FONT_LAZY window init_us=%llu heap_delta=%d",
             (unsigned long long)(t1 - t0), h1 - h0);

    for (int f = 0; f < 5; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 8, 12, 22, 255 });
            DrawRectangle(10, 10, 100, 50, RED);
            DrawRectangle(120, 10, 100, 50, BLUE);
        EndDrawing();
    }
    int h2 = heapUsed();
    TraceLog(LOG_INFO, "FONT_LAZY unused_frames heap_delta=%d", h2 - h0);

    t0 = (unsigned long long)sceKernelGetSystemTimeWide();
    Font font = GetFontDefault();
    t1 = (unsigned long long)sceKernelGetSystemTimeWide();
    int h3 = heapUsed();
    TraceLog(LOG_INFO, "FONT_LAZY loaded load_us=%llu tex=%u glyphs=%d heap_delta=%d",
             (unsigned long long)(t1 - t0), font.texture.id, font.glyphCount, h3 - h0);

    BeginDrawing();
        ClearBackground(BLACK);
        DrawText("lazy font probe", 10, 10, 20, WHITE);
    EndDrawing();
    int h4 = heapUsed();
    TraceLog(LOG_INFO, "FONT_LAZY first_text heap_delta=%d", h4 - h0);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
