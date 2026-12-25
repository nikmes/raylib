/*******************************************************************************************
*
*   raylib [models] example - loading iqm (PSP port, P13-S15)
*
*   Ported from examples/models/models_loading_iqm.c.
*   Textured mesh -> sample-local UpdateMeshBuffer animation workaround. guytex.png is
*   staged 1024x1024 -> 256x256 (gen_assets.py, 262,144 B at 8888). CAMERA_ORBITAL ->
*   fixed 1/60 orbit; LEFT/RIGHT/UP/DOWN schedule; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("loading_iqm", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - loading iqm");

    Camera camera = { 0 };
    camera.position = (Vector3){ 10.0f, 10.0f, 10.0f };
    camera.target = (Vector3){ 0.0f, 4.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Model model = LoadModel("host0:/resources/models/iqm/guy.iqm");
    Texture2D texture = LoadTexture("host0:/resources/models/iqm/guytex.png");
    SetMaterialTexture(&model.materials[0], MATERIAL_MAP_DIFFUSE, texture);
    Vector3 position = { 0.0f, 0.0f, 0.0f };

    int animCount = 0;
    ModelAnimation *anims = LoadModelAnimations("host0:/resources/models/iqm/guyanim.iqm", &animCount);
    TraceLog(LOG_INFO, "MODEL loading_iqm mesh=%i bones=%u anims=%i tex=%ix%i",
             model.meshCount, model.skeleton.boneCount, animCount, texture.width, texture.height);

    unsigned int animIndex = 0;
    float animCurrentFrame = 0.0f;
    float animSpeed = 1.0f;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsKeyPressed(KEY_RIGHT))
        {
            animIndex = (animIndex == (unsigned int)(animCount - 1))? 0 : animIndex + 1;
            animCurrentFrame = 0.0f;
        }
        if (IsKeyPressed(KEY_LEFT))
        {
            animIndex = (animIndex == 0)? (unsigned int)(animCount - 1) : animIndex - 1;
            animCurrentFrame = 0.0f;
        }
        if (IsKeyPressed(KEY_UP)) animSpeed = fminf(5.0f, animSpeed + 0.1f);
        if (IsKeyPressed(KEY_DOWN)) animSpeed = fmaxf(0.0f, animSpeed - 0.1f);

        animCurrentFrame += animSpeed;
        PspUpdateAnimation(model, anims[animIndex], animCurrentFrame);
        if (animCurrentFrame >= anims[animIndex].keyframeCount) animCurrentFrame = 0;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModelEx(model, position, (Vector3){ 1.0f, 0.0f, 0.0f }, -90.0f, (Vector3){ 1.0f, 1.0f, 1.0f }, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();
            DrawText(TextFormat("Current animation: %s", anims[animIndex].name), 10, 10, 15, MAROON);
            DrawText(TextFormat("Animation speed: %.2f", animSpeed), 10, 30, 15, MAROON);
            DrawText("Left/right: animation. Up/down: speed", 10, screenHeight - 30, 10, BLACK);
            DrawText("(c) Guy IQM 3D model by @culacant", screenWidth - 200, screenHeight - 16, 10, GRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
