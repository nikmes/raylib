/*******************************************************************************************
*
*   raylib [shaders] example - fog rendering — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_fog_rendering.c (Chris Camacho).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): fog.fs shades with one
*   point light (0,2,6) + ambient 0.02 and applies exponential fog
*   exp(-(dist*density)^2) towards gray. The rewrite uses fixed-function
*   lighting (rlpspEnableLighting/Light/LightAmbient/Material) and GE linear fog
*   (rlpspEnableFog/Fog) with start 0 and end 1.73/density (where the
*   exponential factor reaches ~0.05), gray fog colour. Fidelity: linear fog
*   instead of exponential, no gamma correction, no specular; the sphere uses
*   16x16 segments instead of 32x32 for the PSP ceiling. texel_checker.png is
*   staged downscaled to 256x256 in this sample's resources/ (4444, 131,072 B).
*   The torus rotates with the upstream fixed increments; density follows the
*   deterministic schedule 0.19@180, 0.10@300, 0.15@420 (default at the end);
*   D-pad UP/DOWN change it by 0.01.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "mesh_local.h"
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))
#include "psp_input.h"

PSP_MODULE_INFO("fog_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - fog rendering");

    Camera camera = { 0 };
    camera.position = (Vector3){ 2.0f, 2.0f, 6.0f };
    camera.target = (Vector3){ 0.0f, 0.5f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    // Local torus/sphere (par_shapes-based GenMeshTorus/GenMeshSphere trap with
    // FPU IUV on PSP; see mesh_local.h)
    Model modelA = LoadModelFromMesh(LocalMeshTorus(0.4f, 1.0f, 16, 32));
    Model modelB = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    Model modelC = LoadModelFromMesh(LocalMeshSphere(0.5f, 16, 16));

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Texture2D texture = LoadTexture("resources/texel_checker_256.png");
    modelA.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    modelB.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    modelC.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    TraceLog(LOG_INFO, "TEX texel_checker %ix%i", texture.width, texture.height);

    float fogDensity = 0.15f;

    rlpspEnableLighting(1);
    rlpspLightAmbient(GE_RGBA(255, 255, 255, 255));
    rlpspMaterial(GE_RGBA(5, 5, 5, 255), GE_RGBA(255, 255, 255, 255),
                  GE_RGBA(0, 0, 0, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
    rlpspLight(0, 0, 0.0f, 2.0f, 6.0f,
               GE_RGBA(255, 255, 255, 255), GE_RGBA(0, 0, 0, 255), 1.0f, 0.0f, 0.0f);
    rlpspEnableFog(1);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Deterministic schedule (frames 180/300/420) plus D-pad UP/DOWN
        if (frame == 180) fogDensity = 0.19f;
        if (frame == 300) fogDensity = 0.10f;
        if (frame == 420) fogDensity = 0.15f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP))
        {
            fogDensity += 0.01f;
            if (fogDensity > 1.0f) fogDensity = 1.0f;
        }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN))
        {
            fogDensity -= 0.01f;
            if (fogDensity < 0.0f) fogDensity = 0.0f;
        }

        // Gradient fog: fogFactor = exp(-(dist*density)^2) reaches ~0.05 at d = sqrt(ln 20)/density
        const float fogEnd = (fogDensity > 0.001f)? (1.73f/fogDensity) : 1000.0f;
        rlpspFog(0.0f, fogEnd, GE_RGBA(GRAY.r, GRAY.g, GRAY.b, 255));

        modelA.transform = MatrixMultiply(modelA.transform, MatrixRotateX(-0.025f));
        modelA.transform = MatrixMultiply(modelA.transform, MatrixRotateZ(0.012f));

        BeginDrawing();

            ClearBackground(GRAY);

            BeginMode3D(camera);

                DrawModel(modelA, (Vector3){ 0, 0, 0 }, 1.0f, WHITE);
                DrawModel(modelB, (Vector3){ -2.6f, 0, 0 }, 1.0f, WHITE);
                DrawModel(modelC, (Vector3){ 2.6f, 0, 0 }, 1.0f, WHITE);

                for (int i = -20; i < 20; i += 2)
                    DrawModel(modelA, (Vector3){ (float)i, 0.0f, 2.0f }, 1.0f, WHITE);

            EndMode3D();

            DrawText(TextFormat("Use KEY_UP/KEY_DOWN to change fog density [%.2f]", fogDensity), 10, 10, 10, RAYWHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i density %.2f fogEnd %.2f fps %i", frame + 1, fogDensity, fogEnd, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
