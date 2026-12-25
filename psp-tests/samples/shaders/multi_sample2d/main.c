/*******************************************************************************************
*
*   raylib [shaders] example - multi sample2d — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_multi_sample2d.c (Ramon Santamaria).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): color_mix.fs mixes a
*   red texture and a blue texture with smoothstep(divider-0.1, divider+0.1, u).
*   The rewrite computes that mix on the CPU into a 480x272 image (5650,
*   524,288 B) and re-uploads it when divider changes. A deterministic sweep
*   moves divider from 0.5 to 0.75 over frames 60..109; the pad left/right
*   buttons still adjust it.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("multi_sample2d", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

static float SmoothStep(float edge0, float edge1, float x)
{
    float t = (x - edge0)/(edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t*t*(3.0f - 2.0f*t);
}

static unsigned short pixels[480*272];

// Packed 5650 in the GE layout (R low 5, G 6, B high 5): the driver's
// UpdateTexture fast path copies a packed source directly, while its RGBA8
// conversion path swaps R and B.
static inline unsigned short Pack565(int r, int g, int b)
{
    return (unsigned short)(((r >> 3) & 0x1F) | (((g >> 2) & 0x3F) << 5) | (((b >> 3) & 0x1F) << 11));
}

static void BuildMixImage(unsigned short *pixels, int w, int h, float divider)
{
    for (int x = 0; x < w; x++)
    {
        const float u = (x + 0.5f)/(float)w;
        const float t = SmoothStep(divider - 0.1f, divider + 0.1f, u);
        const unsigned short p = Pack565((int)(255.0f*(1.0f - t) + 0.5f), 0, (int)(255.0f*t + 0.5f));
        for (int y = 0; y < h; y++) pixels[y*w + x] = p;
    }
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - multi sample2d");

    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    float dividerValue = 0.5f;
    BuildMixImage(pixels, screenWidth, screenHeight, dividerValue);

    Image image = {
        .data = pixels,
        .width = screenWidth,
        .height = screenHeight,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R5G6B5
    };
    Texture2D texture = LoadTextureFromImage(image);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        const float oldDivider = dividerValue;
        if (PspKeyDown(KEY_RIGHT) || ((frame >= 60) && (frame < 110))) dividerValue += 0.005f;
        else if (PspKeyDown(KEY_LEFT)) dividerValue -= 0.005f;

        if (dividerValue < 0.0f) dividerValue = 0.0f;
        else if (dividerValue > 1.0f) dividerValue = 1.0f;

        if (dividerValue != oldDivider)
        {
            BuildMixImage(pixels, screenWidth, screenHeight, dividerValue);
            UpdateTexture(texture, pixels);
        }

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexture(texture, 0, 0, WHITE);

            DrawText("Use KEY_LEFT/KEY_RIGHT to move texture mixing in shader!", 10, 248, 10, RAYWHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i divider %.3f fps %i", frame + 1, dividerValue, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
