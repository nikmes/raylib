/*******************************************************************************************
*
*   psp_2d_jungle_run - infinite 2D side-scrolling jungle runner with parallax layers.
*
*   Written for this port (native PSPGU 2D path). Everything is generated procedurally:
*     - one 256x160 RGBA atlas (pixel-art runner frames, outlined high-contrast obstacles,
*       bananas, clouds, mountain/hill/jungle/near-tree tiles, ground tile, foreground
*       fronds, ground deco, ground shadows) built at boot from code - no external assets
*     - parallax layers driven by Camera2D (zoom 3 on a 240x136 canvas, offset -136 so the
*       ground sits at screen y=176; the 1.5x zoom makes every sprite and tile 1.5x bigger):
*       two cloud bands, far mountains 0.14, mid hills 0.27, jungle silhouette 0.45, near
*       trees 0.65, gameplay/ground 1.0, foreground fronds 1.35
*     - audio: CC0 rFXGen jump (spring.wav) and collect (coin.wav) sounds created in memory
*       with LoadWaveFromMemory/LoadSoundFromWave, plus a background tracker module
*       (mini1111.xm by tPORt, Mod Archive Distribution license, royalty-free with
*       attribution) played through the ME sequencer via LoadMusicStreamFromMemory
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
#include "audio_data.h"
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
#define ATLH 160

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

// 1-pixel dark outline around the opaque pixels inside a box (drawn into transparent
// pixels only). Gives sprites/obstacles a crisp silhouette against busy backgrounds.
static void aOutline(int x0, int y0, int w, int h, Color oc)
{
    Color *p = (Color *)atlasImg.data;
    unsigned char src[20*20];
    if ((w > 20) || (h > 20) || (x0 < 1) || (y0 < 1) || (x0 + w + 1 > ATLW) || (y0 + h + 1 > ATLH)) return;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            src[j*20 + i] = (p[(y0 + j)*ATLW + (x0 + i)].a != 0)? 1 : 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
        {
            if (src[j*20 + i]) continue;
            int hit = 0;
            if ((i > 0) && src[j*20 + i - 1]) hit = 1;
            if ((i + 1 < w) && src[j*20 + i + 1]) hit = 1;
            if ((j > 0) && src[(j - 1)*20 + i]) hit = 1;
            if ((j + 1 < h) && src[(j + 1)*20 + i]) hit = 1;
            if (hit) apx(x0 + i, y0 + j, oc);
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
    const Color outl = { 26, 22, 18, 255 };
    // rock: slot 10x9 at (88,25), content 8x7 at (89,26)
    {
        const int ox = 89, oy = 26;
        const Color base = { 150, 160, 172, 255 };
        const Color hi   = { 216, 224, 232, 255 };
        const Color hi2  = { 242, 247, 250, 255 };
        const Color dk   = { 92, 100, 114, 255 };
        const Color crk  = { 62, 68, 82, 255 };
        const Color moss = { 104, 178, 76, 255 };
        aellipse(ox + 3, oy + 3, 3, 3, base, 0.0f);
        aellipse(ox + 4, oy + 2, 3, 2, base, 0.0f);
        arect(ox + 1, oy + 6, 6, 1, dk);
        aellipse(ox + 3, oy + 2, 2, 1, hi, 0.0f);
        apx(ox + 3, oy + 1, hi2); apx(ox + 4, oy + 1, hi2);
        apx(ox + 2, oy + 2, hi); apx(ox + 6, oy + 2, hi);
        apx(ox + 3, oy + 4, crk); apx(ox + 4, oy + 5, crk); apx(ox + 5, oy + 4, crk);
        apx(ox + 2, oy + 2, moss); apx(ox + 3, oy + 2, moss); apx(ox + 1, oy + 3, moss);
        aOutline(88, 25, 10, 9, outl);
    }
    // log: slot 16x9 at (100,26), content 14x7 at (101,27)
    {
        const int ox = 101, oy = 27;
        const Color base = { 172, 110, 54, 255 };
        const Color hi   = { 218, 154, 82, 255 };
        const Color dk   = { 104, 62, 30, 255 };
        const Color bark = { 132, 80, 38, 255 };
        const Color cut  = { 238, 198, 130, 255 };
        const Color ring = { 152, 98, 46, 255 };
        const Color moss = { 112, 184, 76, 255 };
        arect(ox + 1, oy + 1, 10, 5, base);
        arect(ox + 1, oy + 1, 10, 1, hi);
        arect(ox + 1, oy + 5, 10, 1, dk);
        for (int k = 0; k < 4; k++)
        {
            apx(ox + 2 + k*2, oy + 3, bark);
            apx(ox + 3 + k*2, oy + 4, dk);
        }
        aellipse(ox + 11, oy + 3, 2, 2, cut, 0.0f);
        apx(ox + 11, oy + 3, ring);
        apx(ox + 12, oy + 2, ring);
        apx(ox + 2, oy + 1, moss); apx(ox + 3, oy + 1, moss);
        apx(ox + 7, oy + 1, moss);
        aOutline(100, 26, 16, 9, outl);
    }
    // stump: slot 11x14 at (118,21), content 9x12 at (119,22)
    {
        const int ox = 119, oy = 22;
        const Color base = { 138, 88, 46, 255 };
        const Color hi   = { 184, 126, 68, 255 };
        const Color dk   = { 88, 54, 28, 255 };
        const Color cut  = { 242, 200, 130, 255 };
        const Color cutD = { 194, 146, 86, 255 };
        const Color moss = { 112, 184, 76, 255 };
        arect(ox + 1, oy + 3, 7, 7, base);
        arect(ox + 1, oy + 3, 1, 7, hi);
        arect(ox + 7, oy + 3, 1, 7, dk);
        arect(ox + 4, oy + 4, 1, 5, dk);
        arect(ox + 5, oy + 5, 1, 4, hi);
        arect(ox + 1, oy + 1, 7, 2, cut);
        arect(ox + 3, oy + 1, 3, 1, cutD);
        apx(ox + 4, oy + 2, dk);
        apx(ox + 2, oy + 2, cutD);
        arect(ox + 0, oy + 9, 2, 2, dk);
        arect(ox + 7, oy + 9, 2, 2, dk);
        apx(ox + 1, oy + 3, moss); apx(ox + 2, oy + 3, moss);
        apx(ox + 6, oy + 3, moss);
        aOutline(118, 21, 11, 14, outl);
    }
    // thorn bush: slot 12x11 at (132,24), content 10x9 at (133,25)
    {
        const int ox = 133, oy = 25;
        const Color dgreen = { 32, 98, 44, 255 };
        const Color mgreen = { 56, 146, 60, 255 };
        const Color lgreen = { 110, 202, 86, 255 };
        const Color thorn  = { 82, 58, 30, 255 };
        const Color berry  = { 244, 60, 48, 255 };
        const Color berryH = { 255, 150, 120, 255 };
        const Color flower = { 252, 226, 88, 255 };
        aellipse(ox + 2, oy + 5, 2, 3, dgreen, 0.0f);
        aellipse(ox + 7, oy + 5, 2, 3, mgreen, 0.0f);
        aellipse(ox + 4, oy + 4, 3, 3, mgreen, 0.0f);
        aellipse(ox + 3, oy + 3, 2, 2, lgreen, 0.0f);
        apx(ox + 1, oy + 1, thorn); apx(ox + 5, oy + 1, thorn); apx(ox + 8, oy + 2, thorn);
        apx(ox + 0, oy + 4, thorn); apx(ox + 9, oy + 4, thorn);
        arect(ox + 3, oy + 4, 2, 2, berry); apx(ox + 4, oy + 4, berryH);
        arect(ox + 6, oy + 6, 2, 2, berry); apx(ox + 7, oy + 6, berryH);
        apx(ox + 1, oy + 6, berry); apx(ox + 1, oy + 7, berry);
        apx(ox + 2, oy + 2, flower); apx(ox + 6, oy + 3, flower); apx(ox + 6, oy + 4, flower);
        arect(ox + 2, oy + 8, 6, 1, dgreen);
        aOutline(132, 24, 12, 11, outl);
    }
    // banana: slot 8x8 at (146,27), content 6x6 at (147,28)
    {
        const int ox = 147, oy = 28;
        const Color y   = { 255, 226, 92, 255 };
        const Color yH  = { 255, 248, 182, 255 };
        const Color yD  = { 226, 168, 46, 255 };
        const Color tip = { 150, 100, 40, 255 };
        apx(ox + 1, oy + 1, tip); apx(ox + 2, oy + 0, y); apx(ox + 3, oy + 0, yH);
        apx(ox + 0, oy + 2, tip);
        apx(ox + 2, oy + 1, yH); apx(ox + 3, oy + 1, yD);
        apx(ox + 1, oy + 2, y); apx(ox + 2, oy + 2, y); apx(ox + 4, oy + 1, tip);
        apx(ox + 1, oy + 3, y); apx(ox + 2, oy + 3, yD); apx(ox + 3, oy + 2, yH);
        apx(ox + 2, oy + 4, y); apx(ox + 3, oy + 3, yD); apx(ox + 4, oy + 2, tip);
        apx(ox + 3, oy + 4, y); apx(ox + 4, oy + 3, yD);
        apx(ox + 4, oy + 4, tip);
        aOutline(146, 27, 8, 8, (Color){ 56, 36, 14, 255 });
    }
    // leaf: slot 5x4 at (156,31)
    {
        const int ox = 156, oy = 31;
        const Color g = { 104, 176, 70, 255 };
        const Color gD = { 62, 128, 46, 255 };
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
    // Far mountains (0,40,128,32): hazy blue ridge, periodic over 128 px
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
            apx(x, 40 + y, c);
        }
    }
    // Mid hills (128,40,128,32): green rolling ridge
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
            apx(128 + x, 40 + y, c);
        }
    }
    // Jungle canopy silhouette (0,72,128,32): ragged dark canopy, solid below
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
            apx(x, 72 + y, c);
        }
    }
    // Ground tile (0,104,32,32): grass cap + soil strata + stones (seamless)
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
            apx(x, 104 + y, c);
        }
    }
    // Foreground frond strip (32,104,128,16)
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
            apx(32 + x, 104 + y, c);
        }
    }
    // Foreground bush (160,104,24,16)
    {
        const int ox = 160, oy = 104;
        aellipse(ox + 7, oy + 11, 6, 4, (Color){ 18, 62, 40, 255 }, 0.0f);
        aellipse(ox + 15, oy + 10, 7, 5, (Color){ 14, 52, 36, 255 }, 0.0f);
        aellipse(ox + 11, oy + 8, 5, 3, (Color){ 26, 82, 50, 255 }, 0.0f);
        aellipse(ox + 19, oy + 12, 4, 3, (Color){ 18, 66, 42, 255 }, 0.0f);
        apx(ox + 5, oy + 7, (Color){ 34, 96, 56, 255 });
        apx(ox + 14, oy + 4, (Color){ 30, 88, 52, 255 });
        arect(ox + 3, oy + 14, 18, 2, (Color){ 12, 44, 30, 255 });
    }
    // Foreground fern (184,104,20,14)
    {
        const int ox = 184, oy = 104;
        for (int i = -2; i <= 2; i++)
        {
            int tipx = ox + 9 + i*4;
            int tipy = oy + 3 + ((i < 0)? -i : i);
            for (int st = 0; st < 12; st++)
            {
                int x = ox + 9 + (int)((float)(tipx - (ox + 9))*(float)st/12.0f);
                int y = oy + 14 - (int)((float)(14 - tipy + oy)*(float)st/12.0f);
                apx(x, y, (Color){ 16, 58, 38, 255 });
                if (st > 7) apx(x, y + 1, (Color){ 22, 74, 46, 255 });
            }
        }
    }
    // Ground deco sprites
    {
        // tuft A (0,142,6,4)
        for (int i = 0; i < 5; i++)
        {
            int h = 2 + (int)(hash32((unsigned)(i*11 + 3)) & 1u);
            for (int y = 4 - h; y < 4; y++) apx(0 + i, 142 + y, (y == 4 - h)? (Color){ 122, 198, 88, 255 } : (Color){ 76, 156, 60, 255 });
        }
        // tuft B (8,142,5,4)
        for (int i = 0; i < 5; i++)
        {
            int h = 1 + (int)(hash32((unsigned)(i*13 + 9)) & 2u);
            if (h < 2) h = 2;
            for (int y = 4 - h; y < 4; y++) apx(8 + i, 142 + y, (y == 4 - h)? (Color){ 112, 186, 82, 255 } : (Color){ 66, 140, 56, 255 });
        }
        // flower (16,140,4,6)
        arect(17, 141, 1, 5, (Color){ 68, 146, 58, 255 });
        arect(16, 140, 3, 2, (Color){ 240, 96, 78, 255 });
        apx(17, 140, (Color){ 252, 220, 96, 255 });
        apx(15, 142, (Color){ 90, 162, 68, 255 });
        apx(19, 142, (Color){ 90, 162, 68, 255 });
        // pebble (24,143,4,3)
        arect(24, 143, 4, 3, (Color){ 144, 138, 128, 255 });
        arect(24, 145, 4, 1, (Color){ 104, 100, 92, 255 });
        apx(25, 143, (Color){ 184, 178, 166, 255 });
    }
    // Ground shadows (dark translucent ellipses): player 10x4, small 14x4, large 18x4
    aellipse(160 + 5, 124, 5, 2, (Color){ 8, 26, 14, 140 }, 0.55f);
    aellipse(172 + 7, 124, 7, 2, (Color){ 8, 26, 14, 140 }, 0.55f);
    aellipse(188 + 9, 124, 9, 2, (Color){ 8, 26, 14, 140 }, 0.55f);
}

static void buildAtlas(void)
{
    atlasImg = GenImageColor(ATLW, ATLH, BLANK);
    const Color plOut = { 26, 20, 18, 255 };
    for (int f = 0; f < 6; f++)
    {
        genPlayerFrame(1 + f*14, 1, f);
        aOutline(f*14, 0, 14, 18, plOut);
    }
    genObstacles();
    genCloud(170, 2, 32, 12, 17u, (Color){ 255, 250, 238, 225 }, (Color){ 226, 208, 198, 215 });
    genCloud(204, 4, 22, 9, 29u, (Color){ 255, 248, 236, 215 }, (Color){ 228, 212, 202, 200 });
    genCloud(228, 5, 16, 6, 41u, (Color){ 255, 250, 240, 190 }, (Color){ 232, 216, 206, 175 });
    genCloud(204, 104, 40, 14, 53u, (Color){ 255, 250, 240, 230 }, (Color){ 228, 210, 200, 215 });
    genStrips();

    atlas = LoadTextureFromImage(atlasImg);
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);
    UnloadImage(atlasImg);
}

/* ------------------------------------------------------------------------------------------
 * Procedural background trees: 16 unique skeletons generated at boot (8 large near trees +
 * 8 smaller mid-distance trees) with structural alternates:
 *   - recursive branching (L-system-style rewrite: a limb spawns 2-3 children at jittered
 *     angles, shorter and thinner each level) for oak / tall / emergent species
 *   - biased random-walk trunk curvature, quadratic-Bezier drooping fronds for palms
 *   - leaf clusters at branch tips, tiered horizontal branches for the emergent species
 * The RNG is seeded from the boot clock, so every launch gets a fresh jungle backdrop.
 * ---------------------------------------------------------------------------------------- */

#define TREE_W 32
#define TREE_H 48
#define TREE_COLS 8
#define TREE_ROWS 2
#define TREEW (TREE_W*TREE_COLS)
#define TREEH (TREE_H*TREE_ROWS)

static Image treeImg;
static Texture2D treeTex;
static unsigned int treeBootSeed;

typedef struct { unsigned int s; } TrRng;

static inline float trnd(TrRng *r)
{
    r->s ^= r->s << 13;
    r->s ^= r->s >> 17;
    r->s ^= r->s << 5;
    return (float)(r->s & 0xFFFFFFu)/16777215.0f;
}

typedef struct { Color hi, mid, dk; } LeafPal;

static void tpx(int ox, int oy, int x, int y, Color c)
{
    if ((x < 0) || (y < 0) || (x >= TREE_W) || (y >= TREE_H)) return;
    Color *p = (Color *)treeImg.data;
    p[(oy + y)*TREEW + (ox + x)] = c;
}

static void tdisc(int ox, int oy, float cx, float cy, float r, Color c)
{
    int ir = (int)ceilf(r);
    for (int j = -ir; j <= ir; j++)
        for (int i = -ir; i <= ir; i++)
            if ((float)(i*i + j*j) <= r*r) tpx(ox, oy, (int)(cx + 0.5f) + i, (int)(cy + 0.5f) + j, c);
}

// Tapered shaded limb segment (rounded cross-section, light on the left, dark on the right)
static void tline(int ox, int oy, float x0, float y0, float x1, float y1, float r0, float r1,
                  Color base, Color hi, Color dk)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx*dx + dy*dy);
    int steps = (int)(len*1.5f) + 1;
    for (int st = 0; st <= steps; st++)
    {
        float t = (float)st/(float)steps;
        float x = x0 + dx*t, y = y0 + dy*t;
        float r = r0 + (r1 - r0)*t;
        if (r < 0.45f) r = 0.45f;
        int ir = (int)ceilf(r);
        for (int j = -ir; j <= ir; j++)
            for (int i = -ir; i <= ir; i++)
            {
                if ((float)(i*i + j*j) > r*r) continue;
                Color c = base;
                if ((float)i < -r*0.30f) c = hi;
                else if ((float)i > r*0.35f) c = dk;
                tpx(ox, oy, (int)(x + 0.5f) + i, (int)(y + 0.5f) + j, c);
            }
    }
}

static void tleafCluster(int ox, int oy, float cx, float cy, float r, const LeafPal *lf, TrRng *rg)
{
    // dark under-blob, mid body, light top-left highlights + a few dither pixels
    tdisc(ox, oy, cx + 0.6f, cy + 0.7f, r, lf->dk);
    tdisc(ox, oy, cx - 0.4f, cy - 0.2f, r*0.86f, lf->mid);
    tdisc(ox, oy, cx - r*0.35f, cy - r*0.42f, r*0.52f, lf->hi);
    for (int k = 0; k < 4; k++)
    {
        int px = (int)(cx + (trnd(rg) - 0.5f)*r*2.2f);
        int py = (int)(cy + (trnd(rg) - 0.5f)*r*1.8f);
        tpx(ox, oy, px, py, (trnd(rg) < 0.5f)? lf->hi : lf->dk);
    }
}

// Recursive branching skeleton: a limb (curved over 2-3 pieces) splits into 2-3 children at
// jittered angles, shrinking in length and thickness each level; tips carry leaf clusters.
static void growLimb(int ox, int oy, float x, float y, float ang, float len, float thick, int depth,
                     int maxDepth, float spread, int kids, TrRng *rg,
                     Color tBase, Color tHi, Color tDk, const LeafPal *lf)
{
    float px = x, py = y, a = ang;
    int segs = (depth >= maxDepth - 1)? 3 : 2;
    for (int sg = 0; sg < segs; sg++)
    {
        float segLen = len/(float)segs;
        float na = a + (trnd(rg) - 0.5f)*0.20f;
        float nx = px + sinf(na)*segLen;
        float ny = py - cosf(na)*segLen;
        float r0 = thick*(1.0f - 0.42f*(float)sg/(float)segs);
        float r1 = thick*(1.0f - 0.42f*(float)(sg + 1)/(float)segs);
        tline(ox, oy, px, py, nx, ny, r0, r1, tBase, tHi, tDk);
        px = nx; py = ny; a = na;
    }
    if (depth <= 0)
    {
        tleafCluster(ox, oy, px, py, 2.9f + 2.4f*trnd(rg), lf, rg);
        return;
    }
    if (depth == 1) tleafCluster(ox, oy, px + (trnd(rg) - 0.5f)*2.0f, py, 2.2f + 1.6f*trnd(rg), lf, rg);
    int n = kids;
    if ((depth < maxDepth) && (trnd(rg) < 0.35f)) n = 3;
    if (thick < 0.8f) n = 1;
    for (int k = 0; k < n; k++)
    {
        float t = (n == 1)? 0.0f : (float)k/(float)(n - 1) - 0.5f;
        float ca = a + t*2.0f*spread + (trnd(rg) - 0.5f)*0.32f;
        float cl = len*(0.56f + 0.24f*trnd(rg));
        float ct = thick*0.66f;
        if (ct < 0.62f) ct = 0.62f;
        growLimb(ox, oy, px, py, ca, cl, ct, depth - 1, maxDepth, spread*0.92f, kids, rg, tBase, tHi, tDk, lf);
    }
}

// Quadratic Bezier frond: tapered frond drooping outward from the palm crown.
static void tfrond(int ox, int oy, float x0, float y0, float cx, float cy, float x1, float y1,
                   float r0, const LeafPal *lf)
{
    float px = x0, py = y0;
    for (int i = 1; i <= 9; i++)
    {
        float t = (float)i/9.0f;
        float u = 1.0f - t;
        float x = u*u*x0 + 2.0f*u*t*cx + t*t*x1;
        float y = u*u*y0 + 2.0f*u*t*cy + t*t*y1;
        float r = r0*(1.0f - 0.72f*t);
        if (r < 0.55f) r = 0.55f;
        tline(ox, oy, px, py, x, y, r, r*0.9f, lf->mid, lf->hi, lf->dk);
        px = x; py = y;
    }
}

static void mixHaze(Color *c, float k)
{
    const Color haze = { 146, 182, 162, 255 };
    *c = mixc(*c, haze, k);
}

static void genTreeSprite(int col, int row, unsigned int seed)
{
    const int ox = col*TREE_W, oy = row*TREE_H;
    TrRng rg; rg.s = seed? seed : 1u;
    for (int i = 0; i < 4; i++) (void)trnd(&rg);

    static const LeafPal palettes[4] = {
        { { 78, 160, 76, 255 }, { 46, 116, 56, 255 }, { 26, 78, 42, 255 } },  // fresh jungle green
        { { 96, 172, 86, 255 }, { 58, 130, 62, 255 }, { 32, 88, 48, 255 } },  // yellow-green
        { { 66, 148, 100, 255 }, { 38, 104, 70, 255 }, { 22, 68, 46, 255 } }, // teal-green
        { { 122, 174, 78, 255 }, { 78, 132, 56, 255 }, { 40, 86, 42, 255 } }, // olive
    };
    LeafPal lf = palettes[(int)(trnd(&rg)*4.0f) & 3];
    Color tBase = { 86, 60, 34, 255 };
    Color tHi   = { 118, 84, 48, 255 };
    Color tDk   = { 52, 36, 20, 255 };
    float tv = trnd(&rg);
    if (tv < 0.35f) { tBase = (Color){ 92, 68, 44, 255 }; tHi = (Color){ 128, 96, 64, 255 }; tDk = (Color){ 56, 40, 26, 255 }; }
    else if (tv < 0.6f) { tBase = (Color){ 76, 62, 48, 255 }; tHi = (Color){ 108, 90, 70, 255 }; tDk = (Color){ 46, 36, 26, 255 }; }
    if (row == 1)
    {
        mixHaze(&lf.hi, 0.22f); mixHaze(&lf.mid, 0.24f); mixHaze(&lf.dk, 0.26f);
        mixHaze(&tBase, 0.22f); mixHaze(&tHi, 0.22f); mixHaze(&tDk, 0.22f);
    }

    int species = (int)(trnd(&rg)*4.0f);
    if (species > 3) species = 3;
    float sc = (row == 0)? (0.92f + 0.16f*trnd(&rg)) : (0.62f + 0.12f*trnd(&rg));
    float baseY = 46.0f;

    if (species == 2)
    {
        // palm / banana: random-walk curved trunk + bezier fronds
        float height = 27.0f*sc + 4.0f*trnd(&rg);
        float lean = (trnd(&rg) - 0.5f)*0.52f;
        float shift = sinf(lean)*(height*0.5f);
        float px = 16.0f - shift*0.65f;
        float py = baseY;
        float ang = lean;
        float segH = height/5.0f;
        for (int i = 0; i < 5; i++)
        {
            ang += (trnd(&rg) - 0.5f)*0.15f;
            float nx = px + sinf(ang)*segH;
            float ny = py - cosf(ang)*segH;
            tline(ox, oy, px, py, nx, ny, 2.5f - 0.42f*(float)i, 2.1f - 0.42f*(float)i, tBase, tHi, tDk);
            px = nx; py = ny;
        }
        int nf = 5 + (int)(trnd(&rg)*3.0f);
        for (int i = 0; i < nf; i++)
        {
            float a = -1.35f + 2.7f*(float)i/(float)(nf - 1) + (trnd(&rg) - 0.5f)*0.22f;
            float len = 6.0f + 2.4f*trnd(&rg);
            float ex = px + sinf(a)*len*1.15f;
            float ey = py - cosf(a)*len*0.55f + len*0.34f;
            float cx2 = px + sinf(a)*len*0.55f;
            float cy2 = py - cosf(a)*len*0.95f;
            tfrond(ox, oy, px, py, cx2, cy2, ex, ey, 1.9f, &lf);
        }
        // small fruit dots under the crown
        for (int i = 0; i < 3; i++)
            tdisc(ox, oy, px - 3.0f + 3.0f*(float)i, py + 2.2f, 1.05f, (Color){ 190, 128, 46, 255 });
        return;
    }

    if (species == 1)
    {
        // tall emergent with tiered horizontal branches
        float height = 31.0f*sc + 3.0f;
        float lean = (trnd(&rg) - 0.5f)*0.12f;
        float x = 16.0f - sinf(lean)*height*0.4f;
        float y = baseY;
        float a = lean;
        float segH = height/4.0f;
        float thick = 2.5f;
        float txp[5], typ[5];
        for (int i = 0; i < 4; i++)
        {
            txp[i] = x; typ[i] = y;
            a += (trnd(&rg) - 0.5f)*0.10f;
            float nx = x + sinf(a)*segH;
            float ny = y - cosf(a)*segH;
            tline(ox, oy, x, y, nx, ny, thick, thick*0.82f, tBase, tHi, tDk);
            thick *= 0.86f;
            x = nx; y = ny;
        }
        txp[4] = x; typ[4] = y;
        int tiers = 2 + (int)(trnd(&rg)*2.0f);
        for (int ti = 0; ti < tiers; ti++)
        {
            float fr = 0.55f + 0.30f*(float)ti + 0.08f*trnd(&rg);
            if (fr > 0.92f) fr = 0.92f;
            float sx = x + (txp[0] - x)*fr + (trnd(&rg) - 0.5f)*1.5f;
            float sy = y + (typ[0] - y)*fr;
            for (int side = -1; side <= 1; side += 2)
            {
                float ba = (float)side*(1.02f + 0.32f*trnd(&rg));
                float bl = 5.5f*sc + 2.2f*trnd(&rg);
                growLimb(ox, oy, sx, sy, ba, bl, 1.15f, 1, 1, 0.55f, 2, &rg, tBase, tHi, tDk, &lf);
            }
        }
        tleafCluster(ox, oy, x, y - 1.0f, 3.4f + 1.6f*trnd(&rg), &lf, &rg);
        return;
    }

    if (species == 3)
    {
        // broad dome oak: short trunk then a dense multi-level recursive crown
        float trunk = 13.0f*sc + 2.0f;
        float lean = (trnd(&rg) - 0.5f)*0.22f;
        float x = 16.0f - sinf(lean)*trunk*0.4f;
        float y = baseY;
        float nx = x + sinf(lean)*trunk;
        float ny = y - cosf(lean)*trunk;
        tline(ox, oy, x, y, nx, ny, 3.0f, 2.2f, tBase, tHi, tDk);
        int kids = 2 + (int)(trnd(&rg)*2.0f);
        float spread = 0.62f + 0.16f*trnd(&rg);
        for (int k = 0; k < kids; k++)
        {
            float t = (float)k/(float)(kids - 1) - 0.5f;
            float ba = lean + t*1.9f*spread + (trnd(&rg) - 0.5f)*0.18f;
            float bl = (9.0f + 2.5f*trnd(&rg))*sc;
            growLimb(ox, oy, nx, ny, ba, bl, 1.9f, 3, 3, spread, 2, &rg, tBase, tHi, tDk, &lf);
        }
        tleafCluster(ox, oy, nx, ny - 1.5f, 3.0f + 1.4f*trnd(&rg), &lf, &rg);
        return;
    }

    // species 0: tall broadleaf forest tree
    {
        float trunk = 18.0f*sc + 2.0f;
        float lean = (trnd(&rg) - 0.5f)*0.20f;
        float x = 16.0f - sinf(lean)*trunk*0.4f;
        float y = baseY;
        float nx = x + sinf(lean)*trunk;
        float ny = y - cosf(lean)*trunk;
        tline(ox, oy, x, y, nx, ny, 2.9f, 2.0f, tBase, tHi, tDk);
        float spread = 0.46f + 0.16f*trnd(&rg);
        growLimb(ox, oy, nx, ny, lean, 8.5f*sc + 2.0f, 1.8f, 4, 4, spread, 2, &rg, tBase, tHi, tDk, &lf);
    }
}

static void buildTreeAtlas(void)
{
    treeImg = GenImageColor(TREEW, TREEH, BLANK);
    unsigned int seed = (unsigned int)((long long)(GetTime()*1000000.0)) * 2654435761u;
    seed ^= (unsigned int)(uintptr_t)&seed;
    seed ^= 0xA53C9E1Du;
    if (seed == 0u) seed = 1u;
    treeBootSeed = seed;
    for (int row = 0; row < TREE_ROWS; row++)
        for (int col = 0; col < TREE_COLS; col++)
        {
            unsigned int sd = hash32(seed ^ ((unsigned int)(row*TREE_COLS + col)*0x9E3779B1u));
            genTreeSprite(col, row, sd);
        }
    treeTex = LoadTextureFromImage(treeImg);
    SetTextureFilter(treeTex, TEXTURE_FILTER_POINT);
    UnloadImage(treeImg);
    TraceLog(LOG_INFO, "JUNGLE trees seed=%08x variants=%d", treeBootSeed, TREE_COLS*TREE_ROWS);
}

/* atlas source rectangles */
static const Rectangle rcPlayer[6] = {
    { 1, 1, 12, 16 }, { 15, 1, 12, 16 }, { 29, 1, 12, 16 },
    { 43, 1, 12, 16 }, { 57, 1, 12, 16 }, { 71, 1, 12, 16 }
};
static const Rectangle rcBanana = { 146, 27, 8, 8 };
static const Rectangle rcLeaf   = { 156, 31, 5, 4 };
static const Rectangle rcCloudBig   = { 170, 2, 32, 12 };
static const Rectangle rcCloudSmall = { 204, 4, 22, 9 };
static const Rectangle rcCloudWisp  = { 228, 5, 16, 6 };
static const Rectangle rcCloudBig2  = { 204, 104, 40, 14 };
static const Rectangle rcFar    = { 0, 40, 128, 32 };
static const Rectangle rcMid    = { 128, 40, 128, 32 };
static const Rectangle rcJungle = { 0, 72, 128, 32 };
static const Rectangle rcGround = { 0, 104, 32, 32 };
static const Rectangle rcFgStrip = { 32, 104, 128, 16 };
static const Rectangle rcFgBush = { 160, 104, 24, 16 };
static const Rectangle rcFgFern = { 184, 104, 20, 14 };
static const Rectangle rcTuftA  = { 0, 142, 6, 4 };
static const Rectangle rcTuftB  = { 8, 142, 5, 4 };
static const Rectangle rcFlower = { 16, 140, 4, 6 };
static const Rectangle rcPebble = { 24, 143, 4, 3 };
static const Rectangle rcShadowP = { 160, 122, 10, 4 };
static const Rectangle rcShadowS = { 172, 122, 14, 4 };
static const Rectangle rcShadowL = { 188, 122, 18, 4 };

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

static Sound sJump = { 0 };
static Sound sCoin = { 0 };
static Music bgm = { 0 };
static int jumpOk = 0, coinOk = 0, musicOk = 0;

static const int obstSrcX[4] = { 88, 100, 118, 132 };
static const int obstSrcY[4] = { 25,  26,  21,  24 };
static const int obstSrcW[4] = { 10,  16,  11,  12 };
static const int obstSrcH[4] = {  9,   9,  14,  11 };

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
        static const float hts[4]  = { 24.0f, 30.0f, 30.0f, 24.0f };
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
            if (jumpOk) PlaySound(sJump);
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
                    if (coinOk) PlaySound(sCoin);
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
    // jump so the apex lands on the obstacle centre (works for wide logs and pairs)
    float px = scrollX + PLAYER_X;
    for (int i = 0; i < obstN; i++)
    {
        float cx = obst[i].x + (float)obstSrcW[obst[i].type]*0.5f;
        float tc = (cx - px)/speedCur;
        if ((tc > -0.02f) && (tc < 0.26f)) return 1;
    }
    return 0;
}
#endif

/* ------------------------------------------------------------------------------------------
 * Rendering: Camera2D parallax layers (240x136 logical, zoom 2)
 * ---------------------------------------------------------------------------------------- */

// Zoom 3 on the 240x136 canvas: every sprite/tile draws 1.5x bigger than the zoom-2 build.
// offset.y = -136 puts logical y=136 at the bottom of the screen, so the ground top
// (GROUND_Y=104) sits at screen y = 104*3 - 136 = 176.
static Camera2D makeCam(float targetX)
{
    Camera2D c = { 0 };
    c.target = (Vector2){ targetX, 0.0f };
    c.offset = (Vector2){ 0.0f, -136.0f };
    c.rotation = 0.0f;
    c.zoom = 3.0f;
    return c;
}

static void drawSkyScreen(float t)
{
    (void)t;
    // screen-space gradient (480x272); logical ground top Y=104 maps to screen y=176
    DrawRectangleGradientV(0, 0, VW*S, 92, (Color){ 28, 92, 148, 255 }, (Color){ 110, 174, 208, 255 });
    DrawRectangleGradientV(0, 92, VW*S, 84, (Color){ 110, 174, 208, 255 }, (Color){ 252, 224, 166, 255 });
    DrawRectangle(0, 176, VW*S, VH*S - 176, (Color){ 16, 44, 30, 255 });

    // sun + hazy halo (1.5x scene scale)
    DrawCircle(392, 54, 92, (Color){ 255, 228, 158, 32 });
    DrawCircle(392, 54, 60, (Color){ 255, 234, 176, 62 });
    DrawCircle(392, 54, 36, (Color){ 255, 246, 198, 255 });
    DrawCircle(384, 46, 11, (Color){ 255, 252, 230, 255 });

    // warm horizon mist bands
    DrawRectangle(0, 138, VW*S, 12, (Color){ 255, 220, 164, 46 });
    DrawRectangle(0, 156, VW*S, 12, (Color){ 255, 214, 150, 34 });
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

// Stream individual procedural trees on a parallax layer (row 0 = large near trees,
// row 1 = smaller hazed mid-distance trees); hashed gaps/positions/variants per period.
static void drawTreeLayer(float factor, float period, int row, unsigned seed)
{
    float tx = floorf(scrollX*factor + 0.5f);
    Camera2D cam = makeCam(tx);
    BeginMode2D(cam);
    int k0 = (int)floorf((tx - TREE_W)/period);
    int k1 = (int)floorf((tx + VW + 8.0f)/period);
    for (int k = k0; k <= k1; k++)
    {
        unsigned id = (unsigned)k*73u + seed;
        if (hf(id, 31u) < 0.22f) continue;
        int variant = (int)(hf(id, 37u)*8.0f);
        if (variant > 7) variant = 7;
        float x = (float)k*period + hf(id, 41u)*(period - (float)TREE_W);
        DrawTexturePro(treeTex, (Rectangle){ (float)(variant*TREE_W), (float)(row*TREE_H), (float)TREE_W, (float)TREE_H },
                       (Rectangle){ floorf(x), GROUND_Y - 46.0f, (float)TREE_W, (float)TREE_H },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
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

    // ground shadows under obstacles + player (anchor them on the grass and add contrast)
    for (int i = 0; i < obstN; i++)
    {
        float dx = floorf(obst[i].x) - camX;
        if ((dx < -24.0f) || (dx > VW + 12.0f)) continue;
        int ty = obst[i].type;
        const Rectangle *sh = (obstSrcW[ty] > 11)? &rcShadowL : &rcShadowS;
        float sx = floorf(obst[i].x) + (float)obstSrcW[ty]*0.5f - (float)sh->width*0.5f;
        DrawTexturePro(atlas, *sh, (Rectangle){ sx, GROUND_Y - 3.0f, (float)sh->width, 4.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
    DrawTexturePro(atlas, rcShadowP, (Rectangle){ camX + PLAYER_X - 5.0f, GROUND_Y - 3.0f, 10.0f, 4.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);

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
        DrawTexturePro(atlas, rcBanana, (Rectangle){ floorf(coins[i].x - 4.0f),
                                                     floorf(coins[i].y - 4.0f) - bob, 8.0f, 8.0f },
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
            float y = 50.0f + 66.0f*hf(id, 83u) + 3.5f*sinf(t*1.7f + (float)k*1.3f);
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
 * Audio: jump/collect SFX + background XM module (ME sequencer, royalty-free assets)
 * ---------------------------------------------------------------------------------------- */

static void audioInit(void)
{
    InitAudioDevice();
    if (!IsAudioDeviceReady())
    {
        TraceLog(LOG_WARNING, "JUNGLE audio device unavailable");
        return;
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_spring_wav, (int)sizeof(audio_spring_wav));
        if (IsWaveValid(w))
        {
            sJump = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sJump)) { SetSoundVolume(sJump, 0.55f); jumpOk = 1; }
        }
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_coin_wav, (int)sizeof(audio_coin_wav));
        if (IsWaveValid(w))
        {
            sCoin = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sCoin)) { SetSoundVolume(sCoin, 0.65f); coinOk = 1; }
        }
    }
    bgm = LoadMusicStreamFromMemory(".xm", audio_mini1111_xm, (int)sizeof(audio_mini1111_xm));
    if (IsMusicValid(bgm))
    {
        SetMusicVolume(bgm, 0.5f);
        PlayMusicStream(bgm);
        musicOk = 1;
    }
    TraceLog(LOG_INFO, "JUNGLE audio jump=%d coin=%d music=%d xmBytes=%d",
             jumpOk, coinOk, musicOk, (int)sizeof(audio_mini1111_xm));
}

static void audioClose(void)
{
    if (musicOk) { StopMusicStream(bgm); UnloadMusicStream(bgm); musicOk = 0; }
    if (jumpOk) { UnloadSound(sJump); jumpOk = 0; }
    if (coinOk) { UnloadSound(sCoin); coinOk = 0; }
    CloseAudioDevice();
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
    buildTreeAtlas();
    hudInit();
    audioInit();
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
        if (musicOk) UpdateMusicStream(bgm);

        BeginDrawing();
            ClearBackground((Color){ 14, 40, 28, 255 });
            drawSkyScreen(t);
            drawCloudLayer(0.04f, 340.0f, 48.0f, 82.0f, t*1.4f, 7u, (Color){ 255, 244, 232, 210 });
            drawCloudLayer(0.09f, 430.0f, 54.0f, 90.0f, t*2.4f, 91u, (Color){ 255, 240, 228, 235 });
            drawStripLayer(0.14f, rcFar, 64.0f, 128.0f, WHITE);
            drawStripLayer(0.27f, rcMid, 76.0f, 128.0f, WHITE);
            drawStripLayer(0.45f, rcJungle, 84.0f, 128.0f, WHITE);
            drawTreeLayer(0.50f, 74.0f, 1, 0x51u);
            drawTreeLayer(0.65f, 56.0f, 0, 0x77u);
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
    audioClose();
    TraceLog(LOG_INFO, "DONE frames %d", frame);

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }
    return 0;
}
