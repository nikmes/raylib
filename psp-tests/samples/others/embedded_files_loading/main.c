/*******************************************************************************************
*
*   raylib [others] example - embedded files loading — PSP port (Phase 13)
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 3.0, last time updated with raylib 3.5
*   Example contributed by Kristian Holmgren (@defutura) and reviewed by Ramon Santamaria (@raysan5)
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*   Copyright (c) 2020-2025 Kristian Holmgren (@defutura) and Ramon Santamaria (@raysan5)
*
*   PSP adaptation: 480x272 window drawn through the shared 0.6 virtual camera,
*   bounded 600-frame run, Cross/Space auto-trigger and a DONE line for capture.
*   The embedded headers are included from examples/others/resources unchanged
*   (via the Makefile include path); the image and wave data stay in program .data
*   and must not be freed with UnloadImage/UnloadWave.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#include "resources/audio_data.h"   // Wave file exported with ExportWaveAsCode()
#include "resources/image_data.h"   // Image file exported with ExportImageAsCode()

PSP_MODULE_INFO("embedded_files_loading", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 800;
    const int screenHeight = 450;
    (void)screenHeight;

    InitWindow(480, 272, "raylib [others] example - embedded files loading");

    InitAudioDevice();              // Initialize audio device

    // Loaded in CPU memory (RAM) from header file (audio_data.h)
    // Same as: Wave wave = LoadWave("sound.wav");
    Wave wave = { 0 };
    wave.data = (void *)AUDIO_DATA;
    wave.frameCount = AUDIO_FRAME_COUNT;
    wave.sampleRate = AUDIO_SAMPLE_RATE;
    wave.sampleSize = AUDIO_SAMPLE_SIZE;
    wave.channels = AUDIO_CHANNELS;

    // Wave converted to Sound to be played
    Sound sound = LoadSoundFromWave(wave);

    // Loaded in CPU memory (RAM) from header file (image_data.h)
    // Same as: Image image = LoadImage("raylib_logo.png");
    Image image = { 0 };
    image.data = (void *)IMAGE_DATA;
    image.width = IMAGE_WIDTH;
    image.height = IMAGE_HEIGHT;
    image.format = IMAGE_FORMAT;
    image.mipmaps = 1;

    // Image converted to Texture (VRAM) to be drawn
    Texture2D texture = LoadTextureFromImage(image);

    TraceLog(LOG_INFO, "EMBEDDED wave=%u frames %u Hz %u bits %u ch sound=%u tex=%u %dx%d fmt=%d",
             wave.frameCount, wave.sampleRate, wave.sampleSize, wave.channels,
             (unsigned)sound.frameCount, (unsigned)texture.id, texture.width, texture.height, image.format);

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        if (IsKeyPressed(KEY_SPACE))
        {
            PlaySound(sound);      // Play sound (Cross/Space auto)
            TraceLog(LOG_INFO, "SOUND play frame=%i", frame);
        }
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            DrawTexture(texture, screenWidth/2 - texture.width/2, 40, WHITE);

            DrawText("raylib logo and sound loaded from header files", 150, 320, 20, LIGHTGRAY);
            DrawText("Press SPACE to PLAY the sound!", 220, 370, 20, LIGHTGRAY);
            DrawText("P13 others/embedded_files_loading", 8, 8, 10, GRAY);

            EndMode2D();

        EndDrawing();
        //----------------------------------------------------------------------------------

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadSound(sound);     // Unload sound from VRAM
    UnloadTexture(texture); // Unload texture from VRAM
    // NOTE: Wave and Image point at program .data; do not free them.
    CloseAudioDevice();     // Close audio device

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
