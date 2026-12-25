/*******************************************************************************************
*
*   raylib [text] example - words alignment (PSP port, P13-S14)
*
*   Ported from examples/text/text_words_alignment.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   Arrow keys come from the sample-local pad schedule (psp_input.h: LEFT 60/300/540,
*   RIGHT 120/360, UP 180/420, DOWN 210/450); the one-word-per-second cycle uses
*   frame/60 instead of GetTime(). Default font only. Bounded 600-frame run.
*   No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"    // Required for: Lerp()
#include "psp_input.h"

typedef enum TextAlignment {
    TEXT_ALIGN_LEFT   = 0,
    TEXT_ALIGN_TOP    = 0,
    TEXT_ALIGN_CENTRE = 1,
    TEXT_ALIGN_MIDDLE = 1,
    TEXT_ALIGN_RIGHT  = 2,
    TEXT_ALIGN_BOTTOM = 2
} TextAlignment;

PSP_MODULE_INFO("text_words_alignment", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [text] example - words alignment");

    Rectangle textContainerRect = (Rectangle){ (float)screenWidth/2-(float)screenWidth/4, (float)screenHeight/2-(float)screenHeight/3, (float)screenWidth/2, (float)screenHeight*2/3 };
    const char *textAlignNameH[] = { "Left", "Centre", "Right" };
    const char *textAlignNameV[] = { "Top", "Middle", "Bottom" };
    int wordIndex = 0;
    int wordCount = 0;
    char **words = TextSplit("raylib is a simple and easy-to-use library to enjoy videogames programming", ' ', &wordCount);
    int fontSize = 40;
    Font font = GetFontDefault();
    TextAlignment hAlign = TEXT_ALIGN_CENTRE;
    TextAlignment vAlign = TEXT_ALIGN_MIDDLE;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (IsKeyPressed(KEY_LEFT))
        {
            if (hAlign > 0) hAlign = hAlign - 1;
        }
        if (IsKeyPressed(KEY_RIGHT))
        {
            hAlign = hAlign + 1;
            if (hAlign > 2) hAlign = 2;
        }
        if (IsKeyPressed(KEY_UP))
        {
            if (vAlign > 0) vAlign = vAlign - 1;
        }
        if (IsKeyPressed(KEY_DOWN))
        {
            vAlign = vAlign + 1;
            if (vAlign > 2) vAlign = 2;
        }

        // One word per second (upstream used GetTime())
        if (wordCount > 0) wordIndex = (int)(frame/60)%wordCount;
        else wordIndex = 0;

        BeginDrawing();
            ClearBackground(DARKBLUE);

            BeginMode2D(PspSceneCamera());
                DrawText("Use Arrow Keys to change the text alignment", 20, 20, 20, LIGHTGRAY);
                DrawText(TextFormat("Alignment: Horizontal = %s, Vertical = %s", textAlignNameH[hAlign], textAlignNameV[vAlign]), 20, 40, 20, LIGHTGRAY);
                DrawRectangleRec(textContainerRect, BLUE);

                Vector2 textSize = MeasureTextEx(font, words[wordIndex], (float)fontSize, fontSize*.1f);
                Vector2 textPos = (Vector2){
                    textContainerRect.x + Lerp(0.0f, textContainerRect.width  - textSize.x, ((float)hAlign)*0.5f),
                    textContainerRect.y + Lerp(0.0f, textContainerRect.height - textSize.y, ((float)vAlign)*0.5f)
                };
                DrawTextEx(font, words[wordIndex], textPos, (float)fontSize, fontSize*.1f, RAYWHITE);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i word %i align %i,%i fps %i", frame + 1, wordIndex, (int)hAlign, (int)vAlign, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
