/*******************************************************************************************
*
*   raylib [models] example - rlgl solar system (PSP port, P13-S15)
*
*   Ported from examples/models/models_rlgl_solar_system.c.
*   Rewrite: rlPushMatrix/rlScalef/rlRotatef/rlTranslatef + immediate rlBegin sphere do
*   not transform batched vertices on the native backend. The matrix stack is computed
*   in CPU (raymath) and the unit sphere is the local analytic mesh drawn with DrawMesh;
*   the orbit circle is world-space DrawLine3D; rlCheckRenderBatchLimit is dropped.
*   Static camera; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

PSP_MODULE_INFO("rlgl_solar_system", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    const float sunRadius = 4.0f;
    const float earthRadius = 0.6f;
    const float earthOrbitRadius = 8.0f;
    const float moonRadius = 0.16f;
    const float moonOrbitRadius = 1.5f;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - rlgl solar system");

    Camera camera = { 0 };
    camera.position = (Vector3){ 16.0f, 16.0f, 16.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float rotationSpeed = 0.2f;
    float earthRotation = 0.0f;
    float earthOrbitRotation = 0.0f;
    float moonRotation = 0.0f;
    float moonOrbitRotation = 0.0f;

    Mesh sphere = PspUnitSphereMesh();
    TraceLog(LOG_INFO, "MODEL rlgl_solar_system sphereVerts=%i", sphere.vertexCount);
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        earthRotation += (5.0f*rotationSpeed);
        earthOrbitRotation += (365/360.0f*(5.0f*rotationSpeed)*rotationSpeed);
        moonRotation += (2.0f*rotationSpeed);
        moonOrbitRotation += (8.0f*rotationSpeed);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);

                // Sun
                PspDrawMeshTint(sphere, (Vector3){ 0.0f, 0.0f, 0.0f },
                    (Vector3){ sunRadius, sunRadius, sunRadius }, GOLD);

                // Earth: orbit -> translate -> self rotate -> scale
                Matrix orbit = MatrixRotateY(DEG2RAD*earthOrbitRotation);
                Matrix earthM = MatrixMultiply(orbit,
                    MatrixMultiply(MatrixTranslate(earthOrbitRadius, 0.0f, 0.0f),
                        MatrixMultiply(MatrixRotate((Vector3){ 0.25f, 1.0f, 0.0f }, DEG2RAD*earthRotation),
                            MatrixScale(earthRadius, earthRadius, earthRadius))));
                PspDrawMeshTransform(sphere, earthM, BLUE);

                // Moon: orbit -> translate earth -> moon orbit -> translate moon -> self rotate -> scale
                Matrix moonM = MatrixMultiply(orbit,
                    MatrixMultiply(MatrixTranslate(earthOrbitRadius, 0.0f, 0.0f),
                        MatrixMultiply(MatrixRotateY(DEG2RAD*moonOrbitRotation),
                            MatrixMultiply(MatrixTranslate(moonOrbitRadius, 0.0f, 0.0f),
                                MatrixMultiply(MatrixRotateY(DEG2RAD*moonRotation),
                                    MatrixScale(moonRadius, moonRadius, moonRadius))))));
                PspDrawMeshTransform(sphere, moonM, LIGHTGRAY);

                // Orbit reference circle in the XZ plane (world-space lines)
                Color orbitCol = Fade(RED, 0.5f);
                Vector3 prev = { earthOrbitRadius, 0.0f, 0.0f };
                for (int i = 1; i <= 36; i++)
                {
                    float a = (float)i/36.0f*2.0f*PI;
                    Vector3 cur = { cosf(a)*earthOrbitRadius, 0.0f, sinf(a)*earthOrbitRadius };
                    DrawLine3D(prev, cur, orbitCol);
                    prev = cur;
                }

                DrawGrid(20, 1.0f);

            EndMode3D();

            DrawText("EARTH ORBITING AROUND THE SUN!", 10, 10, 15, MAROON);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
