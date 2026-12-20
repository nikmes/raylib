/*******************************************************************************************
*
*   raylib [textures] example - sprite button — PSP port (Phase 13)
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 2.5, last time updated with raylib 2.5
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*   Copyright (c) 2019-2025 Ramon Santamaria (@raysan5)
*
*   PSP adaptation: 480x272 window drawn through the shared 0.6 virtual camera,
*   bounded 600-frame run, nub mapped to the virtual pointer through psp_input.h
*   (with an automatic press/release schedule) and a DONE line for capture.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("textures_sprite_button", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define NUM_FRAMES  3       // Number of frames (rectangles) for the button sprite texture

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 800;
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [textures] example - sprite button");

    InitAudioDevice();      // Initialize audio device

    Sound fxButton = LoadSound("resources/buttonfx.wav"); // Load button sound
    Texture2D texButton = LoadTexture("resources/button.png"); // Load button texture

    TraceLog(LOG_INFO, "BUTTON sound=%u tex=%u %dx%d", (unsigned)fxButton.frameCount,
             (unsigned)texButton.id, texButton.width, texButton.height);

    // Define frame rectangle for drawing
    float frameHeight = (float)texButton.height/NUM_FRAMES;
    Rectangle sourceRec = { 0, 0, (float)texButton.width, frameHeight };

    // Define button bounds on screen
    Rectangle btnBounds = { screenWidth/2.0f - texButton.width/2.0f, screenHeight/2.0f - (float)texButton.height/NUM_FRAMES/2.0f, (float)texButton.width, frameHeight };

    int btnState = 0;               // Button state: 0-NORMAL, 1-MOUSE_HOVER, 2-PRESSED
    bool btnAction = false;         // Button action should be activated
    int lastState = -1;

    Vector2 mousePoint = { 0.0f, 0.0f };

    SetTargetFPS(60);
    //--------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        mousePoint = GetMousePosition();
        btnAction = false;

        // Check button state
        if (CheckCollisionPointRec(mousePoint, btnBounds))
        {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) btnState = 2;
            else btnState = 1;

            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) btnAction = true;
        }
        else btnState = 0;

        if (btnAction)
        {
            PlaySound(fxButton);

            // TODO: Any desired action
        }

        if (btnState != lastState)
        {
            TraceLog(LOG_INFO, "BUTTON frame=%i state=%i ptr=%.0f,%.0f action=%i",
                     frame, btnState, mousePoint.x, mousePoint.y, btnAction? 1 : 0);
            lastState = btnState;
        }

        // Calculate button frame rectangle to draw depending on button state
        sourceRec.y = btnState*frameHeight;
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            DrawTextureRec(texButton, sourceRec, (Vector2){ btnBounds.x, btnBounds.y }, WHITE); // Draw button frame
            DrawText("P13 textures/sprite_button", 8, 8, 10, GRAY);

            EndMode2D();

        EndDrawing();
        //----------------------------------------------------------------------------------

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadTexture(texButton);  // Unload button texture
    UnloadSound(fxButton);  // Unload sound

    CloseAudioDevice();     // Close audio device

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
