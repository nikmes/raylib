/*******************************************************************************************
*
*   raylib [models] example - heightmap rendering (PSP port, P13-S15)
*
*   Ported from examples/models/models_heightmap_rendering.c.
*   CAMERA_ORBITAL -> fixed 1/60 orbit; heightmap.png 128x128 = 65,536 B;
*   480x272; bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

PSP_MODULE_INFO("heightmap_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - heightmap rendering");

    Camera camera = { 0 };
    camera.position = (Vector3){ 18.0f, 21.0f, 18.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Image image = LoadImage("host0:/resources/heightmap.png");
    Texture2D texture = LoadTextureFromImage(image);
    Mesh mesh = GenMeshHeightmap(image, (Vector3){ 16, 8, 16 });
    Model model = LoadModelFromMesh(mesh);
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    Vector3 mapPosition = { -8.0f, 0.0f, -8.0f };
    UnloadImage(image);
    TraceLog(LOG_INFO, "MODEL heightmap_rendering mesh=%i tex=%ix%i", model.meshCount, texture.width, texture.height);

    SetTargetFPS(60);
    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(model, mapPosition, 1.0f, RED);
                DrawGrid(20, 1.0f);
            EndMode3D();
            DrawTexture(texture, screenWidth - texture.width - 20, 20, WHITE);
            DrawRectangleLines(screenWidth - texture.width - 20, 20, texture.width, texture.height, GREEN);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
