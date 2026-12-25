/*******************************************************************************************
*
*   raylib [models] example - animation blending (PSP port, P13-S15)
*
*   Ported from examples/models/models_animation_blending.c.
*   SUPPORT_GPU_SKINNING is undefined in sample builds, so the skinning shader block is
*   compiled out and CPU skinning runs; UpdateModelAnimation/Ex go through the
*   sample-local UpdateMeshBuffer workaround (model_helpers.h). GetFrameTime -> 1/60;
*   CAMERA_ORBITAL -> fixed 1/60 orbit; raygui UI adapted to 480x272; SPACE/P schedule;
*   bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("animation_blending", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - animation blending");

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
    TraceLog(LOG_INFO, "MODEL animation_blending mesh=%i bones=%u anims=%i", model.meshCount, model.skeleton.boneCount, animCount);

    int currentAnimPlaying = 0;
    int nextAnimToPlay = 1;
    bool animTransition = false;
    int animIndex0 = 10;
    float animCurrentFrame0 = 0.0f;
    float animFrameSpeed0 = 0.5f;
    int animIndex1 = 6;
    float animCurrentFrame1 = 0.0f;
    float animFrameSpeed1 = 0.5f;
    float animBlendFactor = 0.0f;
    float animBlendTime = 2.0f;
    float animBlendTimeCounter = 0.0f;
    bool animPause = false;

    char *animNames[64] = { 0 };
    for (int i = 0; i < animCount; i++) animNames[i] = anims[i].name;

    bool dropdownEditMode0 = false;
    bool dropdownEditMode1 = false;
    float animFrameProgress0 = 0.0f;
    float animFrameProgress1 = 0.0f;
    float animBlendProgress = 0.0f;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsKeyPressed(KEY_P)) animPause = !animPause;

        if (!animPause && (animCount > 0))
        {
            if (IsKeyPressed(KEY_SPACE) && !animTransition)
            {
                if (currentAnimPlaying == 0) { nextAnimToPlay = 1; animCurrentFrame1 = 0.0f; }
                else { nextAnimToPlay = 0; animCurrentFrame0 = 0.0f; }
                animTransition = true;
                animBlendTimeCounter = 0.0f;
                animBlendFactor = 0.0f;
            }

            if (animTransition)
            {
                animCurrentFrame0 += animFrameSpeed0;
                if (animCurrentFrame0 >= anims[animIndex0].keyframeCount) animCurrentFrame0 = 0.0f;
                animCurrentFrame1 += animFrameSpeed1;
                if (animCurrentFrame1 >= anims[animIndex1].keyframeCount) animCurrentFrame1 = 0.0f;

                animBlendFactor = animBlendTimeCounter/animBlendTime;
                animBlendTimeCounter += 1.0f/60.0f;
                animBlendProgress = animBlendFactor;

                if (nextAnimToPlay == 1)
                    PspUpdateAnimationEx(model, anims[animIndex0], animCurrentFrame0, anims[animIndex1], animCurrentFrame1, animBlendFactor);
                else
                    PspUpdateAnimationEx(model, anims[animIndex1], animCurrentFrame1, anims[animIndex0], animCurrentFrame0, animBlendFactor);

                if (animBlendFactor > 1.0f)
                {
                    if (currentAnimPlaying == 0) animCurrentFrame0 = 0.0f;
                    else if (currentAnimPlaying == 1) animCurrentFrame1 = 0.0f;
                    currentAnimPlaying = nextAnimToPlay;
                    animBlendFactor = 0.0f;
                    animTransition = false;
                    animBlendTimeCounter = 0.0f;
                }
            }
            else
            {
                if (currentAnimPlaying == 0)
                {
                    animCurrentFrame0 += animFrameSpeed0;
                    if (animCurrentFrame0 >= anims[animIndex0].keyframeCount) animCurrentFrame0 = 0.0f;
                    PspUpdateAnimation(model, anims[animIndex0], animCurrentFrame0);
                }
                else if (currentAnimPlaying == 1)
                {
                    animCurrentFrame1 += animFrameSpeed1;
                    if (animCurrentFrame1 >= anims[animIndex1].keyframeCount) animCurrentFrame1 = 0.0f;
                    PspUpdateAnimation(model, anims[animIndex1], animCurrentFrame1);
                }
            }
        }
        animFrameProgress0 = animCurrentFrame0;
        animFrameProgress1 = animCurrentFrame1;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(model, position, 1.0f, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();

            if (animTransition) DrawText("ANIM TRANSITION BLENDING!", 120, 50, 20, BLUE);

            if (dropdownEditMode0) GuiDisable();
            GuiSlider((Rectangle){ 10, 38, 160, 12 }, NULL, TextFormat("x%.1f", animFrameSpeed0), &animFrameSpeed0, 0.1f, 2.0f);
            GuiEnable();
            if (dropdownEditMode1) GuiDisable();
            GuiSlider((Rectangle){ GetScreenWidth() - 170.0f, 38, 160, 12 }, TextFormat("%.1fx", animFrameSpeed1), NULL, &animFrameSpeed1, 0.1f, 2.0f);
            GuiEnable();

            GuiSetStyle(DROPDOWNBOX, DROPDOWN_ITEMS_SPACING, 1);
            if (GuiDropdownBox((Rectangle){ 10, 10, 160, 24 }, TextJoin(animNames, animCount, ";"),
                &animIndex0, dropdownEditMode0)) dropdownEditMode0 = !dropdownEditMode0;

            if (nextAnimToPlay == 1) GuiSetStyle(PROGRESSBAR, PROGRESS_SIDE, 0);
            else GuiSetStyle(PROGRESSBAR, PROGRESS_SIDE, 1);
            GuiProgressBar((Rectangle){ 180, 14, 120, 16 }, NULL, NULL, &animBlendProgress, 0.0f, 1.0f);
            GuiSetStyle(PROGRESSBAR, PROGRESS_SIDE, 0);

            if (GuiDropdownBox((Rectangle){ GetScreenWidth() - 170.0f, 10, 160, 24 }, TextJoin(animNames, animCount, ";"),
                &animIndex1, dropdownEditMode1)) dropdownEditMode1 = !dropdownEditMode1;

            GuiSetStyle(LABEL, TEXT_ALIGNMENT, TEXT_ALIGN_CENTER);
            GuiSetStyle(DEFAULT, TEXT_SIZE, GuiGetFont().baseSize*2);
            GuiLabel((Rectangle){ 0, GetScreenHeight() - 100.0f, (float)GetScreenWidth(), 40 }, "PRESS SPACE to START BLENDING");
            GuiSetStyle(DEFAULT, TEXT_SIZE, GuiGetFont().baseSize);
            GuiSetStyle(LABEL, TEXT_ALIGNMENT, TEXT_ALIGN_LEFT);

            if (animCount > 0)
            {
                GuiProgressBar((Rectangle){ 60, GetScreenHeight() - 60.0f, GetScreenWidth() - 180.0f, 20 }, "ANIM 0",
                    TextFormat("FRAME: %.2f / %i", animFrameProgress0, anims[animIndex0].keyframeCount),
                    &animFrameProgress0, 0.0f, (float)anims[animIndex0].keyframeCount);
                for (int i = 0; i < anims[animIndex0].keyframeCount; i++)
                    DrawRectangle(60 + (int)(((float)(GetScreenWidth() - 180)/(float)anims[animIndex0].keyframeCount)*(float)i),
                        GetScreenHeight() - 60, 1, 20, BLUE);

                GuiProgressBar((Rectangle){ 60, GetScreenHeight() - 30.0f, GetScreenWidth() - 180.0f, 20 }, "ANIM 1",
                    TextFormat("FRAME: %.2f / %i", animFrameProgress1, anims[animIndex1].keyframeCount),
                    &animFrameProgress1, 0.0f, (float)anims[animIndex1].keyframeCount);
                for (int i = 0; i < anims[animIndex1].keyframeCount; i++)
                    DrawRectangle(60 + (int)(((float)(GetScreenWidth() - 180)/(float)anims[animIndex1].keyframeCount)*(float)i),
                        GetScreenHeight() - 30, 1, 20, BLUE);
            }
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
