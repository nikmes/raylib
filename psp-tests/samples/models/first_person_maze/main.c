/*******************************************************************************************
*
*   raylib [models] example - first person maze (PSP port)
*
*   Ported from examples/models/models_first_person_maze.c.
*   Screen adapted to 480x272; controls use the shared PSP input map (D-pad moves,
*   nub looks around). Resources are staged under host0:/resources/.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("first_person_maze", 0, 1, 1);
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

    InitWindow(screenWidth, screenHeight, "raylib [models] example - first person maze");

    // Define the camera to look into our 3d world
    Camera camera = { 0 };
    camera.position = (Vector3){ 0.2f, 0.4f, 0.2f };    // Camera position
    camera.target = (Vector3){ 0.185f, 0.4f, 0.0f };    // Camera looking at point
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };          // Camera up vector (rotation towards target)
    camera.fovy = 45.0f;                                // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;             // Camera projection type

    Image imCubicmap = LoadImage("resources/cubicmap.png"); // Load cubicmap image (RAM)
    Texture2D texCubicmap = LoadTextureFromImage(imCubicmap); // Convert image to texture to display (VRAM)
    Mesh mesh = GenMeshCubicmap(imCubicmap, (Vector3){ 1.0f, 1.0f, 1.0f });
    Model model = LoadModelFromMesh(mesh);

    // NOTE: By default each cube is mapped to one part of texture atlas
    Texture2D texAtlas = LoadTexture("resources/cubicmap_atlas.png");    // Load map texture
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texAtlas;    // Set map diffuse texture

    // Get map image data to be used for collision detection
    Color *mapPixels = LoadImageColors(imCubicmap);
    UnloadImage(imCubicmap);             // Unload image from RAM

    Vector3 mapPosition = { -16.0f, 0.0f, -8.0f };  // Set model position

    DisableCursor();                // Limit cursor to relative movement inside the window

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop (bounded for a clean host-driven run)
    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        Vector3 oldCamPos = camera.position;    // Store old camera position

        UpdateCamera(&camera, CAMERA_FIRST_PERSON);

        // Check player collision (we simplify to 2D collision detection)
        Vector2 playerPos = { camera.position.x, camera.position.z };
        float playerRadius = 0.1f;  // Collision radius (player is modelled as a cilinder for collision)

        int playerCellX = (int)(playerPos.x - mapPosition.x + 0.5f);
        int playerCellY = (int)(playerPos.y - mapPosition.z + 0.5f);

        // Out-of-limits security check
        if (playerCellX < 0) playerCellX = 0;
        else if (playerCellX >= texCubicmap.width) playerCellX = texCubicmap.width - 1;

        if (playerCellY < 0) playerCellY = 0;
        else if (playerCellY >= texCubicmap.height) playerCellY = texCubicmap.height - 1;

        // Check map collisions using image data and player position against surrounding cells only
        for (int y = playerCellY - 1; y <= playerCellY + 1; y++)
        {
            // Avoid map accessing out of bounds
            if ((y >= 0) && (y < texCubicmap.height))
            {
                for (int x = playerCellX - 1; x <= playerCellX + 1; x++)
                {
                    // NOTE: Collision: Only checking R channel for white pixel
                    if (((x >= 0) && (x < texCubicmap.width)) &&
                        (mapPixels[y*texCubicmap.width + x].r == 255) &&
                        (CheckCollisionCircleRec(playerPos, playerRadius,
                        (Rectangle){ mapPosition.x - 0.5f + x*1.0f, mapPosition.z - 0.5f + y*1.0f, 1.0f, 1.0f })))
                    {
                        // Collision detected, reset camera position
                        camera.position = oldCamPos;
                    }
                }
            }
        }
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);
                DrawModel(model, mapPosition, 1.0f, WHITE);                     // Draw maze map
            EndMode3D();

            int mapX = screenWidth - texCubicmap.width*4 - 12;
            int mapY = 18;

            DrawTextureEx(texCubicmap, (Vector2){ (float)mapX, (float)mapY }, 0.0f, 4.0f, WHITE);
            DrawRectangleLines(mapX, mapY, texCubicmap.width*4, texCubicmap.height*4, GREEN);

            // Draw player position radar
            DrawRectangle(mapX + playerCellX*4, mapY + playerCellY*4, 4, 4, RED);

            DrawFPS(10, 10);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
        //----------------------------------------------------------------------------------
    }

    // De-Initialization
    //--------------------------------------------------------------------------------------
    // Leave the final frame on screen and sleep, matching the other ported samples.
    TraceLog(LOG_INFO, "DONE frames %i", 600);
    for (;;)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }

    return 0;
}
