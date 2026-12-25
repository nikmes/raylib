/*******************************************************************************************
*
*   raylib [shapes] example - collision area (PSP port, P13-S18)
*
*   Ported from examples/shapes/shapes_collision_area.c (bring-up row re-homed for the
*   Phase 13 exit audit; the sprint002 capture was a single PNG with no sample tree).
*   Screen adapted to 480x272; the nub moves box B, SPACE pauses via the sample-local
*   pad/nub schedule; bounded 600 frames; DONE frames 600 + sleep; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("collision_area", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shapes] example - collision area");

    Rectangle boxA = { 10, GetScreenHeight()/2.0f - 50, 200, 100 };
    int boxASpeedX = 4;
    Rectangle boxB = { GetScreenWidth()/2.0f - 30, GetScreenHeight()/2.0f - 30, 60, 60 };
    Rectangle boxCollision = { 0 };
    int screenUpperLimit = 40;
    bool pause = false;
    bool collision = false;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (!pause) boxA.x += boxASpeedX;
        if (((boxA.x + boxA.width) >= GetScreenWidth()) || (boxA.x <= 0)) boxASpeedX *= -1;

        boxB.x = GetMouseX() - boxB.width/2;
        boxB.y = GetMouseY() - boxB.height/2;

        if ((boxB.x + boxB.width) >= GetScreenWidth()) boxB.x = GetScreenWidth() - boxB.width;
        else if (boxB.x <= 0) boxB.x = 0;
        if ((boxB.y + boxB.height) >= GetScreenHeight()) boxB.y = GetScreenHeight() - boxB.height;
        else if (boxB.y <= screenUpperLimit) boxB.y = (float)screenUpperLimit;

        collision = CheckCollisionRecs(boxA, boxB);
        if (collision) boxCollision = GetCollisionRec(boxA, boxB);
        if (IsKeyPressed(KEY_SPACE)) pause = !pause;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawRectangle(0, 0, screenWidth, screenUpperLimit, collision? RED : BLACK);
            DrawRectangleRec(boxA, GOLD);
            DrawRectangleRec(boxB, BLUE);
            if (collision)
            {
                DrawRectangleRec(boxCollision, LIME);
                DrawText("COLLISION!", GetScreenWidth()/2 - MeasureText("COLLISION!", 20)/2, screenUpperLimit/2 - 10, 20, BLACK);
                DrawText(TextFormat("Collision Area: %i", (int)boxCollision.width*(int)boxCollision.height), GetScreenWidth()/2 - 100, screenUpperLimit + 10, 20, BLACK);
            }
            DrawText("Press SPACE to PAUSE/RESUME", 20, screenHeight - 35, 15, LIGHTGRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
