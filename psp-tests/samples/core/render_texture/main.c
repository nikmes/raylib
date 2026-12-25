/*******************************************************************************************
*
*   raylib [core] example - render texture (PSP port, P13-S9)
*
*   Ported from examples/core/core_render_texture.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The 300x300 render target is created at 180x180 (0.6x): it pads to 256x256
*   (8888 colour 262,144 B + 16-bit depth 139,264 B) and fits the VRAM budget.
*   The scene is drawn into it at 0.6x and displayed at the upstream 300x300
*   virtual size; the source rectangle uses a POSITIVE height (PSP targets are
*   top-down, the upstream OpenGL negative-height flip would invert it).
*   No DrawFPS (captures must be deterministic); bounded 600-frame run.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("render_texture", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [core] example - render texture");

    // Upstream 300x300 target at 0.6 scale -> 180x180 (pads 256x256)
    int renderTextureWidth = 300;
    int renderTextureHeight = 300;
    const int rtW = 180;
    const int rtH = 180;
    RenderTexture2D target = LoadRenderTexture(rtW, rtH);
    TraceLog(LOG_INFO, "RT render_texture %ix%i id=%u tex=%u depth=%u",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    Vector2 ballPosition = { renderTextureWidth/2.0f, renderTextureHeight/2.0f };
    Vector2 ballSpeed = { 5.0f, 4.0f };
    int ballRadius = 20;
    float rotation = 0.0f;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Ball movement logic (upstream 300x300 coordinates)
        ballPosition.x += ballSpeed.x;
        ballPosition.y += ballSpeed.y;

        if ((ballPosition.x >= (renderTextureWidth - ballRadius)) || (ballPosition.x <= ballRadius)) ballSpeed.x *= -1.0f;
        if ((ballPosition.y >= (renderTextureHeight - ballRadius)) || (ballPosition.y <= ballRadius)) ballSpeed.y *= -1.0f;

        rotation += 0.5f;

        BeginTextureMode(target);
            ClearBackground(SKYBLUE);
            DrawRectangle(0, 0, 12, 12, RED);      // upstream 20x20 at 0.6 scale
            DrawCircleV((Vector2){ ballPosition.x*0.6f, ballPosition.y*0.6f }, ballRadius*0.6f, MAROON);
        EndTextureMode();

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            DrawTexturePro(target.texture,
                (Rectangle){ 0, 0, (float)target.texture.width, (float)target.texture.height },
                (Rectangle){ screenWidth/2.0f, screenHeight/2.0f, (float)renderTextureWidth, (float)renderTextureHeight },
                (Vector2){ renderTextureWidth/2.0f, renderTextureHeight/2.0f }, rotation, WHITE);

            DrawText("DRAWING BOUNCING BALL INSIDE RENDER TEXTURE!", 10, screenHeight - 40, 20, BLACK);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i ball %.1f,%.1f fps %i", frame + 1, ballPosition.x, ballPosition.y, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
