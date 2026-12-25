/*******************************************************************************************
*
*   raylib [models] example - cubicmap rendering (PSP port)
*
*   Ported from examples/models/models_cubicmap_rendering.c.
*   Screen adapted to 480x272 and the HUD placed in the top-right corner; the upstream
*   CAMERA_ORBITAL auto-orbit is replaced by a fixed 1/60 orbit (orbit pauses on Square).
*   Resources are staged under host0:/resources/. Refreshed for P13-S15 (2026-12-25).
*
********************************************************************************************/

#include <pspkernel.h>
#include "raylib.h"
#include "model_helpers.h"

PSP_MODULE_INFO("cubicmap_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - cubicmap rendering");

    // Define the camera to look into our 3d world
    Camera camera = { 0 };
    camera.position = (Vector3){ 16.0f, 14.0f, 16.0f };     // Camera position
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };          // Camera looking at point
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };              // Camera up vector (rotation towards target)
    camera.fovy = 45.0f;                                    // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;                 // Camera projection type

    Image imCubicmap = LoadImage("host0:/resources/cubicmap.png"); // Load cubicmap image (RAM)
    Texture2D texCubicmap = LoadTextureFromImage(imCubicmap); // Convert image to texture to display (VRAM)

    Mesh mesh = GenMeshCubicmap(imCubicmap, (Vector3){ 1.0f, 1.0f, 1.0f });
    Model model = LoadModelFromMesh(mesh);

    // NOTE: By default each cube is mapped to one part of texture atlas
    Texture2D texAtlas = LoadTexture("host0:/resources/cubicmap_atlas.png");    // Load map texture
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texAtlas;    // Set map diffuse texture

    Vector3 mapPosition = { -16.0f, 0.0f, -8.0f };          // Set model position
    Vector3 camInit = camera.position;
    float orbitT = 0.0f;
    TraceLog(LOG_INFO, "MODEL cubicmap_rendering mesh=%i atlas=%ix%i", model.meshCount, texAtlas.width, texAtlas.height);

    UnloadImage(imCubicmap);     // Unload cubicmap image from RAM, already uploaded to VRAM

    bool pause = false;     // Pause camera orbital rotation

    SetTargetFPS(60);       // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop
    for (int frames = 0; frames < 600; frames++)    // bounded for a clean host-driven run
    {
        // Update
        //----------------------------------------------------------------------------------
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) pause = !pause;

        if (!pause) orbitT += 1.0f/60.0f;
        PspOrbitCamera(&camera, camInit, orbitT);
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                DrawModel(model, mapPosition, 1.0f, WHITE);

            EndMode3D();

            int mapX = screenWidth - texCubicmap.width*4 - 12;
            int mapY = 18;

            DrawTextureEx(texCubicmap, (Vector2){ (float)mapX, (float)mapY }, 0.0f, 4.0f, WHITE);
            DrawRectangleLines(mapX, mapY, texCubicmap.width*4, texCubicmap.height*4, GREEN);

            DrawText("cubicmap image used to", mapX + 6, mapY + texCubicmap.height*4 + 8, 10, GRAY);
            DrawText("generate map 3d model", mapX + 6, mapY + texCubicmap.height*4 + 22, 10, GRAY);

        EndDrawing();

        if (((frames + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frames + 1, GetFPS());
        //----------------------------------------------------------------------------------
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
