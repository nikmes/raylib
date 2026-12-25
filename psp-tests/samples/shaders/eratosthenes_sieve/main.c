/*******************************************************************************************
*
*   raylib [shaders] example - eratosthenes sieve — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_eratosthenes_sieve.c (ProfJski).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): eratosthenes.fs divides
*   the screen into a 1000x1000 grid of integers and colours each box by the
*   largest divisor <= 47 it finds (the shader does not break after a match),
*   white when none divides. The rewrite computes the same image once on the
*   CPU into a 480x272 image (5650, 524,288 B) and draws it full screen.
*   Fidelity: the image is sampled at pixel centres, the same 1000x1000 grid;
*   the shader's Y orientation is matched by flipping v.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("eratosthenes_sieve", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

static float SmoothStep(float edge0, float edge1, float x)
{
    float t = (x - edge0)/(edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t*t*(3.0f - 2.0f*t);
}

static void Colorizer(float counter, float maxSize, unsigned char *r, unsigned char *g, unsigned char *b)
{
    const float normsize = counter/maxSize;
    const float red = SmoothStep(0.3f, 0.7f, normsize);
    const float green = sinf(3.14159f*normsize);
    const float blue = 1.0f - SmoothStep(0.0f, 0.4f, normsize);

    *r = (unsigned char)(0.8f*red*255.0f + 0.5f);
    *g = (unsigned char)(0.8f*green*255.0f + 0.5f);
    *b = (unsigned char)(0.8f*blue*255.0f + 0.5f);
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;
    const float scale = 1000.0f;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - eratosthenes sieve");

    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Color *pixels = (Color *)MemAlloc((unsigned int)(screenWidth*screenHeight*sizeof(Color)));

    for (int y = 0; y < screenHeight; y++)
    {
        const float v = 1.0f - (y + 0.5f)/(float)screenHeight;
        for (int x = 0; x < screenWidth; x++)
        {
            const float u = (x + 0.5f)/(float)screenWidth;
            const float value = scale*floorf(v*scale) + floorf(u*scale);

            Color c = { 255, 255, 255, 255 };   // vec4(1.0)
            for (int i = 2; i < 48; i++)
            {
                if ((value - (float)i*floorf(value/(float)i)) <= 0.0f)
                {
                    Colorizer((float)i, scale, &c.r, &c.g, &c.b);
                    c.a = 255;
                }
            }
            pixels[y*screenWidth + x] = c;
        }
    }

    Image image = {
        .data = pixels,
        .width = screenWidth,
        .height = screenHeight,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);

    TraceLog(LOG_INFO, "TEX sieve %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();

            ClearBackground(RAYWHITE);
            DrawTexture(texture, 0, 0, WHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
