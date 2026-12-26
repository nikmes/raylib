/*******************************************************************************************
*
*   psp_2d_jungle_run - infinite 2D side-scrolling jungle runner with parallax layers.
*
*   Written for this port (native PSPGU 2D path). Everything is generated procedurally:
*     - one 256x128 RGBA atlas (pixel-art runner frames, obstacles, bananas, clouds,
*       mountain/hill/jungle/near-tree tiles, ground tile, foreground fronds, ground deco)
*       built at boot from code - no external assets
*     - six parallax layers driven by Camera2D (zoom 2, virtual 240x136 canvas): two cloud
*       bands, far mountains 0.14, mid hills 0.27, jungle silhouette 0.45, near trees 0.65,
*       gameplay/ground 1.0, foreground fronds 1.35
*     - an endless world streamed ahead from a deterministic hash per spawn step (obstacle
*       types rock/log/stump/bush, occasional pairs, banana arcs over obstacles); ground
*       details (tufts, flowers, pebbles) and foreground bushes are hashed per world chunk,
*       so the layout is unbounded and identical on every run
*     - auto-running explorer: jump with X or D-pad up, collision, crash screen with
*       auto-restart after a pause (or X to retry immediately), score = distance + bananas
*
*   Build:
*       make                 600-frame capture run (deterministic frame-indexed simulation)
*       make FRAMES=0        play until power-off
*       make VSYNC=0         uncapped
*       make CLOCK=333       raise a PSP-1000 (Lane A) to 333/166 MHz
*       make DEBUG_FLAGS="-DAUTOPILOT"  scripted jump bot (AUTODBG log every 120 frames)
*
*   Controls:
*       X (cross) / D-pad up   jump; restart after a crash
*       START                  restart after a crash
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#include "raylib.h"
#include "psp_counters.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_2d_jungle_run", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif

#define VW 240
#define VH 136
#define S  2

#define GROUND_Y  104.0f
#define PLAYER_X  38.0f
#define GRAV      900.0f
#define JUMP_V    230.0f
#define SPEED_MIN 80.0f
#define SPEED_MAX 158.0f

#define OBST_MAX 24
#define COIN_MAX 48
#define FX_MAX   32
#define ATLW 256
#define ATLH 128

static inline float clampf(float x, float a, float b) { return (x < a)? a : ((x > b)? b : x); }
static inline float minf(float a, float b) { return (a < b)? a : b; }
static inline float maxf(float a, float b) { return (a > b)? a : b; }

static inline unsigned int hash32(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static inline float hf(unsigned int a, unsigned int b)
{
    return (float)(hash32(a*2654435761u + b*2246822519u) & 0xFFFFFFu)/16777215.0f;
}

static inline Color mixc(Color a, Color b, float t)
{
    t = clampf(t, 0.0f, 1.0f);
    return (Color){
        (unsigned char)((float)a.r + ((float)b.r - (float)a.r)*t),
        (unsigned char)((float)a.g + ((float)b.g - (float)a.g)*t),
        (unsigned char)((float)a.b + ((float)b.b - (float)a.b)*t),
        (unsigned char)((float)a.a + ((float)b.a - (float)a.a)*t)
    };
}

/* ------------------------------------------------------------------------------------------
 * Procedural atlas (image pixels are logical pixels; Camera2D zoom 2 maps them to 480x272)
 * ---------------------------------------------------------------------------------------- */

static Image atlasImg;
static Texture2D atlas;

static void apx(int x, int y, Color c)
{
    if ((x < 0) || (y < 0) || (x >= ATLW) || (y >= ATLH) || (c.a == 0)) return;
    ImageDrawPixel(&atlasImg, x, y, c);
}

static void arect(int x, int y, int w, int h, Color c)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) apx(x + i, y + j, c);
}

static void aellipse(int cx, int cy, int rx, int ry, Color c, float soft)
{
    if ((rx <= 0) || (ry <= 0)) return;
    for (int j = -ry; j <= ry; j++)
        for (int i = -rx; i <= rx; i++)
        {
            float q = (float)(i*i)/(float)(rx*rx) + (float)(j*j)/(float)(ry*ry);
            if (q > 1.0f) continue;
            Color p = c;
            if ((soft > 0.0f) && (q > (1.0f - soft))) p.a = (unsigned char)((float)c.a*(0.55f + 0.45f*(1.0f - q)/soft));
            apx(cx + i, cy + j, p);
        }
}

/* ---- runner sprite: 12x16 frames (run 0-3, jump, dead) ---- */
static void genPlayerFrame(int ox, int oy, int frame)
{
    const Color skin   = { 226, 176, 122, 255 };
    const Color skinD  = { 190, 140, 94, 255 };
    const Color hat    = { 156, 104, 56, 255 };
    const Color hatD   = { 104, 66, 34, 255 };
    const Color shirt  = { 202, 74, 46, 255 };
    const Color shirtD = { 150, 48, 28, 255 };
    const Color pants  = { 58, 68, 86, 255 };
    const Color boot   = { 48, 36, 28, 255 };
    const Color pack   = { 122, 86, 46, 255 };
    const Color eye    = { 28, 22, 18, 255 };

    // backpack + torso
    arect(ox + 2, oy + 7, 2, 4, pack);
    apx(ox + 2, oy + 7, hatD);
    arect(ox + 4, oy + 8, 4, 4, shirt);
    arect(ox + 4, oy + 11, 4, 1, shirtD);
    // head + hat
    arect(ox + 4, oy + 4, 4, 3, skin);
    apx(ox + 7, oy + 5, eye);
    arect(ox + 4, oy + 1, 4, 2, hat);
    arect(ox + 2, oy + 3, 8, 1, hatD);
    apx(ox + 4, oy + 1, hatD);

    switch (frame)
    {
        case 0:
            arect(ox + 4, oy + 12, 2, 2, pants); arect(ox + 4, oy + 14, 2, 2, boot);
            arect(ox + 7, oy + 12, 2, 1, pants); arect(ox + 8, oy + 13, 2, 2, boot);
            arect(ox + 1, oy + 8, 2, 2, skin);  arect(ox + 8, oy + 9, 2, 2, shirtD);
            break;
        case 1:
            arect(ox + 4, oy + 12, 2, 3, pants); arect(ox + 4, oy + 15, 2, 1, boot);
            arect(ox + 6, oy + 12, 2, 3, pants); arect(ox + 6, oy + 15, 2, 1, boot);
            arect(ox + 1, oy + 9, 2, 2, shirtD); arect(ox + 8, oy + 9, 2, 2, skin);
            break;
        case 2:
            arect(ox + 3, oy + 12, 2, 1, pants); arect(ox + 2, oy + 13, 2, 2, boot);
            arect(ox + 7, oy + 12, 2, 2, pants); arect(ox + 7, oy + 14, 2, 2, boot);
            arect(ox + 1, oy + 8, 2, 2, shirtD); arect(ox + 8, oy + 10, 2, 2, skin);
            break;
        case 3:
            arect(ox + 4, oy + 12, 2, 3, pants); arect(ox + 4, oy + 15, 2, 1, boot);
            arect(ox + 6, oy + 12, 2, 3, pants); arect(ox + 6, oy + 15, 2, 1, boot);
            arect(ox + 1, oy + 10, 2, 2, skin);  arect(ox + 8, oy + 9, 2, 2, shirtD);
            break;
        case 4: // jump: tucked legs, arms up
            arect(ox + 3, oy + 11, 2, 2, pants); arect(ox + 2, oy + 12, 2, 2, boot);
            arect(ox + 6, oy + 11, 2, 2, pants); arect(ox + 7, oy + 12, 2, 2, boot);
            arect(ox + 1, oy + 5, 2, 2, skin);   arect(ox + 8, oy + 5, 2, 2, skin);
            break;
        default: // dead: X eye, arms in the air
            arect(ox + 4, oy + 12, 2, 3, pants); arect(ox + 4, oy + 15, 2, 1, boot);
            arect(ox + 6, oy + 12, 2, 3, pants); arect(ox + 6, oy + 15, 2, 1, boot);
            arect(ox + 1, oy + 6, 2, 2, shirt);  arect(ox + 8, oy + 6, 2, 2, shirt);
            apx(ox + 6, oy + 4, eye); apx(ox + 7, oy + 5, eye);
            apx(ox + 6, oy + 5, eye); apx(ox + 7, oy + 4, eye);
            apx(ox + 5, oy + 6, eye); apx(ox + 5, oy + 4, skinD);
            break;
    }
}

static void genObstacles(void)
{
    // rock 8x8 at (72,8): boulder with moss
    {
        const int ox = 72, oy = 8;
        aellipse(ox + 4, oy + 5, 4, 3, (Color){ 118, 122, 126, 255 }, 0.0f);
        aellipse(ox + 3, oy + 4, 3, 2, (Color){ 152, 158, 162, 255 }, 0.0f);
        arect(ox + 2, oy + 7, 5, 1, (Color){ 78, 82, 88, 255 });
        apx(ox + 2, oy + 2, (Color){ 72, 126, 62, 255 });
        apx(ox + 3, oy + 2, (Color){ 88, 146, 72, 255 });
        apx(ox + 4, oy + 2, (Color){ 60, 108, 54, 255 });
        apx(ox + 6, oy + 5, (Color){ 88, 92, 98, 255 });
        apx(ox + 2, oy + 5, (Color){ 150, 148, 140, 255 });
        apx(ox + 5, oy + 3, (Color){ 132, 138, 142, 255 });
    }
    // log 14x7 at (80,9)
    {
        const int ox = 80, oy = 9;
        arect(ox + 1, oy + 1, 10, 5, (Color){ 112, 74, 40, 255 });
        arect(ox + 1, oy + 1, 10, 1, (Color){ 146, 100, 54, 255 });
        arect(ox + 1, oy + 5, 10, 1, (Color){ 82, 52, 28, 255 });
        for (int i = 0; i < 5; i++)
        {
            apx(ox + 2 + i*2, oy + 3, (Color){ 88, 56, 30, 255 });
            apx(ox + 3 + i*2, oy + 4, (Color){ 134, 90, 48, 255 });
        }
        aellipse(ox + 12, oy + 3, 2, 2, (Color){ 178, 134, 82, 255 }, 0.0f);
        apx(ox + 12, oy + 3, (Color){ 116, 78, 40, 255 });
        apx(ox + 3, oy + 1, (Color){ 76, 124, 62, 255 });
        apx(ox + 4, oy + 1, (Color){ 92, 144, 74, 255 });
        apx(ox + 8, oy + 1, (Color){ 70, 116, 58, 255 });
    }
    // stump 9x12 at (96,4)
    {
        const int ox = 96, oy = 4;
        arect(ox + 1, oy + 3, 7, 8, (Color){ 98, 64, 36, 255 });
        arect(ox + 1, oy + 3, 1, 8, (Color){ 74, 46, 24, 255 });
        arect(ox + 7, oy + 3, 1, 8, (Color){ 70, 44, 24, 255 });
        arect(ox + 3, oy + 5, 1, 5, (Color){ 76, 48, 26, 255 });
        arect(ox + 5, oy + 6, 1, 4, (Color){ 116, 78, 44, 255 });
        aellipse(ox + 4, oy + 2, 4, 2, (Color){ 190, 142, 88, 255 }, 0.0f);
        apx(ox + 4, oy + 2, (Color){ 124, 82, 44, 255 });
        apx(ox + 3, oy + 1, (Color){ 226, 180, 120, 255 });
        arect(ox + 0, oy + 10, 2, 2, (Color){ 84, 54, 30, 255 });
        arect(ox + 7, oy + 10, 2, 2, (Color){ 84, 54, 30, 255 });
        apx(ox + 1, oy + 4, (Color){ 74, 122, 58, 255 });
        apx(ox + 2, oy + 4, (Color){ 90, 142, 70, 255 });
        apx(ox + 6, oy + 3, (Color){ 68, 114, 54, 255 });
    }
    // thorn bush 10x9 at (106,7)
    {
        const int ox = 106, oy = 7;
        aellipse(ox + 3, oy + 5, 3, 3, (Color){ 34, 98, 44, 255 }, 0.0f);
        aellipse(ox + 7, oy + 5, 3, 3, (Color){ 40, 110, 48, 255 }, 0.0f);
        aellipse(ox + 5, oy + 4, 3, 3, (Color){ 52, 128, 56, 255 }, 0.0f);
        aellipse(ox + 4, oy + 3, 2, 2, (Color){ 74, 150, 66, 255 }, 0.0f);
        apx(ox + 3, oy + 1, (Color){ 34, 98, 44, 255 });
        apx(ox + 6, oy + 1, (Color){ 40, 110, 48, 255 });
        apx(ox + 8, oy + 2, (Color){ 34, 98, 44, 255 });
        apx(ox + 1, oy + 4, (Color){ 34, 98, 44, 255 });
        apx(ox + 4, oy + 5, (Color){ 222, 62, 50, 255 });
        apx(ox + 7, oy + 4, (Color){ 222, 62, 50, 255 });
        apx(ox + 6, oy + 6, (Color){ 236, 196, 84, 255 });
        arect(ox + 2, oy + 8, 6, 1, (Color){ 24, 74, 36, 255 });
    }
    // banana 6x6 at (118,9)
    {
        const int ox = 118, oy = 9;
        const Color y = { 248, 208, 72, 255 };
        const Color yD = { 206, 160, 40, 255 };
        const Color tip = { 122, 84, 36, 255 };
        apx(ox + 1, oy + 1, tip); apx(ox + 2, oy + 0, y); apx(ox + 3, oy + 0, y);
        apx(ox + 0, oy + 2, tip);
        apx(ox + 2, oy + 1, y); apx(ox + 3, oy + 1, yD);
        apx(ox + 1, oy + 2, y); apx(ox + 2, oy + 2, y); apx(ox + 4, oy + 1, tip);
        apx(ox + 1, oy + 3, y); apx(ox + 2, oy + 3, yD); apx(ox + 3, oy + 2, y);
        apx(ox + 2, oy + 4, y); apx(ox + 3, oy + 3, yD); apx(ox + 4, oy + 2, tip);
        apx(ox + 3, oy + 4, y); apx(ox + 4, oy + 3, yD);
        apx(ox + 4, oy + 4, tip);
    }
    // leaf 5x4 at (126,11)
    {
        const int ox = 126, oy = 11;
        const Color g = { 96, 164, 66, 255 };
        const Color gD = { 58, 122, 44, 255 };
        apx(ox + 2, oy + 0, g);
        apx(ox + 1, oy + 1, g); apx(ox + 3, oy + 1, gD);
        apx(ox + 0, oy + 2, gD); apx(ox + 1, oy + 2, g); apx(ox + 4, oy + 2, gD);
        apx(ox + 2, oy + 3, gD);
    }
}

static void genCloud(int ox, int oy, int w, int h, unsigned seed, Color top, Color bot)
{
    int n = 3 + (w > 26);
    for (int i = 0; i < n; i++)
    {
        int cx = ox + 2 + (int)(((float)i + 0.5f)/(float)n*(float)(w - 4));
        int cy = oy + h - 3 - (int)((float)(h - 4)*(0.35f + 0.65f*hf(seed + (unsigned)i, 5u)));
        int rx = 4 + (int)((float)w*0.22f*(0.55f + 0.55f*hf(seed + (unsigned)i, 7u)));
        int ry = 2 + (int)((float)h*0.34f*(0.55f + 0.60f*hf(seed + (unsigned)i, 11u)));
        for (int j = -ry; j <= ry; j++)
            for (int k = -rx; k <= rx; k++)
            {
                float q = (float)(k*k)/(float)(rx*rx) + (float)(j*j)/(float)(ry*ry);
                if (q > 1.0f) continue;
                float t = (float)j/(float)ry*0.5f + 0.5f;
                Color c = mixc(top, bot, t);
                if (q > 0.78f) c.a = (unsigned char)((float)c.a*0.55f);
                apx(cx + k, cy + j, c);
            }
    }
}

static void genStrips(void)
{
    // Far mountains (0,16,128,32): hazy blue ridge, periodic over 128 px
    for (int x = 0; x < 128; x++)
    {
        float a = 6.2831853f*(float)x/128.0f;
        float h = 17.0f + 9.0f*(0.55f*sinf(a*2.0f + 0.4f) + 0.30f*sinf(a*5.0f + 1.7f) + 0.15f*sinf(a*11.0f + 3.1f));
        int top = 31 - (int)h;
        for (int y = top; y < 32; y++)
        {
            float u = (float)(y - top)/(float)(31 - top + 1);
            Color c = mixc((Color){ 132, 170, 198, 255 }, (Color){ 78, 120, 154, 255 }, u);
            if (y == top) c = mixc(c, (Color){ 196, 218, 228, 255 }, 0.35f);
            int nz = (int)(hash32((unsigned)(x*131 + y*17)) & 7u) - 3;
            c.r = (unsigned char)((int)c.r + nz);
            c.g = (unsigned char)((int)c.g + nz);
            apx(x, 16 + y, c);
        }
    }
    // Mid hills (128,16,128,32): green rolling ridge
    for (int x = 0; x < 128; x++)
    {
        float a = 6.2831853f*(float)x/128.0f;
        float h = 9.0f + 4.5f*(0.55f*sinf(a*1.0f + 2.2f) + 0.30f*sinf(a*3.0f + 0.7f) + 0.15f*sinf(a*7.0f + 1.1f));
        int top = 31 - (int)h;
        for (int y = top; y < 32; y++)
        {
            float u = (float)(y - top)/(float)(31 - top + 1);
            Color c = mixc((Color){ 116, 168, 128, 255 }, (Color){ 58, 118, 92, 255 }, u);
            if (y == top) c = mixc(c, (Color){ 156, 200, 152, 255 }, 0.3f);
            int nz = (int)(hash32((unsigned)(x*97 + y*29)) & 7u) - 3;
            c.r = (unsigned char)((int)c.r + nz);
            c.g = (unsigned char)((int)c.g + nz);
            apx(128 + x, 16 + y, c);
        }
    }
    // Jungle canopy silhouette (0,48,128,32): ragged dark canopy, solid below
    for (int x = 0; x < 128; x++)
    {
        float a = 6.2831853f*(float)x/128.0f;
        float h = 15.0f + 5.0f*sinf(a*3.0f + 0.3f) + 3.0f*sinf(a*7.0f + 1.9f) + 2.0f*sinf(a*13.0f + 0.8f);
        int top = 30 - (int)h;
        for (int y = top; y < 32; y++)
        {
            Color c = (Color){ 26, 78, 48, 255 };
            unsigned int n = hash32((unsigned)(x*53 + y*71));
            if ((y - top) < 4)
            {
                if ((n & 3u) == 0u) c = (Color){ 46, 110, 62, 255 };
                else if ((n & 3u) == 1u) c = (Color){ 34, 92, 54, 255 };
            }
            else if (y > 24) c = (Color){ 18, 56, 36, 255 };
            else if ((n & 7u) == 0u) c = (Color){ 38, 98, 58, 255 };
            apx(x, 48 + y, c);
        }
    }
    // Near trees (128,48,128,32): individual trunks + layered canopies, bottom filled
    for (int x = 0; x < 128; x++)
    {
        int nz = (int)(hash32((unsigned)(x*29 + 7)) & 5u);
        apx(128 + x, 48 + 31, (Color){ 20, 64, 40, 255 });
        apx(128 + x, 48 + 30, (Color){ 24, 74, 44, 255 });
        if (nz == 0) apx(128 + x, 48 + 29, (Color){ 28, 82, 48, 255 });
    }
    {
        static const int tx[4] = { 12, 46, 82, 112 };
        for (int k = 0; k < 4; k++)
        {
            int cx = tx[k];
            int th = 12 + (k & 1)*5;
            // trunk
            for (int y = 31 - th; y < 31; y++)
            {
                apx(128 + cx, 48 + y, (Color){ 86, 60, 34, 255 });
                apx(128 + cx + 1, 48 + y, (Color){ 68, 46, 26, 255 });
                if ((k & 1) && (y > 22)) apx(128 + cx + 2, 48 + y, (Color){ 62, 42, 24, 255 });
            }
            // canopy blobs
            int cy = 31 - th - 4;
            aellipse(128 + cx + 1, 48 + cy - 3, 8, 6, (Color){ 30, 92, 48, 255 }, 0.0f);
            aellipse(128 + cx - 4, 48 + cy, 6, 5, (Color){ 38, 108, 54, 255 }, 0.0f);
            aellipse(128 + cx + 6, 48 + cy + 1, 6, 5, (Color){ 26, 84, 44, 255 }, 0.0f);
            aellipse(128 + cx + 1, 48 + cy - 5, 5, 4, (Color){ 58, 134, 64, 255 }, 0.0f);
            aellipse(128 + cx - 2, 48 + cy - 6, 3, 2, (Color){ 78, 154, 74, 255 }, 0.0f);
            apx(128 + cx - 6, 48 + cy - 5, (Color){ 40, 112, 56, 255 });
            apx(128 + cx + 8, 48 + cy - 3, (Color){ 34, 98, 50, 255 });
        }
    }
    // Ground tile (0,80,32,32): grass cap + soil strata + stones (seamless, function of x mod 32)
    for (int x = 0; x < 32; x++)
    {
        for (int y = 0; y < 32; y++)
        {
            unsigned int n = hash32((unsigned)(x*37 + y*101));
            Color c;
            if (y == 0)
            {
                c = ((n & 1u) == 0u)? (Color){ 132, 200, 92, 255 } : (Color){ 100, 172, 72, 255 };
            }
            else if (y < 4)
            {
                c = ((n & 3u) == 0u)? (Color){ 54, 128, 48, 255 } : (Color){ 74, 152, 58, 255 };
            }
            else if (y == 5)
            {
                c = (Color){ 40, 96, 42, 255 };
            }
            else if (y == 6)
            {
                c = ((n & 3u) == 0u)? (Color){ 104, 70, 38, 255 } : (Color){ 132, 92, 52, 255 };
            }
            else
            {
                int band = (y/5) & 1;
                c = band? (Color){ 120, 84, 46, 255 } : (Color){ 134, 96, 54, 255 };
                int nz = (int)(n & 15u) - 7;
                if (y > 26) { c.r = (unsigned char)((int)c.r - 22); c.g = (unsigned char)((int)c.g - 20); c.b = (unsigned char)((int)c.b - 12); }
                else { c.r = (unsigned char)((int)c.r + nz); c.g = (unsigned char)((int)c.g + nz); }
                if (((n >> 8) & 127u) == 3u)
                {
                    c = (Color){ 156, 148, 132, 255 };
                    if (y > 27) c = (Color){ 118, 110, 98, 255 };
                }
                if (((n >> 12) & 63u) == 5u) c = (Color){ 96, 66, 36, 255 };
            }
            apx(x, 80 + y, c);
        }
    }
    // Foreground frond strip (32,80,128,16): dark grass/leaf blades along the bottom
    for (int x = 0; x < 128; x++)
    {
        float a = 6.2831853f*(float)x/128.0f;
        float hgt = 4.0f + 3.0f*sinf(a*4.0f + 0.4f) + 2.5f*sinf(a*9.0f + 2.1f) + 1.5f*sinf(a*17.0f + 1.0f);
        if (hgt < 2.0f) hgt = 2.0f;
        int top = 15 - (int)hgt;
        for (int y = top; y < 16; y++)
        {
            Color c = (Color){ 14, 52, 36, 255 };
            if (y <= top + 1) c = (Color){ 26, 86, 52, 255 };
            else if ((hash32((unsigned)(x*19 + y*13)) & 3u) == 0u) c = (Color){ 20, 66, 42, 255 };
            apx(32 + x, 80 + y, c);
        }
    }
    // Foreground bush (64,96,24,16) and fern (92,96,20,14)
    {
        aellipse(64 + 7, 96 + 11, 6, 4, (Color){ 18, 62, 40, 255 }, 0.0f);
        aellipse(64 + 15, 96 + 10, 7, 5, (Color){ 14, 52, 36, 255 }, 0.0f);
        aellipse(64 + 11, 96 + 8, 5, 3, (Color){ 26, 82, 50, 255 }, 0.0f);
        aellipse(64 + 19, 96 + 12, 4, 3, (Color){ 18, 66, 42, 255 }, 0.0f);
        apx(64 + 5, 96 + 7, (Color){ 34, 96, 56, 255 });
        apx(64 + 14, 96 + 4, (Color){ 30, 88, 52, 255 });
        arect(64 + 3, 96 + 14, 18, 2, (Color){ 12, 44, 30, 255 });
    }
    {
        const int ox = 92, oy = 96;
        for (int i = -2; i <= 2; i++)
        {
            int tipx = ox + 9 + i*4;
            int tipy = oy + 3 + ((i < 0)? -i : i);
            for (int s = 0; s < 12; s++)
            {
                int x = ox + 9 + (int)((float)(tipx - (ox + 9))*(float)s/12.0f);
                int y = oy + 14 - (int)((float)(14 - tipy + oy)*(float)s/12.0f);
                apx(x, y, (Color){ 16, 58, 38, 255 });
                if (s > 7) apx(x, y + 1, (Color){ 22, 74, 46, 255 });
            }
        }
    }
    // Ground deco sprites
    {
        // tuft A (32,96,6,4)
        for (int i = 0; i < 5; i++)
        {
            int h = 2 + (int)(hash32((unsigned)(i*11 + 3)) & 1u);
            for (int y = 4 - h; y < 4; y++) apx(32 + i, 96 + y, (y == 4 - h)? (Color){ 116, 190, 84, 255 } : (Color){ 74, 152, 58, 255 });
        }
        // tuft B (40,96,5,4)
        for (int i = 0; i < 5; i++)
        {
            int h = 1 + (int)(hash32((unsigned)(i*13 + 9)) & 2u);
            if (h < 2) h = 2;
            for (int y = 4 - h; y < 4; y++) apx(40 + i, 96 + y, (y == 4 - h)? (Color){ 104, 178, 78, 255 } : (Color){ 62, 136, 54, 255 });
        }
        // flower (48,96,4,6)
        arect(49, 97, 1, 5, (Color){ 66, 142, 56, 255 });
        arect(48, 96, 3, 2, (Color){ 236, 92, 74, 255 });
        apx(49, 96, (Color){ 248, 214, 92, 255 });
        apx(47, 98, (Color){ 86, 158, 66, 255 });
        apx(51, 98, (Color){ 86, 158, 66, 255 });
        // pebble (54,98,4,3)
        arect(54, 98, 4, 3, (Color){ 138, 132, 122, 255 });
        arect(54, 100, 4, 1, (Color){ 100, 96, 88, 255 });
        apx(55, 98, (Color){ 176, 170, 158, 255 });
    }
}

static void buildAtlas(void)
{
    atlasImg = GenImageColor(ATLW, ATLH, BLANK);
    for (int f = 0; f < 6; f++) genPlayerFrame(f*12, 0, f);
    genObstacles();
    genCloud(136, 2, 32, 12, 17u, (Color){ 255, 250, 238, 225 }, (Color){ 226, 208, 198, 215 });
    genCloud(170, 4, 22, 9, 29u, (Color){ 255, 248, 236, 215 }, (Color){ 228, 212, 202, 200 });
    genCloud(194, 5, 16, 6, 41u, (Color){ 255, 250, 240, 190 }, (Color){ 232, 216, 206, 175 });
    genCloud(160, 80, 40, 14, 53u, (Color){ 255, 250, 240, 230 }, (Color){ 228, 210, 200, 215 });
    genStrips();

    atlas = LoadTextureFromImage(atlasImg);
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);
    UnloadImage(atlasImg);
}

/* atlas source rectangles */
static const Rectangle rcPlayer[6] = {
    { 0, 0, 12, 16 }, { 12, 0, 12, 16 }, { 24, 0, 12, 16 },
    { 36, 0, 12, 16 }, { 48, 0, 12, 16 }, { 60, 0, 12, 16 }
};
static const Rectangle rcBanana = { 118, 9, 6, 6 };
static const Rectangle rcLeaf   = { 126, 11, 5, 4 };
static const Rectangle rcCloudBig   = { 136, 2, 32, 12 };
static const Rectangle rcCloudSmall = { 170, 4, 22, 9 };
static const Rectangle rcCloudWisp  = { 194, 5, 16, 6 };
static const Rectangle rcCloudBig2  = { 160, 80, 40, 14 };
static const Rectangle rcFar    = { 0, 16, 128, 32 };
static const Rectangle rcMid    = { 128, 16, 128, 32 };
static const Rectangle rcJungle = { 0, 48, 128, 32 };
static const Rectangle rcNear   = { 128, 48, 128, 32 };
static const Rectangle rcGround = { 0, 80, 32, 32 };
static const Rectangle rcFgStrip = { 32, 80, 128, 16 };
static const Rectangle rcFgBush = { 64, 96, 24, 16 };
static const Rectangle rcFgFern = { 92, 96, 20, 14 };
static const Rectangle rcTuftA  = { 32, 96, 6, 4 };
static const Rectangle rcTuftB  = { 40, 96, 5, 4 };
static const Rectangle rcFlower = { 48, 96, 4, 6 };
static const Rectangle rcPebble = { 54, 98, 4, 3 };

/* ------------------------------------------------------------------------------------------
 * Game state, deterministic world stream
 * ---------------------------------------------------------------------------------------- */

typedef struct { float x; unsigned char type; } Obst;
typedef struct { float x, y; unsigned char taken; } Coin;
typedef struct { float x, y, vx, vy, age, life; unsigned char kind; Color col; } Fx;

static float scrollX;
static float speedCur;
static float plY, plVy;
static int grounded;
static int dead;
static float deadT;
static float animDist;
static unsigned spawnIdx;
static float spawnX;
static int bananas;
static int score;
static int runNo;

static Obst obst[OBST_MAX];
static int obstN;
static Coin coins[COIN_MAX];
static int coinN;
static Fx fx[FX_MAX];
static int fxN;
static unsigned fxSeed;

static int jumps, deaths;

static const int obstSrcX[4] = { 72, 80, 96, 106 };
static const int obstSrcY[4] = {  8,  9,  4,   7 };
static const int obstSrcW[4] = {  8, 14,  9,  10 };
static const int obstSrcH[4] = {  8,  7, 12,   9 };

static void fxSpawn(float x, float y, float vx, float vy, float life, int kind, Color col)
{
    if (fxN >= FX_MAX) return;
    Fx *p = &fx[fxN++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->age = 0.0f; p->life = life; p->kind = (unsigned char)kind; p->col = col;
}

static void gameReset(void)
{
    scrollX = 0.0f;
    speedCur = SPEED_MIN;
    plY = GROUND_Y;
    plVy = 0.0f;
    grounded = 1;
    dead = 0;
    deadT = 0.0f;
    animDist = 0.0f;
    spawnIdx = 0;
    spawnX = 300.0f;
    bananas = 0;
    score = 0;
    obstN = 0;
    coinN = 0;
    fxN = 0;
    fxSeed = 1u;
    runNo++;
    TraceLog(LOG_INFO, "JUNGLE reset run=%d", runNo);
}

static void addObst(float x, int type)
{
    if (obstN >= OBST_MAX) return;
    obst[obstN].x = x;
    obst[obstN].type = (unsigned char)type;
    obstN++;
}

static void addCoin(float x, float y)
{
    if (coinN >= COIN_MAX) return;
    coins[coinN].x = x;
    coins[coinN].y = y;
    coins[coinN].taken = 0;
    coinN++;
}

// One deterministic spawn step: obstacle (+ optional pair), then a banana arc over it and
// a gap sized for the jump arc at max speed.
static void spawnStep(void)
{
    unsigned id = spawnIdx++;
    int type = (int)(hf(id, 103u)*4.0f);
    if (type > 3) type = 3;
    int w = obstSrcW[type];
    float x = spawnX;
    addObst(x, type);
    float endX = x + (float)w;

    if ((type <= 1) && (hf(id, 107u) < 0.25f))
    {
        int type2 = type ^ 1;
        addObst(x + (float)w + 4.0f, type2);
        endX = x + (float)w + 4.0f + (float)obstSrcW[type2];
    }

    if (hf(id, 113u) < 0.68f)
    {
        float cx = (x + endX)*0.5f;
        int n = (hf(id, 127u) < 0.5f)? 4 : 3;
        static const float offs[4] = { -12.0f, -4.0f, 4.0f, 12.0f };
        static const float hts[4]  = { 16.0f, 26.0f, 26.0f, 16.0f };
        for (int k = 0; k < n; k++)
        {
            int j = (n == 4)? k : k + 1;
            addCoin(cx + offs[j], GROUND_Y - hts[j]);
        }
    }

    float gap = 96.0f + 62.0f*hf(id, 109u);
    spawnX = endX + gap;
}

static void compactLists(void)
{
    float cut = scrollX - 24.0f;
    int n = 0;
    for (int i = 0; i < obstN; i++)
        if (obst[i].x > cut) obst[n++] = obst[i];
    obstN = n;
    n = 0;
    for (int i = 0; i < coinN; i++)
        if ((coins[i].x > cut) && !coins[i].taken) coins[n++] = coins[i];
    coinN = n;
}

static void updateGame(float t, float dt, int jumpPressed)
{
    (void)t;
    if (dead)
    {
        deadT += dt;
        if ((deadT > 0.45f) && jumpPressed) gameReset();
        else if (deadT > 3.2f) gameReset();
    }
    else
    {
        // speed ramps smoothly from SPEED_MIN to SPEED_MAX over the first ~5500 px
        float sf = clampf(scrollX*(1.0f/5200.0f), 0.0f, 1.0f);
        speedCur = SPEED_MIN + (SPEED_MAX - SPEED_MIN)*(sf*(2.0f - sf));
        scrollX += speedCur*dt;
        animDist += speedCur*dt;
        score = (int)(scrollX*0.125f) + bananas*10;

        if (jumpPressed && grounded)
        {
            plVy = -JUMP_V;
            grounded = 0;
            jumps++;
            fxSpawn(scrollX + PLAYER_X - 3.0f, GROUND_Y - 1.0f, -14.0f, -20.0f, 0.32f, 0, (Color){ 214, 196, 158, 220 });
            fxSpawn(scrollX + PLAYER_X + 3.0f, GROUND_Y - 1.0f,  16.0f, -16.0f, 0.32f, 0, (Color){ 198, 180, 144, 220 });
        }
        if (!grounded)
        {
            plY += plVy*dt;
            plVy += GRAV*dt;
            if (plY >= GROUND_Y)
            {
                plY = GROUND_Y;
                plVy = 0.0f;
                grounded = 1;
                fxSpawn(scrollX + PLAYER_X - 4.0f, GROUND_Y - 1.0f, -20.0f, -14.0f, 0.28f, 0, (Color){ 210, 194, 156, 200 });
                fxSpawn(scrollX + PLAYER_X + 4.0f, GROUND_Y - 1.0f,  20.0f, -14.0f, 0.28f, 0, (Color){ 196, 180, 144, 200 });
            }
        }

        while (spawnX < scrollX + 270.0f) spawnStep();
        compactLists();

        // player AABB vs obstacles
        float px0 = scrollX + PLAYER_X - 5.0f, px1 = scrollX + PLAYER_X + 5.0f;
        float py0 = plY - 14.0f, py1 = plY - 1.0f;
        for (int i = 0; i < obstN; i++)
        {
            int ty = obst[i].type;
            float ox0 = obst[i].x + 1.5f, ox1 = obst[i].x + (float)obstSrcW[ty] - 1.5f;
            float oy0 = GROUND_Y - (float)obstSrcH[ty] + 1.5f, oy1 = GROUND_Y;
            if ((px1 > ox0) && (px0 < ox1) && (py1 > oy0) && (py0 < oy1))
            {
                dead = 1;
                deadT = 0.0f;
                deaths++;
                TraceLog(LOG_INFO, "JUNGLE crash scroll=%.0f score=%d ban=%d", scrollX, score, bananas);
                for (int k = 0; k < 6; k++)
                {
                    float a = hf(fxSeed++, 17u)*3.14159f;
                    fxSpawn(scrollX + PLAYER_X, plY - 8.0f, -60.0f*cosf(a), -80.0f*sinf(a) - 20.0f,
                            0.5f, 1, (Color){ 236, 96, 64, 235 });
                }
                break;
            }
        }
        if (!dead)
        {
            for (int i = 0; i < coinN; i++)
            {
                if (coins[i].taken) continue;
                float cx = coins[i].x, cy = coins[i].y;
                if ((cx > px0 - 3.0f) && (cx < px1 + 3.0f) && (cy > py0 - 4.0f) && (cy < py1 + 4.0f))
                {
                    coins[i].taken = 1;
                    bananas++;
                    score = (int)(scrollX*0.125f) + bananas*10;
                    for (int k = 0; k < 4; k++)
                    {
                        float a = 6.2831853f*(float)k/4.0f + 0.5f;
                        fxSpawn(cx, cy, 46.0f*cosf(a), 46.0f*sinf(a) - 12.0f, 0.32f, 1, (Color){ 250, 216, 96, 235 });
                    }
                }
            }
        }
    }

    for (int i = 0; i < fxN; )
    {
        Fx *p = &fx[i];
        p->age += dt;
        if (p->age >= p->life) { fx[i] = fx[--fxN]; continue; }
        p->x += p->vx*dt;
        p->y += p->vy*dt;
        if (p->kind == 0) p->vy += 260.0f*dt;
        else p->vy += 240.0f*dt;
        i++;
    }
}

#if defined(AUTOPILOT)
static int botWantsJump(void)
{
    if (dead) return (deadT > 0.52f) ? 1 : 0;
    if (!grounded) return 0;
    float px = scrollX + PLAYER_X + 5.0f;
    for (int i = 0; i < obstN; i++)
    {
        float d = obst[i].x - px;
        if ((d > -1.0f) && (d < speedCur*0.27f)) return 1;
    }
    return 0;
}
#endif

/* ------------------------------------------------------------------------------------------
 * Rendering: Camera2D parallax layers (240x136 logical, zoom 2)
 * ---------------------------------------------------------------------------------------- */

static Camera2D makeCam(float targetX)
{
    Camera2D c = { 0 };
    c.target = (Vector2){ targetX, 0.0f };
    c.offset = (Vector2){ 0.0f, 0.0f };
    c.rotation = 0.0f;
    c.zoom = (float)S;
    return c;
}

static void drawSkyScreen(float t)
{
    (void)t;
    // screen-space gradient (480x272); logical horizon Y=104 maps to screen y=208
    DrawRectangleGradientV(0, 0, VW*S, 110, (Color){ 28, 92, 148, 255 }, (Color){ 110, 174, 208, 255 });
    DrawRectangleGradientV(0, 110, VW*S, 98, (Color){ 110, 174, 208, 255 }, (Color){ 252, 224, 166, 255 });
    DrawRectangle(0, 208, VW*S, VH*S - 208, (Color){ 16, 44, 30, 255 });

    // sun + hazy halo
    DrawCircle(392, 78, 68, (Color){ 255, 228, 158, 34 });
    DrawCircle(392, 78, 44, (Color){ 255, 234, 176, 64 });
    DrawCircle(392, 78, 26, (Color){ 255, 246, 198, 255 });
    DrawCircle(386, 72, 8, (Color){ 255, 252, 230, 255 });

    // warm horizon mist bands
    DrawRectangle(0, 168, VW*S, 10, (Color){ 255, 220, 164, 46 });
    DrawRectangle(0, 186, VW*S, 12, (Color){ 255, 214, 150, 34 });
}

static void drawCloudLayer(float factor, float period, float yMin, float yMax,
                           float drift, unsigned seed, Color tint)
{
    float tx = floorf(scrollX*factor + drift + 0.5f);
    Camera2D cam = makeCam(tx);
    BeginMode2D(cam);
    int k0 = (int)floorf((tx - 48.0f)/period);
    int k1 = (int)floorf((tx + VW + 8.0f)/period);
    for (int k = k0; k <= k1; k++)
    {
        unsigned id = seed + (unsigned)k*13u;
        if (hf(id, 31u) < 0.22f) continue;
        const Rectangle *src = &rcCloudWisp;
        float r = hf(id, 37u);
        if (r < 0.35f) src = &rcCloudWisp;
        else if (r < 0.72f) src = &rcCloudSmall;
        else if (r < 0.90f) src = &rcCloudBig;
        else src = &rcCloudBig2;
        float x = (float)k*period + hf(id, 41u)*(period - 44.0f);
        float y = yMin + (yMax - yMin)*hf(id, 43u);
        DrawTexturePro(atlas, *src, (Rectangle){ x, y, src->width, src->height },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
    }
    EndMode2D();
}

static void drawStripLayer(float factor, Rectangle src, float y, float period, Color tint)
{
    float tx = floorf(scrollX*factor + 0.5f);
    Camera2D cam = makeCam(tx);
    BeginMode2D(cam);
    int k0 = (int)floorf((tx - period)/period);
    int k1 = (int)floorf((tx + VW + period)/period);
    for (int k = k0; k <= k1; k++)
        DrawTexturePro(atlas, src, (Rectangle){ (float)k*period, y, src.width, src.height },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
    EndMode2D();
}

static void drawGameplayLayer(float t)
{
    (void)t;
    float camX = floorf(scrollX + 0.5f);
    Camera2D cam = makeCam(camX);
    BeginMode2D(cam);

    // ground tiles (period 32)
    int g0 = (int)floorf((camX - 32.0f)/32.0f);
    int g1 = (int)floorf((camX + VW)/32.0f);
    for (int k = g0; k <= g1; k++)
        DrawTexturePro(atlas, rcGround, (Rectangle){ (float)k*32.0f, GROUND_Y, 32.0f, 32.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);

    // hashed ground details per 48-px chunk
    int c0 = (int)floorf((camX - 12.0f)/48.0f);
    int c1 = (int)floorf((camX + VW)/48.0f);
    for (int k = c0; k <= c1; k++)
    {
        unsigned id = (unsigned)k*29u + 5u;
        float r = hf(id, 53u);
        float x = (float)k*48.0f + 6.0f + hf(id, 59u)*34.0f;
        const Rectangle *src = NULL;
        if (r < 0.38f) src = &rcTuftA;
        else if (r < 0.62f) src = &rcTuftB;
        else if (r < 0.82f) src = &rcFlower;
        else src = &rcPebble;
        float y = GROUND_Y - (float)src->height + 1.0f;
        DrawTexturePro(atlas, *src, (Rectangle){ floorf(x), y, src->width, src->height },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        if (hf(id, 61u) < 0.35f)
        {
            const Rectangle *s2 = (hf(id, 67u) < 0.5f)? &rcTuftB : &rcPebble;
            float x2 = x + 10.0f + hf(id, 71u)*18.0f;
            DrawTexturePro(atlas, *s2, (Rectangle){ floorf(x2), GROUND_Y - (float)s2->height + 1.0f,
                                                    s2->width, s2->height }, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        }
    }

    // obstacles
    for (int i = 0; i < obstN; i++)
    {
        int ty = obst[i].type;
        float dx = floorf(obst[i].x) - camX;
        if ((dx < -20.0f) || (dx > VW + 8.0f)) continue;
        DrawTexturePro(atlas, (Rectangle){ (float)obstSrcX[ty], (float)obstSrcY[ty],
                                       (float)obstSrcW[ty], (float)obstSrcH[ty] },
                       (Rectangle){ floorf(obst[i].x), GROUND_Y - (float)obstSrcH[ty],
                                    (float)obstSrcW[ty], (float)obstSrcH[ty] },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    // bananas (gentle bob by time, deterministic)
    for (int i = 0; i < coinN; i++)
    {
        if (coins[i].taken) continue;
        float dx = coins[i].x - camX;
        if ((dx < -12.0f) || (dx > VW + 6.0f)) continue;
        float bob = ((int)(t*6.0f + (float)i) & 1)? 1.0f : 0.0f;
        DrawTexturePro(atlas, rcBanana, (Rectangle){ floorf(coins[i].x - 3.0f),
                                                     floorf(coins[i].y - 3.0f) - bob, 6.0f, 6.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    // player (screen x fixed at PLAYER_X; sprite sits with feet at plY)
    {
        int frame;
        if (dead) frame = 5;
        else if (!grounded) frame = 4;
        else frame = ((int)(animDist*(1.0f/9.0f))) & 3;
        float px = camX + PLAYER_X;
        DrawTexturePro(atlas, rcPlayer[frame], (Rectangle){ px - 6.0f, floorf(plY) - 16.0f, 12.0f, 16.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    // dust / spark particles
    for (int i = 0; i < fxN; i++)
    {
        const Fx *p = &fx[i];
        float u = p->age/p->life;
        Color c = p->col;
        c.a = (unsigned char)((float)c.a*(1.0f - u));
        if (p->kind == 1)
            DrawTexturePro(atlas, rcLeaf, (Rectangle){ floorf(p->x) - 2.0f, floorf(p->y) - 2.0f, 5.0f, 4.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, c);
        else
            DrawRectangle((int)floorf(p->x), (int)floorf(p->y), 2, 2, c);
    }

    EndMode2D();
}

static void drawForegroundLayer(float t)
{
    float camX = floorf(scrollX*1.35f + 0.5f);
    Camera2D cam = makeCam(camX);
    BeginMode2D(cam);

    // drifting leaves (ambient, deterministic)
    {
        const float period = 320.0f;
        int k0 = (int)floorf((camX - 16.0f)/period);
        int k1 = (int)floorf((camX + VW + 16.0f)/period);
        for (int k = k0; k <= k1; k++)
        {
            unsigned id = (unsigned)k*43u + 11u;
            float base = hf(id, 73u)*period;
            float spd = 8.0f + 9.0f*hf(id, 79u);
            float x = (float)k*period + base + t*spd;
            x = (float)k*period + fmodf(x - (float)k*period, period);
            float y = 16.0f + 84.0f*hf(id, 83u) + 3.5f*sinf(t*1.7f + (float)k*1.3f);
            Color tint = { 255, 255, 255, (unsigned char)(170 + 40*(hf(id, 89u) < 0.5f)) };
            if (hf(id, 91u) < 0.35f) tint = (Color){ 250, 226, 150, 200 };
            if ((x > camX - 8.0f) && (x < camX + VW + 8.0f))
                DrawTexturePro(atlas, rcLeaf, (Rectangle){ floorf(x), floorf(y), 5.0f, 4.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
        }
    }

    // hashed foreground bushes / ferns (period 170)
    {
        const float period = 170.0f;
        int k0 = (int)floorf((camX - 30.0f)/period);
        int k1 = (int)floorf((camX + VW + 10.0f)/period);
        for (int k = k0; k <= k1; k++)
        {
            unsigned id = (unsigned)k*61u + 3u;
            if (hf(id, 97u) < 0.25f) continue;
            const Rectangle *src = (hf(id, 101u) < 0.5f)? &rcFgBush : &rcFgFern;
            float x = (float)k*period + hf(id, 103u)*(period - 40.0f);
            float y = (float)VH - (float)src->height;
            DrawTexturePro(atlas, *src, (Rectangle){ floorf(x), y, src->width, src->height },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        }
    }

    // foreground frond strip (period 128)
    {
        const float period = 128.0f;
        int k0 = (int)floorf((camX - period)/period);
        int k1 = (int)floorf((camX + VW + period)/period);
        for (int k = k0; k <= k1; k++)
            DrawTexturePro(atlas, rcFgStrip, (Rectangle){ (float)k*period, (float)VH - 16.0f, 128.0f, 16.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    EndMode2D();
}

/* ------------------------------------------------------------------------------------------
 * HUD (screen pixels)
 * ---------------------------------------------------------------------------------------- */

static int hudTitleId = -1;
static int hudSubId = -1;
static int hudCtrlId = -1;

static void hudInit(void)
{
    Font font = GetFontDefault();
    if (font.texture.id == 0) return;
    hudTitleId = PSP_TextCacheCreate(font, "JUNGLE RUN", (Vector2){ 16.0f, 10.0f }, 22.0f, 2.2f,
                                     (Color){ 255, 238, 184, 255 });
    hudSubId = PSP_TextCacheCreate(font, "ENDLESS PARALLAX RUN", (Vector2){ 17.0f, 34.0f }, 9.0f, 1.0f,
                                   (Color){ 224, 214, 170, 220 });
    hudCtrlId = PSP_TextCacheCreate(font, "X / UP  JUMP      X  RESTART", (Vector2){ 16.0f, 255.0f }, 9.0f, 0.6f,
                                    (Color){ 236, 228, 196, 220 });
}

static void drawHud(float t, int frame)
{
    // title plate
    DrawRectangle(10, 6, 188, 44, (Color){ 8, 24, 16, 150 });
    DrawRectangleLines(10, 6, 188, 44, (Color){ 188, 156, 92, 140 });
    if (hudTitleId >= 0) PSP_TextCacheReplay(hudTitleId);
    if (hudSubId >= 0) PSP_TextCacheReplay(hudSubId);

    // score panel
    DrawRectangle(332, 6, 138, 44, (Color){ 8, 24, 16, 150 });
    DrawRectangleLines(332, 6, 138, 44, (Color){ 188, 156, 92, 120 });
    DrawText(TextFormat("SCORE %06d", score), 340, 12, 10, (Color){ 255, 232, 176, 240 });
    DrawText(TextFormat("BANANA %02d   %d FPS", bananas, GetFPS()), 340, 26, 10, (Color){ 236, 214, 170, 225 });
    DrawText(TextFormat("SPD %d", (int)speedCur), 340, 38, 10, (Color){ 210, 196, 156, 200 });

    // controls plate
    DrawRectangle(10, 251, 258, 17, (Color){ 8, 24, 16, 150 });
    DrawRectangleLines(10, 251, 258, 17, (Color){ 188, 156, 92, 100 });
    if (hudCtrlId >= 0) PSP_TextCacheReplay(hudCtrlId);

    // crash overlay
    if (dead)
    {
        DrawRectangle(0, 100, VW*S, 72, (Color){ 6, 14, 10, 168 });
        DrawRectangleLines(60, 104, 360, 64, (Color){ 214, 120, 84, 180 });
        DrawText("CRASHED!", 96, 112, 22, (Color){ 255, 210, 150, 255 });
        DrawText(TextFormat("SCORE %06d   BANANAS %02d", score, bananas), 96, 140, 10,
                 (Color){ 244, 230, 196, 240 });
        if (((frame / 15) & 1) == 0)
            DrawText("PRESS X TO RUN AGAIN", 172, 154, 10, (Color){ 255, 236, 180, 220 });
    }
    (void)t;
}

/* ------------------------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------------------------- */

int main(void)
{
    InitWindow(VW*S, VH*S, "jungle run");
    PSP_PROFILE_SELF_REPORT("psp_2d_jungle_run");
#if defined(PSP_CLOCK_MHZ) && (PSP_CLOCK_MHZ > 0)
    scePowerSetClockFrequency(PSP_CLOCK_MHZ, PSP_CLOCK_MHZ, PSP_CLOCK_MHZ/2);
#endif
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);

    buildAtlas();
    hudInit();
    gameReset();

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;

    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        float t = (float)frame/60.0f;
        const float dt = 1.0f/60.0f;

        int jumpPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ||
                          IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP) ||
                          IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT);
#if defined(AUTOPILOT)
        jumpPressed = botWantsJump();
        if ((frame % 120) == 119)
            TraceLog(LOG_INFO, "AUTODBG frame=%d scroll=%.1f speed=%.1f score=%d ban=%d dead=%d jumps=%d deaths=%d run=%d",
                     frame, scrollX, speedCur, score, bananas, dead, jumps, deaths, runNo);
#endif

        updateGame(t, dt, jumpPressed);

        BeginDrawing();
            ClearBackground((Color){ 14, 40, 28, 255 });
            drawSkyScreen(t);
            drawCloudLayer(0.04f, 340.0f, 8.0f, 42.0f, t*1.4f, 7u, (Color){ 255, 244, 232, 210 });
            drawCloudLayer(0.09f, 430.0f, 22.0f, 60.0f, t*2.4f, 91u, (Color){ 255, 240, 228, 235 });
            drawStripLayer(0.14f, rcFar, 60.0f, 128.0f, WHITE);
            drawStripLayer(0.27f, rcMid, 70.0f, 128.0f, WHITE);
            drawStripLayer(0.45f, rcJungle, 82.0f, 128.0f, WHITE);
            drawStripLayer(0.65f, rcNear, 72.0f, 128.0f, WHITE);
            drawGameplayLayer(t);
            drawForegroundLayer(t);
            drawHud(t, frame);
        EndDrawing();

        sumFrame += GetFrameTime();
        if ((frame % 60) == 59)
        {
            if (FRAMES <= 0) TraceLog(LOG_INFO, "FRAME %d fps %d", frame + 1, GetFPS());
            scePowerTick(PSP_POWER_TICK_ALL);
        }
    }

    double elapsed = GetTime() - startTime;
    double avgMs = (frame > 0)? (elapsed*1000.0)/(double)frame : 0.0;
    double frameAvg = (frame > 0)? (sumFrame/(double)frame)*1000.0 : 0.0;
    double swapAvg = (PspCountersSwapCalls() > 0)?
                     (PspCountersSwapSeconds()/(double)PspCountersSwapCalls())*1000.0 : 0.0;
    TraceLog(LOG_INFO, "STATS frames=%d vsync=%d avg_ms=%.3f fps=%.2f",
             frame, VSYNC, avgMs, (avgMs > 0.0001)? 1000.0/avgMs : 0.0);
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frame, frameAvg,
             (frameAvg > 0.0)? 1000.0/frameAvg : 0.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", frame, frameAvg - swapAvg, swapAvg);
    PspCountersDump("JUNGLE", frame);
    TraceLog(LOG_INFO, "DONE frames %d", frame);

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }
    return 0;
}
