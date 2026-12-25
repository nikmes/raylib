/*******************************************************************************************
*
*   raylib [models] example - orthographic projection (PSP port, P13-S15)
*
*   Ported from examples/models/models_orthographic_projection.c.
*   Rewrite: cubes/spheres/cylinders use world-space meshes/lines (model_helpers.h,
*   DrawCylinderEx/WiresEx); SPACE toggles projection from the pad schedule; static
*   camera; 480x272; bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("orthographic_projection", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define FOVY_PERSPECTIVE    45.0f
#define WIDTH_ORTHOGRAPHIC  10.0f

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - orthographic projection");

    Camera camera = { { 0.0f, 10.0f, 10.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, FOVY_PERSPECTIVE, CAMERA_PERSPECTIVE };

    TraceLog(LOG_INFO, "MODEL orthographic_projection cube/sphere/cylinder");
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (IsKeyPressed(KEY_SPACE))
        {
            if (camera.projection == CAMERA_PERSPECTIVE)
            {
                camera.fovy = WIDTH_ORTHOGRAPHIC;
                camera.projection = CAMERA_ORTHOGRAPHIC;
            }
            else
            {
                camera.fovy = FOVY_PERSPECTIVE;
                camera.projection = CAMERA_PERSPECTIVE;
            }
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);

                PspDrawCubeAt((Vector3){ -4.0f, 0.0f, 2.0f }, 2.0f, 5.0f, 2.0f, RED);
                PspDrawCubeWireAt((Vector3){ -4.0f, 0.0f, 2.0f }, 2.0f, 5.0f, 2.0f, GOLD);
                PspDrawCubeWireAt((Vector3){ -4.0f, 0.0f, -2.0f }, 3.0f, 6.0f, 2.0f, MAROON);

                PspDrawSphereAt((Vector3){ -1.0f, 0.0f, -2.0f }, 1.0f, GREEN);
                PspDrawSphereWireAt((Vector3){ 1.0f, 0.0f, 2.0f }, 2.0f, 16, 16, LIME);

                DrawCylinderEx((Vector3){ 4.0f, 0.0f, -2.0f }, (Vector3){ 4.0f, 3.0f, -2.0f }, 2.0f, 1.0f, 4, SKYBLUE);
                DrawCylinderWiresEx((Vector3){ 4.0f, 0.0f, -2.0f }, (Vector3){ 4.0f, 3.0f, -2.0f }, 2.0f, 1.0f, 4, DARKBLUE);
                DrawCylinderWiresEx((Vector3){ 4.5f, -1.0f, 2.0f }, (Vector3){ 4.5f, 1.0f, 2.0f }, 1.0f, 1.0f, 6, BROWN);

                DrawCylinderEx((Vector3){ 1.0f, 0.0f, -4.0f }, (Vector3){ 1.0f, 3.0f, -4.0f }, 1.5f, 0.0f, 8, GOLD);
                DrawCylinderWiresEx((Vector3){ 1.0f, 0.0f, -4.0f }, (Vector3){ 1.0f, 3.0f, -4.0f }, 1.5f, 0.0f, 8, PINK);

                DrawGrid(10, 1.0f);

            EndMode3D();

            DrawText("Press Spacebar to switch camera type", 10, 242, 15, DARKGRAY);
            if (camera.projection == CAMERA_ORTHOGRAPHIC) DrawText("ORTHOGRAPHIC", 10, 40, 20, BLACK);
            else DrawText("PERSPECTIVE", 10, 40, 20, BLACK);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
