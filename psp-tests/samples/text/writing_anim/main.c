/*******************************************************************************************
*
*   raylib [text] example - writing anim (PSP port, P13-S14)
*
*   Ported from examples/text/text_writing_anim.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   Hold-SPACE has a deterministic frame window (60..120 and 360..420), ENTER
*   restarts at frame 300. Default font only; bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("text_writing_anim", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "raylib [text] example - writing anim");

    const char message[128] = "This sample illustrates a text writing\nanimation effect! Check it out! ;)";
    int framesCounter = 0;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        bool holdSpace = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ||
                         ((frame >= 60) && (frame < 120)) || ((frame >= 360) && (frame < 420));
        bool pressEnter = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || (frame == 300);

        if (holdSpace) framesCounter += 8;
        else framesCounter++;

        if (pressEnter) framesCounter = 0;

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawText(TextSubtext(message, 0, framesCounter/10), 210, 160, 20, MAROON);
                DrawText("PRESS [ENTER] to RESTART!", 240, 260, 20, LIGHTGRAY);
                DrawText("HOLD [SPACE] to SPEED UP!", 239, 300, 20, LIGHTGRAY);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i counter %i fps %i", frame + 1, framesCounter, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
