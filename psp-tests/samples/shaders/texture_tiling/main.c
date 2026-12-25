/*******************************************************************************************
*
*   raylib [shaders] example - texture tiling — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_texture_tiling.c (Luis Almeida).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): tiling.fs multiplies
*   the texture coordinate by tiling {3,3}. The rewrite scales the generated
*   cube mesh's texcoords by 3 on the CPU and relies on the fixed-function
*   REPEAT wrap, which is exactly what the fragment shader does.
*   Camera is fixed at the upstream start (4,4,4) -> (0,0.5,0); the mouse
*   free-camera orbit is replaced by a deterministic slow orbit.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "psp_input.h"

PSP_MODULE_INFO("texture_tiling", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - texture tiling");

    Camera camera = { 0 };
    camera.position = (Vector3){ 4.0f, 4.0f, 4.0f };
    camera.target = (Vector3){ 0.0f, 0.5f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Mesh mesh = GenMeshCube(1.0f, 1.0f, 1.0f);
    Model model = LoadModelFromMesh(mesh);

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Texture2D texture = LoadTexture("resources/cubicmap_atlas.png");   // 256x256 -> 131,072 B
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;

    // tiling.fs: vec2 texCoord = fragTexCoord*tiling (tiling = {3,3})
    Mesh *cubeMesh = &model.meshes[0];
    for (int i = 0; i < cubeMesh->vertexCount; i++)
    {
        cubeMesh->texcoords[i*2 + 0] *= 3.0f;
        cubeMesh->texcoords[i*2 + 1] *= 3.0f;
    }
    SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);

    TraceLog(LOG_INFO, "TEX cubicmap_atlas %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Deterministic orbit around the upstream start position (4,4,4)
        const float angle = (float)frame*0.01f;
        camera.position.x = 5.6568f*cosf(angle + 0.7854f);
        camera.position.y = 4.0f + 1.0f*sinf(angle*0.5f);
        camera.position.z = 5.6568f*sinf(angle + 0.7854f);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                DrawModel(model, (Vector3){ 0.0f, 0.0f, 0.0f }, 2.0f, WHITE);

                DrawGrid(10, 1.0f);

            EndMode3D();

            DrawText("Use mouse to rotate the camera", 10, 10, 20, DARKGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
