/*******************************************************************************************
*
*   raylib [text] example - format text (PSP port, P13-S14)
*
*   Ported from examples/text/text_format_text.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   GetFrameTime() is replaced by the fixed 1/60 step so the timer string is
*   deterministic. Default font only; bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("text_format_text", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "raylib [text] example - format text");

    int score = 100020;
    int hiscore = 200450;
    int lives = 5;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawText(TextFormat("Score: %08i", score), 200, 80, 20, RED);
                DrawText(TextFormat("HiScore: %08i", hiscore), 200, 120, 20, GREEN);
                DrawText(TextFormat("Lives: %02i", lives), 200, 160, 40, BLUE);
                DrawText(TextFormat("Elapsed Time: %02.02f ms", (1.0f/60.0f)*1000), 200, 220, 20, BLACK);
                DrawText("P13 text/format_text", 10, 10, 10, GRAY);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
