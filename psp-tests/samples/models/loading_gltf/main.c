/*******************************************************************************************
*
*   raylib [models] example - loading gltf (PSP port, P13-S15)
*
*   Ported from examples/models/models_loading_gltf.c.
*   robot.glb has no TEXCOORD_0 so pspGePack does not bake it; CPU skinning renders
*   through the state-pointer path (no workaround needed; kept for consistency).
*   CAMERA_ORBITAL -> fixed 1/60 orbit; LEFT/RIGHT schedule; 480x272; 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("loading_gltf", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - loading gltf");

    Camera camera = { 0 };
    camera.position = (Vector3){ 6.0f, 6.0f, 6.0f };
    camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Model model = LoadModel("host0:/resources/models/gltf/robot.glb");
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    int animCount = 0;
    ModelAnimation *anims = LoadModelAnimations("host0:/resources/models/gltf/robot.glb", &animCount);
    TraceLog(LOG_INFO, "MODEL loading_gltf mesh=%i bones=%u anims=%i", model.meshCount, model.skeleton.boneCount, animCount);

    unsigned int animIndex = 0;
    unsigned int animCurrentFrame = 0;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsKeyPressed(KEY_RIGHT)) animIndex = (animIndex + 1)%animCount;
        else if (IsKeyPressed(KEY_LEFT)) animIndex = (animIndex + animCount - 1)%animCount;

        animCurrentFrame = (animCurrentFrame + 1)%anims[animIndex].keyframeCount;
        PspUpdateAnimation(model, anims[animIndex], (float)animCurrentFrame);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(model, position, 1.0f, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();
            DrawText(TextFormat("Current animation: %s", anims[animIndex].name), 10, 10, 15, MAROON);
            DrawText("Use the LEFT/RIGHT keys to switch animation", 10, 32, 10, GRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
