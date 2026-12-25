/*******************************************************************************************
*
*   raylib [textures] example - sprite stacking — PSP port (Phase 13)
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 6.0, last time updated with raylib 6.0
*
*   Example contributed by kluchek and reviewed by Ramon Santamaria (@raysan5)
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*   Copyright (c) 2025 kluchek and Ramon Santamaria (@raysan5)
*
*   PSP adaptation (P13-S8): 480x272 window, 0.6 virtual camera (psp_input.h)
*   keeping the upstream 800x450 layout, bounded 600-frame run, DONE + sleep.
*   booth.png (112x11468, 122 frames of 112x94) exceeds the 1024 texture
*   buffer; it is staged as three 512x256 atlases (9x5 cells of 56x47,
*   0.5x NEAREST, frames 0-44 / 45-89 / 90-121) and loaded at 4444 (binary
*   alpha preserved; 3 x 262,144 = 786,432 B VRAM, fits the 916,992 B
*   budget). Rotation uses a fixed 1/60 s step (deterministic captures);
*   the sample-local pad/nub map supplies the wheel and A/D keys.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "psp_input.h"

#define STACK_COUNT 122
#define FRAME_W 112
#define FRAME_H 94
#define CELL_W 56
#define CELL_H 47
#define COLS 9
#define ROWS 5
#define PER_ATLAS (COLS*ROWS)   // 45 frames per atlas
#define ATLAS_COUNT 3           // 45 + 45 + 32 = 122 frames

PSP_MODULE_INFO("sprite_stacking", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 800;
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [textures] example - sprite stacking");

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    static const char *atlasPaths[ATLAS_COUNT] = {
        "resources/booth_atlas_0.png",
        "resources/booth_atlas_1.png",
        "resources/booth_atlas_2.png"
    };
    Texture2D atlases[ATLAS_COUNT] = { 0 };
    for (int a = 0; a < ATLAS_COUNT; a++)
    {
        atlases[a] = LoadTexture(atlasPaths[a]);
        TraceLog(LOG_INFO, "ATLAS %i %ix%i", a, atlases[a].width, atlases[a].height);
    }

    float stackScale = 3.0f; // Overall scale of the stacked sprite
    float stackSpacing = 2.0f; // Vertical spacing between each layer
    float rotationSpeed = 30.0f; // Stacked sprites rotation speed
    float rotation = 0.0f; // Current rotation of the stacked sprite
    const float speedChange = 0.25f; // Amount speed will change by when the user presses A/D

    SetTargetFPS(60);
    //---------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        // Use mouse wheel to affect stack separation
        stackSpacing += GetMouseWheelMove()*0.1f;
        stackSpacing = Clamp(stackSpacing, 0.0f, 5.0f);

        // Add a positive/negative offset to spin right/left at different speeds
        if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) rotationSpeed -= speedChange;
        if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) rotationSpeed += speedChange;

        rotation += rotationSpeed*(1.0f/60.0f);     // fixed step: deterministic on the PSP
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());

                // The logical frame size (112x94) is drawn at the upstream scale; the
                // atlases hold those frames at half resolution (56x47) and are sampled.
                float scaledWidth = (float)FRAME_W*stackScale;
                float scaledHeight = (float)FRAME_H*stackScale;

                // Draw the stacked sprite, rotated to the correct angle, with an vertical offset applied based on its y location
                for (int i = STACK_COUNT - 1; i >= 0; i--)
                {
                    int atlas = i/PER_ATLAS;
                    int slot = i%PER_ATLAS;
                    Rectangle source = { (float)((slot%COLS)*CELL_W), (float)((slot/COLS)*CELL_H), (float)CELL_W, (float)CELL_H };
                    Rectangle dest = { screenWidth/2.0f, (screenHeight/2.0f) + (i*stackSpacing) - (stackSpacing*STACK_COUNT/2.0f), scaledWidth, scaledHeight };
                    Vector2 origin = { scaledWidth/2.0f, scaledHeight/2.0f };

                    DrawTexturePro(atlases[atlas], source, dest, origin, rotation, WHITE);
                }

                DrawText("A/D to spin\nmouse wheel to change separation (aka 'angle')", 10, 10, 20, DARKGRAY);
                DrawText(TextFormat("current spacing: %.01f", stackSpacing), 10, 50, 20, DARKGRAY);
                DrawText(TextFormat("current speed: %.02f", rotationSpeed), 10, 70, 20, DARKGRAY);
                DrawText("redbooth model (c) kluchek under cc 4.0", 10, 420, 20, DARKGRAY);

            EndMode2D();

        EndDrawing();
        //----------------------------------------------------------------------------------

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    for (int a = 0; a < ATLAS_COUNT; a++) UnloadTexture(atlases[a]);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
