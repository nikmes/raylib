/*******************************************************************************************
*
*   raylib [shaders] example - shapes textures — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_shapes_textures.c (Ramon Santamaria).
*   PSP adaptation: 480x272 window with the upstream 800x450 virtual frame,
*   bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): the upstream shader is
*   grayscale.fs (NTSC luma, alpha kept). The rewrite applies the same luma on
*   the CPU to the fudesumi image and to the colours passed to the shapes in
*   the "custom shader" section. Fidelity: text in the shader section is gray,
*   matching the shader's output; gradients keep the per-corner luma.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("shapes_textures", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

static Color GrayColor(Color c)
{
    const unsigned char gray = (unsigned char)(c.r*0.299f + c.g*0.587f + c.b*0.114f);
    return (Color){ gray, gray, gray, c.a };
}

int main(void)
{
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [shaders] example - shapes textures");

    // fudesumi.png is only ever drawn in the custom (grayscale) shader section,
    // so one CPU-grayscaled texture covers both sections. 384x512 -> 512x512
    // padded, 4444 = 524,288 B.
    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Image image = LoadImage("resources/fudesumi.png");
    if (image.data != 0)
    {
        Color *colors = LoadImageColors(image);
        const int count = image.width*image.height;
        for (int i = 0; i < count; i++)
        {
            const unsigned char gray = (unsigned char)(colors[i].r*0.299f + colors[i].g*0.587f + colors[i].b*0.114f);
            colors[i].r = gray;
            colors[i].g = gray;
            colors[i].b = gray;
        }
        unsigned char *dst = (unsigned char *)image.data;
        for (int i = 0; i < count; i++)
        {
            dst[i*4 + 0] = colors[i].r;
            dst[i*4 + 1] = colors[i].g;
            dst[i*4 + 2] = colors[i].b;
            dst[i*4 + 3] = colors[i].a;
        }
        UnloadImageColors(colors);
    }
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            // Start drawing with default shader
            DrawText("USING DEFAULT SHADER", 20, 40, 10, RED);

            DrawCircle(80, 120, 35, DARKBLUE);
            DrawCircleGradient((Vector2){ 80.0f, 220.0f }, 60, GREEN, SKYBLUE);
            DrawCircleLines(80, 340, 80, DARKBLUE);

            // "Custom shader" section: same shapes, NTSC-luma colours
            DrawText("USING CUSTOM SHADER", 190, 40, 10, GrayColor(RED));

            DrawRectangle(250 - 60, 90, 120, 60, GrayColor(RED));
            DrawRectangleGradientH(250 - 90, 170, 180, 130, GrayColor(MAROON), GrayColor(GOLD));
            DrawRectangleLines(250 - 40, 320, 80, 60, GrayColor(ORANGE));

            DrawText("USING DEFAULT SHADER", 370, 40, 10, RED);

            DrawTriangle((Vector2){430, 80},
                         (Vector2){430 - 60, 150},
                         (Vector2){430 + 60, 150}, VIOLET);

            DrawTriangleLines((Vector2){430, 160},
                              (Vector2){430 - 20, 230},
                              (Vector2){430 + 20, 230}, DARKBLUE);

            DrawPoly((Vector2){430, 320}, 6, 80, 0, BROWN);

            // Texture drawn grayscale ("custom shader" section upstream)
            DrawTexture(texture, 500, -30, WHITE);

            DrawText("(c) Fudesumi sprite by Eiden Marsal", 380, screenHeight - 20, 10, GRAY);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
