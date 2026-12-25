/*******************************************************************************************
*
*   raylib [models] example - loading m3d (PSP port, P13-S18 follow-up)
*
*   Ported from examples/models/models_loading_m3d.c.
*   The M3D loader in src/external/m3d.h now reads every numeric field through
*   memcpy-based helpers (the raw file buffer has arbitrary byte offsets and the
*   previous pointer casts trapped on MIPS). CPU skinning uses the sample-local
*   UpdateMeshBuffer workaround; DrawCube -> world-space helper; SPACE skeleton
*   toggle on a fixed schedule; CAMERA_ORBITAL -> fixed 1/60 orbit; 480x272;
*   bounded 600 frames; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("loading_m3d", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static void DrawModelSkeleton(ModelSkeleton skeleton, ModelAnimPose pose, float scale, Color color);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - loading m3d");

    Camera camera = { 0 };
    camera.position = (Vector3){ 1.5f, 1.5f, 1.5f };
    camera.target = (Vector3){ 0.0f, 0.4f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Model model = LoadModel("host0:/resources/models/m3d/cesium_man.m3d");
    Vector3 position = { 0.0f, 0.0f, 0.0f };

    int animCount = 0;
    ModelAnimation *anims = LoadModelAnimations("host0:/resources/models/m3d/cesium_man.m3d", &animCount);
    TraceLog(LOG_INFO, "MODEL loading_m3d mesh=%i bones=%u anims=%i", model.meshCount,
             model.skeleton.boneCount, animCount);
    if ((model.meshCount == 0) || (animCount == 0)) { TraceLog(LOG_ERROR, "MODEL loading_m3d failed"); sceKernelSleepThread(); return 0; }

    unsigned int animIndex = 0;
    float animCurrentFrame = 0.0f;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsKeyPressed(KEY_RIGHT)) animIndex = (animIndex + 1)%animCount;
        else if (IsKeyPressed(KEY_LEFT)) animIndex = (animIndex + animCount - 1)%animCount;

        animCurrentFrame += 1.0f;
        if (animCurrentFrame >= anims[animIndex].keyframeCount) animCurrentFrame = 0.0f;
        PspUpdateAnimation(model, anims[animIndex], animCurrentFrame);

        bool showSkeleton = IsKeyDown(KEY_SPACE) || ((frame >= 300) && (frame < 420));

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                if (!showSkeleton) DrawModel(model, position, 1.0f, WHITE);
                else DrawModelSkeleton(model.skeleton, anims[animIndex].keyframePoses[(int)animCurrentFrame], 1.0f, RED);
                DrawGrid(10, 1.0f);
            EndMode3D();

            DrawText(TextFormat("Current animation: %s", anims[animIndex].name), 10, 10, 14, LIGHTGRAY);
            DrawText("Press SPACE to draw skeleton", 10, 30, 12, MAROON);
            DrawText("(c) CesiumMan model by KhronosGroup", screenWidth - 210, screenHeight - 16, 10, GRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}

static void DrawModelSkeleton(ModelSkeleton skeleton, ModelAnimPose pose, float scale, Color color)
{
    for (unsigned int i = 0; i < skeleton.boneCount - 1; i++)
    {
        PspDrawCubeAt(pose[i].translation, scale*0.05f, scale*0.05f, scale*0.05f, color);
        if (skeleton.bones[i].parent >= 0)
            DrawLine3D(pose[i].translation, pose[skeleton.bones[i].parent].translation, color);
    }
}
