/*******************************************************************************************
*
*   raylib [shaders] example - mandelbrot set — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_mandelbrot_set.c (Jordi Santonja).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): mandelbrot_set.fs is
*   evaluated on the CPU into a 240x136 image (8888, 256x256 padded =
*   262,144 B) and drawn scaled 2x to 480x272. Formula, palette
*   (sin(normR/G/B*PI) with iter%55/69/40) and initial view (offset -0.5,0,
*   zoom 0.6, maxIterations 43) follow the shader; the image is recomputed only
*   when a control changes it. Compute time is logged.
*   The set is symmetric about the real axis, so the shader's Y flip is not
*   visible in the default view.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("mandelbrot_set", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define IMG_W 240
#define IMG_H 136
#define PI 3.14159265358979323846f

static const float pointsOfInterest[6][3] =
{
    { -1.76826775f, -0.00422996283f, 28435.9238f },
    { 0.322004497f, -0.0357099883f, 56499.7266f },
    { -0.748880744f, -0.0562955774f, 9237.59082f },
    { -1.78385007f, -0.0156200649f, 14599.5283f },
    { -0.0985441282f, -0.924688697f, 26259.8535f },
    { 0.317785531f, -0.0322612226f, 29297.9258f },
};

static const float startingZoom = 0.6f;
static const float startingOffset[2] = { -0.5f, 0.0f };

static Color pixels[IMG_W*IMG_H];

static unsigned char ClampByte(float v)
{
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    return (unsigned char)(v*255.0f + 0.5f);
}

static void RenderMandelbrot(float offsetX, float offsetY, float zoom, int maxIterations)
{
    const int maxIterationsLimit = 20000;
    for (int y = 0; y < IMG_H; y++)
    {
        for (int x = 0; x < IMG_W; x++)
        {
            const float u = (x + 0.5f)/(float)IMG_W;
            const float v = (y + 0.5f)/(float)IMG_H;
            const float cx = (u - 0.5f)*2.5f/zoom + offsetX;
            const float cy = (v - 0.5f)*1.5f/zoom + offsetY;

            float a = 0.0f;
            float b = 0.0f;
            Color out = { 0, 0, 0, 255 };

            for (int iter = 0; iter < maxIterationsLimit; iter++)
            {
                const float aa = a*a;
                const float bb = b*b;
                if (iter >= maxIterations) break;       // black, stays as set
                if (aa + bb > 16.0f)
                {
                    const float normR = (float)(iter%55)/55.0f;
                    const float normG = (float)(iter%69)/69.0f;
                    const float normB = (float)(iter%40)/40.0f;
                    out.r = ClampByte(sinf(normR*PI));
                    out.g = ClampByte(sinf(normG*PI));
                    out.b = ClampByte(sinf(normB*PI));
                    out.a = 255;
                    break;
                }
                const float twoab = 2.0f*a*b;
                a = aa - bb + cx;
                b = twoab + cy;
            }
            pixels[y*IMG_W + x] = out;
        }
    }
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - mandelbrot set");

    float offset[2] = { startingOffset[0], startingOffset[1] };
    float zoom = startingZoom;
    int maxIterations = 43;
    float maxIterationsMultiplier = 22.0f;
    int presetIndex = -1;

    PSP_SetTextureFormat(PSP_TEXTURE_8888);

    const double t0 = GetTime();
    RenderMandelbrot(offset[0], offset[1], zoom, maxIterations);
    TraceLog(LOG_INFO, "MANDELBROT init compute %.1f ms iter %i", (GetTime() - t0)*1000.0, maxIterations);

    Image image = {
        .data = pixels,
        .width = IMG_W,
        .height = IMG_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    Texture2D texture = LoadTextureFromImage(image);
    TraceLog(LOG_INFO, "TEX mandelbrot %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        bool updateShader = false;

        // Pad controls: LEFT/RIGHT cycle the points of interest, UP/DOWN iterations, R reset
        if (PspKeyPressed(KEY_LEFT))
        {
            presetIndex = (presetIndex <= 0)? 5 : presetIndex - 1;
            offset[0] = pointsOfInterest[presetIndex][0];
            offset[1] = pointsOfInterest[presetIndex][1];
            zoom = pointsOfInterest[presetIndex][2];
            updateShader = true;
        }
        else if (PspKeyPressed(KEY_RIGHT))
        {
            presetIndex = (presetIndex + 1)%6;
            offset[0] = pointsOfInterest[presetIndex][0];
            offset[1] = pointsOfInterest[presetIndex][1];
            zoom = pointsOfInterest[presetIndex][2];
            updateShader = true;
        }

        if (PspKeyPressed(KEY_R))
        {
            presetIndex = -1;
            offset[0] = startingOffset[0];
            offset[1] = startingOffset[1];
            zoom = startingZoom;
            maxIterationsMultiplier = 22.0f;
            updateShader = true;
        }

        if (PspKeyPressed(KEY_UP))
        {
            maxIterationsMultiplier *= 1.4f;
            updateShader = true;
        }
        else if (PspKeyPressed(KEY_DOWN))
        {
            maxIterationsMultiplier /= 1.4f;
            updateShader = true;
        }

        if (updateShader)
        {
            maxIterations = (int)(sqrtf(2.0f*sqrtf(fabsf(1.0f - sqrtf(37.5f*zoom))))*maxIterationsMultiplier);
            if (maxIterations < 1) maxIterations = 1;
            if (maxIterations > 2000) maxIterations = 2000;
            const double ts = GetTime();
            RenderMandelbrot(offset[0], offset[1], zoom, maxIterations);
            TraceLog(LOG_INFO, "MANDELBROT compute %.1f ms zoom %.4f iter %i", (GetTime() - ts)*1000.0, zoom, maxIterations);
            UpdateTexture(texture, pixels);
        }

        BeginDrawing();

            ClearBackground(BLACK);

            DrawTexturePro(texture, (Rectangle){ 0, 0, (float)IMG_W, (float)IMG_H },
                           (Rectangle){ 0, 0, (float)screenWidth, (float)screenHeight },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawText("LEFT/RIGHT change point of interest", 10, 15, 10, RAYWHITE);
            DrawText("UP | DOWN change number of iterations", 10, 30, 10, RAYWHITE);
            DrawText("R recenter the camera", 10, 45, 10, RAYWHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i iter %i fps %i", frame + 1, maxIterations, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
