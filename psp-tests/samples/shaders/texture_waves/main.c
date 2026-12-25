/*******************************************************************************************
*
*   raylib [shaders] example - texture waves — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_texture_waves.c (Anata).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): wave.fs offsets the
*   sampled texture coordinate by a sine/cosine of the other axis and time.
*   The rewrite samples the same formula at the vertices of a 16x12 grid per
*   tile (two 320x240 tiles side by side, as the upstream draws the 640x480
*   space.png twice) through rlBegin(RL_QUADS) with the texture bound. The
*   offset is linear inside each 20x20 px cell; the shader's per-fragment
*   offset is curved, so the wave is a piecewise-linear approximation.
*   Resource: space.png transformed to 320x240 (5650, 512x256 padded =
*   262,144 B) in this sample's resources/ directory.
*   Deterministic time: seconds = frame/60 (upstream accumulates GetFrameTime).
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("texture_waves", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCREEN_W 480
#define SCREEN_H 272
#define TEX_W 320
#define TEX_H 240
#define GRID_X 16
#define GRID_Y 12

static inline void WaveUV(float u, float v, float seconds, float *ou, float *ov)
{
    // wave.fs: pixelWidth = 1/size.x, pixelHeight = 1/size.y, aspect = ph/pw
    // freqX/(pixelWidth*750) = freqY*aspect/(pixelHeight*750) = 16 for 480x272
    const float freq = 16.0f;
    *ou = u + cosf(v*freq + seconds*8.0f)*(5.0f/SCREEN_W);
    *ov = v + sinf(u*freq + seconds*8.0f)*(5.0f/SCREEN_H);
}

static void DrawTile(const Texture2D *texture, float tileX, float seconds)
{
    for (int gy = 0; gy < GRID_Y; gy++)
    {
        const float v0 = (float)gy/GRID_Y;
        const float v1 = (float)(gy + 1)/GRID_Y;
        const float y0 = (float)gy*TEX_H/GRID_Y;
        const float y1 = (float)(gy + 1)*TEX_H/GRID_Y;
        for (int gx = 0; gx < GRID_X; gx++)
        {
            const float u0 = (float)gx/GRID_X;
            const float u1 = (float)(gx + 1)/GRID_X;
            const float x0 = tileX + (float)gx*TEX_W/GRID_X;
            const float x1 = tileX + (float)(gx + 1)*TEX_W/GRID_X;

            // Quad order TL, BL, BR, TR (same winding as raylib's 2D quads; the
            // batch emits (q0,q1,q2),(q0,q2,q3) and 2D culling is on).
            float tu, tv;
            rlColor4ub(255, 255, 255, 255);
            WaveUV(u0, v0, seconds, &tu, &tv);
            rlTexCoord2f(tu, tv); rlVertex2f(x0, y0);
            WaveUV(u0, v1, seconds, &tu, &tv);
            rlTexCoord2f(tu, tv); rlVertex2f(x0, y1);
            WaveUV(u1, v1, seconds, &tu, &tv);
            rlTexCoord2f(tu, tv); rlVertex2f(x1, y1);
            WaveUV(u1, v0, seconds, &tu, &tv);
            rlTexCoord2f(tu, tv); rlVertex2f(x1, y0);
        }
    }
}

int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "raylib [shaders] example - texture waves");

    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Texture2D texture = LoadTexture("resources/space_320x240.png");
    TraceLog(LOG_INFO, "TEX space %ix%i", texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        const float seconds = (float)frame/60.0f;

        BeginDrawing();

            ClearBackground(RAYWHITE);

            rlSetTexture(texture.id);
            rlBegin(RL_QUADS);
                DrawTile(&texture, 0.0f, seconds);
                DrawTile(&texture, (float)TEX_W, seconds);
            rlEnd();
            rlSetTexture(0);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i seconds %.2f fps %i", frame + 1, seconds, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
