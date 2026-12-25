/*******************************************************************************************
*
*   raylib [shaders] example - texture rendering (cubes panning) — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_texture_rendering.c (Michał Ciesielski).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): cubes_panning.fs is a
*   pure procedural pattern (5x5 rotating rounded squares, gray 0.3, alpha 0/1)
*   driven by uTime. The rewrite evaluates the same formula on the CPU into a
*   240x136 packed RGBA4444 image (R4G4B4A4, 256x256 padded = 131,072 B), drawn
*   scaled 2x to 480x272, and uploads it every frame; the text says the
*   background is painted on the CPU instead of "on SHADER".
*   Resolution is half of 480x272 and the per-column term is hoisted out of the
*   inner loop to stay interactive on the PSP CPU (12 fps at 480x272 before).
*   Deterministic time: uTime = frame/60 (upstream uses GetTime()).
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"

PSP_MODULE_INFO("texture_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCREEN_W 480
#define SCREEN_H 272
#define IMG_W 240
#define IMG_H 136
#define PI 3.14159265358979323846f

// Packed 4444 in the GE layout the driver's packRGBA uses: A B G R nibbles (R low).
static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}

static unsigned short pixels[IMG_W*IMG_H];

static float VectorRotateTimeAngle(float localTime)
{
    const float PI_4 = PI*0.25f;
    if (localTime < 0.25f) return 0.0f;
    if (localTime < 0.50f) return PI_4*sinf(2.0f*PI*localTime - PI*0.5f);
    if (localTime < 0.75f) return PI_4;
    return PI_4*sinf(2.0f*PI*localTime);
}

static void RenderFrame(float uTime)
{
    const float divisions = 5.0f;
    const float localTime = uTime*0.2f - floorf(uTime*0.2f);
    const float angle = VectorRotateTimeAngle(localTime);
    const float ca = cosf(angle);
    const float sa = sinf(angle);
    const float pan = uTime/9.0f;
    const float roundSize = 0.5f - 0.216f*0.5f;
    const unsigned short insideColor = Pack4444(77, 77, 77, 255);

    // Precompute the x term once per column (it does not depend on y)
    static float fx[IMG_W];
    for (int x = 0; x < IMG_W; x++)
    {
        float v = ((x + 0.5f)/(float)IMG_W + pan)*divisions;
        fx[x] = (v - (float)(int)v) - 0.5f;
    }

    for (int y = 0; y < IMG_H; y++)
    {
        float fy = ((y + 0.5f)/(float)IMG_H + pan)*divisions;
        fy = (fy - (float)(int)fy) - 0.5f;
        unsigned short *row = &pixels[y*IMG_W];

        for (int x = 0; x < IMG_W; x++)
        {
            // GLSL mat2(cos, -sin, sin, cos) * v -> (cos*x + sin*y, -sin*x + cos*y)
            const float rx = ca*fx[x] + sa*fy + 0.5f;
            const float ry = -sa*fx[x] + ca*fy + 0.5f;
            const bool inside = (rx >= roundSize) && (ry >= roundSize) &&
                                ((1.0f - rx) >= roundSize) && ((1.0f - ry) >= roundSize);
            row[x] = inside? insideColor : 0;
        }
    }
}

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "raylib [shaders] example - texture rendering");

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    RenderFrame(0.0f);

    Image image = {
        .data = pixels,
        .width = IMG_W,
        .height = IMG_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4
    };
    Texture2D texture = LoadTextureFromImage(image);
    TraceLog(LOG_INFO, "TEX cubes_panning %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        const float uTime = (float)frame/60.0f;
        RenderFrame(uTime);
        UpdateTexture(texture, pixels);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexturePro(texture, (Rectangle){ 0, 0, (float)IMG_W, (float)IMG_H },
                           (Rectangle){ 0, 0, (float)SCREEN_W, (float)SCREEN_H },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawText("BACKGROUND is PAINTED and ANIMATED on CPU!", 10, 10, 20, MAROON);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i utime %.2f fps %i", frame + 1, uTime, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
