/*******************************************************************************************
*
*   raylib [core] example - input mouse wheel (PSP port, P13-S18 follow-up)
*
*   Ported from examples/core/core_input_mouse_wheel.c.
*   The shared psp_input.h remap schedules one wheel step at frame 90 (D-pad up/down
*   also feed the wheel). 480x272; bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("input_mouse_wheel", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - input mouse wheel");

    int boxPositionY = screenHeight/2 - 40;
    int scrollSpeed = 4;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        boxPositionY -= (int)(GetMouseWheelMove()*scrollSpeed);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawRectangle(screenWidth/2 - 40, boxPositionY, 80, 80, MAROON);
            DrawText("Use mouse wheel to move the cube up and down!", 10, 10, 10, GRAY);
            DrawText(TextFormat("Box position Y: %03i", boxPositionY), 10, 26, 12, LIGHTGRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i y=%i", frame + 1, GetFPS(), boxPositionY);
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
