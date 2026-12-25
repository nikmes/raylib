/*******************************************************************************************
*
*   raylib [textures] example - image channel — PSP port (Phase 13)
*
*   Example complexity rating: [★★☆☆] 2/4
*
*   Example originally created with raylib 5.5, last time updated with raylib 5.5
*
*   Example contributed by Bruno Cabral (@brccabral) and reviewed by Ramon Santamaria (@raysan5)
*
*   Example licensed under an unmodified zlib/libpng license, which is an OSI-certified,
*   BSD-like license that allows static linking with closed source software
*   Copyright (c) 2024-2025 Bruno Cabral (@brccabral) and Ramon Santamaria (@raysan5)
*
*   PSP adaptation (P13-S8): 480x272 window, layout scaled 0.6 from the
*   upstream 800x450 coordinates, bounded 600-frame run, DONE + sleep.
*   Asset/format adaptation: fudesumi.png (384x512) is staged downscaled 0.5x
*   as resources/fudesumi_192x256.png (see the sprint evidence transform
*   record); the checked background is generated at 240x136 and drawn 2x.
*   The four channel images are GRAY_ALPHA after ImageFromChannel+AlphaMask;
*   the PSP driver forces GRAY_ALPHA uploads to 8888, so they are converted
*   to RGBA with ImageFormat() to allow 4444. Main + 4 channel textures load
*   at 4444 (5 x 131,072 B), background at 5650 (131,072 B) = 786,432 B
*   VRAM (fits the 916,992 B default budget). Heap is declared in source
*   (PSP_HEAP_SIZE_KB(4096)); the Makefile variable is inert.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

PSP_MODULE_INFO("image_channel", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [textures] example - image channel");

    Image imFudesumi = LoadImage("resources/fudesumi_192x256.png"); // 384x512 downscaled 0.5x

    Image imFudesumiAlpha = ImageFromChannel(imFudesumi, 3);
    ImageAlphaMask(&imFudesumiAlpha, imFudesumiAlpha);

    Image imFudesumiRed = ImageFromChannel(imFudesumi, 0);
    ImageAlphaMask(&imFudesumiRed, imFudesumiAlpha);

    Image imFudesumiGreen = ImageFromChannel(imFudesumi, 1);
    ImageAlphaMask(&imFudesumiGreen, imFudesumiAlpha);

    Image imFudesumiBlue = ImageFromChannel(imFudesumi, 2);
    ImageAlphaMask(&imFudesumiBlue, imFudesumiAlpha);

    // GRAY_ALPHA sources are forced to 8888 by the PSP driver; convert to RGBA
    // so the explicit 4444 upload format applies (4-bit alpha, 2 B/texel).
    ImageFormat(&imFudesumiAlpha, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&imFudesumiRed, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&imFudesumiGreen, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&imFudesumiBlue, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    // Checked background generated at half resolution (240x136) and drawn 2x
    Image imBackground = GenImageChecked(240, 136, 12, 12, ORANGE, YELLOW);

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Texture2D texFudesumi = LoadTextureFromImage(imFudesumi);
    Texture2D texFudesumiAlpha = LoadTextureFromImage(imFudesumiAlpha);
    Texture2D texFudesumiRed = LoadTextureFromImage(imFudesumiRed);
    Texture2D texFudesumiGreen = LoadTextureFromImage(imFudesumiGreen);
    Texture2D texFudesumiBlue = LoadTextureFromImage(imFudesumiBlue);
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Texture2D texBackground = LoadTextureFromImage(imBackground);

    UnloadImage(imFudesumi);
    UnloadImage(imFudesumiAlpha);
    UnloadImage(imFudesumiRed);
    UnloadImage(imFudesumiGreen);
    UnloadImage(imFudesumiBlue);
    UnloadImage(imBackground);

    Rectangle fudesumiRec = { 0, 0, (float)imFudesumi.width, (float)imFudesumi.height };

    // Upstream 800x450 layout scaled 0.6 to the 480x272 window
    Rectangle fudesumiPos = { 30.0f, 6.0f, 184.32f, 245.76f };
    Rectangle redPos = { 246.0f, 6.0f, fudesumiPos.width/2.0f, fudesumiPos.height/2.0f };
    Rectangle greenPos = { 360.0f, 6.0f, fudesumiPos.width/2.0f, fudesumiPos.height/2.0f };
    Rectangle bluePos = { 246.0f, 138.0f, fudesumiPos.width/2.0f, fudesumiPos.height/2.0f };
    Rectangle alphaPos = { 360.0f, 138.0f, fudesumiPos.width/2.0f, fudesumiPos.height/2.0f };

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    for (int frame = 0; frame < 600; frame++)    // bounded for a clean host-driven run
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTextureEx(texBackground, (Vector2){ 0.0f, 0.0f }, 0.0f, 2.0f, WHITE);
            DrawTexturePro(texFudesumi, fudesumiRec, fudesumiPos, (Vector2) {0, 0}, 0, WHITE);

            DrawTexturePro(texFudesumiRed, fudesumiRec, redPos, (Vector2) {0, 0}, 0, RED);
            DrawTexturePro(texFudesumiGreen, fudesumiRec, greenPos, (Vector2) {0, 0}, 0, GREEN);
            DrawTexturePro(texFudesumiBlue, fudesumiRec, bluePos, (Vector2) {0, 0}, 0, BLUE);
            DrawTexturePro(texFudesumiAlpha, fudesumiRec, alphaPos, (Vector2) {0, 0}, 0, WHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    UnloadTexture(texFudesumi);
    UnloadTexture(texFudesumiAlpha);
    UnloadTexture(texFudesumiRed);
    UnloadTexture(texFudesumiGreen);
    UnloadTexture(texFudesumiBlue);
    UnloadTexture(texBackground);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
