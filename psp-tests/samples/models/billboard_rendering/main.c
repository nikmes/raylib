/*******************************************************************************************
*
*   raylib [models] example - billboard rendering (PSP port, P13-S15)
*
*   Ported from examples/models/models_billboard_rendering.c.
*   CAMERA_ORBITAL (wall-clock) -> fixed 1/60 orbit around the same target.
*   480x272; billboard.png 128x256 at 8888 = 131,072 B; bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

PSP_MODULE_INFO("billboard_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - billboard rendering");

    Camera camera = { 0 };
    camera.position = (Vector3){ 5.0f, 4.0f, 5.0f };
    camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Texture2D texBillboard = LoadTexture("host0:/resources/billboard.png");
    Vector3 billPositionStatic = { 0.0f, 2.0f, 0.0f };
    Vector3 billPositionRotating = { 1.0f, 2.0f, 1.0f };
    Rectangle source = { 0.0f, 0.0f, (float)texBillboard.width, (float)texBillboard.height };
    Vector3 billUp = { 0.0f, 1.0f, 0.0f };
    Vector2 size = { source.width/source.height, 1.0f };
    Vector2 origin = Vector2Scale(size, 0.5f);

    float rotation = 0.0f;
    TraceLog(LOG_INFO, "MODEL billboard_rendering tex=%ix%i", texBillboard.width, texBillboard.height);
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        rotation += 0.4f;
        float distanceStatic = Vector3Distance(camera.position, billPositionStatic);
        float distanceRotating = Vector3Distance(camera.position, billPositionRotating);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawGrid(10, 1.0f);
                if (distanceStatic > distanceRotating)
                {
                    DrawBillboard(camera, texBillboard, billPositionStatic, 2.0f, WHITE);
                    DrawBillboardPro(camera, texBillboard, source, billPositionRotating, billUp, size, origin, rotation, WHITE);
                }
                else
                {
                    DrawBillboardPro(camera, texBillboard, source, billPositionRotating, billUp, size, origin, rotation, WHITE);
                    DrawBillboard(camera, texBillboard, billPositionStatic, 2.0f, WHITE);
                }
            EndMode3D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
