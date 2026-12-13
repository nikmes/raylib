/*
 * n1_calls - P10-S47 T0: the CPU cost of the rl* entry points, per call.
 *
 * One loop of rlBegin/rlColor4ub/rlVertex2f x4/rlEnd (7 rl* calls per quad), one flush per
 * frame, quads drawn inside a real Begin/EndDrawing frame. The GL build is the control; the
 * native build runs the same source, so the number is the translation the backend removes.
 */
#include "raylib.h"
#include "rlgl.h"
#include <pspkernel.h>
#include <stdlib.h>
#include "psp_counters.h"

PSP_MODULE_INFO("n1_calls", 0, 1, 1);

#define QUADS 1000
#define FRAMES 20

static int cmpd(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    InitWindow(480, 272, "n1 calls");
    SetTargetFPS(0);

    for (int w = 0; w < 5; w++) { BeginDrawing(); ClearBackground(BLACK); EndDrawing(); }

    PspCountersReset();
    double t[FRAMES];

    for (int f = 0; f < FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            double a = GetTime();
            rlBegin(RL_QUADS);
                for (int q = 0; q < QUADS; q++)
                {
                    float x = (float)(q % 40)*11.0f;
                    float y = (float)(q / 40)*10.0f;
                    rlColor4ub(200, 120, 40, 255);
                    rlVertex2f(x, y);
                    rlVertex2f(x + 10.0f, y);
                    rlVertex2f(x + 10.0f, y + 9.0f);
                    rlVertex2f(x, y + 9.0f);
                }
            rlEnd();
            rlDrawRenderBatchActive();
            t[f] = GetTime() - a;
        EndDrawing();
    }

    qsort(t, FRAMES, sizeof(double), cmpd);
    double med = t[FRAMES/2];
    double calls = (double)QUADS*7.0;
    TraceLog(LOG_WARNING, "CALLS quads=%d med=%.3f us/frame us_per_quad=%.3f us_per_rlcall=%.3f",
             QUADS, med*1e6, med*1e6/QUADS, med*1e6/calls);
    PspCountersDump("calls", FRAMES);
    TraceLog(LOG_INFO, "DONE n1_calls");
    sceKernelSleepThread();
    return 0;
}
