/*******************************************************************************************
*
*   raylib [models] example - geometric shapes (PSP port, P13-S15)
*
*   Ported from examples/models/models_geometric_shapes.c.
*   Rewrite: DrawCube/DrawSphere/DrawSphereWires/DrawCylinder/DrawCylinderWires use
*   rlPushMatrix + relative vertices, which the native batch does not transform. The
*   cubes/spheres are world-space GenMeshCube/local analytic meshes + DrawMesh (drawn
*   through model_helpers.h), the cylinders are DrawCylinderEx/WiresEx (absolute
*   vertices) and the capsules stay DrawCapsule/Wires (absolute). Static camera,
*   480x272, bounded 600 frames, no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

PSP_MODULE_INFO("geometric_shapes", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - geometric shapes");

    Camera camera = { 0 };
    camera.position = (Vector3){ 0.0f, 10.0f, 10.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    TraceLog(LOG_INFO, "MODEL geometric_shapes cube/sphere/cylinder/capsule");
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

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

                DrawCapsule((Vector3){ -3.0f, 1.5f, -4.0f }, (Vector3){ -4.0f, -1.0f, -4.0f }, 1.2f, 8, 8, VIOLET);
                DrawCapsuleWires((Vector3){ -3.0f, 1.5f, -4.0f }, (Vector3){ -4.0f, -1.0f, -4.0f }, 1.2f, 8, 8, PURPLE);

                DrawGrid(10, 1.0f);

            EndMode3D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
