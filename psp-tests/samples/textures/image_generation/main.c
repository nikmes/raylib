/*******************************************************************************************
*
*   raylib [textures] example - image generation — PSP port (Phase 13)
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 1.8, last time updated with raylib 1.8
*
*   Example contributed by Wilhem Barbier (@nounoursheureux) and reviewed by Ramon Santamaria (@raysan5)
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*   Copyright (c) 2017-2025 Wilhem Barbier (@nounoursheureux) and Ramon Santamaria (@raysan5)
*
*   PSP adaptation (P13-S8): 480x272 window, bounded 600-frame run, DONE + sleep.
*   One-at-a-time rewrite: the upstream sample holds nine 800x450 textures
*   (~9 MiB VRAM at 8888) and nine CPU images; neither fits the PSP default
*   budget (916,992 B VRAM / ~768 KB auto heap). This port keeps only the
*   current texture alive: generate a 480x272 image, upload at 5650 (opaque;
*   padded 512x512 = 524,288 B fits, while 8888 1,048,576 B does not), then
*   free the CPU image. Heap is declared in source (PSP_HEAP_SIZE_KB(4096)).
*   The nine textures are cycled deterministically every 60 frames
*   (60..480) and also on mouse-left/RIGHT via psp_input.h; the RNG is
*   seeded per image so white noise and cellular are reproducible.
*   Labels/bars are laid out for 480x272; the texture-name label is kept.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define NUM_TEXTURES  9      // Currently we have 8 generation algorithms but some have multiple purposes (Linear and Square Gradients)

PSP_MODULE_INFO("image_generation", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

static const char *texNames[NUM_TEXTURES] = {
    "VERTICAL GRADIENT", "HORIZONTAL GRADIENT", "DIAGONAL GRADIENT",
    "RADIAL GRADIENT", "SQUARE GRADIENT", "CHECKED",
    "WHITE NOISE", "PERLIN NOISE", "CELLULAR"
};

static const Color texColors[NUM_TEXTURES] = {
    RAYWHITE, RAYWHITE, RAYWHITE, LIGHTGRAY, LIGHTGRAY,
    RAYWHITE, RED, RED, RAYWHITE
};

//------------------------------------------------------------------------------------
// Module Functions Declaration
//------------------------------------------------------------------------------------
static Image GenerateProceduralImage(int index, int width, int height);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [textures] example - image generation");

    // All generated images are opaque: 5650 halves VRAM (524,288 B per 480x272
    // texture) and fits the default budget; 8888 would be 1,048,576 B.
    PSP_SetTextureFormat(PSP_TEXTURE_5650);

    int currentTexture = 0;
    Texture2D texture = { 0 };

    Image firstImage = GenerateProceduralImage(currentTexture, screenWidth, screenHeight);
    texture = LoadTextureFromImage(firstImage);
    UnloadImage(firstImage);
    TraceLog(LOG_INFO, "TEX load %i %s", currentTexture, texNames[currentTexture]);

    SetTargetFPS(60);
    //---------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        // Deterministic auto-cycle at frames 60..480 (all 9 textures exercised), plus
        // the sample-local mouse-left / RIGHT mapping from psp_input.h.
        bool advance = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsKeyPressed(KEY_RIGHT) ||
                       ((frame > 0) && ((frame%60) == 0) && (frame <= 480));

        if (advance)
        {
            currentTexture = (currentTexture + 1)%NUM_TEXTURES;

            // One-at-a-time: release the previous texture before generating the next
            UnloadTexture(texture);
            Image image = GenerateProceduralImage(currentTexture, screenWidth, screenHeight);
            texture = LoadTextureFromImage(image);
            UnloadImage(image);
            TraceLog(LOG_INFO, "TEX switch %i %s", currentTexture, texNames[currentTexture]);
        }
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexture(texture, 0, 0, WHITE);

            DrawRectangle(18, 240, 195, 18, Fade(SKYBLUE, 0.5f));
            DrawRectangleLines(18, 240, 195, 18, Fade(WHITE, 0.5f));
            DrawText("LEFT MOUSE / RIGHT: CYCLE", 22, 244, 10, WHITE);
            DrawText(texNames[currentTexture], 300, 10, 10, texColors[currentTexture]);

        EndDrawing();
        //----------------------------------------------------------------------------------

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadTexture(texture);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

//------------------------------------------------------------------------------------
// Module Functions Definition
//------------------------------------------------------------------------------------
static Image GenerateProceduralImage(int index, int width, int height)
{
    // Deterministic RNG for white noise and cellular seeds on every run
    SetRandomSeed(0x5EED + index);

    switch (index)
    {
        case 0: return GenImageGradientLinear(width, height, 0, RED, BLUE);
        case 1: return GenImageGradientLinear(width, height, 90, RED, BLUE);
        case 2: return GenImageGradientLinear(width, height, 45, RED, BLUE);
        case 3: return GenImageGradientRadial(width, height, 0.0f, WHITE, BLACK);
        case 4: return GenImageGradientSquare(width, height, 0.0f, WHITE, BLACK);
        case 5: return GenImageChecked(width, height, 32, 32, RED, BLUE);
        case 6: return GenImageWhiteNoise(width, height, 0.5f);
        case 7: return GenImagePerlinNoise(width, height, 50, 50, 4.0f);
        case 8: return GenImageCellular(width, height, 32);
        default: break;
    }

    return GenImageColor(width, height, BLANK);
}
