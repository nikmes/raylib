/*
 * decal_probe - P10-S37 (111): a coplanar decal that z-fights, and the depth bias
 * that fixes it. Raw raylib 3D draws; the bias comes from PSP_SetDepthBias().
 *
 * Setup: a 20x20 floor at y=0 and a red decal quad 1 mm *below* it (farther from the
 * camera above). Unbiased, the 1 mm is resolvable at 0.5 m (decal hidden) and rounds
 * to the same depth at 50 m (decal wins, and flickers as the camera nudges). A bias
 * toward the viewer must make the decal stable at both distances.
 *
 * Metric: red pixels per frame over 10 sub-pixel camera nudges, mean and sigma.
 * A clean arm is stable; a fighting arm varies or disappears.
 *
 *   run: ./decal_probe.prx  (prints CSV: dist,bias,red_mean,red_sigma)
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("decal_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCR_W 480
#define SCR_H 272
#define NUDGES 10

static void quad3(float y, float h, Color c)
{
    DrawTriangle3D((Vector3){ -h, y, -h }, (Vector3){ h, y, -h }, (Vector3){ h, y, h }, c);
    DrawTriangle3D((Vector3){ -h, y, -h }, (Vector3){ h, y, h }, (Vector3){ -h, y, h }, c);
}

static int count_red(const unsigned char *px)
{
    int n = 0;
    for (int i = 0; i < SCR_W * SCR_H; i++)
    {
        if (px[i*4+0] > 200 && px[i*4+1] < 60 && px[i*4+2] < 60) n++;
    }
    return n;
}

static int count_nonblack(const unsigned char *px)
{
    int n = 0;
    for (int i = 0; i < SCR_W * SCR_H; i++)
    {
        if (px[i*4+0] || px[i*4+1] || px[i*4+2]) n++;
    }
    return n;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    InitWindow(SCR_W, SCR_H, "decal_probe");
    SetTargetFPS(0);
    // The floor quads are wound down; from a camera above they are back faces.
    rlDisableBackfaceCulling();

    const float dists[2] = { 0.5f, 50.0f };
    const float biases[5] = { -0.05f, -0.02f, 0.0f, 0.02f, 0.05f };

    printf("DECAL_PROBE distances=0.5,50 biases=-0.05,-0.02,0,0.02,0.05 nudges=%d\n", NUDGES);

    for (int di = 0; di < 2; di++)
    {
        float d = dists[di];
        float decal_h = d * 0.12f;     /* ~24 % of the view at every distance */
        float floor_h = d * 0.50f;     /* the floor fits the frustum at every distance */

        for (int bi = 0; bi < 5; bi++)
        {
            float bias = biases[bi];
            int sum = 0, sum2 = 0;

            for (int k = 0; k < NUDGES; k++)
            {
                Camera cam = { 0 };
                cam.position = (Vector3){ (k - NUDGES/2) * 0.002f * d, d, 0.001f };
                cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
                cam.up = (Vector3){ 0.0f, 0.0f, -1.0f };
                cam.fovy = 50.0f;
                cam.projection = CAMERA_PERSPECTIVE;

                BeginDrawing();
                    ClearBackground((Color){ 0, 0, 0, 255 });
                    BeginMode3D(cam);
                        quad3(0.0f, floor_h, (Color){ 60, 60, 70, 255 });
                        PSP_SetDepthBias(bias, d);
                        quad3(-0.001f, decal_h, (Color){ 255, 0, 0, 255 });
                        PSP_SetDepthBias(0.0f, d);
                    EndMode3D();

                    /* Read before the swap: the driver is one frame behind after it. */
                    unsigned char *px = rlReadScreenPixels(SCR_W, SCR_H);
                    int red = count_red(px);
                    if (k == 0) printf("  nudge0 nonblack=%d\n", count_nonblack(px));
                    MemFree(px);
                EndDrawing();
                sum += red; sum2 += red*red;
            }

            int mean = sum / NUDGES;
            int var = (sum2 / NUDGES) - mean*mean;
            if (var < 0) var = 0;
            int sigma = (int)sqrtf((float)var);
            printf("dist=%.1f bias=%.2f red_mean=%d red_sigma=%d\n", d, bias, mean, sigma);
        }
    }

    /* Reference: the decal clearly in front of the floor, no bias. If this is not
       red, the probe's draw or readback is wrong, not the bias. */
    {
        Camera cam = { 0 };
        cam.position = (Vector3){ 0.0f, 50.0f, 0.001f };
        cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
        cam.up = (Vector3){ 0.0f, 0.0f, -1.0f };
        cam.fovy = 50.0f;
        cam.projection = CAMERA_PERSPECTIVE;

        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            BeginMode3D(cam);
                quad3(0.0f, 25.0f, (Color){ 60, 60, 70, 255 });
                PSP_SetDepthBias(0.5f, 50.0f);     /* 6 units: unambiguously in front */
                quad3(0.0f, 6.0f, (Color){ 255, 0, 0, 255 });
                PSP_SetDepthBias(0.0f, 50.0f);
            EndMode3D();

            unsigned char *px = rlReadScreenPixels(SCR_W, SCR_H);
            printf("reference red=%d nonblack=%d\n", count_red(px), count_nonblack(px));
            MemFree(px);
        EndDrawing();
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
