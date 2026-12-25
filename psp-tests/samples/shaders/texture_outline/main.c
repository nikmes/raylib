/*******************************************************************************************
*
*   raylib [shaders] example - texture outline — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_texture_outline.c (Serenity Skiff).
*   PSP adaptation: 480x272 window with the upstream 800x450 virtual frame,
*   bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): outline.fs samples the
*   four corner alphas at +/-outlineSize texels and mixes black -> outlineColor
*   -> texel. The rewrite performs exactly that on the CPU into a 384x512 RGBA
*   image and uploads it as one texture (512x512 padded, 4444 = 524,288 B).
*   The wheel input (LEFT-face UP / psp_input schedule at frame 90) raises the
*   outline size from 2 to 3 px and the image is recomputed.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("texture_outline", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

static unsigned short outPacked[384*512];

// Pack 4444 in the GE layout the driver's packRGBA uses: A B G R nibbles (R low).
static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}

static void BuildOutlineImage(const Color *src, int w, int h, int outlineSize, unsigned short *dst)
{
    const int s = outlineSize;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const Color texel = src[y*w + x];

            // corners.x = (+s,+s), y = (+s,-s), z = (-s,+s), w = (-s,-s) in texel space
            const int xp = (x + s < w)? x + s : w - 1;
            const int xm = (x - s >= 0)? x - s : 0;
            const int yp = (y + s < h)? y + s : h - 1;
            const int ym = (y - s >= 0)? y - s : 0;

            const float cx = src[yp*w + xp].a;
            const float cy = src[ym*w + xp].a;
            const float cz = src[yp*w + xm].a;
            const float cw = src[ym*w + xm].a;
            float outline = (cx + cy + cz + cw)/255.0f;
            if (outline > 1.0f) outline = 1.0f;

            // vec4 color = mix(vec4(0), outlineColor(RED), outline)
            const float cr = outline;
            const float ca = outline;

            // gl_FragColor = mix(color, texel, texel.a)
            const float t = texel.a/255.0f;
            const float r = cr*(1.0f - t) + (texel.r/255.0f)*t;
            const float g = 0.0f*(1.0f - t) + (texel.g/255.0f)*t;
            const float b = 0.0f*(1.0f - t) + (texel.b/255.0f)*t;
            const float a = ca*(1.0f - t) + t;

            dst[y*w + x] = Pack4444((int)(r*255.0f + 0.5f), (int)(g*255.0f + 0.5f),
                                    (int)(b*255.0f + 0.5f), (int)(a*255.0f + 0.5f));
        }
    }
}

int main(void)
{
    const int screenWidth = 800;

    InitWindow(480, 272, "raylib [shaders] example - texture outline");

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Image image = LoadImage("resources/fudesumi.png");
    const int tw = image.width;
    const int th = image.height;
    TraceLog(LOG_INFO, "TEX fudesumi %ix%i", tw, th);

    int outlineSize = 2;

    // Keep only the source colours on the heap (786 KB); the packed 4444 output
    // lives in BSS (393 KB) and the Image is released before the texture shadow
    // is allocated, so the 4 MB newlib heap holds one full copy plus the shadow.
    Color *srcColors = LoadImageColors(image);
    UnloadImage(image);
    BuildOutlineImage(srcColors, tw, th, outlineSize, outPacked);
    Image outImage = {
        .data = outPacked,
        .width = tw,
        .height = th,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4
    };
    Texture2D texture = LoadTextureFromImage(outImage);
    TraceLog(LOG_INFO, "TEX outline %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        const int wheel = (int)PspMouseWheel();
        if (wheel != 0)
        {
            outlineSize += wheel;
            if (outlineSize < 1) outlineSize = 1;
            TraceLog(LOG_INFO, "OUTLINE size %i", outlineSize);

            // Rebuild in place for the new outline size (no allocation)
            BuildOutlineImage(srcColors, tw, th, outlineSize, outPacked);
            UpdateTexture(texture, outPacked);
        }

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            DrawTexture(texture, screenWidth/2 - texture.width/2, -30, WHITE);

            DrawText("Shader-based\ntexture\noutline", 10, 10, 20, GRAY);
            DrawText("Scroll mouse wheel to\nchange outline size", 10, 72, 20, GRAY);
            DrawText(TextFormat("Outline size: %i px", outlineSize), 10, 120, 20, MAROON);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
