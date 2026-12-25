/*******************************************************************************************
*
*   raylib [shaders] example - color correction — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_color_correction.c (Jordi Santonja).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): color_correction.fs
*   applies contrast, brightness then saturation to the texel. The rewrite
*   applies the same three transforms on the CPU to a 320x240 canvas (5650,
*   512x256 padded = 262,144 B) and re-uploads it only when a value changes.
*   Only one source picture is decoded at a time (heap 4096). The raygui slider
*   panel is replaced by DrawText/DrawRectangle controls; the deterministic
*   schedule exercises brightness, contrast, saturation and all four pictures.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("color_correction", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define MAX_TEXTURES 4
#define CANVAS_W 320
#define CANVAS_H 240

static const char *pictureFiles[MAX_TEXTURES] = {
    "resources/parrots.png",
    "resources/cat.png",
    "resources/mandrill.png",
    "resources/fudesumi.png"
};

static Color baseCanvas[CANVAS_W*CANVAS_H];
static unsigned short outCanvas[CANVAS_W*CANVAS_H];

static inline unsigned short Pack565(int r, int g, int b)
{
    return (unsigned short)(((r >> 3) & 0x1F) | (((g >> 2) & 0x3F) << 5) | (((b >> 3) & 0x1F) << 11));
}

static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}


static void LoadPictureBase(int imageIndex)
{
    Image src = LoadImage(pictureFiles[imageIndex]);
    if (src.data == 0)
    {
        TraceLog(LOG_WARNING, "IMG load failed %s", pictureFiles[imageIndex]);
        for (int i = 0; i < CANVAS_W*CANVAS_H; i++) baseCanvas[i] = RAYWHITE;
        return;
    }

    // Fit into the 320x240 canvas keeping the aspect ratio (nearest downscale)
    int newW = src.width;
    int newH = src.height;
    if ((newW > CANVAS_W) || (newH > CANVAS_H))
    {
        const float sx = (float)CANVAS_W/(float)src.width;
        const float sy = (float)CANVAS_H/(float)src.height;
        const float s = (sx < sy)? sx : sy;
        newW = (int)(src.width*s);
        newH = (int)(src.height*s);
        if (newW < 1) newW = 1;
        if (newH < 1) newH = 1;
        ImageResizeNN(&src, newW, newH);
    }

    Color *colors = LoadImageColors(src);
    const int offX = (CANVAS_W - newW)/2;
    const int offY = (CANVAS_H - newH)/2;
    for (int y = 0; y < CANVAS_H; y++)
    {
        for (int x = 0; x < CANVAS_W; x++)
        {
            Color c = RAYWHITE;
            const int sx = x - offX;
            const int sy = y - offY;
            if ((sx >= 0) && (sx < newW) && (sy >= 0) && (sy < newH)) c = colors[sy*newW + sx];
            baseCanvas[y*CANVAS_W + x] = c;
        }
    }
    UnloadImageColors(colors);
    UnloadImage(src);

    TraceLog(LOG_INFO, "IMG %i %s %ix%i->%ix%i", imageIndex, pictureFiles[imageIndex],
             newW, newH, newW, newH);
}

static void ApplyCorrection(float contrast, float saturation, float brightness)
{
    const float c = contrast/100.0f + 1.0f;
    const float b = brightness/100.0f;
    const float s = saturation/100.0f;
    for (int i = 0; i < CANVAS_W*CANVAS_H; i++)
    {
        float r = baseCanvas[i].r/255.0f;
        float g = baseCanvas[i].g/255.0f;
        float bl = baseCanvas[i].b/255.0f;

        // Apply contrast
        r = (r - 0.5f)*c + 0.5f;
        g = (g - 0.5f)*c + 0.5f;
        bl = (bl - 0.5f)*c + 0.5f;
        // Apply brightness
        r += b; g += b; bl += b;
        // Apply saturation
        const float intensity = r*0.299f + g*0.587f + bl*0.114f;
        r = (r - intensity)*s + r;
        g = (g - intensity)*s + g;
        bl = (bl - intensity)*s + bl;

        if (r < 0.0f) r = 0.0f; else if (r > 1.0f) r = 1.0f;
        if (g < 0.0f) g = 0.0f; else if (g > 1.0f) g = 1.0f;
        if (bl < 0.0f) bl = 0.0f; else if (bl > 1.0f) bl = 1.0f;

        outCanvas[i] = Pack565((int)(r*255.0f + 0.5f), (int)(g*255.0f + 0.5f), (int)(bl*255.0f + 0.5f));
    }
}

static void DrawSlider(int x, int y, int w, const char *label, float value)
{
    const int barW = w;
    DrawRectangle(x, y, barW, 8, LIGHTGRAY);
    const int fill = (int)((value + 100.0f)*0.5f/100.0f*barW);
    DrawRectangle(x, y, fill, 8, BLUE);
    DrawRectangleLines(x, y, barW, 8, GRAY);
    DrawText(TextFormat("%s %.0f", label, value), x, y - 11, 8, DARKGRAY);
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shaders] example - color correction");

    int imageIndex = 0;
    float contrast = 0.0f;
    float saturation = 0.0f;
    float brightness = 0.0f;

    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    LoadPictureBase(imageIndex);
    ApplyCorrection(contrast, saturation, brightness);

    Image outImage = {
        .data = outCanvas,
        .width = CANVAS_W,
        .height = CANVAS_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R5G6B5
    };
    Texture2D texture = LoadTextureFromImage(outImage);
    TraceLog(LOG_INFO, "TEX color_correction %ix%i", texture.width, texture.height);

    float lastContrast = contrast;
    float lastSaturation = saturation;
    float lastBrightness = brightness;
    int lastImage = imageIndex;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Deterministic schedule (pictures 1-4, each control exercised)
        if (frame == 60) brightness = 50.0f;
        if (frame == 120) contrast = 40.0f;
        if (frame == 180) saturation = 40.0f;
        if (frame == 240) contrast = -40.0f;
        if (frame == 300) brightness = -50.0f;
        if (frame == 360) { saturation = -40.0f; imageIndex = 1; }
        if (frame == 420) { contrast = 0.0f; saturation = 0.0f; brightness = 0.0f; }
        if (frame == 480) imageIndex = 2;
        if (frame == 540) imageIndex = 3;

        // Pad overrides
        if (PspKeyDown(KEY_UP)) brightness += 0.5f;
        else if (PspKeyDown(KEY_DOWN)) brightness -= 0.5f;
        if (PspKeyDown(KEY_RIGHT)) contrast += 0.5f;
        else if (PspKeyDown(KEY_LEFT)) contrast -= 0.5f;
        if (PspKeyDown(KEY_SPACE)) saturation += 0.5f;
        if (PspKeyPressed(KEY_ENTER)) imageIndex = (imageIndex + 1)%MAX_TEXTURES;
        if (PspKeyPressed(KEY_R)) { contrast = 0.0f; saturation = 0.0f; brightness = 0.0f; }

        if (brightness > 100.0f) brightness = 100.0f;
        else if (brightness < -100.0f) brightness = -100.0f;
        if (contrast > 100.0f) contrast = 100.0f;
        else if (contrast < -100.0f) contrast = -100.0f;
        if (saturation > 100.0f) saturation = 100.0f;
        else if (saturation < -100.0f) saturation = -100.0f;

        bool dirty = false;
        if (imageIndex != lastImage)
        {
            LoadPictureBase(imageIndex);
            lastImage = imageIndex;
            dirty = true;
        }
        if ((contrast != lastContrast) || (saturation != lastSaturation) ||
            (brightness != lastBrightness)) dirty = true;
        if (dirty)
        {
            ApplyCorrection(contrast, saturation, brightness);
            UpdateTexture(texture, outCanvas);
            lastContrast = contrast;
            lastSaturation = saturation;
            lastBrightness = brightness;
        }

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexture(texture, (348 - CANVAS_W)/2, (screenHeight - CANVAS_H)/2, WHITE);

            DrawLine(348, 0, 348, screenHeight, (Color){ 218, 218, 218, 255 });
            DrawRectangle(348, 0, screenWidth - 348, screenHeight, (Color){ 232, 232, 232, 255 });

            DrawText("Color Correction", 353, 14, 12, GRAY);
            DrawText("Picture", 355, 34, 10, GRAY);
            DrawText(TextFormat("%i / %i", imageIndex + 1, MAX_TEXTURES), 420, 34, 10, MAROON);
            DrawText("1-4 change  R reset", 355, 50, 8, GRAY);

            DrawSlider(355, 86, 112, "Contrast", contrast);
            DrawSlider(355, 116, 112, "Saturation", saturation);
            DrawSlider(355, 146, 112, "Brightness", brightness);

            DrawText("UP/DOWN  brightness", 355, 184, 8, GRAY);
            DrawText("LEFT/RIGHT contrast", 355, 196, 8, GRAY);
            DrawText("SPACE  saturation", 355, 208, 8, GRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i img %i c %.0f s %.0f b %.0f fps %i", frame + 1, imageIndex, contrast, saturation, brightness, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
