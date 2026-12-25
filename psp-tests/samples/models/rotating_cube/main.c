/*******************************************************************************************
*
*   raylib [models] example - rotating cube (PSP port, P13-S15)
*
*   Ported from examples/models/models_rotating_cube.c.
*   Screen adapted to 480x272; static camera; bounded 600-frame run; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"

PSP_MODULE_INFO("rotating_cube", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - rotating cube");

    Camera camera = { 0 };
    camera.position = (Vector3){ 0.0f, 3.0f, 3.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Model model = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    Image img = LoadImage("host0:/resources/cubicmap_atlas.png");
    Image crop = ImageFromImage(img, (Rectangle){ 0, img.height/2.0f, img.width/2.0f, img.height/2.0f });
    Texture2D texture = LoadTextureFromImage(crop);
    UnloadImage(img);
    UnloadImage(crop);

    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    TraceLog(LOG_INFO, "MODEL rotating_cube mesh=%i tex=%ix%i", model.meshCount, texture.width, texture.height);

    float rotation = 0.0f;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        rotation += 1.0f;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModelEx(model, (Vector3){ 0.0f, 0.0f, 0.0f }, (Vector3){ 0.5f, 1.0f, 0.0f },
                    rotation, (Vector3){ 1.0f, 1.0f, 1.0f }, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
