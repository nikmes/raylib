/*******************************************************************************************
*
*   raylib [core] example - input keys
*
*   Example complexity rating: [★☆☆☆] 1/4
*
*   Ported for this tree from examples/core/core_input_keys.c (raylib master).
*   Adjustments: 480x272; a bounded frame count and a DONE line so the host can
*   capture deterministically. P13-S18 follow-up port: the shared psp_input.h remap
*   drives the arrow keys from the pad schedule (sample-local).
*
*   Example originally created with raylib 1.0, last time updated with raylib 1.0
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*
*   Copyright (c) 2014-2025 Ramon Santamaria (@raysan5)
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

#ifndef FRAMES
    #define FRAMES 900
#endif

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - input keys");
    SetTargetFPS(60);

    Vector2 ballPosition = { (float)screenWidth/2, (float)screenHeight/2 };

    for (int frames = 0; frames < FRAMES; frames++)
    {
        pspFrame = frames;
        scePowerTick(PSP_POWER_TICK_ALL);
        bool kLeft = (frames >= 60) && (frames < 75);
        bool kRight = (frames >= 120) && (frames < 150);
        bool kUp = (frames >= 180) && (frames < 210);
        bool kDown = (frames >= 240) && (frames < 255);
        if (IsKeyDown(KEY_RIGHT) || kRight) ballPosition.x += 2.0f;
        if (IsKeyDown(KEY_LEFT) || kLeft) ballPosition.x -= 2.0f;
        if (IsKeyDown(KEY_UP) || kUp) ballPosition.y -= 2.0f;
        if (IsKeyDown(KEY_DOWN) || kDown) ballPosition.y += 2.0f;

        if (ballPosition.x < 50.0f) ballPosition.x = 50.0f;
        if (ballPosition.x > (float)screenWidth - 50.0f) ballPosition.x = (float)screenWidth - 50.0f;
        if (ballPosition.y < 50.0f) ballPosition.y = 50.0f;
        if (ballPosition.y > (float)screenHeight - 50.0f) ballPosition.y = (float)screenHeight - 50.0f;

        BeginDrawing();
        ClearBackground(RAYWHITE);
        DrawText("move the ball with arrow keys", 10, 10, 20, DARKGRAY);
        DrawCircleV(ballPosition, 50, MAROON);
        DrawText(TextFormat("x %.0f  y %.0f", ballPosition.x, ballPosition.y), 10, 240, 10, DARKGRAY);
        EndDrawing();

        if (((frames + 1)%60) == 0)
            TraceLog(LOG_INFO, "BALL frame=%i x=%.1f y=%.1f", frames + 1, ballPosition.x, ballPosition.y);
    }

    TraceLog(LOG_INFO, "DONE frames %i", FRAMES);
    sceKernelSleepThread();

    return 0;
}
