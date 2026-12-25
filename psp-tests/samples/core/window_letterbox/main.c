/*******************************************************************************************
*
*   raylib [core] example - window letterbox (PSP port, P13-S9)
*
*   Ported from examples/core/core_window_letterbox.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The 640x480 game target cannot fit (pad 1024x512); the game resolution is
*   halved to 320x240 in 5650 with bilinear sampling (pad 512x256: 262,144 B +
*   278,528 B depth = 540,672 B, fits). Letterbox scaling, virtual-mouse clamp
*   and SPACE recolour are kept; the window is fixed (no resize on PSP). Source
*   rectangle positive height. Seeded RNG for the bar colours; no DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"        // Required for: Vector2Clamp()
#include "psp_input.h"

#define MAX(a, b) ((a)>(b)? (a) : (b))
#define MIN(a, b) ((a)<(b)? (a) : (b))

PSP_MODULE_INFO("window_letterbox", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [core] example - window letterbox");

    // Upstream 640x480; halved to 320x240 so the target fits VRAM (5650, pad 512x256)
    const int gameScreenWidth = 320;
    const int gameScreenHeight = 240;

    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D target = LoadRenderTextureEx(gameScreenWidth, gameScreenHeight, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
    SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
    TraceLog(LOG_INFO, "RT window_letterbox %ix%i id=%u tex=%u depth=%u",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    Color colors[10] = { 0 };
    SetRandomSeed(1234);
    for (int i = 0; i < 10; i++) colors[i] = (Color){ GetRandomValue(100, 250), GetRandomValue(50, 150), GetRandomValue(10, 100), 255 };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Compute required framebuffer scaling (virtual 800x450)
        float scale = MIN((float)screenWidth/gameScreenWidth, (float)screenHeight/gameScreenHeight);

        if (IsKeyPressed(KEY_SPACE))
        {
            for (int i = 0; i < 10; i++) colors[i] = (Color){ GetRandomValue(100, 250), GetRandomValue(50, 150), GetRandomValue(10, 100), 255 };
            TraceLog(LOG_INFO, "COLORS reseeded frame %i", frame);
        }

        // Update virtual mouse (clamped mouse value behind game screen)
        Vector2 mouse = PspMousePosition();
        Vector2 virtualMouse = { 0 };
        virtualMouse.x = (mouse.x - (screenWidth - (gameScreenWidth*scale))*0.5f)/scale;
        virtualMouse.y = (mouse.y - (screenHeight - (gameScreenHeight*scale))*0.5f)/scale;
        virtualMouse = Vector2Clamp(virtualMouse, (Vector2){ 0, 0 }, (Vector2){ (float)gameScreenWidth, (float)gameScreenHeight });

        BeginTextureMode(target);
            ClearBackground(RAYWHITE);

            for (int i = 0; i < 10; i++) DrawRectangle(0, (gameScreenHeight/10)*i, gameScreenWidth, gameScreenHeight/10, colors[i]);

            DrawText("If executed inside a window,\nyou can resize the window,\nand see the screen scaling!", 5, 12, 10, WHITE);
            DrawText(TextFormat("Default Mouse: [%i , %i]", (int)mouse.x, (int)mouse.y), 170, 12, 9, GREEN);
            DrawText(TextFormat("Virtual Mouse: [%i , %i]", (int)virtualMouse.x, (int)virtualMouse.y), 170, 26, 9, YELLOW);
        EndTextureMode();

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(BLACK);

            DrawTexturePro(target.texture,
                (Rectangle){ 0.0f, 0.0f, (float)gameScreenWidth, (float)gameScreenHeight },
                (Rectangle){ (screenWidth - ((float)gameScreenWidth*scale))*0.5f, (screenHeight - ((float)gameScreenHeight*scale))*0.5f,
                    (float)gameScreenWidth*scale, (float)gameScreenHeight*scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i vm %.0f,%.0f fps %i", frame + 1, virtualMouse.x, virtualMouse.y, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
