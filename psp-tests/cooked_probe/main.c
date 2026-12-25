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
#include <string.h>

#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("cooked_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCR_W 480
#define SCR_H 272

static unsigned char shot_a[SCR_W * SCR_H * 4] __attribute__((aligned(64)));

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

            if (a == 0) memcpy(shot_a, px, sizeof(shot_a));
            else
            {
                /* region split: the 16x16 minified quad, the 256x256 magnified one, rest */
                int d_mini = 0, d_mag = 0, d_other = 0, maxd = 0;
                for (int y = 0; y < SCR_H; y++)
                {
                    for (int x = 0; x < SCR_W; x++)
                    {
                        int i = (y*SCR_W + x) * 4;
                        int d = abs(px[i] - shot_a[i]);
                        if (abs(px[i+1] - shot_a[i+1]) > d) d = abs(px[i+1] - shot_a[i+1]);
                        if (abs(px[i+2] - shot_a[i+2]) > d) d = abs(px[i+2] - shot_a[i+2]);
                        if (d > maxd) maxd = d;
                        if (!d) continue;
                        if ((x >= 20) && (x < 36) && (y >= 20) && (y < 36)) d_mini++;
                        else if ((x >= 100) && (x < 356) && (y >= 60) && (y < 316)) d_mag++;
                        else d_other++;
                    }
                }
                printf("diff mini=%d mag=%d other=%d max=%d\n", d_mini, d_mag, d_other, maxd);
            }
            MemFree(px);
        EndDrawing();
    }

    // N3: hold the trilinear scene so the display buffer settles on the arm whose hash is
    // deterministic in both builds. The bilinear in-frame hash is a first-use readback and
    // varies run to run on the GL control too; it is logged, not gated.
    if (tex.id != 0) SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    for (int f = 0; f < 8; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            if (tex.id != 0)
            {
                DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                               (Rectangle){ 20, 20, 16, 16 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                               (Rectangle){ 100, 60, 256, 256 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            }
        EndDrawing();
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
