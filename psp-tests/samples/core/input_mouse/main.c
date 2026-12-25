/*******************************************************************************************
*
*   raylib [core] example - input mouse (PSP port, P13-S18 follow-up)
*
*   Ported from examples/core/core_input_mouse.c.
*   The nub maps to the virtual pointer (rest at screen centre); left click via the pad
*   schedule changes the ball colour. Cursor visibility is a sample-local bool toggled
*   by a scheduled H (no system cursor on PSP). 480x272; bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("input_mouse", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - input mouse");

    Vector2 ballPosition = { -100.0f, -100.0f };
    Color ballColor = DARKBLUE;
    bool cursorHidden = false;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if ((frame == 180) || (frame == 420)) cursorHidden = !cursorHidden;

        ballPosition = GetMousePosition();

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ballColor = MAROON;
        else if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) ballColor = LIME;
        else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) ballColor = DARKBLUE;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawCircleV(ballPosition, 40, ballColor);
            DrawText("move ball with mouse and click mouse button to change color", 10, 10, 10, DARKGRAY);
            DrawText("Press 'H' to toggle cursor visibility", 10, 24, 10, DARKGRAY);
            if (cursorHidden) DrawText("CURSOR HIDDEN", 20, 42, 14, RED);
            else DrawText("CURSOR VISIBLE", 20, 42, 14, LIME);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
