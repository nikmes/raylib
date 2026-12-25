/*******************************************************************************************
*
*   raylib [core] example - smooth pixelperfect (PSP port, P13-S9)
*
*   Ported from examples/core/core_smooth_pixelperfect.c.
*   Screen adapted to 480x272 (direct coordinates, 0.6 of the upstream 800x450):
*   the 160x90 world target pads to 256x128 (8888: 131,072 B + 139,264 B depth)
*   and fits; virtualRatio is 480/160 = 3. Time-based motion uses frame/60;
*   smooth/overscan toggles follow a deterministic schedule (S/O keys are not
*   on the pad) alongside square/circle. Source rectangle positive height.
*   No DrawFPS; bounded 600-frame run.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("smooth_pixelperfect", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    const int virtualScreenWidth = 160;
    const int virtualScreenHeight = 90;

    const float virtualRatio = (float)screenWidth/(float)virtualScreenWidth;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - smooth pixelperfect");

    Camera2D worldSpaceCamera = { 0 };
    worldSpaceCamera.zoom = 1.0f;

    Camera2D screenSpaceCamera = { 0 };
    screenSpaceCamera.zoom = 1.0f;

    RenderTexture2D target = LoadRenderTexture(virtualScreenWidth, virtualScreenHeight);
    TraceLog(LOG_INFO, "RT smooth_pixelperfect %ix%i id=%u tex=%u depth=%u",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    Rectangle rec01 = { 70.0f, 35.0f, 20.0f, 20.0f };
    Rectangle rec02 = { 90.0f, 55.0f, 30.0f, 10.0f };
    Rectangle rec03 = { 80.0f, 65.0f, 15.0f, 25.0f };

    Rectangle sourceRec = { 0.0f, 0.0f, (float)virtualScreenWidth, (float)virtualScreenHeight };
    Rectangle destRec = { (screenWidth - screenWidth/1.25f)/2.0f, (screenHeight - screenHeight/1.25f)/2.0f, screenWidth/1.25f, screenHeight/1.25f };

    Vector2 origin = { 0.0f, 0.0f };

    float rotation = 0.0f;
    float cameraX = 0.0f;
    float cameraY = 0.0f;

    bool smoothOn = true;
    bool overscan = false;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        const float t = (float)frame/60.0f;      // upstream GetTime()

        rotation += 1.0f;                        // upstream 60 deg/s at 60 fps
        cameraX = (sinf(t)*50.0f) - 10.0f;
        cameraY = cosf(t)*30.0f;

        screenSpaceCamera.target = (Vector2){ cameraX, cameraY };

        worldSpaceCamera.target.x = truncf(screenSpaceCamera.target.x);
        screenSpaceCamera.target.x -= worldSpaceCamera.target.x;
        screenSpaceCamera.target.x *= virtualRatio;

        worldSpaceCamera.target.y = truncf(screenSpaceCamera.target.y);
        screenSpaceCamera.target.y -= worldSpaceCamera.target.y;
        screenSpaceCamera.target.y *= virtualRatio;

        // Upstream: S toggles smooth, O toggles overscan (pad: square / circle)
        // plus a deterministic schedule so the headless capture sees both states.
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || (frame == 150) || (frame == 450)) smoothOn = !smoothOn;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || (frame == 300)) overscan = !overscan;

        if (overscan)
        {
            destRec = (Rectangle) { -virtualRatio, -virtualRatio, (float)screenWidth + (virtualRatio*2), (float)screenHeight + (virtualRatio*2) };
        }
        else
        {
            destRec = (Rectangle) { (screenWidth - screenWidth/1.25f)/2.0f, (screenHeight - screenHeight/1.25f)/2.0f, screenWidth/1.25f, screenHeight/1.25f };
        }

        BeginTextureMode(target);
            ClearBackground(RAYWHITE);

            BeginMode2D(worldSpaceCamera);
                DrawRectanglePro(rec01, origin, rotation, BLACK);
                DrawRectanglePro(rec02, origin, -rotation, RED);
                DrawRectanglePro(rec03, origin, rotation + 45.0f, BLUE);
            EndMode2D();
        EndTextureMode();

        BeginDrawing();
            ClearBackground(LIGHTGRAY);

            if (smoothOn)
            {
                BeginMode2D(screenSpaceCamera);
                    DrawTexturePro(target.texture, sourceRec, destRec, origin, 0.0f, WHITE);
                EndMode2D();
            }
            else
            {
                DrawTexturePro(target.texture, sourceRec, destRec, origin, 0.0f, WHITE);
            }

            DrawText(TextFormat("Screen resolution: %ix%i", screenWidth, screenHeight), 10, 10, 20, DARKBLUE);
            DrawText(TextFormat("World resolution: %ix%i", virtualScreenWidth, virtualScreenHeight), 10, 40, 20, DARKGREEN);
            DrawText(TextFormat("Smooth: %s", (smoothOn ? "ON" : "OFF")), 10, screenHeight - 60, 20, RED);
            DrawText(TextFormat("Overscan: %s", (overscan ? "ON" : "OFF")), 10, screenHeight - 30, 20, RED);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i smooth %i overscan %i fps %i", frame + 1, smoothOn? 1 : 0, overscan? 1 : 0, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
