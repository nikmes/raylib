/*******************************************************************************************
*
*   raylib [shaders] example - mesh instancing — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_mesh_instancing.c (seanpringle, Max).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): the instancing shader
*   shades red instances with one directional white light + ambient 0.2. The
*   rewrite keeps the same DrawMeshInstanced path with fixed-function GE
*   lighting (rlpspEnableLighting/Light/LightAmbient/Material); the blue
*   default-material cubes at x = +/-10 stay as DrawMesh. MAX_INSTANCES is
*   reduced from 10000 to 1500 (PSP CPU/GE ceiling), and the cubes are scaled
*   3x so the cloud keeps the upstream screen coverage at 480x272 (a 1-unit
*   cube is ~1.5 px at the upstream camera distance). Spread stays +/-50 and
*   transforms use SetRandomSeed(1234) for a deterministic cloud. Camera
*   follows a deterministic orbit around the upstream position
*   (-125,125,-125) -> (0,0,0).
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))
#include "psp_input.h"

PSP_MODULE_INFO("mesh_instancing", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define MAX_INSTANCES 1500

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - mesh instancing");

    Camera camera = { 0 };
    camera.position = (Vector3){ -125.0f, 125.0f, -125.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Mesh mesh = GenMeshCube(1.0f, 1.0f, 1.0f);

    Matrix *transforms = (Matrix *)MemAlloc((unsigned int)(MAX_INSTANCES*sizeof(Matrix)));
    SetRandomSeed(1234);
    for (int i = 0; i < MAX_INSTANCES; i++)
    {
        Matrix translation = MatrixTranslate((float)GetRandomValue(-50, 50), (float)GetRandomValue(-50, 50), (float)GetRandomValue(-50, 50));
        Vector3 axis = Vector3Normalize((Vector3){ (float)GetRandomValue(0, 360), (float)GetRandomValue(0, 360), (float)GetRandomValue(0, 360) });
        float angle = (float)GetRandomValue(0, 180)*DEG2RAD;
        Matrix rotation = MatrixRotate(axis, angle);
        transforms[i] = MatrixMultiply(MatrixMultiply(MatrixScale(3.0f, 3.0f, 3.0f), rotation), translation);
    }

    rlpspEnableLighting(1);
    rlpspLightAmbient(GE_RGBA(51, 51, 51, 255));   // 0.2
    rlpspLight(0, 1, 0.7071f, 0.7071f, 0.0f,
               GE_RGBA(255, 255, 255, 255), GE_RGBA(0, 0, 0, 255), 0.0f, 0.0f, 0.0f);

    Material matInstances = LoadMaterialDefault();
    matInstances.maps[MATERIAL_MAP_DIFFUSE].color = RED;
    Material matDefault = LoadMaterialDefault();
    matDefault.maps[MATERIAL_MAP_DIFFUSE].color = BLUE;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        const float angle = -2.3562f + (float)frame*0.005f;
        camera.position.x = 176.78f*cosf(angle);
        camera.position.y = 125.0f;
        camera.position.z = 176.78f*sinf(angle);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                rlpspEnableLighting(1);

                // GE lighting: glColor (the material map colour from DrawMesh) becomes
                // the model ambient; the diffuse term comes from rlpspMaterial, so
                // each draw sets its own diffuse to keep blue vs red cubes.
                const Matrix cubeScale = MatrixScale(3.0f, 3.0f, 3.0f);
                rlpspMaterial(GE_RGBA(0, 0, 255, 255), GE_RGBA(0, 0, 255, 255),
                              GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
                DrawMesh(mesh, matDefault, MatrixMultiply(cubeScale, MatrixTranslate(-10.0f, 0.0f, 0.0f)));

                rlpspMaterial(GE_RGBA(255, 0, 0, 255), GE_RGBA(255, 0, 0, 255),
                              GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
                DrawMeshInstanced(mesh, matInstances, transforms, MAX_INSTANCES);

                rlpspMaterial(GE_RGBA(0, 0, 255, 255), GE_RGBA(0, 0, 255, 255),
                              GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
                DrawMesh(mesh, matDefault, MatrixMultiply(cubeScale, MatrixTranslate(10.0f, 0.0f, 0.0f)));

            EndMode3D();

            DrawText(TextFormat("Mesh instancing: %i instances (red), 2 default cubes (blue)", MAX_INSTANCES), 10, 10, 10, DARKGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i instances %i fps %i", frame + 1, MAX_INSTANCES, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
