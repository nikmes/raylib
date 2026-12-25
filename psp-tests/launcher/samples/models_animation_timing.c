/*******************************************************************************************
*
*   raylib [models] example - animation timing (PSP port, P13-S15)
*
*   Ported from examples/models/models_animation_timing.c.
*   robot.glb (no texcoords -> no bake; PspUpdateAnimation keeps the CPU path uniform).
*   CAMERA_ORBITAL -> fixed 1/60 orbit; UI layout adapted to 480x272; raygui from
*   psp-tests/samples/models/raygui.h; P key schedule; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"
#include "raygui.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

void sample_models_animation_timing(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

Camera camera = { 0 };
    camera.position = (Vector3){ 6.0f, 6.0f, 6.0f };
    camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Model model = LoadModel("resources/models/gltf/robot.glb");
    Vector3 position = { 0.0f, 0.0f, 0.0f };

    int animCount = 0;
    ModelAnimation *anims = LoadModelAnimations("resources/models/gltf/robot.glb", &animCount);
    TraceLog(LOG_INFO, "MODEL animation_timing mesh=%i bones=%u anims=%i", model.meshCount, model.skeleton.boneCount, animCount);

    int animIndex = 10;
    float animCurrentFrame = 0.0f;
    float animFrameSpeed = 0.5f;
    bool animPause = false;

    char *animNames[64] = { 0 };
    for (int i = 0; i < animCount; i++) animNames[i] = anims[i].name;

    bool dropdownEditMode = false;
    float animFrameProgress = 0.0f;

    SetTargetFPS(60);

    for (int frame = 0; !IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) && !WindowShouldClose(); frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsKeyPressed(KEY_P)) animPause = !animPause;

        if (!animPause && (animIndex < animCount))
        {
            animCurrentFrame += animFrameSpeed;
            if (animCurrentFrame >= anims[animIndex].keyframeCount) animCurrentFrame = 0.0f;
            PspUpdateAnimation(model, anims[animIndex], animCurrentFrame);
        }
        animFrameProgress = animCurrentFrame;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(model, position, 1.0f, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();

            GuiSetStyle(DROPDOWNBOX, DROPDOWN_ITEMS_SPACING, 1);
            if (GuiDropdownBox((Rectangle){ 10, 10, 140, 24 }, TextJoin(animNames, animCount, ";"),
                &animIndex, dropdownEditMode)) dropdownEditMode = !dropdownEditMode;

            GuiSlider((Rectangle){ 170, 10, 290, 24 }, "SPEED: ", TextFormat("x%.1f", animFrameSpeed),
                &animFrameSpeed, 0.1f, 2.0f);

            GuiLabel((Rectangle){ 10, screenHeight - 64.0f, screenWidth - 20.0f, 24 },
                TextFormat("CURRENT FRAME: %.2f / %i", animFrameProgress, anims[animIndex].keyframeCount));
            GuiProgressBar((Rectangle){ 10, screenHeight - 40.0f, screenWidth - 20.0f, 24 }, NULL, NULL,
                &animFrameProgress, 0.0f, (float)anims[animIndex].keyframeCount);
            for (int i = 0; i < anims[animIndex].keyframeCount; i++)
                DrawRectangle(10 + (int)(((float)(GetScreenWidth() - 20)/(float)anims[animIndex].keyframeCount)*(float)i),
                    GetScreenHeight() - 40, 1, 24, BLUE);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }
    ;
        UnloadModel(model);
    if (anims != NULL) UnloadModelAnimations(anims, animCount);
    return;
}
