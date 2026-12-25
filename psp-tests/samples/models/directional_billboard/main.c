/*******************************************************************************************
*
*   raylib [models] example - directional billboard (PSP port, P13-S15)
*
*   Ported from examples/models/models_directional_billboard.c.
*   GetFrameTime -> 1/60; CAMERA_ORBITAL -> fixed 1/60 orbit; skillbot.png 96x192
*   pads 128x256 at 8888 = 131,072 B; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <stdlib.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

PSP_MODULE_INFO("directional_billboard", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - directional billboard");

    Camera camera = { 0 };
    camera.position = (Vector3){ 2.0f, 1.0f, 2.0f };
    camera.target = (Vector3){ 0.0f, 0.5f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Texture2D texSkillbot = LoadTexture("host0:/resources/skillbot.png");
    TraceLog(LOG_INFO, "MODEL directional_billboard tex=%ix%i", texSkillbot.width, texSkillbot.height);

    float deltaTime = 0.0f;
    unsigned int anim = 0;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);
        deltaTime += 1.0f/60.0f;
        if (deltaTime > 0.5f)
        {
            deltaTime = 0.0f;
            anim += 1;
        }
        if (anim >= 4) anim = 0;

        float direction = (float)floor(((Vector2Angle((Vector2){ 2.0f, 0.0f },
            (Vector2){ camera.position.x, camera.position.z })/PI)*4.0f) + 0.25f);
        if (direction < 0.0f) direction = 8.0f - (float)abs((int)direction);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawGrid(10, 1.0f);
                DrawBillboardPro(camera, texSkillbot, (Rectangle){ 0.0f + (anim*24.0f), 0.0f + (direction*24.0f), 24.0f, 24.0f },
                    Vector3Zero(), (Vector3){ 0.0f, 1.0f, 0.0f }, Vector2One(), (Vector2){ 0.5f, 0.0f }, 0, WHITE);
            EndMode3D();
            DrawText(TextFormat("animation: %d", anim), 10, 10, 15, DARKGRAY);
            DrawText(TextFormat("direction frame: %.0f", direction), 10, 32, 15, DARKGRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
