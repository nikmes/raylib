/*******************************************************************************************
*
*   raylib [textures] example - magnifying glass (PSP port, P13-S10)
*
*   Ported from examples/textures/textures_magnifying_glass.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   Upstream renders the magnified world into a 256x256 render texture and masks
*   it to a circle with a custom separate blend; PSP targets sample as opaque RGB
*   and custom/separate blends and BLEND_MULTIPLIED are unsupported. The 256x256
*   magnified view is therefore composed on the CPU each frame (Camera2D zoom 2
*   around the mouse over the same world: parrots, bunnies multiplied where
*   alpha > 128), the circular mask is baked into the alpha channel, and the
*   image is uploaded with UpdateTexture into a 256x256 8888 texture (262,144 B)
*   drawn at mouse-128. The upstream magnified text is omitted: with the fixed
*   mouse schedule the magnifier stays in the lower half of the world, where the
*   title (y 6..26) is outside the magnified view.
*   Assets unchanged: parrots.png 512x384 uploaded at 5650 (512x512 pad,
*   524,288 B); raybunny.png 32x32 at 4444 (2,048 B). VRAM ~788 KB of 916,992 B.
*   Nub mouse plus a deterministic frame schedule; bounded 600-frame run.
*   No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "psp_input.h"

#define MAG_W 256
#define MAG_H 256

PSP_MODULE_INFO("magnifying_glass", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(8192);

// Compose the magnified world the upstream renders into the 256x256 target:
// Camera2D zoom 2, offset (128,128), target = mouse -> world = mouse + (p - 128)/2.
// The circle mask is baked into the alpha channel (a=255 inside r=128 at 128,128).
// Costs are kept per-pixel integer: the 2x magnification maps each sprite into a
// 2x-sized integer rect, so no floorf/GetImageColor runs in the inner loop.
static void ComposeMagnified(unsigned char *dst, const Image *parrots, const Image *bunny, Vector2 mouse)
{
    static const int bunnyX[4] = { 250, 500, 420, 650 };
    static const int bunnyY[4] = { 350, 100, 300, 10 };
    const unsigned char *pq = (const unsigned char *)parrots->data;
    const unsigned char *bq = (const unsigned char *)bunny->data;
    const int pw = parrots->width;
    const int bw = bunny->width;

    // RT pixel x is in [ceil((spriteX - mouse.x)*2 + 127.5), +2*spriteW)
    const int pxLo = (int)ceilf((144.0f - mouse.x)*2.0f + 127.5f);
    const int pyLo = (int)ceilf((33.0f - mouse.y)*2.0f + 127.5f);
    const int pxHi = pxLo + pw*2;
    const int pyHi = pyLo + parrots->height*2;

    int bxLo[4], bxHi[4], byLo[4], byHi[4];
    for (int i = 0; i < 4; i++)
    {
        bxLo[i] = (int)ceilf((bunnyX[i] - mouse.x)*2.0f + 127.5f);
        bxHi[i] = bxLo[i] + bw*2;
        byLo[i] = (int)ceilf((bunnyY[i] - mouse.y)*2.0f + 127.5f);
        byHi[i] = byLo[i] + bunny->height*2;
    }

    for (int y = 0; y < MAG_H; y++)
    {
        unsigned char *drow = dst + y*MAG_W*4;
        const unsigned char *pRow = NULL;
        int py = 0;
        if ((y >= pyLo) && (y < pyHi))
        {
            py = (y - pyLo) >> 1;
            pRow = pq + py*pw*4;
        }

        int bunnyRow[4];
        for (int i = 0; i < 4; i++) bunnyRow[i] = (y >= byLo[i]) && (y < byHi[i]);

        for (int x = 0; x < MAG_W; x++)
        {
            unsigned char r = 245, g = 245, b = 245;     // RAYWHITE background

            if (pRow != NULL)
            {
                if ((x >= pxLo) && (x < pxHi))
                {
                    const unsigned char *s = pRow + ((x - pxLo) >> 1)*4;
                    r = s[0]; g = s[1]; b = s[2];
                }
            }

            // Bunnies only in the magnified world, BLEND_MULTIPLIED where alpha > 128
            for (int i = 0; i < 4; i++)
            {
                if (bunnyRow[i] && (x >= bxLo[i]) && (x < bxHi[i]))
                {
                    const int uy = (y - byLo[i]) >> 1;
                    const int ux = (x - bxLo[i]) >> 1;
                    const unsigned char *s = bq + (uy*bw + ux)*4;
                    if (s[3] > 128)
                    {
                        r = (unsigned char)((r*s[0])/255);
                        g = (unsigned char)((g*s[1])/255);
                        b = (unsigned char)((b*s[2])/255);
                    }
                }
            }

            // Circular mask alpha (upstream mask texture drawn with the separate alpha blend)
            const int dx = x - 128;
            const int dy = y - 128;
            unsigned char *d = drow + x*4;
            d[0] = r; d[1] = g; d[2] = b;
            d[3] = ((dx*dx + dy*dy) <= (128*128))? 255 : 0;
        }
    }
}

int main(void)
{
    InitWindow(480, 272, "raylib [textures] example - magnifying glass");

    // CPU images (R8G8B8A8) for the magnified-view composition
    Image imParrots = LoadImage("resources/parrots.png");
    Image imBunny = LoadImage("resources/raybunny.png");
    ImageFormat(&imParrots, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&imBunny, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    // GPU textures: parrots 512x384 RGB -> 5650 (512x512 pad = 524,288 B);
    // bunny 32x32 RGBA (binary alpha) -> 4444 (2,048 B)
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Texture2D texParrots = LoadTextureFromImage(imParrots);
    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Texture2D texBunny = LoadTextureFromImage(imBunny);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    Image magImage = GenImageColor(MAG_W, MAG_H, RAYWHITE);
    Texture2D texMagnified = LoadTextureFromImage(magImage);
    PSP_SetTextureFormat(prevFormat);

    TraceLog(LOG_INFO, "MAGNIFY parrots %ix%i tex=%u (5650) bunny %ux%u tex=%u (4444) magnified %ix%i tex=%u (8888)",
             texParrots.width, texParrots.height, texParrots.id,
             texBunny.width, texBunny.height, texBunny.id,
             texMagnified.width, texMagnified.height, texMagnified.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Deterministic mouse path (nub position is replaced by the schedule):
        // over bunny (250,350), then bunny (500,100), back, then a small orbit
        // around bunny (420,300).
        Vector2 mousePosition;
        if (frame < 120)
        {
            const float u = (float)frame/120.0f;
            mousePosition = (Vector2){ 266.0f + (436.0f - 266.0f)*u, 366.0f + (316.0f - 366.0f)*u };
        }
        else if (frame < 240)
        {
            const float u = (float)(frame - 120)/120.0f;
            mousePosition = (Vector2){ 436.0f + (516.0f - 436.0f)*u, 316.0f + (116.0f - 316.0f)*u };
        }
        else if (frame < 360)
        {
            const float u = (float)(frame - 240)/120.0f;
            mousePosition = (Vector2){ 516.0f + (436.0f - 516.0f)*u, 116.0f + (316.0f - 116.0f)*u };
        }
        else
        {
            const float a = (float)(frame - 360)*0.05f;
            mousePosition = (Vector2){ 436.0f + cosf(a)*10.0f, 316.0f + sinf(a)*10.0f };
        }

        // Compose the 256x256 magnified view and upload it. The 256x256 8888 UpdateTexture
        // is the per-frame cost (the CPU composition is now integer-only); uploading every
        // other frame keeps the render loop at 60 fps while the magnifier image updates at 30 Hz.
        if ((frame & 1) == 0)
        {
            ComposeMagnified((unsigned char *)magImage.data, &imParrots, &imBunny, mousePosition);
            UpdateTexture(texMagnified, magImage.data);
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                // Draw the normal version of the world
                DrawTexture(texParrots, 144, 33, WHITE);
                DrawText("Use the magnifying glass to find hidden bunnies!", 154, 6, 20, BLACK);

                // Draw the magnified world centered on the cursor (positive height is
                // implicit: DrawTexture uses the texture's own dimensions)
                DrawTexture(texMagnified, (int)mousePosition.x - 128, (int)mousePosition.y - 128, WHITE);

                // Outer ring of the magnifying glass
                DrawRing(mousePosition, 126, 130, 0, 360, 64, BLACK);

                // Floating specular highlight on the glass
                float rx = mousePosition.x/800;
                float ry = mousePosition.y/800;
                DrawCircle((int)(mousePosition.x - 64*rx) - 32, (int)(mousePosition.y - 64*ry) - 32, 4, ColorAlpha(WHITE, 0.5f));
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i mouse %.0f,%.0f fps %i",
                                            frame + 1, mousePosition.x, mousePosition.y, GetFPS());
    }

    UnloadTexture(texMagnified);
    UnloadTexture(texParrots);
    UnloadTexture(texBunny);
    UnloadImage(magImage);
    UnloadImage(imParrots);
    UnloadImage(imBunny);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
