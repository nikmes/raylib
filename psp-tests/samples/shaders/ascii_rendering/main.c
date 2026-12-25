/*******************************************************************************************
*
*   raylib [shaders] example - ascii rendering — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_ascii_rendering.c (Maicon Santana).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): ascii.fs groups the
*   scene into fontSize x fontSize cells, picks a 5x5 bitmap glyph from the
*   cell's luminance and draws the cell colour only where the glyph bit is set.
*   The rewrite evaluates that on the CPU every frame into a 480x272 RGB image
*   (5650, 524,288 B) and uploads it. Font size is 7 px (69x39 cells): at 5 px
*   only 3 of the 5 glyph columns fall inside the cell (the shader's
*   floor(p*-4+2.5) mapping), so 7 px is the smallest cell that shows the whole
*   5x5 glyph. The scene is composed on the fly: fudesumi scaled to 230x307 at
*   (300,-18) and the 38x38 raysan square moving 0.6 px/frame between x=24 and
*   x=120 at y=135 (upstream 800x450 positions x 0.6). Black top bar + text.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("ascii_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define SCREEN_W 480
#define SCREEN_H 272
#define CELL 7
#define FONT_SIZE 7.0f

static Color *fude;
static int fudeW, fudeH;
static Color *raysan;
static int raysanW, raysanH;
static unsigned short outPixels[SCREEN_W*SCREEN_H];

static inline unsigned short Pack565(int r, int g, int b)
{
    return (unsigned short)(((r >> 3) & 0x1F) | (((g >> 2) & 0x3F) << 5) | (((b >> 3) & 0x1F) << 11));
}

static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}


static inline Color SampleImage(const Color *img, int w, int h, float u, float v)
{
    int x = (int)(u*(float)w);
    int y = (int)(v*(float)h);
    if (x < 0) x = 0; else if (x >= w) x = w - 1;
    if (y < 0) y = 0; else if (y >= h) y = h - 1;
    return img[y*w + x];
}

// Scene sampled in 480x272 screen coordinates (matches the upstream render texture)
static inline Color SampleScene(int sx, int sy, int circleX)
{
    Color c = WHITE;

    // fudesumi at (300,-18), 230x307
    if ((sx >= 300) && (sx < 300 + 230) && (sy >= -18) && (sy < -18 + 307))
    {
        const float u = (float)(sx - 300)/230.0f;
        const float v = (float)(sy + 18)/307.0f;
        c = SampleImage(fude, fudeW, fudeH, u, v);
    }

    // raysan at (circleX,135), 38x38
    if ((sx >= circleX) && (sx < circleX + 38) && (sy >= 135) && (sy < 135 + 38))
    {
        const float u = (float)(sx - circleX)/38.0f;
        const float v = (float)(sy - 135)/38.0f;
        c = SampleImage(raysan, raysanW, raysanH, u, v);
    }

    return c;
}

// Bitmap glyph selection (ascii.fs): 8 luminance thresholds -> 5x5 bitmaps.
// The shader maps a cell pixel through floor(p*-4+2.5) / floor(p*4+2.5); for
// CELL=7 all five glyph columns/rows are visible (CELL=5 shows only 3 of 5).
static const int glyphN[8] = {
    4096, 65600, 18725316, 15255086, 13121101, 15252014, 13195790, 11512810
};
static int gxMap[CELL];
static int gyMap[CELL];

static void InitGlyphMaps(void)
{
    for (int d = 0; d < CELL; d++)
    {
        const float local = ((float)d + 0.5f)/(float)CELL;
        const float p = local*2.0f - 1.0f;
        gxMap[d] = (int)floorf(p*-4.0f + 2.5f);
        gyMap[d] = (int)floorf(p*4.0f + 2.5f);
    }
}

static void RenderAscii(float seconds, int circleX)
{
    (void)seconds;
    const int cellsX = (SCREEN_W + CELL - 1)/CELL;
    const int cellsY = (SCREEN_H + CELL - 1)/CELL;

    for (int cy = 0; cy < cellsY; cy++)
    {
        for (int cx = 0; cx < cellsX; cx++)
        {
            const Color cellColor = SampleScene(cx*CELL, cy*CELL, circleX);
            const float gray = (cellColor.r*0.2126f + cellColor.g*0.7152f + cellColor.b*0.0722f)/255.0f;

            int gi = 0;
            if (gray > 0.2f) gi = 1;
            if (gray > 0.3f) gi = 2;
            if (gray > 0.4f) gi = 3;
            if (gray > 0.5f) gi = 4;
            if (gray > 0.6f) gi = 5;
            if (gray > 0.7f) gi = 6;
            if (gray > 0.8f) gi = 7;

            const int n = glyphN[gi];
            const unsigned short col = Pack565(cellColor.r, cellColor.g, cellColor.b);
            const int baseY = cy*CELL;
            const int baseX = cx*CELL;

            for (int py = 0; py < CELL; py++)
            {
                const int y = baseY + py;
                if (y >= SCREEN_H) break;
                const int gy = gyMap[py];
                unsigned short *row = &outPixels[y*SCREEN_W + baseX];
                const int maxDx = (baseX + CELL <= SCREEN_W)? CELL : (SCREEN_W - baseX);
                for (int px = 0; px < maxDx; px++)
                {
                    unsigned short c = 0;
                    if ((gy >= 0) && (gy <= 4))
                    {
                        const int gx = gxMap[px];
                        if ((gx >= 0) && (gx <= 4) && ((n >> (gx + 5*gy)) & 1)) c = col;
                    }
                    row[px] = c;
                }
            }
        }
    }
}

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "raylib [shaders] example - ascii rendering");

    InitGlyphMaps();

    Image imgFude = LoadImage("resources/fudesumi.png");
    fudeW = imgFude.width; fudeH = imgFude.height;
    fude = LoadImageColors(imgFude);
    UnloadImage(imgFude);
    Image imgRaysan = LoadImage("resources/raysan.png");
    raysanW = imgRaysan.width; raysanH = imgRaysan.height;
    raysan = LoadImageColors(imgRaysan);
    UnloadImage(imgRaysan);
    TraceLog(LOG_INFO, "IMG fudesumi %ix%i raysan %ix%i", fudeW, fudeH, raysanW, raysanH);

    PSP_SetTextureFormat(PSP_TEXTURE_5650);

    float circlePosX = 24.0f;
    float circleSpeed = 0.6f;
    RenderAscii(0.0f, (int)circlePosX);

    Image outImage = {
        .data = outPixels,
        .width = SCREEN_W,
        .height = SCREEN_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R5G6B5
    };
    Texture2D texture = LoadTextureFromImage(outImage);
    TraceLog(LOG_INFO, "TEX ascii %ix%i fontSize %.0f", texture.width, texture.height, FONT_SIZE);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Move the raysan square (upstream: +1 px/frame at 800x450, 0.6 here)
        circlePosX += circleSpeed;
        if ((circlePosX > 120.0f) || (circlePosX < 24.0f))
        {
            circleSpeed *= -1.0f;
            circlePosX += circleSpeed;
        }
        const int circleX = (int)circlePosX;

        const double ts = GetTime();
        RenderAscii((float)frame/60.0f, circleX);
        const double ms = (GetTime() - ts)*1000.0;
        UpdateTexture(texture, outPixels);

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexture(texture, 0, 0, WHITE);

            DrawRectangle(0, 0, SCREEN_W, 36, BLACK);
            DrawText("Ascii effect - FontSize: 7 - [Left] -1 [Right] +1 ", 90, 13, 10, LIGHTGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i circleX %i cpu %.1f ms fps %i", frame + 1, circleX, ms, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
