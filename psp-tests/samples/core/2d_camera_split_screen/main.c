/*******************************************************************************************
*
*   raylib [core] example - 2d camera split screen (PSP port, P13-S9)
*
*   Ported from examples/core/core_2d_camera_split_screen.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The two 400x440 targets are created at 200x220 (0.5x) in 5650 with depth:
*   two targets cost 2 x (131,072 + 139,264) = 540,672 B and fit (two 8888
*   targets exceed the VRAM budget). The scenes are rendered through a 0.5-zoom
*   Camera2D (offset 100,100 = upstream 200,200 at 0.5x) so the upstream world
*   coordinates are unchanged; source rectangles are POSITIVE height (PSP
*   targets are top-down). Held-key movement has a deterministic frame schedule
*   alongside the pad keys. No DrawFPS; bounded 600-frame run.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define PLAYER_SIZE 40

PSP_MODULE_INFO("2d_camera_split_screen", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;
    const int screenHeight = 440;

    InitWindow(480, 272, "raylib [core] example - 2d camera split screen");

    Rectangle player1 = { 200, 200, PLAYER_SIZE, PLAYER_SIZE };
    Rectangle player2 = { 250, 200, PLAYER_SIZE, PLAYER_SIZE };

    Camera2D camera1 = { 0 };
    camera1.target = (Vector2){ player1.x, player1.y };
    camera1.offset = (Vector2){ 100.0f, 100.0f };   // upstream 200,200 at 0.5x
    camera1.rotation = 0.0f;
    camera1.zoom = 0.5f;

    Camera2D camera2 = { 0 };
    camera2.target = (Vector2){ player2.x, player2.y };
    camera2.offset = (Vector2){ 100.0f, 100.0f };
    camera2.rotation = 0.0f;
    camera2.zoom = 0.5f;

    // Two 200x220 targets in 5650 (pad 256x256): 2 x 270,336 B fits; 8888 does not.
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D rtScreenCamera1 = LoadRenderTextureEx(200, 220, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    RenderTexture2D rtScreenCamera2 = LoadRenderTextureEx(200, 220, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "RT split_screen %ix%i / %ix%i id=%u/%u tex=%u/%u depth=%u/%u",
             rtScreenCamera1.texture.width, rtScreenCamera1.texture.height,
             rtScreenCamera2.texture.width, rtScreenCamera2.texture.height,
             rtScreenCamera1.id, rtScreenCamera2.id,
             rtScreenCamera1.texture.id, rtScreenCamera2.texture.id,
             rtScreenCamera1.depth.id, rtScreenCamera2.depth.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Pad keys plus deterministic schedule windows (headless capture)
        bool p1Up = IsKeyDown(KEY_W) || (frame >= 300 && frame < 360);
        bool p1Down = IsKeyDown(KEY_S) || (frame >= 60 && frame < 120);
        bool p1Left = IsKeyDown(KEY_A) || (frame >= 420 && frame < 480);
        bool p1Right = IsKeyDown(KEY_D) || (frame >= 180 && frame < 240);
        bool p2Up = IsKeyDown(KEY_UP) || (frame >= 180 && frame < 240);
        bool p2Down = IsKeyDown(KEY_DOWN) || (frame >= 420 && frame < 480);
        bool p2Left = IsKeyDown(KEY_LEFT) || (frame >= 60 && frame < 120);
        bool p2Right = IsKeyDown(KEY_RIGHT) || (frame >= 300 && frame < 360);

        if (p1Down) player1.y += 3.0f;
        else if (p1Up) player1.y -= 3.0f;
        if (p1Right) player1.x += 3.0f;
        else if (p1Left) player1.x -= 3.0f;

        if (p2Up) player2.y -= 3.0f;
        else if (p2Down) player2.y += 3.0f;
        if (p2Right) player2.x += 3.0f;
        else if (p2Left) player2.x -= 3.0f;

        camera1.target = (Vector2){ player1.x, player1.y };
        camera2.target = (Vector2){ player2.x, player2.y };

        // Player 1 view
        BeginTextureMode(rtScreenCamera1);
            ClearBackground(RAYWHITE);
            BeginMode2D(camera1);
                for (int i = 0; i < screenWidth/PLAYER_SIZE + 1; i++)
                    DrawLineV((Vector2){(float)PLAYER_SIZE*i, 0}, (Vector2){ (float)PLAYER_SIZE*i, (float)screenHeight}, LIGHTGRAY);
                for (int i = 0; i < screenHeight/PLAYER_SIZE + 1; i++)
                    DrawLineV((Vector2){0, (float)PLAYER_SIZE*i}, (Vector2){ (float)screenWidth, (float)PLAYER_SIZE*i}, LIGHTGRAY);
                for (int i = 0; i < screenWidth/PLAYER_SIZE; i++)
                    for (int j = 0; j < screenHeight/PLAYER_SIZE; j++)
                        DrawText(TextFormat("[%i,%i]", i, j), 10 + PLAYER_SIZE*i, 15 + PLAYER_SIZE*j, 14, LIGHTGRAY);
                DrawRectangleRec(player1, RED);
                DrawRectangleRec(player2, BLUE);
            EndMode2D();
            DrawRectangle(0, 0, 200, 15, Fade(RAYWHITE, 0.6f));
            DrawText("PLAYER1: W/S/A/D to move", 5, 4, 8, MAROON);
        EndTextureMode();

        // Player 2 view
        BeginTextureMode(rtScreenCamera2);
            ClearBackground(RAYWHITE);
            BeginMode2D(camera2);
                for (int i = 0; i < screenWidth/PLAYER_SIZE + 1; i++)
                    DrawLineV((Vector2){(float)PLAYER_SIZE*i, 0}, (Vector2){ (float)PLAYER_SIZE*i, (float)screenHeight}, LIGHTGRAY);
                for (int i = 0; i < screenHeight/PLAYER_SIZE + 1; i++)
                    DrawLineV((Vector2){0, (float)PLAYER_SIZE*i}, (Vector2){ (float)screenWidth, (float)PLAYER_SIZE*i}, LIGHTGRAY);
                for (int i = 0; i < screenWidth/PLAYER_SIZE; i++)
                    for (int j = 0; j < screenHeight/PLAYER_SIZE; j++)
                        DrawText(TextFormat("[%i,%i]", i, j), 10 + PLAYER_SIZE*i, 15 + PLAYER_SIZE*j, 14, LIGHTGRAY);
                DrawRectangleRec(player1, RED);
                DrawRectangleRec(player2, BLUE);
            EndMode2D();
            DrawRectangle(0, 0, 200, 15, Fade(RAYWHITE, 0.6f));
            DrawText("PLAYER2: UP/DOWN/LEFT/RIGHT to move", 5, 4, 8, DARKBLUE);
        EndTextureMode();

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(BLACK);

            DrawTexturePro(rtScreenCamera1.texture,
                (Rectangle){ 0, 0, (float)rtScreenCamera1.texture.width, (float)rtScreenCamera1.texture.height },
                (Rectangle){ 0, 0, screenWidth/2.0f, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            DrawTexturePro(rtScreenCamera2.texture,
                (Rectangle){ 0, 0, (float)rtScreenCamera2.texture.width, (float)rtScreenCamera2.texture.height },
                (Rectangle){ screenWidth/2.0f, 0, screenWidth/2.0f, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawRectangle(screenWidth/2 - 2, 0, 4, screenHeight, LIGHTGRAY);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i p1 %.0f,%.0f p2 %.0f,%.0f fps %i", frame + 1, player1.x, player1.y, player2.x, player2.y, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
