/*******************************************************************************************
*
*   raylib [text] example - sprite fonts (PSP port, P13-S14)
*
*   Ported from examples/text/text_sprite_fonts.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   Eight 128x128 sprite-font PNGs load through LoadFont -> LoadFontFromImage:
*   8 x 128x128 at 8888 = 8 x 65,536 = 524,288 B (free after the default font
*   916,992 B). No input; bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define MAX_FONTS 8

PSP_MODULE_INFO("text_sprite_fonts", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;

    InitWindow(480, 272, "raylib [text] example - sprite fonts");

    Font fonts[MAX_FONTS] = { 0 };
    fonts[0] = LoadFont("resources/sprite_fonts/alagard.png");
    fonts[1] = LoadFont("resources/sprite_fonts/pixelplay.png");
    fonts[2] = LoadFont("resources/sprite_fonts/mecha.png");
    fonts[3] = LoadFont("resources/sprite_fonts/setback.png");
    fonts[4] = LoadFont("resources/sprite_fonts/romulus.png");
    fonts[5] = LoadFont("resources/sprite_fonts/pixantiqua.png");
    fonts[6] = LoadFont("resources/sprite_fonts/alpha_beta.png");
    fonts[7] = LoadFont("resources/sprite_fonts/jupiter_crash.png");

    TraceLog(LOG_INFO, "SPRITEFONTS loaded=%i first=%ix%i base=%i", MAX_FONTS,
             fonts[0].texture.width, fonts[0].texture.height, fonts[0].baseSize);

    const char *messages[MAX_FONTS] = { "ALAGARD FONT designed by Hewett Tsoi",
                                "PIXELPLAY FONT designed by Aleksander Shevchuk",
                                "MECHA FONT designed by Captain Falcon",
                                "SETBACK FONT designed by Brian Kent (AEnigma)",
                                "ROMULUS FONT designed by Hewett Tsoi",
                                "PIXANTIQUA FONT designed by Gerhard Grossmann",
                                "ALPHA_BETA FONT designed by Brian Kent (AEnigma)",
                                "JUPITER_CRASH FONT designed by Brian Kent (AEnigma)" };
    const int spacings[MAX_FONTS] = { 2, 4, 8, 4, 3, 4, 4, 1 };
    Vector2 positions[MAX_FONTS] = { 0 };

    for (int i = 0; i < MAX_FONTS; i++)
    {
        positions[i].x = screenWidth/2.0f - MeasureTextEx(fonts[i], messages[i], fonts[i].baseSize*2.0f, (float)spacings[i]).x/2.0f;
        positions[i].y = 60.0f + fonts[i].baseSize + 45.0f*i;
    }

    positions[3].y += 8;
    positions[4].y += 2;
    positions[7].y -= 8;

    Color colors[MAX_FONTS] = { MAROON, ORANGE, DARKGREEN, DARKBLUE, DARKPURPLE, LIME, GOLD, RED };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawText("free sprite fonts included with raylib", 220, 20, 20, DARKGRAY);
                DrawLine(220, 50, 600, 50, DARKGRAY);
                for (int i = 0; i < MAX_FONTS; i++)
                {
                    DrawTextEx(fonts[i], messages[i], positions[i], fonts[i].baseSize*2.0f, (float)spacings[i], colors[i]);
                }
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    for (int i = 0; i < MAX_FONTS; i++) UnloadFont(fonts[i]);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
