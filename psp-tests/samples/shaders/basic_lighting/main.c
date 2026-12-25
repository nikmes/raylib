/*******************************************************************************************
*
*   raylib [shaders] example - basic lighting — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_basic_lighting.c (Chris Camacho).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): lighting.fs shades a
*   plane and cube with four point lights (yellow/red/green/blue) and ambient
*   0.1. The rewrite uses the fixed-function GE lighting path:
*   rlpspEnableLighting/Light/LightAmbient/Material with the same four world
*   lights (constant attenuation 1), GenMeshPlane(10x10) and GenMeshCube(2,4,2)
*   through DrawMesh. Fidelity: no per-pixel gamma correction and no specular
*   highlight (GE per-vertex lighting, hardware specular off).
*   Deterministic schedule toggles the lights: Y@60, B@120, R via KEY_R
*   (150/390), G via KEY_G (210), then back on at frames 300/360/420/480 so
*   the capture is the fully lit scene; the pad D-pad keys also toggle.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))
#include "psp_input.h"

PSP_MODULE_INFO("basic_lighting", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static const Vector3 lightPos[4] = {
    { -2.0f, 1.0f, -2.0f },
    {  2.0f, 1.0f,  2.0f },
    { -2.0f, 1.0f,  2.0f },
    {  2.0f, 1.0f, -2.0f }
};

static const Color lightCol[4] = { YELLOW, RED, GREEN, BLUE };
static bool lightEnabled[4] = { true, true, true, true };

static void ApplyLight(int i)
{
    if (lightEnabled[i])
    {
        rlpspLight(i, 0, lightPos[i].x, lightPos[i].y, lightPos[i].z,
                   GE_RGBA(lightCol[i].r, lightCol[i].g, lightCol[i].b, 255),
                   GE_RGBA(0, 0, 0, 255), 1.0f, 0.0f, 0.0f);
    }
    else
    {
        rlpspLight(i, 0, lightPos[i].x, lightPos[i].y, lightPos[i].z,
                   GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 1.0f, 0.0f, 0.0f);
    }
}

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - basic lighting");

    Camera camera = { 0 };
    camera.position = (Vector3){ 2.0f, 4.0f, 6.0f };
    camera.target = (Vector3){ 0.0f, 0.5f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Mesh planeMesh = GenMeshPlane(10.0f, 10.0f, 1, 1);
    Mesh cubeMesh = GenMeshCube(2.0f, 4.0f, 2.0f);
    Material material = LoadMaterialDefault();
    material.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    rlpspEnableLighting(1);
    rlpspLightAmbient(GE_RGBA(26, 26, 26, 255));    // 0.1
    rlpspMaterial(GE_RGBA(255, 255, 255, 255), GE_RGBA(255, 255, 255, 255),
                  GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
    for (int i = 0; i < 4; i++) ApplyLight(i);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        bool changed = false;
        // Deterministic schedule: all lights off one by one (60..210), then
        // back on (300..480) so the final capture is the fully lit scene.
        if (frame == 60) { lightEnabled[0] = false; changed = true; }     // Y
        if (frame == 120) { lightEnabled[3] = false; changed = true; }    // B
        if (PspKeyPressed(KEY_R)) { lightEnabled[1] = false; changed = true; }
        if (PspKeyPressed(KEY_G)) { lightEnabled[2] = false; changed = true; }
        if (frame == 300) { lightEnabled[0] = true; changed = true; }
        if (frame == 360) { lightEnabled[3] = true; changed = true; }
        if (frame == 420) { lightEnabled[1] = true; changed = true; }
        if (frame == 480) { lightEnabled[2] = true; changed = true; }
        // Pad toggles (Y/R/G/B via D-pad)
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) { lightEnabled[0] = !lightEnabled[0]; changed = true; }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) { lightEnabled[1] = !lightEnabled[1]; changed = true; }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) { lightEnabled[2] = !lightEnabled[2]; changed = true; }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) { lightEnabled[3] = !lightEnabled[3]; changed = true; }
        if (changed) for (int i = 0; i < 4; i++) ApplyLight(i);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                rlpspEnableLighting(1);
                DrawMesh(planeMesh, material, MatrixIdentity());
                DrawMesh(cubeMesh, material, MatrixIdentity());
                rlpspEnableLighting(0);

                // Spheres show where the lights are
                for (int i = 0; i < 4; i++)
                {
                    if (lightEnabled[i]) DrawSphereEx(lightPos[i], 0.2f, 8, 8, lightCol[i]);
                    else DrawSphereWires(lightPos[i], 0.2f, 8, 8, Fade(lightCol[i], 0.3f));
                }

                DrawGrid(10, 1.0f);

            EndMode3D();

            DrawText("Use keys [Y][R][G][B] to toggle lights", 10, 40, 20, DARKGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i lights %i%i%i%i fps %i", frame + 1,
                                           lightEnabled[0], lightEnabled[1], lightEnabled[2], lightEnabled[3], GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
