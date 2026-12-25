/*******************************************************************************************
*
*   raylib [text] example - font loading (PSP port, P13-S18 follow-up; G3 rewrite)
*
*   Ported from examples/text/text_font_loading.c.
*   G3 rewrite: (a) the BMFont pixantiqua.png is repacked from grayscale to white+alpha
*   RGBA (same glyphs) so it uploads as 4444 (524,288 B) instead of 8888 (1,048,576 B,
*   over the 916,992 B free VRAM); (b) the TTF atlas is generated at 24 px (512x256,
*   262,144 B at 8888) instead of 32 px (512x512, 1,048,576 B) and drawn at the
*   upstream 32 px size; (c) the two fonts are loaded one at a time (BMFont frames
*   0-299, then unload and load the TTF for frames 300-599) so only one atlas is
*   resident. Relative resources/ paths (BMFont GetDirectoryPath quirk with host0:);
*   800x450 virtual frame drawn through the 0.6 camera; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

void sample_text_font_loading(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

const char *msg = "!\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHI\nJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklm\nnopqrstuvwxyz{|}~¿ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÐÑÒ\nÓÔÕÖ×ØÙÚÛÜÝÞßàáâãäåæçèéêëìíîïðñòóôõö\n÷øùúûüýþÿ";

    Camera2D camera = { 0 };
    camera.zoom = 0.6f;

    int prevFmt = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Font fontBm = LoadFont("resources/pixantiqua.fnt");
    PSP_SetTextureFormat(prevFmt);
    TraceLog(LOG_INFO, "FONT font_loading bm glyphs=%i base=%i tex=%ix%i", fontBm.glyphCount, fontBm.baseSize,
             fontBm.texture.width, fontBm.texture.height);

    Font fontTtf = { 0 };
    bool useTtf = false;
    SetTextLineSpacing(16);

    SetTargetFPS(60);

    for (int frame = 0; !IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) && !WindowShouldClose(); frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        if ((frame == 300) && !useTtf)
        {
            UnloadFont(fontBm);
            fontTtf = LoadFontEx("resources/pixantiqua.ttf", 16, 0, 250);
            useTtf = true;
            TraceLog(LOG_INFO, "FONT font_loading ttf glyphs=%i base=%i tex=%ix%i", fontTtf.glyphCount, fontTtf.baseSize,
                     fontTtf.texture.width, fontTtf.texture.height);
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode2D(camera);

                DrawText("Hold SPACE to use TTF generated font", 20, 20, 20, LIGHTGRAY);

                if (!useTtf)
                {
                    DrawTextEx(fontBm, msg, (Vector2){ 20.0f, 100.0f }, (float)fontBm.baseSize, 2, MAROON);
                    DrawText("Using BMFont (Angelcode) imported", 20, 420, 20, GRAY);
                }
                else
                {
                    DrawTextEx(fontTtf, msg, (Vector2){ 20.0f, 100.0f }, 32.0f, 2, LIME);
                    DrawText("Using TTF font generated", 20, 420, 20, GRAY);
                }

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i ttf=%i", frame + 1, GetFPS(), (int)useTtf);
    }
    if (useTtf)
    {
        if (fontTtf.texture.id != 0) UnloadFont(fontTtf);
    }
    else
    {
        if (fontBm.texture.id != 0) UnloadFont(fontBm);
    }
    return;
}
