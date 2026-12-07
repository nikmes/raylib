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

    const int filters[2] = { TEXTURE_FILTER_BILINEAR, TEXTURE_FILTER_TRILINEAR };
    const char *names[2] = { "bilinear", "trilinear" };

    for (int a = 0; a < 2; a++)
    {
        if (tex.id != 0) SetTextureFilter(tex, filters[a]);

        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            if (tex.id != 0)
            {
                /* 4x4 minification: the GE must choose a level, not sample level 0. */
                DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                               (Rectangle){ 20, 20, 16, 16 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
                /* and a magnified copy as the level-0 control */
                DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                               (Rectangle){ 100, 60, 256, 256 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            }
            rlDrawRenderBatchActive();

            unsigned char *px = rlReadScreenPixels(SCR_W, SCR_H);
            unsigned int hsh = 2166136261u;
            int nonblack = 0;
            for (int i = 0; i < SCR_W * SCR_H; i++)
            {
                for (int c = 0; c < 3; c++) { hsh ^= px[i*4 + c]; hsh *= 16777619u; }
                if (px[i*4] || px[i*4+1] || px[i*4+2]) nonblack++;
            }
            printf("arm=%s hash=%08x nonblack=%d\n", names[a], hsh, nonblack);
            free(px);
        EndDrawing();
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
