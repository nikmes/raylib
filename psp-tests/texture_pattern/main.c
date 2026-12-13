/*
 * texture_pattern - sprint 012 T1: one capture that separates "wrong texel" from
 * "wrong alpha" from "wrong blend".
 *
 * Three hypothesis-driven runs failed to explain why pspgu's sprites differ from pspGL's.
 * This draws textures whose contents are known, so a wrong texel is a wrong COLOUR in a
 * known place rather than a vague impression:
 *
 *   1. a 4x4 texture, four 2x2 quadrants: red, green, blue, and fully transparent,
 *      drawn 16x at (40,40)  -> texel order, corner mapping and alpha in one sprite
 *   2. a 33x17 checkerboard (not a power of two) drawn 3x at (240,40)
 *                          -> the padded stride path: wrong tbw shows as diagonal shear
 *   3. a 32x32 half-red/half-transparent sprite at (40,140)
 *                          -> alpha per texel, no tint, straight 1:1
 *
 * Everything is drawn twice and the app sleeps, so a capture after DONE shows a settled
 * frame. Compare the two drivers' captures pixel by pixel.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

#include "raylib.h"

PSP_MODULE_INFO("texture_pattern", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define FRAMES 2

static Texture2D makeQuadrantTexture(void)
{
    Image img = GenImageColor(4, 4, BLANK);
    Color *px = (Color *)img.data;              // RGBA8888: one Color per pixel

    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 4; x++)
        {
            Color c;
            if ((x < 2) && (y < 2))      c = (Color){ 255,   0,   0, 255 };   // TL red
            else if ((x >= 2) && (y < 2)) c = (Color){   0, 255,   0, 255 };   // TR green
            else if ((x < 2) && (y >= 2)) c = (Color){   0,   0, 255, 255 };   // BL blue
            else                          c = (Color){   0,   0,   0,   0 };   // BR transparent
            px[y*4 + x] = c;
        }
    }

    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);

    return t;
}

static Texture2D makeCheckerTexture(void)
{
    // 33x17: not a power of two, so the padded stride path is exercised
    Image img = GenImageColor(33, 17, BLANK);
    Color *px = (Color *)img.data;

    for (int y = 0; y < 17; y++)
    {
        for (int x = 0; x < 33; x++)
        {
            px[y*33 + x] = ((x + y) & 1)? (Color){ 255, 255,   0, 255 }
                                        : (Color){   0, 128, 255, 255 };
        }
    }

    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);

    return t;
}

static Texture2D makeHalfAlphaTexture(void)
{
    Image img = GenImageColor(32, 32, BLANK);
    Color *px = (Color *)img.data;

    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 32; x++)
        {
            px[y*32 + x] = (x < 16)? (Color){ 255, 255, 255, 255 }
                                   : (Color){ 255,   0,   0, 128 };   // half alpha on the right
        }
    }

    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);

    return t;
}

#ifdef UPLOAD_PROBE
// Sprint 015 T4: time a 256x256 RGBA upload with the image pre-built, so the timed
// region is LoadTextureFromImage (driver glTexImage2D) + UnloadTexture, not PNG decode.
static int cmpDouble(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void uploadArm(const char *name, int format, float *median_out)
{
    double load[30], del[30];

    PSP_SetTextureFormat(format);

    for (int i = 0; i < 30; i++)
    {
        Image img = GenImageColor(256, 256, (Color){ 90, 140, 200, 255 });
        double a = GetTime();
        Texture2D tx = LoadTextureFromImage(img);
        double b = GetTime();
        UnloadTexture(tx);
        double c = GetTime();
        load[i] = b - a;
        del[i] = c - b;
        UnloadImage(img);
    }

    // P10-S42 T0: the first upload in a process is not the steady state (load_path's
    // single upload reads ~35 ms against this probe's ~17 ms median), so report it.
    double first = load[0];

    qsort(load, 30, sizeof(double), cmpDouble);
    qsort(del, 30, sizeof(double), cmpDouble);
    TraceLog(LOG_WARNING, "UPLOAD %s 256x256 RGBA load=%.3f unload=%.3f total=%.3f ms (median, first=%.3f min=%.3f)",
             name, (float)(load[15]*1000.0), (float)(del[15]*1000.0),
             (float)((load[15] + del[15])*1000.0), (float)(first*1000.0), (float)(load[0]*1000.0));
    *median_out = (float)(load[15]*1000.0);
}

static void runUploadProbe(void)
{
    float m8888 = 0.0f, m5650 = 0.0f;

    uploadArm("8888", PSP_TEXTURE_8888, &m8888);
    uploadArm("5650", PSP_TEXTURE_5650, &m5650);

    PSP_SetTextureFormat(PSP_TEXTURE_8888);

    // A quarter-size arm tells a fixed cost (sync, allocation) from a per-texel one.
    {
        double t[30];
        for (int i = 0; i < 30; i++)
        {
            Image img = GenImageColor(64, 64, (Color){ 90, 140, 200, 255 });
            double a = GetTime();
            Texture2D tx = LoadTextureFromImage(img);
            UnloadTexture(tx);
            t[i] = GetTime() - a;
            UnloadImage(img);
        }
        qsort(t, 30, sizeof(double), cmpDouble);
        TraceLog(LOG_WARNING, "UPLOAD 64x64 8888 total=%.3f ms (median)", (float)(t[15]*1000.0));
    }

    TraceLog(LOG_WARNING, "UPLOAD SPLIT 8888=%.3f 5650=%.3f delta=%.3f ms",
             m8888, m5650, m8888 - m5650);
}
#endif

int main(int argc, char **argv)
{
    InitWindow(480, 272, "texture_pattern");
    SetTargetFPS(0);

#ifdef UPLOAD_PROBE
    runUploadProbe();
#endif

    Texture2D quadrants = makeQuadrantTexture();
    Texture2D checker = makeCheckerTexture();
    Texture2D halfAlpha = makeHalfAlphaTexture();

    Texture2D texRGB = { 0 };

#ifdef TEXFMT_PROBE
    // Sprint 015 T2: a 32x32 GL_RGB source. No alpha, so PSP_GU_TEXFMT=auto can choose
    // 5650 and the driver's log shows the PSM and bytes. It is drawn at (400,220): a
    // red/blue swap in that square is the 5650 bit-order test.
    {
        Image rgb = GenImageColor(32, 32, (Color){ 200, 40, 90, 255 });
        ImageFormat(&rgb, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        texRGB = LoadTextureFromImage(rgb);
        UnloadImage(rgb);
        TraceLog(LOG_INFO, "TEXFMT probe id=%u %ix%i format=%i",
                 texRGB.id, texRGB.width, texRGB.height, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    }
#endif

    TraceLog(LOG_INFO, "PATTERN textures: quadrant=%u checker=%u half=%u", quadrants.id, checker.id, halfAlpha.id);
#ifdef PATTERN_NPOT
    TraceLog(LOG_INFO, "PATTERN NPOT=1: 33x17 checkerboard IS in the scene");
#endif

    for (int frame = 0; frame < FRAMES; frame++)
    {
        BeginDrawing();
            ClearBackground((Color){ 32, 32, 32, 255 });        // dark grey: stands out from every quadrant

            // 1. four quadrants, 16x
            DrawTexturePro(quadrants, (Rectangle){ 0, 0, 4, 4 }, (Rectangle){ 40, 30, 64, 64 },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

#ifdef PATTERN_NPOT
            // 2. non-power-of-two checkerboard, 3x. OFF by default: pspGL HANGS on this
            // texture (see the sprint log), so it cannot be part of a comparison scene.
            // Our driver may well handle it - that would be a capability pspGL lacks, but
            // it has to be measured on its own, not mixed into the parity test.
            DrawTexturePro(checker, (Rectangle){ 0, 0, 33, 17 }, (Rectangle){ 160, 30, 99, 51 },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);
#endif

            // 3. alpha per texel, 1:1
            DrawTexturePro(halfAlpha, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ 320, 30, 32, 32 },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

#ifdef TEXFMT_PROBE
            // 4. 32x32 GL_RGB: the 5650 bit-order test. Expected ~ (200,40,88), not (88,40,200).
            DrawTexture(texRGB, 400, 220, WHITE);
#endif

        EndDrawing();
    }

    TraceLog(LOG_INFO, "DONE frames %i", FRAMES);
    sceKernelSleepThread();

    return 0;
}
