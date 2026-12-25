/*******************************************************************************************
*
*   raylib [shaders] example - palette switch — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_palette_switch.c (Marco Lizza, Ramon Santamaria).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): the upstream fragment
*   shader only maps a red-channel index (the 8 bars are drawn as colours
*   (i,i,i)) to palette[i]. The rewrite draws the 8 bars directly with the
*   palette colours through fixed-function DrawRectangle — exact same output
*   with no shader. LEFT/RIGHT (sample-local psp_input schedule) cycle the
*   three palettes.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define MAX_PALETTES            3
#define COLORS_PER_PALETTE      8
#define VALUES_PER_COLOR        3

static const int palettes[MAX_PALETTES][COLORS_PER_PALETTE*VALUES_PER_COLOR] = {
    {   // 3-BIT RGB
        0, 0, 0,
        255, 0, 0,
        0, 255, 0,
        0, 0, 255,
        0, 255, 255,
        255, 0, 255,
        255, 255, 0,
        255, 255, 255,
    },
    {   // AMMO-8 (GameBoy-like)
        4, 12, 6,
        17, 35, 24,
        30, 58, 41,
        48, 93, 66,
        77, 128, 97,
        137, 162, 87,
        190, 220, 127,
        238, 255, 204,
    },
    {   // RKBV (2-strip film)
        21, 25, 26,
        138, 76, 88,
        217, 98, 117,
        230, 184, 193,
        69, 107, 115,
        75, 151, 166,
        165, 189, 194,
        255, 245, 247,
    }
};

static const char *paletteText[] = {
    "3-BIT RGB",
    "AMMO-8 (GameBoy-like)",
    "RKBV (2-strip film)"
};

PSP_MODULE_INFO("palette_switch", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - palette switch");

    int currentPalette = 0;
    int lineHeight = screenHeight/COLORS_PER_PALETTE;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (IsKeyPressed(KEY_RIGHT)) currentPalette++;
        else if (IsKeyPressed(KEY_LEFT)) currentPalette--;

        if (currentPalette >= MAX_PALETTES) currentPalette = 0;
        else if (currentPalette < 0) currentPalette = MAX_PALETTES - 1;

        BeginDrawing();

            ClearBackground(RAYWHITE);

            for (int i = 0; i < COLORS_PER_PALETTE; i++)
            {
                const int *pal = &palettes[currentPalette][i*VALUES_PER_COLOR];
                Color col = { (unsigned char)pal[0], (unsigned char)pal[1], (unsigned char)pal[2], 255 };
                DrawRectangle(0, lineHeight*i, screenWidth, lineHeight, col);
            }

            DrawText("< >", 10, 10, 20, DARKBLUE);
            DrawText("CURRENT PALETTE:", 48, 14, 16, RAYWHITE);
            DrawText(paletteText[currentPalette], 224, 14, 16, RED);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
