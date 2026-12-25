/*******************************************************************************************
*
*   raylib [shaders] example - julia set — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_julia_set.c (Ramon Santamaria).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): julia_set.fs is
*   evaluated on the CPU into a 240x136 image (8888, 256x256 padded =
*   262,144 B) and drawn scaled 2x to 480x272. Formula, smooth colouring
*   (Hsv2rgb(norm,1,1)) and initial view (c = pointsOfInterest[0], zoom 0.75,
*   offset 0, maxIterations 255) follow the shader. Pixels where the shader's
*   log(log(length(z))) is undefined (inside the set) are drawn black.
*   The default view is static (incrementSpeed 0); LEFT/RIGHT cycle presets,
*   UP/DOWN zoom, R resets. Compute time is logged.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("julia_set", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define IMG_W 240
#define IMG_H 136
#define MAX_ITERATIONS 255
#define COLOR_CYCLES 1.0f

static const float pointsOfInterest[6][2] =
{
    { -0.348827f, 0.607167f },
    { -0.786268f, 0.169728f },
    { -0.8f, 0.156f },
    { 0.285f, 0.0f },
    { -0.835f, -0.2321f },
    { -0.70176f, -0.3842f },
};

static const float startingZoom = 0.75f;

static Color pixels[IMG_W*IMG_H];

static float Fract(float v)
{
    return v - floorf(v);
}

static float Clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static void Hsv2rgb(float h, float s, float v, float *r, float *g, float *b)
{
    const float px = fabsf(Fract(h + 1.0f)*6.0f - 3.0f);
    const float py = fabsf(Fract(h + 2.0f/3.0f)*6.0f - 3.0f);
    const float pz = fabsf(Fract(h + 1.0f/3.0f)*6.0f - 3.0f);
    const float c[3] = { px, py, pz };
    float out[3];
    for (int i = 0; i < 3; i++)
    {
        const float clamped = Clamp01(c[i] - 1.0f);
        // mix(K.xxx = 1, clamped, s)
        out[i] = v*(1.0f*(1.0f - s) + clamped*s);
    }
    *r = out[0]; *g = out[1]; *b = out[2];
}

static void RenderJulia(float cX, float cY, float offsetX, float offsetY, float zoom)
{
    for (int y = 0; y < IMG_H; y++)
    {
        for (int x = 0; x < IMG_W; x++)
        {
            const float u = (x + 0.5f)/(float)IMG_W;
            const float v = (y + 0.5f)/(float)IMG_H;
            float zx = (u - 0.5f)*2.5f/zoom + offsetX;
            float zy = (v - 0.5f)*1.5f/zoom + offsetY;

            int iter = 0;
            for (int i = 0; i < MAX_ITERATIONS; i++)
            {
                const float nx = zx*zx - zy*zy + cX;
                const float ny = zx*zy*2.0f + cY;
                zx = nx; zy = ny;
                if (zx*zx + zy*zy > 4.0f) break;
                iter = i;
            }

            // Two extra iterations for the smoothing calculation
            for (int k = 0; k < 2; k++)
            {
                const float nx = zx*zx - zy*zy + cX;
                const float ny = zx*zy*2.0f + cY;
                zx = nx; zy = ny;
            }

            Color out = { 0, 0, 0, 255 };
            const float len2 = zx*zx + zy*zy;
            if (len2 > 1.0f)
            {
                const float len = sqrtf(len2);
                const float smoothVal = (float)iter + 1.0f - logf(logf(len))/logf(2.0f);
                const float norm = smoothVal/(float)MAX_ITERATIONS;
                if (norm <= 0.999f)
                {
                    float r, g, b;
                    Hsv2rgb(norm*COLOR_CYCLES, 1.0f, 1.0f, &r, &g, &b);
                    out.r = (unsigned char)(Clamp01(r)*255.0f + 0.5f);
                    out.g = (unsigned char)(Clamp01(g)*255.0f + 0.5f);
                    out.b = (unsigned char)(Clamp01(b)*255.0f + 0.5f);
                }
            }
            pixels[y*IMG_W + x] = out;
        }
    }
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - julia set");

    float c[2] = { pointsOfInterest[0][0], pointsOfInterest[0][1] };
    float offset[2] = { 0.0f, 0.0f };
    float zoom = startingZoom;
    int presetIndex = 0;

    PSP_SetTextureFormat(PSP_TEXTURE_8888);

    const double t0 = GetTime();
    RenderJulia(c[0], c[1], offset[0], offset[1], zoom);
    TraceLog(LOG_INFO, "JULIA init compute %.1f ms", (GetTime() - t0)*1000.0);

    Image image = {
        .data = pixels,
        .width = IMG_W,
        .height = IMG_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    Texture2D texture = LoadTextureFromImage(image);
    TraceLog(LOG_INFO, "TEX julia %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        bool updateShader = false;

        if (PspKeyPressed(KEY_LEFT))
        {
            presetIndex = (presetIndex <= 0)? 5 : presetIndex - 1;
            c[0] = pointsOfInterest[presetIndex][0];
            c[1] = pointsOfInterest[presetIndex][1];
            updateShader = true;
        }
        else if (PspKeyPressed(KEY_RIGHT))
        {
            presetIndex = (presetIndex + 1)%6;
            c[0] = pointsOfInterest[presetIndex][0];
            c[1] = pointsOfInterest[presetIndex][1];
            updateShader = true;
        }

        if (PspKeyPressed(KEY_R))
        {
            presetIndex = 0;
            c[0] = pointsOfInterest[0][0];
            c[1] = pointsOfInterest[0][1];
            zoom = startingZoom;
            offset[0] = 0.0f;
            offset[1] = 0.0f;
            updateShader = true;
        }

        if (PspKeyPressed(KEY_UP)) { zoom *= 1.01f; updateShader = true; }
        else if (PspKeyPressed(KEY_DOWN)) { zoom /= 1.01f; updateShader = true; }

        if (updateShader)
        {
            const double ts = GetTime();
            RenderJulia(c[0], c[1], offset[0], offset[1], zoom);
            TraceLog(LOG_INFO, "JULIA compute %.1f ms c %.4f %.4f zoom %.4f", (GetTime() - ts)*1000.0, c[0], c[1], zoom);
            UpdateTexture(texture, pixels);
        }

        BeginDrawing();

            ClearBackground(BLACK);

            DrawTexturePro(texture, (Rectangle){ 0, 0, (float)IMG_W, (float)IMG_H },
                           (Rectangle){ 0, 0, (float)screenWidth, (float)screenHeight },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

            if (frame < 600)
            {
                DrawText("LEFT | RIGHT change point of interest", 10, 15, 10, RAYWHITE);
                DrawText("UP | DOWN zoom in/out", 10, 30, 10, RAYWHITE);
                DrawText("R recenter the camera", 10, 45, 10, RAYWHITE);
            }

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i zoom %.4f fps %i", frame + 1, zoom, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
