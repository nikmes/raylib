/*
 * cooked_probe - P10-S35 (109) T2: load a PSPTCK1 cooked texture and draw it.
 *
 *   host0:/cook7.psptck   the blob from tools/psp-texcook.py
 *
 * Prints the red/green/blue spread and the non-black count so a silent black or
 * palette-shifted upload is visible without a screenshot.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("cooked_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCR_W 480
#define SCR_H 272

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    InitWindow(SCR_W, SCR_H, "cooked_probe");
    SetTargetFPS(0);

    Texture2D tex = PSP_LoadTextureCooked("host0:/cook7.psptck");
    printf("COOKED id=%u %dx%d mipmaps=%d\n", tex.id, tex.width, tex.height, tex.mipmaps);

    for (int frame = 0; frame < 3; frame++)
    {
        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            DrawRectangle(0, 0, 64, 64, (Color){ 255, 0, 0, 255 });   /* 2D path control */
            if (tex.id != 0)
            {
                DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                               (Rectangle){ 0, 0, SCR_W, SCR_H }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            }
        if (frame == 0)
        {
            rlDrawRenderBatchActive();    /* flush before reading: the probe reads mid-frame */
            unsigned char *px = rlReadScreenPixels(SCR_W, SCR_H);
            int red = 0, nonblack = 0;
            for (int i = 0; i < SCR_W * SCR_H; i++)
            {
                if (px[i*4+0] > 200 && px[i*4+1] < 60 && px[i*4+2] < 60) red++;
                if (px[i*4+0] || px[i*4+1] || px[i*4+2]) nonblack++;
            }
            printf("frame0 red=%d nonblack=%d\n", red, nonblack);
            free(px);
        }
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
