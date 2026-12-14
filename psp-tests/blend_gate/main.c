/*
 * blend_gate - P10-S53 T4: check rlSetBlendMode on the PSP GL11/native path.
 *
 * Background red + additive/alpha/colour-add/premultiplied green quads over it. The
 * expected values are computed in the CPU model and compared with a tolerance of 8 (the
 * 5650 framebuffer cannot represent every intermediate channel value exactly).
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("blend_gate", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define W 480
#define H 272
#define FRAMES 4

static int maxDiff(Color got, int er, int eg, int eb)
{
    int d = abs((int)got.r - er);
    int x = abs((int)got.g - eg);
    int y = abs((int)got.b - eb);
    if (x > d) d = x;
    if (y > d) d = y;
    return d;
}

static int runCase(int mode, const char *name, Color src, int er, int eg, int eb)
{
    for (int f = 0; f < FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            // Base quad (drawn before the blend mode change; must flush under ALPHA).
            DrawRectangle(20, 20, 200, 120, (Color){ 248, 0, 0, 255 });
            BeginBlendMode(mode);
                DrawRectangle(80, 40, 100, 80, src);
            EndBlendMode();
            // After EndBlendMode the default alpha blend must be active again.
            DrawRectangle(260, 20, 60, 60, (Color){ 0, 252, 0, 255 });
        EndDrawing();
    }

    Image img = LoadImageFromScreen();
    if (img.data == NULL)
    {
        TraceLog(LOG_WARNING, "BLEND %s readback failed", name);
        return 0;
    }

    Color got = GetImageColor(img, 130, 80);     // overlap of base and src
    Color alphaAfter = GetImageColor(img, 290, 50);
    UnloadImage(img);

    int d = maxDiff(got, er, eg, eb);
    int afterOk = maxDiff(alphaAfter, 0, 252, 0) <= 8;
    int pass = (d <= 8) && afterOk;

    TraceLog(LOG_INFO, "BLEND %-16s got=%d,%d,%d want=%d,%d,%d diff=%d after=%d,%d,%d %s",
             name, got.r, got.g, got.b, er, eg, eb, d,
             alphaAfter.r, alphaAfter.g, alphaAfter.b, pass? "PASS" : "FAIL");
    return pass;
}

int main(void)
{
    InitWindow(W, H, "blend gate");
    SetTargetFPS(0);
    int ok = 1;

    // ALPHA (255): source replaces the red base
    ok &= runCase(BLEND_ALPHA, "ALPHA", (Color){ 0, 252, 0, 255 }, 0, 252, 0);
    // ADDITIVE (255): red + green
    ok &= runCase(BLEND_ADDITIVE, "ADDITIVE", (Color){ 0, 252, 0, 255 }, 248, 252, 0);
    // ADD_COLORS (255): same as additive at alpha 255
    ok &= runCase(BLEND_ADD_COLORS, "ADD_COLORS", (Color){ 0, 252, 0, 255 }, 248, 252, 0);
    // ADDITIVE at alpha 128: src contributes ~half; 0..252*128/255 = 126 -> 5650 ~124/128
    ok &= runCase(BLEND_ADDITIVE, "ADDITIVE_HALF", (Color){ 0, 252, 0, 128 }, 248, 126, 0);
    // ADD_COLORS at alpha 128: alpha is ignored, full green is added
    ok &= runCase(BLEND_ADD_COLORS, "ADDCOLORS_HALF", (Color){ 0, 252, 0, 128 }, 248, 252, 0);
    // PREMULTIPLIED at alpha 128: src*1 + dst*(1-alpha) = half red + full green
    ok &= runCase(BLEND_ALPHA_PREMULTIPLY, "PREMULT_HALF", (Color){ 0, 252, 0, 128 }, 124, 252, 0);

    TraceLog(LOG_INFO, "BLENDGATE %s", ok? "PASS" : "FAIL");
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
