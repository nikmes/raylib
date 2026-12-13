/*
 * upload_wait - P10-S42 follow-up: what an upload costs depending on WHEN it runs.
 *
 * The driver keeps two GE lists and pspguBeginFrame() reuses the alternating one only
 * after its previous submission is DONE. An upload between frames therefore stalls on
 * the list; an upload inside an open list does not. Same image, same driver, three
 * timings:
 *   idle           before any frame has been submitted
 *   between_frames after 30 frames (both lists in flight)
 *   inside_frame   between BeginDrawing and EndDrawing (a list is open)
 */
#include "raylib.h"
#include <pspkernel.h>
#include <pspthreadman.h>
#include <stdlib.h>

PSP_MODULE_INFO("upload_wait", 0, 1, 1);

static int cmpd(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void probe(const char *tag, int rgb)
{
    Image img = GenImageColor(256, 256, (Color){ 90, 140, 200, 255 });
    if (rgb) ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    double t[10];

    for (int i = 0; i < 10; i++)
    {
        double a = GetTime();
        Texture2D tx = LoadTextureFromImage(img);
        UnloadTexture(tx);
        t[i] = GetTime() - a;
    }

    qsort(t, 10, sizeof(double), cmpd);
    TraceLog(LOG_WARNING, "UPLOADWAIT %s median=%.3f min=%.3f max=%.3f ms",
             tag, (float)(t[5]*1000.0), (float)(t[0]*1000.0), (float)(t[9]*1000.0));
    UnloadImage(img);
}

int main(void)
{
    InitWindow(480, 272, "upload wait");
    SetTargetFPS(60);

    probe("idle_rgba", 0);
    probe("idle_rgb", 1);

    for (int i = 0; i < 30; i++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
        EndDrawing();
    }

    probe("between_frames_rgba", 0);

    BeginDrawing();
        probe("inside_frame_rgba", 0);
        ClearBackground(BLACK);
    EndDrawing();

    TraceLog(LOG_INFO, "DONE upload_wait");
    sceKernelSleepThread();
    return 0;
}
