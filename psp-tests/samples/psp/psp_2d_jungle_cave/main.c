/*******************************************************************************************
*
*   psp_2d_jungle_cave - Spelunky-style cave explorer with procedural rooms, ropes, pistol,
*   pots and chicks (native PSPGU 2D path).
*
*   Written for this port. Everything is generated procedurally at boot:
*     - one 256x128 RGBA atlas (surface cave rock / four seamless deep-rock fill variants /
*       one-way platform / rope / pot / torch tiles, two chick frames, potion, 6 player frames
*       + 6 mirrored left-facing copies) built from code
*       - no external assets; rock uses an autotile scheme: every rock cell draws a seamless
*       rock-slab fill variant (4 variants, periodic mottling + crack network + specks), then
*       a 12x12 rim overlay selected by the 4-bit exposure mask (N/E/S/W air contact) adds
*       bright top/left lit rims, dark right/bottom shadow rims and corner bevels, so floors,
*       walls, ceilings and stacked rock blend into one continuous rock mass with lit edges
*     - level layout follows the Spelunky room-graph method: a 4x4 grid of 10x8 tile rooms
*       (40x32 tiles = 480x384 logical px) connected by a randomized Kruskal spanning tree
*       plus a few optional loop edges; rooms are stamped from 8 hand-designed ASCII
*       templates (rock, empty, one-way platform, rope, pot), then doorways (2-tile wide at
*       mid height on horizontal exits, carved vertical shafts with a continuous climbing
*       rope on vertical exits) are carved; a BFS asserts all 16 rooms are reachable
*     - population: one mandatory chick per room (plus 50% extra), 50% extra pots, template
*       pots, 3-5 free potions, and the start-room tutorial pot which always drops a potion;
*       breaking a pot has a 70% chance (hash of level seed + cell) to spawn a potion
*     - platformer: run, jump with height cut, one-way platforms, ladders (ropes) that span
*       room boundaries, pistol with 0.22 s cooldown and 8 live bullets, pots break on touch
*       or bullet hit; collecting every chick completes the cave -> next cave (new seed)
*     - camera: Camera2D on a 240x136 canvas, zoom 3 (1.5x sprites), target clamped to the
*       level and rounded to integer logical pixels, visible area ~160x90.7 logical px
*       (13x8 tiles); screen-space cave gradient + two scrolling silhouette strips
*     - audio: CC0 rFXGen jump/collect sounds (spring.wav, coin.wav) and a royalty-free
*       tracker module (mini1111.xm by tPORt, Mod Archive Distribution license, with
*       attribution) via the ME sequencer
*     - lighting: wall torches (mounted on side rock walls) and hanging oil lamps (hanging
*       from rock ceilings / block undersides and swinging on their chain) are placed per
*       room on rock surfaces, 1-2 torches + 0-1 lamp per room, with a fixed left-wall torch
*       and ceiling lamp in the start room. Each carries a warm flickering point light
*       through the platform 2D lightmap (platforms/rlpsp_light2d.h): dark blue-grey cave
*       ambient plus additive warm lights multiplied over the scene, plus an additive warm
*       radial glow (soft 64x64 halo) drawn over the frame after the lightmap so the round
*       light pool around every torch/lamp is clearly visible. Per-light seed phases drive
*       radius/brightness/position tremble; lamps also swing (+-0.39 rad) around the rock
*       anchor and their light travels with the lamp body; torches use two flame frames
*     - parallax backdrop: cool cave-haze gradient behind three procedural 128x96 silhouette
*       layers (periodic in x, point filtered, 3x screen scale): distant arch wall with tunnel
*       openings + foothill ridge (factor 0.10), mid rock pillars + ceiling stalactites
*       (0.22), dark near rock lip + big hanging stalactite teeth (0.42), each with lit rim
*       edges and hash speckles, plus gentle vertical parallax and far-layer drift
*     - decoration (non-interactive, placed by level-seed hash): hanging vines under rock
*       ceilings, moss strips on top-facing rock, grass tufts / ferns / mushrooms on floors,
*       water drips falling from exposed rock undersides with landing splashes, lying
*       skeletons and treasure chests (closed or open) in the rooms; the start room has one
*       skeleton and one chest for onboarding
*
*   Build:
*       make                 600-frame capture run (deterministic frame-indexed simulation)
*       make FRAMES=0        play until power-off
*       make VSYNC=0         uncapped
*       make CLOCK=333       raise a PSP-1000 (Lane A) to 333/166 MHz
*       make DEBUG_FLAGS="-DCAVE_TEST"  scripted run: shoot pot, collect, climb rope,
*                                        jump to ledge, break pot, forced completion, next cave
*       make LIGHTS=0        no light pass (control arm)
*       make LIGHT_DOWNSCALE=3  coarser lightmap target (default 2)
*
*   Controls:
*       D-pad            run; up/down grabs and climbs ropes
*       X (cross)        jump (release early for a short hop); next cave when complete
*       Square           shoot pistol (breaks pots)
*       START            next cave when complete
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
#include "platforms/rlpsp_light2d.h"
#include "audio_data.h"
#include "psp_counters.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_2d_jungle_cave", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif
#ifndef CAVE_LIGHTS
    #define CAVE_LIGHTS 1
#endif
#ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 2
#endif

#define VW 240
#define VH 136
#define S  2
#define ZOOM 3.0f

#define ROOM_W 10
#define ROOM_H 8
#define ROOMS_X 4
#define ROOMS_Y 4
#define ROOM_N (ROOMS_X*ROOMS_Y)
#define LEVEL_W (ROOM_W*ROOMS_X)
#define LEVEL_H (ROOM_H*ROOMS_Y)
#define TILE 12
#define EDGE_N 24

#define EX_L 1
#define EX_R 2
#define EX_U 4
#define EX_D 8

enum { T_EMPTY = 0, T_ROCK = 1, T_PLAT = 2, T_ROPE = 3, T_POT = 4 };

#define PHW 4.0f
#define PH  14.0f
#define RUN_SPEED 90.0f
#define ROPE_SPEED 60.0f
#define GRAV 620.0f
#define JUMP_V 255.0f
#define MAX_FALL 360.0f

#define ATLW 256
#define ATLH 128

#define CHICK_MAX 40
#define POTION_MAX 64
#define BULLET_MAX 8
#define FX_MAX 32
#define TORCH_MAX 64
#define DECO_MAX 192
#define DRIP_MAX 48

static inline float clampf(float x, float a, float b) { return (x < a)? a : ((x > b)? b : x); }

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
 * Procedural atlas (image pixels are logical pixels; Camera2D zoom 3 scales them 1.5x)
 * ---------------------------------------------------------------------------------------- */

static Image atlasImg;
static Texture2D atlas;

static void apx(int x, int y, Color c)
{
    if ((x < 0) || (y < 0) || (x >= ATLW) || (y >= ATLH)) return;
    Color *p = (Color *)atlasImg.data;
    p[y*ATLW + x] = c;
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

// 1-pixel dark outline around the opaque pixels inside a box (drawn into transparent pixels
// only). The box may start at 0,0; the array is 20x20 so boxes must be <= 20.
static void aOutline(int x0, int y0, int w, int h, Color oc)
{
    Color *p = (Color *)atlasImg.data;
    unsigned char src[20*20];
    if ((w > 20) || (h > 20) || (x0 < 0) || (y0 < 0) || (x0 + w > ATLW) || (y0 + h > ATLH)) return;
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

/* ---- player sprite: 12x16 content inside 14x18 slots, frames 0-3 run, 4 jump, 5 rope ---- */
static void genPlayerFrame(int ox, int oy, int frame)
{
    const Color skin   = { 226, 176, 122, 255 };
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
        case 4: // jump: tucked legs, arms out
            arect(ox + 3, oy + 11, 2, 2, pants); arect(ox + 2, oy + 12, 2, 2, boot);
            arect(ox + 6, oy + 11, 2, 2, pants); arect(ox + 7, oy + 12, 2, 2, boot);
            arect(ox + 1, oy + 5, 2, 2, skin);   arect(ox + 8, oy + 5, 2, 2, skin);
            break;
        default: // frame 5: climbing rope, hands up gripping
            arect(ox + 4, oy + 12, 2, 3, pants); arect(ox + 4, oy + 15, 2, 1, boot);
            arect(ox + 6, oy + 12, 2, 3, pants); arect(ox + 6, oy + 15, 2, 1, boot);
            arect(ox + 1, oy + 5, 2, 3, skin);   arect(ox + 8, oy + 5, 2, 3, skin);
            apx(ox + 1, oy + 8, shirtD); apx(ox + 8, oy + 8, shirtD);
            apx(ox + 2, oy + 8, shirtD); apx(ox + 9, oy + 8, shirtD);
            break;
    }
}

static void genTiles(void)
{
    // continuous deep-rock fill variants 12x12 at (72..119,0): seamless periodic rock-slab
    // texture (soft mottling + dark crack network + sparse specks), no per-tile border or
    // face highlight - this is the base under every rock cell, so rock stacks as one mass
    for (int v = 0; v < 4; v++)
    {
        const int ox = 72 + v*12;
        for (int y = 0; y < 12; y++)
            for (int x = 0; x < 12; x++)
            {
                float px = (float)x/12.0f, py = (float)y/12.0f;
                float a = 6.2831853f;
                float ph = (float)v*1.7f;
                float f = 0.5f*sinf(a*(px + py) + ph) + 0.35f*sinf(a*(px - py) + ph*1.3f + 1.1f) +
                          0.25f*sinf(a*(2.0f*px) + ph*0.7f) + 0.20f*sinf(a*(2.0f*py) + 0.5f);
                f *= 0.5f;
                Color c = mixc((Color){ 74, 78, 94, 255 }, (Color){ 104, 109, 128, 255 },
                               clampf(f*0.6f + 0.5f, 0.0f, 1.0f));
                float seam = sinf(a*(px + 0.25f) + ph)*sinf(a*(py + 0.10f) + ph*0.6f);
                if (seam > 0.72f) c = mixc(c, (Color){ 56, 60, 76, 255 }, 0.55f);
                unsigned int n = hash32((unsigned)(x*53 + y*101 + v*211 + 17));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)((int)c.r + nz);
                c.g = (unsigned char)((int)c.g + nz);
                c.b = (unsigned char)((int)c.b + nz);
                if (((n >> 5) & 63u) == 3u) c = (Color){ 58, 62, 78, 255 };
                if (((n >> 11) & 127u) == 5u) c = (Color){ 126, 132, 152, 255 };
                apx(ox + x, y, c);
            }
    }
    // rock edge-blend rim overlays for the 16 exposure masks at (0..191,116): bit0=N (air
    // above), bit1=E, bit2=S, bit3=W. Only the exposed faces are painted (centre stays
    // transparent so the seamless fill shows through and neighbouring rim tiles fuse).
    for (int m = 1; m < 16; m++)
    {
        const int ox = m*12, oy = 116;
        int eN = (m & 1) != 0, eE = (m & 2) != 0, eS = (m & 4) != 0, eW = (m & 8) != 0;
        const Color hi    = { 152, 160, 178, 255 };
        const Color hi2   = { 124, 132, 150, 255 };
        const Color litL  = { 130, 138, 156, 255 };
        const Color litL2 = { 108, 114, 132, 255 };
        const Color mid   = { 98, 104, 122, 255 };
        const Color darkR = { 52, 56, 70, 255 };
        const Color darkR2= { 68, 72, 88, 255 };
        const Color darkB = { 40, 44, 58, 255 };
        const Color darkB2= { 68, 72, 88, 255 };
        if (eN)
        {
            for (int x = 0; x < 12; x++)
            {
                unsigned int n = hash32((unsigned)(x*31 + m*17 + 5));
                apx(ox + x, oy + 0, ((n & 7u) == 0u)? hi2 : hi);
            }
            for (int x = 0; x < 12; x++)
            {
                unsigned int n = hash32((unsigned)(x*13 + m*7 + 9));
                apx(ox + x, oy + 1, ((n & 3u) == 0u)? mid : hi2);
            }
            for (int x = 0; x < 12; x++)
            {
                unsigned int n = hash32((unsigned)(x*29 + m*3 + 1));
                if ((n & 1u) == 0u) apx(ox + x, oy + 2, mid);
            }
        }
        if (eW)
        {
            for (int y = 0; y < 12; y++)
            {
                unsigned int n = hash32((unsigned)(y*37 + m*11 + 3));
                apx(ox + 0, oy + y, ((n & 7u) == 0u)? litL2 : litL);
            }
            for (int y = 1; y < 11; y++)
            {
                unsigned int n = hash32((unsigned)(y*17 + m*5 + 7));
                if ((n & 1u) == 0u) apx(ox + 1, oy + y, litL2);
            }
        }
        if (eE)
        {
            for (int y = 0; y < 12; y++)
            {
                unsigned int n = hash32((unsigned)(y*41 + m*13 + 2));
                apx(ox + 11, oy + y, ((n & 7u) == 0u)? darkR2 : darkR);
            }
            for (int y = 1; y < 11; y++)
            {
                unsigned int n = hash32((unsigned)(y*19 + m*5 + 8));
                if ((n & 3u) == 0u) apx(ox + 10, oy + y, darkR2);
            }
        }
        if (eS)
        {
            for (int x = 0; x < 12; x++)
            {
                unsigned int n = hash32((unsigned)(x*23 + m*19 + 4));
                apx(ox + x, oy + 11, ((n & 7u) == 0u)? darkB2 : darkB);
            }
            for (int x = 0; x < 12; x++)
            {
                unsigned int n = hash32((unsigned)(x*11 + m*7 + 6));
                if ((n & 3u) == 0u) apx(ox + x, oy + 10, darkB2);
            }
        }
        if (eN && eW) { apx(ox + 0, oy + 0, (Color){ 182, 190, 208, 255 }); apx(ox + 1, oy + 0, hi); apx(ox + 0, oy + 1, litL); }
        if (eN && eE) { apx(ox + 11, oy + 0, hi2); apx(ox + 10, oy + 0, hi); apx(ox + 11, oy + 1, darkR2); }
        if (eS && eW) { apx(ox + 0, oy + 11, darkB2); apx(ox + 1, oy + 11, darkB); apx(ox + 0, oy + 10, mid); }
        if (eS && eE) { apx(ox + 11, oy + 11, (Color){ 32, 36, 48, 255 }); apx(ox + 10, oy + 11, darkB); apx(ox + 11, oy + 10, darkR); }
    }
    // one-way platform plank 12x12 at (12,0)
    {
        const int ox = 12;
        for (int x = 0; x < 12; x++)
        {
            apx(ox + x, 0, (Color){ 240, 202, 128, 255 });
            apx(ox + x, 1, (Color){ 196, 148, 86, 255 });
            apx(ox + x, 2, (Color){ 168, 122, 66, 255 });
            apx(ox + x, 3, (Color){ 118, 82, 42, 255 });
        }
        apx(ox + 2, 1, (Color){ 96, 66, 34, 255 });
        apx(ox + 5, 1, (Color){ 96, 66, 34, 255 });
        apx(ox + 9, 2, (Color){ 96, 66, 34, 255 });
        apx(ox + 1, 4, (Color){ 140, 100, 52, 255 });
        apx(ox + 2, 4, (Color){ 140, 100, 52, 255 });
        apx(ox + 9, 4, (Color){ 140, 100, 52, 255 });
        apx(ox + 10, 4, (Color){ 140, 100, 52, 255 });
    }
    // rope 12x12 at (24,0)
    {
        const int ox = 24;
        for (int y = 0; y < 12; y++)
        {
            apx(ox + 5, y, (Color){ 198, 172, 118, 255 });
            apx(ox + 6, y, (Color){ 146, 122, 78, 255 });
            if ((y % 4) == 1)
            {
                apx(ox + 4, y, (Color){ 170, 146, 98, 255 });
                apx(ox + 7, (y + 1 < 12)? (y + 1) : y, (Color){ 128, 106, 66, 255 });
            }
            if ((y % 4) == 3)
            {
                apx(ox + 7, y, (Color){ 170, 146, 98, 255 });
                apx(ox + 4, y, (Color){ 128, 106, 66, 255 });
            }
        }
    }
    // pot 12x12 at (36,0)
    {
        const int ox = 36;
        const Color clay  = { 206, 128, 68, 255 };
        const Color clayH = { 244, 188, 110, 255 };
        const Color clayD = { 138, 78, 42, 255 };
        const Color rim   = { 108, 60, 34, 255 };
        arect(ox + 4, 2, 4, 1, rim);
        arect(ox + 5, 1, 2, 1, clayD);
        aellipse(ox + 6, 7, 4, 4, clay, 0.0f);
        aellipse(ox + 4, 5, 2, 2, clayH, 0.0f);
        arect(ox + 2, 8, 2, 3, clayD);
        arect(ox + 8, 8, 2, 3, clayD);
        apx(ox + 6, 3, clayD);
        arect(ox + 5, 10, 2, 1, clayD);
        apx(ox + 6, 6, rim);
        apx(ox + 7, 7, rim);
        apx(ox + 6, 8, rim);
    }
    // chick frames: 8x8 boxes at (48,1) and (56,1), content 6x6 at +1,+1
    {
        const Color body  = { 252, 214, 64, 255 };
        const Color bodyH = { 255, 244, 168, 255 };
        const Color wing  = { 226, 172, 48, 255 };
        const Color eye   = { 26, 20, 16, 255 };
        const Color beak  = { 244, 138, 46, 255 };
        const Color leg   = { 222, 138, 46, 255 };
        const Color outl  = { 48, 30, 12, 255 };
        for (int f = 0; f < 2; f++)
        {
            int ox = (f == 0)? 49 : 57, oy = 2;
            aellipse(ox + 2, oy + 3, 2, 2, body, 0.0f);
            apx(ox + 1, oy + 2, bodyH);
            apx(ox + 2, oy + 2, bodyH);
            aellipse(ox + 3, oy + 1, 1, 1, body, 0.0f);
            apx(ox + 4, oy + 1, eye);
            apx(ox + 5, oy + 2, beak);
            if (f == 0) { apx(ox + 1, oy + 3, wing); apx(ox + 1, oy + 4, wing); }
            else { apx(ox + 0, oy + 2, wing); apx(ox + 0, oy + 3, wing); }
            apx(ox + 2, oy + 5, leg);
            apx(ox + 4, oy + 5, leg);
            aOutline(ox - 1, oy - 1, 8, 8, outl);
        }
    }
    // potion: 6x9 box at (64,1)
    {
        const Color cork  = { 166, 112, 58, 255 };
        const Color glass = { 130, 158, 190, 255 };
        const Color liq   = { 156, 74, 208, 255 };
        const Color liqH  = { 224, 180, 255, 255 };
        const Color outl  = { 30, 20, 42, 255 };
        arect(66, 2, 2, 1, cork);
        arect(66, 3, 2, 2, glass);
        aellipse(67, 7, 2, 2, liq, 0.0f);
        apx(66, 6, liqH);
        apx(66, 7, liqH);
        apx(68, 7, liq);
        apx(67, 8, liq);
        aOutline(64, 1, 6, 9, outl);
    }
    // wall torches: 12x12 left-wall mount frames at (0,104)/(12,104), mirrored right-wall
    // copies at (24,104)/(36,104); hanging oil lamp 12x12 at (48,104)
    {
        const Color iron  = { 78, 82, 96, 255 };
        const Color ironH = { 122, 128, 144, 255 };
        const Color ironD = { 48, 52, 64, 255 };
        const Color wood  = { 124, 84, 44, 255 };
        const Color woodD = { 88, 58, 30, 255 };
        const Color flO   = { 255, 146, 38, 255 };
        const Color flR   = { 236, 96, 28, 255 };
        const Color flY   = { 255, 214, 96, 255 };
        const Color flW   = { 255, 244, 178, 255 };
        for (int f = 0; f < 2; f++)
        {
            int ox = f*12, oy = 104;
            // wall plate + arm
            arect(ox + 0, oy + 4, 2, 5, ironD);
            apx(ox + 0, oy + 4, ironH);
            arect(ox + 1, oy + 6, 4, 1, iron);
            apx(ox + 2, oy + 6, ironH);
            // angled wooden torch stick + cup
            for (int i = 0; i < 4; i++)
            {
                apx(ox + 3 + i, oy + 9 - i, wood);
                apx(ox + 4 + i, oy + 9 - i, woodD);
            }
            apx(ox + 4, oy + 5, iron);
            apx(ox + 5, oy + 4, iron);
            apx(ox + 6, oy + 4, ironH);
            // flame at the cup tip
            if (f == 0)
            {
                apx(ox + 5, oy + 0, flR);
                apx(ox + 4, oy + 1, flO); apx(ox + 5, oy + 1, flY); apx(ox + 6, oy + 1, flO);
                apx(ox + 4, oy + 2, flR); apx(ox + 5, oy + 2, flW); apx(ox + 6, oy + 2, flY); apx(ox + 7, oy + 2, flR);
                apx(ox + 4, oy + 3, flO); apx(ox + 5, oy + 3, flY); apx(ox + 6, oy + 3, flO); apx(ox + 7, oy + 3, flR);
            }
            else
            {
                apx(ox + 6, oy + 0, flR);
                apx(ox + 5, oy + 1, flO); apx(ox + 6, oy + 1, flY); apx(ox + 7, oy + 1, flO);
                apx(ox + 4, oy + 2, flR); apx(ox + 5, oy + 2, flY); apx(ox + 6, oy + 2, flW); apx(ox + 7, oy + 2, flO);
                apx(ox + 4, oy + 3, flR); apx(ox + 5, oy + 3, flO); apx(ox + 6, oy + 3, flY); apx(ox + 7, oy + 3, flO);
                apx(ox + 8, oy + 3, flR);
            }
        }
        // mirror the two left-mount frames for right-wall mounting
        Color *p = (Color *)atlasImg.data;
        for (int f = 0; f < 2; f++)
            for (int j = 0; j < 12; j++)
                for (int i = 0; i < 12; i++)
                    p[(104 + j)*ATLW + 24 + f*12 + i] = p[(104 + j)*ATLW + f*12 + (11 - i)];
        // hanging oil lamp body (centered 12x12, chain drawn separately) at (48,104)
        {
            const int ox = 48, oy = 104;
            const Color glowY = { 255, 226, 122, 255 };
            const Color glowW = { 255, 248, 200, 255 };
            const Color glowO = { 240, 164, 66, 255 };
            apx(ox + 5, oy + 0, ironH); apx(ox + 6, oy + 0, ironD);
            apx(ox + 5, oy + 1, iron);  apx(ox + 6, oy + 1, ironD);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 2, iron);
            apx(ox + 4, oy + 2, ironH);
            for (int x = 3; x <= 8; x++) apx(ox + x, oy + 3, iron);
            apx(ox + 3, oy + 3, ironH);
            for (int y = 4; y <= 9; y++) { apx(ox + 3, oy + y, ironD); apx(ox + 8, oy + y, ironD); }
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 4, glowY);
            apx(ox + 4, oy + 5, glowO); apx(ox + 5, oy + 5, glowW); apx(ox + 6, oy + 5, glowW); apx(ox + 7, oy + 5, glowO);
            apx(ox + 4, oy + 6, glowY); apx(ox + 5, oy + 6, glowW); apx(ox + 6, oy + 6, glowW); apx(ox + 7, oy + 6, glowY);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 7, glowY);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 8, glowY);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 9, glowO);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 10, iron);
            apx(ox + 5, oy + 11, ironD); apx(ox + 6, oy + 11, ironD);
        }
    }
}

static void genDecor(void)
{
    // vines hanging from rock (12x12, top anchored) at (0,76) and (12,76)
    {
        const Color dk = { 34, 96, 52, 255 };
        const Color md = { 58, 142, 68, 255 };
        const Color lt = { 104, 190, 90, 255 };
        {
            const int ox = 0, oy = 76;
            for (int y = 0; y < 9; y++)
            {
                int x = 5 + ((y/3) & 1);
                apx(ox + x, oy + y, md);
                apx(ox + x + 1, oy + y, dk);
            }
            apx(ox + 3, oy + 1, lt); apx(ox + 4, oy + 1, md); apx(ox + 3, oy + 2, md);
            apx(ox + 7, oy + 3, md); apx(ox + 8, oy + 3, lt); apx(ox + 8, oy + 4, md);
            apx(ox + 3, oy + 5, dk); apx(ox + 4, oy + 5, md); apx(ox + 4, oy + 6, lt);
            apx(ox + 6, oy + 8, lt); apx(ox + 6, oy + 9, md); apx(ox + 7, oy + 9, dk);
        }
        {
            const int ox = 12, oy = 76;
            for (int y = 0; y < 11; y++)
            {
                int x = 6 - ((y/4) & 1);
                apx(ox + x, oy + y, md);
                apx(ox + x - 1, oy + y, dk);
            }
            apx(ox + 4, oy + 0, lt); apx(ox + 3, oy + 1, md); apx(ox + 2, oy + 2, lt);
            apx(ox + 8, oy + 2, md); apx(ox + 9, oy + 2, lt); apx(ox + 9, oy + 3, md);
            apx(ox + 3, oy + 5, md); apx(ox + 2, oy + 6, lt); apx(ox + 4, oy + 7, dk);
            apx(ox + 5, oy + 8, lt); apx(ox + 5, oy + 9, md);
            apx(ox + 9, oy + 9, md); apx(ox + 8, oy + 9, lt);
            apx(ox + 5, oy + 10, lt);
        }
    }
    // floor plants (12x12, bottom anchored) at (24,76), (36,76), (48,76)
    {
        const Color gLt = { 108, 194, 92, 255 };
        const Color gMd = { 62, 144, 68, 255 };
        const Color gDk = { 34, 96, 52, 255 };
        {
            const int ox = 24, oy = 76;
            static const int bx[4] = { 3, 5, 7, 9 };
            static const int bh[4] = { 4, 6, 3, 5 };
            for (int k = 0; k < 4; k++)
                for (int i = 0; i < bh[k]; i++)
                    apx(ox + bx[k], oy + 11 - i, (i == bh[k] - 1)? gLt : ((k == 1)? gMd : gDk));
            apx(ox + 2, oy + 11, gDk);
            apx(ox + 10, oy + 11, gDk);
        }
        {
            const int ox = 36, oy = 76;
            for (int i = 0; i < 5; i++) apx(ox + 6, oy + 11 - i, gMd);
            apx(ox + 5, oy + 10, gLt); apx(ox + 4, oy + 9, gMd); apx(ox + 3, oy + 8, gDk); apx(ox + 2, oy + 8, gMd);
            apx(ox + 7, oy + 10, gLt); apx(ox + 8, oy + 9, gMd); apx(ox + 9, oy + 8, gDk); apx(ox + 10, oy + 8, gMd);
            apx(ox + 5, oy + 8, gMd); apx(ox + 4, oy + 7, gLt); apx(ox + 7, oy + 8, gMd); apx(ox + 8, oy + 7, gLt);
            apx(ox + 4, oy + 11, gDk); apx(ox + 7, oy + 11, gDk);
        }
        {
            const int ox = 48, oy = 76;
            const Color capD = { 190, 66, 52, 255 };
            const Color capL = { 230, 96, 68, 255 };
            const Color spot = { 252, 238, 220, 255 };
            const Color stem = { 226, 212, 184, 255 };
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 6, capL);
            for (int x = 3; x <= 8; x++) apx(ox + x, oy + 7, capL);
            for (int x = 2; x <= 9; x++) apx(ox + x, oy + 8, capD);
            apx(ox + 4, oy + 7, spot); apx(ox + 7, oy + 7, spot); apx(ox + 5, oy + 6, spot);
            for (int y = 9; y <= 11; y++) { apx(ox + 5, oy + y, stem); apx(ox + 6, oy + y, stem); }
            apx(ox + 2, oy + 10, gMd); apx(ox + 2, oy + 11, gDk);
            apx(ox + 9, oy + 9, gLt); apx(ox + 9, oy + 10, gMd); apx(ox + 9, oy + 11, gDk);
        }
    }
    // moss strips 12x4 at (60,76) and (72,76)
    {
        const Color dk = { 34, 96, 52, 255 };
        const Color md = { 58, 142, 68, 255 };
        const Color lt = { 104, 190, 90, 255 };
        const int offs[2] = { 60, 72 };
        static const int dripA[5] = { 1, 2, 5, 8, 10 };
        static const int dripB[6] = { 0, 3, 4, 7, 9, 11 };
        for (int v = 0; v < 2; v++)
        {
            const int ox = offs[v], oy = 76;
            for (int x = 0; x < 12; x++) apx(ox + x, oy + 0, ((x % 3) == 0)? lt : md);
            for (int x = 0; x < 12; x++) apx(ox + x, oy + 1, ((x % 4) == 0)? dk : md);
            int n = (v == 0)? 5 : 6;
            for (int i = 0; i < n; i++)
            {
                int x = (v == 0)? dripA[i] : dripB[i];
                apx(ox + x, oy + 2, md);
                if ((i & 1)) apx(ox + x, oy + 3, dk);
            }
        }
    }
    // skeletons 16x10 boxes at (0,92) and (20,92), content inset 1, outlined
    {
        const Color bone  = { 224, 218, 200, 255 };
        const Color boneD = { 168, 162, 144, 255 };
        const Color bone2 = { 132, 126, 110, 255 };
        const Color sock  = { 34, 32, 36, 255 };
        const Color outl  = { 28, 26, 24, 255 };
        { // variant 0: skull right, ribs + spine to the left
            const int ox = 0, oy = 92;
            for (int x = 3; x <= 5; x++) apx(ox + x, oy + 2, bone);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 3, bone);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 4, bone);
            apx(ox + 3, oy + 4, sock); apx(ox + 5, oy + 4, sock);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 5, bone);
            for (int x = 3; x <= 5; x++) apx(ox + x, oy + 6, boneD);
            apx(ox + 4, oy + 6, bone2);
            for (int x = 4; x <= 10; x++) apx(ox + x, oy + 6, ((x & 1) == 0)? bone : boneD);
            apx(ox + 11, oy + 6, bone); // skull sits a little higher on the spine
            for (int k = 0; k < 3; k++)
            {
                int x = 5 + k*2;
                apx(ox + x, oy + 3, bone);
                apx(ox + x, oy + 4, bone);
                apx(ox + x, oy + 5, boneD);
            }
            apx(ox + 3, oy + 5, boneD);
            apx(ox + 2, oy + 7, bone); apx(ox + 3, oy + 7, boneD); apx(ox + 1, oy + 6, boneD);
            apx(ox + 13, oy + 7, bone); apx(ox + 14, oy + 7, boneD);
            aOutline(0, 92, 16, 10, outl);
        }
        { // variant 1: skull left, crossed bones right
            const int ox = 20, oy = 92;
            for (int x = 3; x <= 5; x++) apx(ox + x, oy + 2, bone);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 3, bone);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 4, bone);
            apx(ox + 3, oy + 4, sock); apx(ox + 5, oy + 4, sock);
            for (int x = 2; x <= 6; x++) apx(ox + x, oy + 5, bone);
            for (int x = 3; x <= 5; x++) apx(ox + x, oy + 6, boneD);
            apx(ox + 4, oy + 6, bone2);
            for (int i = 0; i < 6; i++)
            {
                apx(ox + 8 + i, oy + 6 - i, bone);
                apx(ox + 9 + i, oy + 6 - i, boneD);
                apx(ox + 8 + i, oy + 2 + i, bone);
                apx(ox + 9 + i, oy + 2 + i, boneD);
            }
            apx(ox + 7, oy + 6, boneD); apx(ox + 14, oy + 1, bone);
            apx(ox + 7, oy + 2, bone); apx(ox + 14, oy + 7, boneD);
            aOutline(20, 92, 16, 10, outl);
        }
    }
    // treasure chests 12x10 boxes at (40,92) and (54,92)
    {
        const Color wood  = { 152, 104, 56, 255 };
        const Color woodL = { 198, 148, 82, 255 };
        const Color woodD = { 104, 68, 34, 255 };
        const Color iron  = { 84, 86, 98, 255 };
        const Color ironL = { 122, 126, 140, 255 };
        const Color gold  = { 244, 204, 92, 255 };
        const Color goldL = { 255, 238, 162, 255 };
        const Color dark  = { 26, 22, 24, 255 };
        const Color outl  = { 30, 22, 16, 255 };
        { // variant 0: closed
            const int ox = 40, oy = 92;
            for (int x = 3; x <= 8; x++) apx(ox + x, oy + 1, woodL);
            for (int x = 2; x <= 9; x++) apx(ox + x, oy + 2, woodL);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 3, wood);
            apx(ox + 2, oy + 3, ironL); apx(ox + 9, oy + 3, iron);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 4, woodD);
            apx(ox + 5, oy + 4, gold); apx(ox + 6, oy + 4, goldL);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 5, wood);
            apx(ox + 5, oy + 5, goldL); apx(ox + 6, oy + 5, gold);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 6, wood);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 7, wood);
            apx(ox + 2, oy + 2, iron); apx(ox + 9, oy + 2, iron);
            apx(ox + 2, oy + 6, iron); apx(ox + 9, oy + 6, iron);
            apx(ox + 2, oy + 7, iron); apx(ox + 9, oy + 7, iron);
            for (int x = 2; x <= 9; x++) apx(ox + x, oy + 8, woodD);
            aOutline(40, 92, 12, 10, outl);
        }
        { // variant 1: open, gold glinting inside
            const int ox = 54, oy = 92;
            for (int x = 3; x <= 8; x++) apx(ox + x, oy + 1, woodL);
            apx(ox + 2, oy + 2, woodD); apx(ox + 3, oy + 2, woodD);
            apx(ox + 2, oy + 3, wood); apx(ox + 3, oy + 3, woodD);
            for (int x = 4; x <= 7; x++) { apx(ox + x, oy + 2, dark); apx(ox + x, oy + 3, dark); }
            apx(ox + 5, oy + 2, gold); apx(ox + 6, oy + 2, goldL); apx(ox + 5, oy + 3, goldL);
            apx(ox + 6, oy + 3, gold); apx(ox + 7, oy + 3, gold);
            apx(ox + 8, oy + 2, woodD); apx(ox + 9, oy + 2, woodD);
            apx(ox + 8, oy + 3, woodD); apx(ox + 9, oy + 3, wood);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 4, woodD);
            apx(ox + 5, oy + 4, gold); apx(ox + 6, oy + 4, goldL);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 5, wood);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 6, wood);
            for (int x = 1; x <= 10; x++) apx(ox + x, oy + 7, wood);
            apx(ox + 2, oy + 4, iron); apx(ox + 9, oy + 4, iron);
            apx(ox + 2, oy + 5, ironL); apx(ox + 9, oy + 5, iron);
            apx(ox + 2, oy + 6, iron); apx(ox + 9, oy + 6, iron);
            apx(ox + 2, oy + 7, iron); apx(ox + 9, oy + 7, iron);
            for (int x = 2; x <= 9; x++) apx(ox + x, oy + 8, woodD);
            aOutline(54, 92, 12, 10, outl);
        }
    }
}

static void buildAtlas(void)
{
    atlasImg = GenImageColor(ATLW, ATLH, BLANK);
    genTiles();
    genDecor();
    {
        const Color plOut = { 26, 20, 18, 255 };
        for (int f = 0; f < 6; f++)
        {
            genPlayerFrame(1 + f*14, 13, f);
            aOutline(f*14, 12, 14, 18, plOut);
        }
        Color *p = (Color *)atlasImg.data;
        for (int f = 0; f < 6; f++)
        {
            int sx = f*14, dx = (6 + f)*14;
            for (int j = 0; j < 18; j++)
                for (int i = 0; i < 14; i++)
                    p[(12 + j)*ATLW + dx + i] = p[(12 + j)*ATLW + sx + (13 - i)];
        }
    }
    atlas = LoadTextureFromImage(atlasImg);
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);
    UnloadImage(atlasImg);
}

/* atlas source rectangles */
static const Rectangle rcRockFill[4] = { { 72, 0, 12, 12 }, { 84, 0, 12, 12 },
                                         { 96, 0, 12, 12 }, { 108, 0, 12, 12 } };
static const Rectangle rcPlat   = { 12, 0, 12, 12 };
static const Rectangle rcRope   = { 24, 0, 12, 12 };
static const Rectangle rcPot    = { 36, 0, 12, 12 };
static const Rectangle rcWallTorch[4] = { { 0, 104, 12, 12 }, { 12, 104, 12, 12 },
                                         { 24, 104, 12, 12 }, { 36, 104, 12, 12 } };
static const Rectangle rcLamp = { 48, 104, 12, 12 };
static const Rectangle rcVine[2]  = { { 0, 76, 12, 12 }, { 12, 76, 12, 12 } };
static const Rectangle rcGrass[3] = { { 24, 76, 12, 12 }, { 36, 76, 12, 12 }, { 48, 76, 12, 12 } };
static const Rectangle rcMoss[2]  = { { 60, 76, 12, 4 }, { 72, 76, 12, 4 } };
static const Rectangle rcSkel[2]  = { { 0, 92, 16, 10 }, { 20, 92, 16, 10 } };
static const Rectangle rcChest[2] = { { 40, 92, 12, 10 }, { 54, 92, 12, 10 } };
static const Rectangle rcChick[2] = { { 48, 1, 8, 8 }, { 56, 1, 8, 8 } };
static const Rectangle rcPotion = { 64, 1, 6, 9 };

/* ------------------------------------------------------------------------------------------
 * Room templates (10x8): '#' rock, '.' empty, '=' one-way platform, 'R' rope, 'P' pot.
 * Column 4 is kept clear of template content so vertical exit shafts stay clean.
 * ---------------------------------------------------------------------------------------- */

static const char *const TPL[8][ROOM_H] = {
    { // T0: start room (tutorial: floor rope, ledge, pots, chick)
        "##########",
        "#........#",
        "#........#",
        "#.==..R==#",
        "#.....R..#",
        "#.....RP.#",
        "##########",
        "##########"
    },
    { // T1: open room with two ledges
        "##########",
        "#........#",
        "#........#",
        "#.==...==#",
        "#........#",
        "#........#",
        "##########",
        "##########"
    },
    { // T2: rope on the right, left ledge
        "##########",
        "#.......R#",
        "#.......R#",
        "#.==....R#",
        "#.......R#",
        "#.......R#",
        "##########",
        "##########"
    },
    { // T3: floating rock block and a right ledge
        "##########",
        "#........#",
        "#........#",
        "#.##.....#",
        "#......=.#",
        "#........#",
        "##########",
        "##########"
    },
    { // T4: ledge and two pots
        "##########",
        "#........#",
        "#........#",
        "#.==.....#",
        "#........#",
        "#..P...P.#",
        "##########",
        "##########"
    },
    { // T5: two ledges and a pot
        "##########",
        "#........#",
        "#........#",
        "#==....==#",
        "#........#",
        "#....P...#",
        "##########",
        "##########"
    },
    { // T6: rope in the middle, ledge and pot
        "##########",
        "#.....R..#",
        "#.....R..#",
        "#.==..R..#",
        "#.....R..#",
        "#..P..R..#",
        "##########",
        "##########"
    },
    { // T7: staggered ledges and a pot
        "##########",
        "#........#",
        "#........#",
        "#......=.#",
        "#..=.....#",
        "#.....P..#",
        "##########",
        "##########"
    }
};

static void validateTemplates(void)
{
    for (int ti = 0; ti < 8; ti++)
        for (int r = 0; r < ROOM_H; r++)
        {
            int len = (int)strlen(TPL[ti][r]);
            if (len != ROOM_W)
                TraceLog(LOG_WARNING, "CAVE template %d row %d len=%d expected=%d", ti, r, len, ROOM_W);
        }
}

/* ------------------------------------------------------------------------------------------
 * Level state and Spelunky-style generation
 * ---------------------------------------------------------------------------------------- */

typedef struct { int a, b; unsigned char exitA, exitB; } Edge;
typedef struct { float cx, cy, ax, ay, wx, wy, phase, radius, chain; int facing; unsigned char type; } Torch;
enum { LIGHT_TORCH = 0, LIGHT_LAMP = 1 };
typedef struct { float x, y; unsigned char type, variant; } Deco;
enum { DECO_VINE = 0, DECO_GRASS, DECO_SKEL, DECO_CHEST };
typedef struct { float x, y0, landY, fallT, period, phase; } Drip;
typedef struct { float x, y; unsigned char taken; } Pickup;
typedef struct { float x, y, vx; float life; int dir; unsigned char active; } Bullet;
typedef struct { float x, y, vx, vy, age, life; Color col; } Fx;
typedef struct { int left, right, up, down, jumpPressed, jumpHeld, shootHeld, nextPressed; } CaveInput;

static unsigned char tiles[LEVEL_H][LEVEL_W];
static unsigned char usedCells[LEVEL_H][LEVEL_W];
static Edge edges[EDGE_N];
static int uf[ROOM_N];

static unsigned int lf;
static unsigned int lseed;
static unsigned int bootSeed;
static int levelNo = 1;

static float plX, plY, plVx, plVy;
static int grounded = 1;
static int onRope = 0;
static int ropeGrabLock = 0;
static int ropeCol = 0;
static float ropeCenterX, ropeTopY, ropeBotY;
static int face = 1;
static int jumpCut = 0;
static float animDist, animT;
static float shootCooldown, shootFlash;

static Torch torches[TORCH_MAX];
static int torchN;
static Deco decos[DECO_MAX];
static int decoN;
static Drip drips[DRIP_MAX];
static int dripN;

static Pickup chicks[CHICK_MAX];
static int chickN, chicksTotal, chicksGot;
static Pickup potions[POTION_MAX];
static int potionN, potionsGot;
static int potsBroken;
static Bullet bullets[BULLET_MAX];
static Fx fx[FX_MAX];
static int fxN;
static unsigned int fxSeed = 1u;
static int levelComplete;
static float completeT;
static float levelMsgT;

static int hudTitleId = -1;
static int hudSubId = -1;
static int hudCtrlId = -1;

static Sound sJump = { 0 };
static Sound sCoin = { 0 };
static Music bgm = { 0 };
static int jumpOk = 0, coinOk = 0, musicOk = 0;

static unsigned int rnd32(void)
{
    lf ^= lf << 13;
    lf ^= lf >> 17;
    lf ^= lf << 5;
    return lf;
}

static float frnd(void)
{
    return (float)(rnd32() & 0xFFFFFFu)/16777216.0f;
}

static unsigned char tileAt(int c, int r)
{
    if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) return T_ROCK;
    return tiles[r][c];
}

static void fxSpawn(float x, float y, float vx, float vy, float life, Color col)
{
    if (fxN >= FX_MAX) return;
    Fx *p = &fx[fxN++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->age = 0.0f; p->life = life; p->col = col;
}

static void spawnChick(int gc, int gr)
{
    if (chickN >= CHICK_MAX) return;
    Pickup *p = &chicks[chickN++];
    p->x = (float)gc*TILE + TILE*0.5f;
    p->y = (float)(gr + 1)*TILE;
    p->taken = 0;
}

static void spawnPotion(float x, float y)
{
    if (potionN >= POTION_MAX) return;
    Pickup *p = &potions[potionN++];
    p->x = x; p->y = y; p->taken = 0;
}

static void spawnPotionCell(int gc, int gr)
{
    spawnPotion((float)gc*TILE + TILE*0.5f, (float)(gr + 1)*TILE);
}

static int ufFind(int x)
{
    while (uf[x] != x) { uf[x] = uf[uf[x]]; x = uf[x]; }
    return x;
}

static void applyTemplate(int rx, int ry, int ti)
{
    int gx = rx*ROOM_W, gy = ry*ROOM_H;
    for (int r = 0; r < ROOM_H; r++)
    {
        const char *row = TPL[ti][r];
        for (int c = 0; c < ROOM_W; c++)
        {
            char ch = row[c];
            unsigned char t = T_EMPTY;
            if (ch == '#') t = T_ROCK;
            else if (ch == '=') t = T_PLAT;
            else if (ch == 'R') t = T_ROPE;
            else if (ch == 'P') t = T_POT;
            tiles[gy + r][gx + c] = t;
        }
    }
}

static void buildEdges(void)
{
    int be = 0;
    for (int ry = 0; ry < ROOMS_Y; ry++)
        for (int rx = 0; rx < ROOMS_X - 1; rx++)
        {
            edges[be].a = ry*ROOMS_X + rx;
            edges[be].b = edges[be].a + 1;
            edges[be].exitA = EX_R;
            edges[be].exitB = EX_L;
            be++;
        }
    for (int ry = 0; ry < ROOMS_Y - 1; ry++)
        for (int rx = 0; rx < ROOMS_X; rx++)
        {
            edges[be].a = ry*ROOMS_X + rx;
            edges[be].b = edges[be].a + ROOMS_X;
            edges[be].exitA = EX_D;
            edges[be].exitB = EX_U;
            be++;
        }
}

static void breakPot(int c, int r)
{
    if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) return;
    if (tiles[r][c] != T_POT) return;
    tiles[r][c] = T_EMPTY;
    potsBroken++;
    float cx = (float)c*TILE + TILE*0.5f;
    float cy = (float)r*TILE + TILE*0.5f;
    for (int k = 0; k < 7; k++)
    {
        float ox = (hf(fxSeed++, 11u) - 0.5f)*10.0f;
        float oy = (hf(fxSeed++, 13u) - 0.5f)*10.0f;
        float vx = (hf(fxSeed++, 17u) - 0.5f)*80.0f;
        float vy = -40.0f - 80.0f*hf(fxSeed++, 19u);
        fxSpawn(cx + ox, cy + oy, vx, vy, 0.45f,
                (k & 1)? (Color){ 214, 140, 74, 240 } : (Color){ 156, 94, 48, 240 });
    }
    int drop = 0;
    if ((c == 7) && (r == 5)) drop = 1; // start-room tutorial pot always yields a potion
    else
    {
        unsigned int h = hash32(lseed ^ ((unsigned int)c*73856093u) ^ ((unsigned int)r*19349663u));
        if ((h % 100u) < 70u) drop = 1;
    }
    if (drop)
    {
        spawnPotion(cx, (float)(r + 1)*TILE);
        TraceLog(LOG_INFO, "CAVE pot broken c=%d r=%d potion=1", c, r);
    }
    else
    {
        TraceLog(LOG_INFO, "CAVE pot broken c=%d r=%d potion=0", c, r);
    }
}

static void addDeco(int gc, int gr, int type, int variant)
{
    if (decoN >= DECO_MAX) return;
    Deco *d = &decos[decoN++];
    d->x = (float)gc*TILE;
    d->y = (float)gr*TILE;
    d->type = (unsigned char)type;
    d->variant = (unsigned char)variant;
}

static void addLight(int gc, int gr, int type, int facing)
{
    if (torchN >= TORCH_MAX) return;
    Torch *th = &torches[torchN++];
    th->cx = (float)gc*TILE;
    th->cy = (float)gr*TILE;
    th->type = (unsigned char)type;
    th->facing = facing;
    unsigned int h = hash32(lseed ^ ((unsigned int)gc*2654435761u) ^ ((unsigned int)gr*2246822519u));
    th->phase = (float)(h & 0xFFFFu)/65535.0f*6.2831853f;
    float rvar = 0.90f + 0.20f*((float)((h >> 16) & 0xFFu)/255.0f);
    if (type == LIGHT_LAMP)
    {
        th->ax = th->cx + 6.0f;
        th->ay = th->cy;
        th->chain = (gr <= 1)? 18.0f : 10.0f;
        th->wx = th->ax;
        th->wy = th->ay + th->chain;
        th->radius = 300.0f*rvar;
    }
    else
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 5.5f;
        th->wy = th->cy + 3.0f;
        th->radius = 270.0f*rvar;
    }
}

static void caveGenerate(unsigned int seed)
{
    lf = seed? seed : 1u;
    lseed = seed;
    memset(tiles, T_EMPTY, sizeof(tiles));
    memset(usedCells, 0, sizeof(usedCells));
    torchN = 0;
    decoN = 0;
    dripN = 0;
    chickN = 0; chicksTotal = 0; chicksGot = 0;
    potionN = 0; potionsGot = 0;
    potsBroken = 0;
    memset(bullets, 0, sizeof(bullets));
    fxN = 0;
    fxSeed = 1u;
    levelComplete = 0;
    completeT = 0.0f;
    levelMsgT = 0.0f;
    shootCooldown = 0.0f;
    shootFlash = 0.0f;
    onRope = 0;
    ropeGrabLock = 0;
    jumpCut = 0;
    plVx = 0.0f; plVy = 0.0f;
    face = 1;
    animDist = 0.0f; animT = 0.0f;

    // randomized spanning tree over the 16 rooms (Kruskal) + optional loops
    buildEdges();
    unsigned char exits[ROOM_N];
    memset(exits, 0, sizeof(exits));
    int usedEdge[EDGE_N];
    memset(usedEdge, 0, sizeof(usedEdge));
    for (int i = 0; i < ROOM_N; i++) uf[i] = i;

    int order[EDGE_N];
    for (int i = 0; i < EDGE_N; i++) order[i] = i;
    for (int i = EDGE_N - 1; i > 0; i--)
    {
        int j = (int)(rnd32() % (unsigned)(i + 1));
        int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
    }
    // room 0 always connects right to room 1 so the start room stays a clean tutorial room
    usedEdge[0] = 1;
    exits[0] |= EX_R;
    exits[1] |= EX_L;
    uf[ufFind(1)] = ufFind(0);

    for (int k = 0; k < EDGE_N; k++)
    {
        int ei = order[k];
        Edge *e = &edges[ei];
        if (usedEdge[ei]) continue;
        if ((e->a == 0) && (e->exitA == EX_D)) continue;
        int ra = ufFind(e->a), rb = ufFind(e->b);
        if (ra == rb) continue;
        uf[ra] = rb;
        usedEdge[ei] = 1;
        exits[e->a] |= e->exitA;
        exits[e->b] |= e->exitB;
    }
    for (int ei = 0; ei < EDGE_N; ei++)
    {
        if (usedEdge[ei]) continue;
        Edge *e = &edges[ei];
        if ((e->a == 0) && (e->exitA == EX_D)) continue;
        if (frnd() < 0.22f)
        {
            usedEdge[ei] = 1;
            exits[e->a] |= e->exitA;
            exits[e->b] |= e->exitB;
        }
    }

    // BFS connectivity assert
    int seen[ROOM_N];
    memset(seen, 0, sizeof(seen));
    int q[ROOM_N], qh = 0, qt = 0;
    q[qt++] = 0;
    seen[0] = 1;
    while (qh < qt)
    {
        int cur = q[qh++];
        int cx = cur % ROOMS_X, cy = cur / ROOMS_X;
        if ((exits[cur] & EX_L) && (cx > 0)) { int nb = cur - 1; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_R) && (cx < ROOMS_X - 1)) { int nb = cur + 1; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_U) && (cy > 0)) { int nb = cur - ROOMS_X; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_D) && (cy < ROOMS_Y - 1)) { int nb = cur + ROOMS_X; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
    }
    int connected = qt;

    // stamp room templates
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int ti = (idx == 0)? 0 : (1 + (int)(rnd32() % 7u));
        applyTemplate(idx % ROOMS_X, idx / ROOMS_X, ti);
    }

    // carve doorways and vertical rope shafts
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        unsigned char ex = exits[idx];
        if (ex & EX_L)
            for (int r = 4; r <= 5; r++) for (int c = 0; c <= 1; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_R)
            for (int r = 4; r <= 5; r++) for (int c = 8; c <= 9; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_U)
            for (int r = 0; r <= 1; r++) for (int c = 4; c <= 5; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_D)
            for (int r = 6; r <= 7; r++) for (int c = 4; c <= 5; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & (EX_U | EX_D))
        {
            int r0 = (ex & EX_U)? 0 : 1;
            int r1 = (ex & EX_D)? 7 : 5;
            for (int r = r0; r <= r1; r++) tiles[gy + r][gx + 4] = T_ROPE;
        }
    }

    // start cell in room 0 (template T0 puts floor at row 6, col 1 row 5 is the spawn)
    int sc = 1, sr = 5;
    if (tiles[sr][sc] != T_EMPTY)
    {
        for (int c = 1; c <= 8; c++)
            if (tiles[sr][c] == T_EMPTY) { sc = c; break; }
    }
    if ((tiles[sr][sc] != T_EMPTY) || (tileAt(sc, sr + 1) != T_ROCK))
    {
        tiles[sr][sc] = T_EMPTY;
        tiles[sr + 1][sc] = T_ROCK;
    }
    plX = (float)sc*TILE + TILE*0.5f;
    plY = (float)(sr + 1)*TILE;
    grounded = 1;

    // populate rooms: chicks, pots, potions
    usedCells[sr][sc] = 1;
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        int cc[40], cr[40], cn = 0;
        for (int r = 1; r <= 5; r++)
            for (int c = 1; c <= 8; c++)
            {
                int gr = gy + r, gc = gx + c;
                if (tiles[gr][gc] != T_EMPTY) continue;
                if (usedCells[gr][gc]) continue;
                unsigned char below = (gr + 1 < LEVEL_H)? tiles[gr + 1][gc] : T_ROCK;
                if ((below != T_ROCK) && (below != T_PLAT)) continue;
                cc[cn] = c; cr[cn] = r; cn++;
            }
        if (idx == 0)
        {
            int placed = 0;
            for (int k = 0; k < cn; k++)
                if ((cc[k] == 5) && (cr[k] == 5))
                {
                    spawnChick(gx + 5, gy + 5);
                    usedCells[gy + 5][gx + 5] = 1;
                    placed = 1;
                }
            if (!placed && (cn > 0))
            {
                int k = (int)(rnd32() % (unsigned)cn);
                spawnChick(gx + cc[k], gy + cr[k]);
                usedCells[gy + cr[k]][gx + cc[k]] = 1;
            }
            for (int k = 0; k < cn; k++)
                if ((cc[k] == 3) && (cr[k] == 5) && !usedCells[gy + 5][gx + 3])
                {
                    spawnPotionCell(gx + 3, gy + 5);
                    usedCells[gy + 5][gx + 3] = 1;
                    break;
                }
        }
        else
        {
            int want = 1 + ((frnd() < 0.5f)? 1 : 0);
            for (int w = 0; w < want; w++)
            {
                int pick = -1;
                for (int tries = 0; (tries < 16) && (pick < 0); tries++)
                {
                    int k = (int)(rnd32() % (unsigned)cn);
                    if ((cn > 0) && !usedCells[gy + cr[k]][gx + cc[k]]) pick = k;
                }
                if ((pick < 0) && (cn > 0))
                    for (int k = 0; k < cn; k++)
                        if (!usedCells[gy + cr[k]][gx + cc[k]]) { pick = k; break; }
                if (pick < 0) break;
                spawnChick(gx + cc[pick], gy + cr[pick]);
                usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
            }
            if (frnd() < 0.5f)
            {
                int pick = -1;
                for (int tries = 0; (tries < 16) && (pick < 0); tries++)
                {
                    int k = (int)(rnd32() % (unsigned)cn);
                    if ((cn > 0) && !usedCells[gy + cr[k]][gx + cc[k]]) pick = k;
                }
                if (pick >= 0)
                {
                    tiles[gy + cr[pick]][gx + cc[pick]] = T_POT;
                    usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                }
            }
        }
    }
    chicksTotal = chickN;

    // free potions scattered over unused floor cells
    {
        static int fc[LEVEL_W*LEVEL_H], fr[LEVEL_W*LEVEL_H];
        int fn = 0;
        for (int r = 1; r < LEVEL_H - 1; r++)
            for (int c = 1; c < LEVEL_W - 1; c++)
            {
                int lc = c % ROOM_W, lr = r % ROOM_H;
                if ((lc < 1) || (lc > 8) || (lr < 1) || (lr > 5)) continue;
                if (tiles[r][c] != T_EMPTY) continue;
                if (usedCells[r][c]) continue;
                unsigned char below = tiles[r + 1][c];
                if ((below != T_ROCK) && (below != T_PLAT)) continue;
                fc[fn] = c; fr[fn] = r; fn++;
            }
        int freeN = 3 + (int)(rnd32() % 3u);
        for (int i = 0; (i < freeN) && (fn > 0); i++)
        {
            int k = (int)(rnd32() % (unsigned)fn);
            int c = fc[k], r = fr[k];
            fc[k] = fc[fn - 1]; fr[k] = fr[fn - 1]; fn--;
            spawnPotionCell(c, r);
            usedCells[r][c] = 1;
        }
    }

    int potsTotal = 0;
    for (int r = 0; r < LEVEL_H; r++)
        for (int c = 0; c < LEVEL_W; c++)
            if (tiles[r][c] == T_POT) potsTotal++;

    // wall torches and swinging oil lamps: mounted on rock surfaces, never on the floor.
    // Start room gets a fixed left-wall torch and a ceiling-hanging lamp; other rooms get
    // 1-2 wall torches and 0-1 oil lamps chosen from free cells adjacent to rock.
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        if (idx == 0)
        {
            addLight(gx + 1, gy + 3, LIGHT_TORCH, -1);
            usedCells[gy + 3][gx + 1] = 1;
            addLight(gx + 6, gy + 1, LIGHT_LAMP, 0);
            usedCells[gy + 1][gx + 6] = 1;
            continue;
        }
        int tc[32], tr[32], tn = 0;
        int lc[32], lr[32], ln = 0;
        for (int r = 1; r <= 4; r++)
            for (int c = 1; c <= 8; c++)
            {
                int gr = gy + r, gc = gx + c;
                if (tiles[gr][gc] != T_EMPTY) continue;
                if (usedCells[gr][gc]) continue;
                if ((r >= 2) && ((tileAt(gc - 1, gr) == T_ROCK) || (tileAt(gc + 1, gr) == T_ROCK)))
                {
                    tc[tn] = c; tr[tn] = r; tn++;
                }
                if (tileAt(gc, gr - 1) == T_ROCK)
                {
                    lc[ln] = c; lr[ln] = r; ln++;
                }
            }
        int wantTorch = 1 + ((frnd() < 0.45f)? 1 : 0);
        for (int w = 0; w < wantTorch; w++)
        {
            int pick = -1;
            for (int tries = 0; (tries < 16) && (tn > 0) && (pick < 0); tries++)
            {
                int k = (int)(rnd32() % (unsigned)tn);
                if (!usedCells[gy + tr[k]][gx + tc[k]]) pick = k;
            }
            if (pick < 0) break;
            int gc = gx + tc[pick], gr = gy + tr[pick];
            int facing = (tileAt(gc - 1, gr) == T_ROCK)? -1 : 1;
            if ((tileAt(gc - 1, gr) == T_ROCK) && (tileAt(gc + 1, gr) == T_ROCK))
                facing = (rnd32() & 1u)? -1 : 1;
            addLight(gc, gr, LIGHT_TORCH, facing);
            usedCells[gr][gc] = 1;
        }
        int wantLamp = (frnd() < 0.60f)? 1 : 0;
        if ((wantLamp == 0) && (frnd() < 0.25f)) wantLamp = 1;
        for (int w = 0; w < wantLamp; w++)
        {
            int pick = -1;
            for (int tries = 0; (tries < 16) && (ln > 0) && (pick < 0); tries++)
            {
                int k = (int)(rnd32() % (unsigned)ln);
                if (!usedCells[gy + lr[k]][gx + lc[k]]) pick = k;
            }
            if (pick < 0) break;
            int gc = gx + lc[pick], gr = gy + lr[pick];
            addLight(gc, gr, LIGHT_LAMP, 0);
            usedCells[gr][gc] = 1;
        }
    }

    // decoration (non-interactive): vines under rock, plants, skeletons, chests
    {
        unsigned char decoUsed[LEVEL_H][LEVEL_W];
        memset(decoUsed, 0, sizeof(decoUsed));
        for (int r = 1; r < LEVEL_H - 1; r++)
            for (int c = 1; c < LEVEL_W - 1; c++)
            {
                if (tiles[r][c] != T_EMPTY) continue;
                if (usedCells[r][c]) continue;
                if (tileAt(c, r - 1) != T_ROCK) continue;
                unsigned int h = hash32(lseed ^ ((unsigned int)c*2654435761u) ^
                                        ((unsigned int)r*2246822519u) ^ 0x51u);
                if ((h % 100u) < 26u)
                {
                    addDeco(c, r, DECO_VINE, (int)((h >> 8) & 1u));
                    decoUsed[r][c] = 1;
                }
            }
        for (int idx = 0; idx < ROOM_N; idx++)
        {
            int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
            int gx = rx*ROOM_W, gy = ry*ROOM_H;
            int cc[40], cr[40], cn = 0;
            for (int r = 1; r <= 5; r++)
                for (int c = 1; c <= 8; c++)
                {
                    int gr = gy + r, gc = gx + c;
                    if (tiles[gr][gc] != T_EMPTY) continue;
                    if (usedCells[gr][gc] || decoUsed[gr][gc]) continue;
                    unsigned char below = (gr + 1 < LEVEL_H)? tiles[gr + 1][gc] : T_ROCK;
                    if ((below != T_ROCK) && (below != T_PLAT)) continue;
                    cc[cn] = c; cr[cn] = r; cn++;
                }
            if (idx == 0)
            {
                for (int k = 0; k < cn; k++)
                {
                    if ((cc[k] == 4) && (cr[k] == 5))
                    {
                        addDeco(gx + 4, gy + 5, DECO_SKEL, 0);
                        decoUsed[gy + 5][gx + 4] = 1;
                        usedCells[gy + 5][gx + 4] = 1;
                    }
                    if ((cc[k] == 8) && (cr[k] == 5))
                    {
                        addDeco(gx + 8, gy + 5, DECO_CHEST, 0);
                        decoUsed[gy + 5][gx + 8] = 1;
                        usedCells[gy + 5][gx + 8] = 1;
                    }
                }
            }
            else
            {
                int wantSkel = (frnd() < 0.65f)? 1 : 0;
                if ((wantSkel == 0) && (frnd() < 0.30f)) wantSkel = 1;
                for (int w = 0; w < wantSkel; w++)
                {
                    int pick = -1;
                    for (int tries = 0; (tries < 16) && (cn > 0) && (pick < 0); tries++)
                    {
                        int k = (int)(rnd32() % (unsigned)cn);
                        if (!usedCells[gy + cr[k]][gx + cc[k]] && !decoUsed[gy + cr[k]][gx + cc[k]]) pick = k;
                    }
                    if (pick < 0) break;
                    addDeco(gx + cc[pick], gy + cr[pick], DECO_SKEL, (int)(rnd32() & 1u));
                    decoUsed[gy + cr[pick]][gx + cc[pick]] = 1;
                    usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                }
                if (frnd() < 0.55f)
                {
                    int pick = -1;
                    for (int tries = 0; (tries < 16) && (cn > 0) && (pick < 0); tries++)
                    {
                        int k = (int)(rnd32() % (unsigned)cn);
                        if (!usedCells[gy + cr[k]][gx + cc[k]] && !decoUsed[gy + cr[k]][gx + cc[k]]) pick = k;
                    }
                    if (pick >= 0)
                    {
                        addDeco(gx + cc[pick], gy + cr[pick], DECO_CHEST, (int)(rnd32() & 1u));
                        decoUsed[gy + cr[pick]][gx + cc[pick]] = 1;
                        usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                    }
                }
            }
            for (int k = 0; k < cn; k++)
            {
                int gr = gy + cr[k], gc = gx + cc[k];
                if (usedCells[gr][gc] || decoUsed[gr][gc]) continue;
                unsigned int h = hash32(lseed ^ ((unsigned int)gc*2654435761u) ^
                                        ((unsigned int)gr*2246822519u) ^ 0xA3u);
                if ((h % 100u) < 26u)
                {
                    addDeco(gc, gr, DECO_GRASS, (int)((h >> 8) % 3u));
                    decoUsed[gr][gc] = 1;
                }
            }
        }
    }

    // water drips falling from exposed rock undersides (start room gets three fixed drips
    // on a staggered 1.8 s cycle so at least one drop or splash is always visible there)
    int forceIdx = 0;
    for (int r = 0; r < LEVEL_H - 1; r++)
        for (int c = 1; c < LEVEL_W - 1; c++)
        {
            if (tiles[r][c] != T_ROCK) continue;
            if (tileAt(c, r + 1) != T_EMPTY) continue;
            if (dripN >= DRIP_MAX) continue;
            unsigned int h = hash32(lseed ^ ((unsigned int)c*2654435761u) ^
                                    ((unsigned int)r*2246822519u) ^ 0x77u);
            int force = (r == 0) && ((c == 1) || (c == 4) || (c == 5));
            if (!force && ((h % 100u) >= 24u)) continue;
            float y0 = (float)(r + 1)*TILE + 2.0f;
            int lr = r + 1;
            while ((lr < LEVEL_H) && (tiles[lr][c] != T_ROCK) && (tiles[lr][c] != T_PLAT)) lr++;
            if (lr >= LEVEL_H) continue;
            float landY = (float)lr*TILE;
            if ((landY - y0) < 22.0f) continue;
            Drip *d = &drips[dripN++];
            d->x = (float)c*TILE + 2.0f + (float)((h >> 8) & 7u);
            d->y0 = y0;
            d->landY = landY;
            d->fallT = sqrtf(2.0f*(landY - y0)/380.0f);
            if (force)
            {
                d->period = 1.8f;
                d->phase = 0.6f*(float)forceIdx;
                forceIdx++;
            }
            else
            {
                d->period = 1.2f + 1.0f*((float)((h >> 12) & 0xFFu)/255.0f);
                d->phase = (float)((h >> 20) & 0xFFu)/255.0f*d->period;
            }
        }

    TraceLog(LOG_INFO, "CAVE level=%d seed=%08x rooms=16 conn=%d chicks=%d pots=%d potions=%d lights=%d deco=%d drips=%d start=(%.0f,%.0f)",
             levelNo, seed, connected, chicksTotal, potsTotal, potionN, torchN, decoN, dripN, plX, plY);
}

static void nextLevel(void)
{
    levelNo++;
    unsigned int s = hash32(lseed ^ (0x9E3779B9u*(unsigned int)levelNo) ^ 0x5BD1E995u);
    if (s == 0u) s = 1u;
    caveGenerate(s);
    TraceLog(LOG_INFO, "CAVE next level=%d seed=%08x chicks=%d potions=%d", levelNo, s, chicksTotal, potionN);
}

/* ------------------------------------------------------------------------------------------
 * Player physics, rope, shooting, pickups
 * ---------------------------------------------------------------------------------------- */

static void moveX(float dx)
{
    plX += dx;
    int r0 = (int)floorf((plY - PH + 0.001f)/TILE);
    int r1 = (int)floorf((plY - 0.001f)/TILE);
    if (r0 < 0) r0 = 0;
    if (r1 >= LEVEL_H) r1 = LEVEL_H - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = 0; c < LEVEL_W; c++)
        {
            if (tiles[r][c] != T_ROCK) continue;
            float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
            float ty0 = (float)(r*TILE), ty1 = (float)((r + 1)*TILE);
            float bx0 = plX - PHW, bx1 = plX + PHW;
            float by0 = plY - PH, by1 = plY;
            if ((bx1 <= tx0) || (bx0 >= tx1) || (by1 <= ty0) || (by0 >= ty1)) continue;
            if (dx > 0.0f) plX = tx0 - PHW - 0.001f;
            else if (dx < 0.0f) plX = tx1 + PHW + 0.001f;
        }
}

static void moveY(float dy)
{
    float oldY = plY;
    plY += dy;
    int c0 = (int)floorf((plX - PHW + 0.001f)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.001f)/TILE);
    if (c0 < 0) c0 = 0;
    if (c1 >= LEVEL_W) c1 = LEVEL_W - 1;
    grounded = 0;
    if (dy >= 0.0f)
    {
        float landY = 1.0e9f;
        for (int r = 0; r < LEVEL_H; r++)
        {
            float top = (float)(r*TILE);
            if (top < oldY - 0.5f) continue;
            if (top > plY + 0.001f) continue;
            for (int c = c0; c <= c1; c++)
            {
                unsigned char t = tiles[r][c];
                if ((t != T_ROCK) && (t != T_PLAT)) continue;
                float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
                if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
                if (top < landY) landY = top;
            }
        }
        if (landY < 1.0e8f) { plY = landY; plVy = 0.0f; grounded = 1; }
    }
    else
    {
        float oldHead = oldY - PH;
        for (int r = 0; r < LEVEL_H; r++)
        {
            float bot = (float)((r + 1)*TILE);
            if (oldHead < bot - 0.5f) continue;
            if ((plY - PH) >= bot) continue;
            for (int c = c0; c <= c1; c++)
            {
                if (tiles[r][c] != T_ROCK) continue;
                float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
                if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
                plY = bot + PH;
                plVy = 0.0f;
            }
        }
    }
}

static int findRopeOverlap(void)
{
    int c0 = (int)floorf((plX - PHW)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.001f)/TILE);
    int r0 = (int)floorf((plY - PH + 0.001f)/TILE);
    int r1 = (int)floorf((plY - 0.001f)/TILE);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            if (tileAt(c, r) != T_ROPE) continue;
            float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
            if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
            int ru = r;
            while ((ru > 0) && (tileAt(c, ru - 1) == T_ROPE)) ru--;
            int rd = r;
            while ((rd < LEVEL_H - 1) && (tileAt(c, rd + 1) == T_ROPE)) rd++;
            ropeCol = c;
            ropeCenterX = (float)c*TILE + TILE*0.5f;
            ropeTopY = (float)ru*TILE;
            if (ropeTopY < (float)TILE + PH) ropeTopY = (float)TILE + PH;
            ropeBotY = (float)(rd + 1)*TILE;
            return 1;
        }
    return 0;
}

static void spawnBullet(void)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (bullets[i].active) continue;
        Bullet *b = &bullets[i];
        b->x = plX + (float)face*5.0f;
        b->y = plY - 8.0f;
        b->vx = (float)face*230.0f;
        b->dir = face;
        b->life = 0.75f;
        b->active = 1;
        return;
    }
}

#if defined(CAVE_TEST)
static int bulletsActiveCount(void)
{
    int n = 0;
    for (int i = 0; i < BULLET_MAX; i++) if (bullets[i].active) n++;
    return n;
}
#endif

static void updateBullets(float dt)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (!b->active) continue;
        b->x += b->vx*dt;
        b->life -= dt;
        if (b->life <= 0.0f) { b->active = 0; continue; }
        int c = (int)floorf(b->x/TILE);
        int r = (int)floorf(b->y/TILE);
        if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) { b->active = 0; continue; }
        unsigned char t = tiles[r][c];
        if (t == T_ROCK)
        {
            for (int k = 0; k < 3; k++)
            {
                float svx = -(float)b->dir*(20.0f + 30.0f*hf(fxSeed++, 23u));
                float svy = -20.0f + 40.0f*hf(fxSeed++, 29u);
                fxSpawn(b->x, b->y, svx, svy, 0.22f, (Color){ 255, 214, 130, 230 });
            }
            b->active = 0;
        }
        else if (t == T_POT)
        {
            b->active = 0;
            breakPot(c, r);
        }
    }
}

static void breakPotsTouchingPlayer(void)
{
    int c0 = (int)floorf((plX - PHW + 0.5f)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.5f)/TILE);
    int r0 = (int)floorf((plY - PH + 0.5f)/TILE);
    int r1 = (int)floorf((plY - 0.5f)/TILE);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (tileAt(c, r) == T_POT) breakPot(c, r);
}

static void collectPickups(void)
{
    float px0 = plX - PHW, px1 = plX + PHW;
    float py0 = plY - PH, py1 = plY;
    for (int i = 0; i < chickN; i++)
    {
        Pickup *p = &chicks[i];
        if (p->taken) continue;
        float x0 = p->x - 4.0f, x1 = p->x + 4.0f;
        float y0 = p->y - 8.0f, y1 = p->y;
        if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
        p->taken = 1;
        chicksGot++;
        if (coinOk) PlaySound(sCoin);
        for (int k = 0; k < 6; k++)
        {
            float a = 6.2831853f*(float)k/6.0f + 0.4f;
            fxSpawn(p->x, p->y - 4.0f, 46.0f*cosf(a), 46.0f*sinf(a) - 14.0f, 0.34f,
                    (k & 1)? (Color){ 255, 236, 120, 240 } : (Color){ 252, 180, 64, 240 });
        }
        TraceLog(LOG_INFO, "CAVE chick %d/%d x=%.0f y=%.0f", chicksGot, chicksTotal, p->x, p->y);
    }
    for (int i = 0; i < potionN; i++)
    {
        Pickup *p = &potions[i];
        if (p->taken) continue;
        float x0 = p->x - 3.0f, x1 = p->x + 3.0f;
        float y0 = p->y - 9.0f, y1 = p->y;
        if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
        p->taken = 1;
        potionsGot++;
        if (coinOk) PlaySound(sCoin);
        for (int k = 0; k < 5; k++)
        {
            float a = 6.2831853f*(float)k/5.0f + 0.9f;
            fxSpawn(p->x, p->y - 5.0f, 40.0f*cosf(a), 40.0f*sinf(a) - 12.0f, 0.32f,
                    (k & 1)? (Color){ 224, 170, 255, 240 } : (Color){ 160, 86, 216, 240 });
        }
        TraceLog(LOG_INFO, "CAVE potion %d x=%.0f y=%.0f", potionsGot, p->x, p->y);
    }
}

static void updateFx(float dt)
{
    for (int i = 0; i < fxN; )
    {
        Fx *p = &fx[i];
        p->age += dt;
        if (p->age >= p->life) { fx[i] = fx[--fxN]; continue; }
        p->x += p->vx*dt;
        p->y += p->vy*dt;
        p->vy += 220.0f*dt;
        i++;
    }
}

static void updateGame(float dt, const CaveInput *in)
{
    levelMsgT += dt;
    if (shootCooldown > 0.0f) shootCooldown -= dt;
    if (shootFlash > 0.0f) shootFlash -= dt;
    if (ropeGrabLock > 0) ropeGrabLock--;

    if (levelComplete)
    {
        completeT += dt;
        if (in->jumpPressed || in->nextPressed || (completeT >= 4.0f))
        {
            nextLevel();
            return;
        }
    }

    if (in->shootHeld && (shootCooldown <= 0.0f) && !levelComplete)
    {
        spawnBullet();
        shootCooldown = 0.22f;
        shootFlash = 0.06f;
    }

    int move = (in->right? 1 : 0) - (in->left? 1 : 0);

    if (onRope)
    {
        if (in->jumpPressed)
        {
            onRope = 0;
            grounded = 0;
            plVy = -JUMP_V*0.90f;
            ropeGrabLock = 12;
            jumpCut = in->jumpHeld? 0 : 1;
            if (jumpOk) PlaySound(sJump);
        }
        else if (move != 0)
        {
            onRope = 0;
            ropeGrabLock = 10;
            face = (move > 0)? 1 : -1;
        }
        else
        {
            if (in->up) plY -= ROPE_SPEED*dt;
            if (in->down) plY += ROPE_SPEED*dt;
            if (plY < ropeTopY) plY = ropeTopY;
            if (plY > ropeBotY) plY = ropeBotY;
            if (in->down && (plY >= ropeBotY - 0.01f))
            {
                onRope = 0;
                ropeGrabLock = 6;
            }
            plX = ropeCenterX;
            plVx = 0.0f; plVy = 0.0f; grounded = 0;
        }
    }

    if (!onRope)
    {
        plVx = (float)move*RUN_SPEED;
        if (move != 0)
        {
            face = (move > 0)? 1 : -1;
            moveX(plVx*dt);
        }
        if (in->jumpPressed && grounded && !levelComplete)
        {
            plVy = -JUMP_V;
            grounded = 0;
            jumpCut = in->jumpHeld? 0 : 1;
            if (jumpOk) PlaySound(sJump);
            fxSpawn(plX - 3.0f, plY - 1.0f, -14.0f, -22.0f, 0.3f, (Color){ 200, 190, 172, 220 });
            fxSpawn(plX + 3.0f, plY - 1.0f, 16.0f, -18.0f, 0.3f, (Color){ 186, 176, 158, 220 });
        }
        if (jumpCut)
        {
            if (!in->jumpHeld && (plVy < -120.0f)) { plVy = -120.0f; jumpCut = 0; }
            else if (plVy >= 0.0f) jumpCut = 0;
        }
        plVy += GRAV*dt;
        if (plVy > MAX_FALL) plVy = MAX_FALL;
        moveY(plVy*dt);

        if ((ropeGrabLock == 0) && (in->up || in->down))
        {
            if (findRopeOverlap())
            {
                onRope = 1;
                plX = ropeCenterX;
                if (plY < ropeTopY) plY = ropeTopY;
                if (plY > ropeBotY) plY = ropeBotY;
                plVx = 0.0f; plVy = 0.0f;
                grounded = 0;
            }
        }
    }

    breakPotsTouchingPlayer();
    collectPickups();
    updateBullets(dt);
    updateFx(dt);

    if (!levelComplete && (chicksTotal > 0) && (chicksGot >= chicksTotal))
    {
        levelComplete = 1;
        completeT = 0.0f;
        TraceLog(LOG_INFO, "CAVE complete level=%d chicks=%d/%d potions=%d",
                 levelNo, chicksGot, chicksTotal, potionsGot);
    }

    if ((move != 0) && grounded) animDist += fabsf(plVx)*dt;
    animT += dt;
}

/* ------------------------------------------------------------------------------------------
 * Rendering
 * ---------------------------------------------------------------------------------------- */

static float camTX, camTY;

static Camera2D makeCaveCam(void)
{
    Camera2D c = { 0 };
    const float halfW = (VW*S*0.5f)/ZOOM;
    const float halfH = (VH*S*0.5f)/ZOOM;
    camTX = clampf(floorf(plX + 0.5f), halfW, (float)(LEVEL_W*TILE) - halfW);
    camTY = clampf(floorf(plY - 7.0f + 0.5f), halfH, (float)(LEVEL_H*TILE) - halfH);
    c.target = (Vector2){ camTX, camTY };
    c.offset = (Vector2){ VW*S*0.5f, VH*S*0.5f };
    c.rotation = 0.0f;
    c.zoom = ZOOM;
    return c;
}

/* ------------------------------------------------------------------------------------------
 * Parallax backdrop: three procedural 128x64 silhouette layers (periodic in x, drawn 3x)
 * over a cool cave-haze gradient: distant arch wall with tunnel openings + foothill ridge,
 * mid rock pillars + ceiling stalactites, dark near rock lip + big hanging stalactite
 * teeth. Each layer has a lit rim edge and hash speckles, gentle vertical parallax and
 * far-layer drift.
 * ---------------------------------------------------------------------------------------- */

#define BG_W 128
#define BG_H 96
static Texture2D bgLayer[3];

static float bgBump(float x, float c, float w, float hgt)
{
    float d = x - c;
    while (d > (float)BG_W*0.5f) d -= (float)BG_W;
    while (d < -(float)BG_W*0.5f) d += (float)BG_W;
    float q = d/w;
    if ((q <= -1.0f) || (q >= 1.0f)) return 0.0f;
    float k = cosf(q*1.5707963f);
    return hgt*k*k;
}

static void genBgLayer(int layer)
{
    Image img = GenImageColor(BG_W, BG_H, BLANK);
    Color *p = (Color *)img.data;
    const float a = 6.2831853f;
    for (int x = 0; x < BG_W; x++)
    {
        float u = (float)x/(float)BG_W;
        if (layer == 0)
        {
            // far: hazy blue-grey cave wall with two tunnel openings + darker foothill ridge
            float h = 64.0f + 10.0f*sinf(a*u*1.0f + 0.4f) + 6.0f*sinf(a*u*3.0f + 1.7f) +
                      3.0f*sinf(a*u*7.0f + 0.6f) + 1.4f*sinf(a*u*13.0f + 2.2f);
            int top = BG_H - (int)h;
            for (int y = top; y < BG_H; y++)
            {
                float dx1 = ((float)x - 34.0f)/15.0f, dy1 = ((float)y - 96.0f)/62.0f;
                float dx2 = ((float)x - 96.0f)/18.0f, dy2 = ((float)y - 98.0f)/64.0f;
                if (((dx1*dx1 + dy1*dy1) < 1.0f) || ((dx2*dx2 + dy2*dy2) < 1.0f)) continue;
                unsigned int n = hash32((unsigned)(x*131 + y*17));
                int nz = (int)(n & 7u) - 3;
                float t = (float)(y - top)/(float)(BG_H - top);
                Color c = mixc((Color){ 60, 80, 124, 255 }, (Color){ 36, 50, 82, 255 }, t);
                if (y <= top + 1) c = (Color){ 92, 118, 164, 255 };
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                if (((n >> 9) & 127u) == 3u) c = (Color){ 82, 104, 148, 255 };
                if (((n >> 12) & 255u) == 5u) c = (Color){ 34, 46, 76, 255 };
                p[y*BG_W + x] = c;
            }
            float h2 = 24.0f + 8.0f*sinf(a*u*2.0f + 1.1f) + 4.0f*sinf(a*u*5.0f + 0.3f) +
                       2.0f*sinf(a*u*9.0f + 2.0f);
            int top2 = BG_H - (int)h2;
            for (int y = top2; y < BG_H; y++)
            {
                float t = (float)(y - top2)/(float)(BG_H - top2);
                Color c = mixc((Color){ 42, 58, 94, 255 }, (Color){ 26, 36, 60, 255 }, t);
                if (y == top2) c = (Color){ 68, 92, 136, 255 };
                unsigned int n = hash32((unsigned)(x*97 + y*29));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                p[y*BG_W + x] = c;
            }
        }
        else if (layer == 1)
        {
            // mid: bulging rock pillars from the floor + stalactites from the ceiling
            float h = 16.0f + bgBump((float)x, 22.0f, 22.0f, 34.0f) + bgBump((float)x, 78.0f, 29.0f, 48.0f) +
                      bgBump((float)x, 116.0f, 16.0f, 24.0f) + 2.0f*sinf(a*u*4.0f + 0.7f);
            int top = BG_H - (int)h;
            for (int y = top; y < BG_H; y++)
            {
                float t = (float)(y - top)/(float)(BG_H - top);
                Color c = mixc((Color){ 40, 54, 86, 255 }, (Color){ 24, 34, 56, 255 }, t);
                if (y <= top + 1) c = (Color){ 64, 86, 128, 255 };
                unsigned int n = hash32((unsigned)(x*151 + y*37));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                if (((n >> 9) & 127u) == 5u) c = (Color){ 56, 74, 112, 255 };
                if (((n >> 13) & 255u) == 3u) c = (Color){ 22, 30, 50, 255 };
                p[y*BG_W + x] = c;
            }
            float hc = bgBump((float)x, 14.0f, 10.0f, 22.0f) + bgBump((float)x, 54.0f, 13.0f, 34.0f) +
                        bgBump((float)x, 98.0f, 9.0f, 20.0f);
            int bot = (int)hc;
            for (int y = 0; y < bot; y++)
            {
                float t = (float)y/(float)bot;
                Color c = mixc((Color){ 46, 62, 98, 255 }, (Color){ 30, 42, 68, 255 }, t);
                if (y == bot - 1) c = (Color){ 60, 80, 120, 255 };
                unsigned int n = hash32((unsigned)(x*73 + y*41));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                p[y*BG_W + x] = c;
            }
        }
        else
        {
            // near: darkest foreground rock lip + big hanging stalactite teeth
            float h = 12.0f + bgBump((float)x, 18.0f, 16.0f, 11.0f) + bgBump((float)x, 66.0f, 20.0f, 15.0f) +
                      bgBump((float)x, 112.0f, 14.0f, 10.0f);
            int top = BG_H - (int)h;
            for (int y = top; y < BG_H; y++)
            {
                float t = (float)(y - top)/(float)(BG_H - top);
                Color c = mixc((Color){ 22, 30, 48, 255 }, (Color){ 10, 14, 24, 255 }, t);
                if (y == top) c = (Color){ 36, 48, 74, 255 };
                unsigned int n = hash32((unsigned)(x*199 + y*53));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                p[y*BG_W + x] = c;
            }
            float hc = bgBump((float)x, 20.0f, 8.0f, 26.0f) + bgBump((float)x, 60.0f, 12.0f, 40.0f) +
                        bgBump((float)x, 104.0f, 7.0f, 20.0f);
            int bot = (int)hc;
            for (int y = 0; y < bot; y++)
            {
                float t = (float)y/(float)bot;
                Color c = mixc((Color){ 26, 36, 56, 255 }, (Color){ 13, 18, 30, 255 }, t);
                if (y == bot - 1) c = (Color){ 32, 44, 68, 255 };
                unsigned int n = hash32((unsigned)(x*113 + y*67));
                int nz = (int)(n & 7u) - 3;
                c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
                p[y*BG_W + x] = c;
            }
        }
    }
    bgLayer[layer] = LoadTextureFromImage(img);
    SetTextureFilter(bgLayer[layer], TEXTURE_FILTER_POINT);
    UnloadImage(img);
}

static void buildBackdropTextures(void)
{
    for (int i = 0; i < 3; i++) genBgLayer(i);
}

static void drawBackdrop(float t)
{
    DrawRectangleGradientV(0, 0, VW*S, VH*S, (Color){ 24, 34, 56, 255 }, (Color){ 7, 10, 18, 255 });
    const float factors[3] = { 0.10f, 0.22f, 0.42f };
    const float drift[3] = { 5.0f, 2.0f, 0.0f };
    for (int layer = 0; layer < 3; layer++)
    {
        if (bgLayer[layer].id == 0) continue;
        float cam = camTX*factors[layer] + t*drift[layer];
        float ox = -fmodf(cam*ZOOM, (float)(BG_W*3));
        float oy = (float)(VH*S - BG_H*3) - (camTY - 65.0f)*ZOOM*factors[layer]*0.6f;
        for (int k = -1; k <= 1; k++)
            DrawTexturePro(bgLayer[layer], (Rectangle){ 0.0f, 0.0f, (float)BG_W, (float)BG_H },
                           (Rectangle){ floorf(ox + (float)(BG_W*3)*(float)k), floorf(oy),
                                        (float)(BG_W*3), (float)(BG_H*3) },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
}

static void drawWorld(float t)
{
    Camera2D cam = makeCaveCam();
    BeginMode2D(cam);

    const float halfW = (VW*S*0.5f)/ZOOM;
    const float halfH = (VH*S*0.5f)/ZOOM;
    int c0 = (int)floorf((camTX - halfW - TILE)/TILE);
    int c1 = (int)floorf((camTX + halfW)/TILE) + 1;
    int r0 = (int)floorf((camTY - halfH - TILE)/TILE);
    int r1 = (int)floorf((camTY + halfH)/TILE) + 1;
    if (c0 < 0) c0 = 0;
    if (c1 >= LEVEL_W) c1 = LEVEL_W - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= LEVEL_H) r1 = LEVEL_H - 1;

    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            unsigned char tl = tiles[r][c];
            if (tl == T_EMPTY) continue;
            float x = (float)(c*TILE), y = (float)(r*TILE);
            switch (tl)
            {
                case T_ROCK:
                {
                    unsigned int n = hash32((unsigned int)(c*73856093) ^ (unsigned int)(r*19349663));
                    int mask = ((tileAt(c, r - 1) != T_ROCK)? 1 : 0) | ((tileAt(c + 1, r) != T_ROCK)? 2 : 0) |
                               ((tileAt(c, r + 1) != T_ROCK)? 4 : 0) | ((tileAt(c - 1, r) != T_ROCK)? 8 : 0);
                    unsigned char v = (unsigned char)(236 + (n & 15u));
                    DrawTexturePro(atlas, rcRockFill[(n >> 8) & 3u],
                                   (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ v, v, v, 255 });
                    if (mask != 0)
                        DrawTexturePro(atlas, (Rectangle){ (float)(mask*TILE), 116.0f, (float)TILE, (float)TILE },
                                       (Rectangle){ x, y, (float)TILE, (float)TILE },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    if (((mask & 1) != 0) && (((n >> 5) & 7u) < 2u))
                        DrawTexturePro(atlas, rcMoss[(n >> 8) & 1u], (Rectangle){ x, y, 12.0f, 4.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                }
                case T_PLAT:
                    DrawTexturePro(atlas, rcPlat, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_ROPE:
                    DrawTexturePro(atlas, rcRope, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_POT:
                    DrawTexturePro(atlas, rcPot, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                default:
                    break;
            }
        }

    // decoration: vines, floor plants, moss (in tile loop), skeletons, chests
    {
        float vx0 = camTX - halfW - 12.0f, vx1 = camTX + halfW + 12.0f;
        float vy0 = camTY - halfH - 12.0f, vy1 = camTY + halfH + 12.0f;
        for (int i = 0; i < decoN; i++)
        {
            const Deco *d = &decos[i];
            if ((d->x + 16.0f < vx0) || (d->x > vx1) || (d->y + 12.0f < vy0) || (d->y > vy1)) continue;
            switch (d->type)
            {
                case DECO_VINE:
                    DrawTexturePro(atlas, rcVine[d->variant & 1u], (Rectangle){ d->x, d->y, 12.0f, 12.0f },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case DECO_GRASS:
                    DrawTexturePro(atlas, rcGrass[d->variant % 3u], (Rectangle){ d->x, d->y, 12.0f, 12.0f },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case DECO_SKEL:
                    DrawTexturePro(atlas, rcSkel[d->variant & 1u],
                                   (Rectangle){ d->x - 2.0f, d->y + 2.0f, 16.0f, 10.0f },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case DECO_CHEST:
                    DrawTexturePro(atlas, rcChest[d->variant & 1u],
                                   (Rectangle){ d->x, d->y + 2.0f, 12.0f, 10.0f },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                default:
                    break;
            }
        }
    }

    // wall torches and swinging oil lamps (mounted on rock surfaces)
    {
        float vx0 = camTX - halfW - 16.0f, vx1 = camTX + halfW + 16.0f;
        float vy0 = camTY - halfH - 16.0f, vy1 = camTY + halfH + 16.0f;
        for (int i = 0; i < torchN; i++)
        {
            const Torch *th = &torches[i];
            if ((th->cx + 12.0f < vx0) || (th->cx > vx1) || (th->cy + 12.0f < vy0) || (th->cy > vy1)) continue;
            if (th->type == LIGHT_LAMP)
            {
                float ang = 0.30f*sinf(t*2.6f + th->phase) + 0.09f*sinf(t*5.6f + th->phase*1.7f);
                float sax = sinf(ang), cay = cosf(ang);
                float bx = th->ax + sax*th->chain;
                float by = th->ay + cay*th->chain;
                for (int k = 0; k < 6; k++)
                {
                    float u = ((float)k + 0.5f)/6.0f;
                    int px = (int)floorf(th->ax + sax*th->chain*u);
                    int py = (int)floorf(th->ay + cay*th->chain*u);
                    DrawRectangle(px, py, 1, 1, (Color){ 112, 118, 134, 255 });
                }
                DrawTexturePro(atlas, rcLamp, (Rectangle){ bx - 6.0f, by - 6.0f, 12.0f, 12.0f },
                               (Vector2){ 6.0f, 6.0f }, ang*57.29578f, WHITE);
            }
            else
            {
                int fr = ((int)(t*9.0f + th->phase) & 1);
                int slot = (th->facing < 0)? 0 : 1;
                DrawTexturePro(atlas, rcWallTorch[slot*2 + fr],
                               (Rectangle){ th->cx, th->cy, 12.0f, 12.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
            }
        }
    }

    // water drops falling from rock ceilings + landing splashes
    {
        float vx0 = camTX - halfW - 6.0f, vx1 = camTX + halfW + 6.0f;
        for (int i = 0; i < dripN; i++)
        {
            const Drip *d = &drips[i];
            if ((d->x < vx0) || (d->x > vx1)) continue;
            float ph = fmodf(t + d->phase, d->period);
            if (ph < d->fallT)
            {
                float u = ph/d->fallT;
                float y = d->y0 + (d->landY - d->y0)*u*u;
                DrawRectangle((int)floorf(d->x), (int)floorf(y), 2, 3, (Color){ 168, 212, 244, 220 });
                DrawRectangle((int)floorf(d->x), (int)floorf(y), 1, 1, (Color){ 240, 250, 255, 255 });
            }
            else
            {
                float su = (ph - d->fallT)/0.24f;
                if (su >= 1.0f) continue;
                int a = (int)(220.0f*(1.0f - su));
                int sp = 1 + (int)(5.0f*su);
                int ly = (int)floorf(d->landY);
                int lx = (int)floorf(d->x);
                DrawRectangle(lx - 1, ly - 1, 3, 1, (Color){ 190, 226, 248, (unsigned char)a });
                DrawRectangle(lx - sp, ly - 1 - (int)(3.0f*su), 2, 2, (Color){ 200, 232, 250, (unsigned char)a });
                DrawRectangle(lx + sp, ly - 1 - (int)(3.0f*su), 2, 2, (Color){ 200, 232, 250, (unsigned char)a });
            }
        }
    }

    for (int i = 0; i < potionN; i++)
    {
        if (potions[i].taken) continue;
        float bob = ((int)(t*5.0f + (float)i) & 1)? 1.0f : 0.0f;
        DrawTexturePro(atlas, rcPotion,
                       (Rectangle){ floorf(potions[i].x - 3.0f), floorf(potions[i].y - 9.0f) - bob, 6.0f, 9.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    for (int i = 0; i < chickN; i++)
    {
        if (chicks[i].taken) continue;
        int fr = ((int)(t*4.0f + (float)i) & 1);
        float bob = ((int)(t*7.0f + (float)i) & 1)? 1.0f : 0.0f;
        DrawTexturePro(atlas, rcChick[fr],
                       (Rectangle){ floorf(chicks[i].x - 4.0f), floorf(chicks[i].y - 8.0f) - bob, 8.0f, 8.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (!bullets[i].active) continue;
        int bx = (int)floorf(bullets[i].x), by = (int)floorf(bullets[i].y);
        DrawRectangle(bx - 1, by - 1, 3, 3, (Color){ 255, 236, 150, 255 });
        DrawRectangle(bx - bullets[i].dir*5, by, 5, 1, (Color){ 255, 196, 96, 200 });
    }

    for (int i = 0; i < fxN; i++)
    {
        const Fx *p = &fx[i];
        float u = p->age/p->life;
        Color c = p->col;
        c.a = (unsigned char)((float)c.a*(1.0f - u));
        DrawRectangle((int)floorf(p->x), (int)floorf(p->y), 2, 2, c);
    }

    {
        int frame;
        if (onRope) frame = ((int)(animT*8.0f) & 1)? 5 : 1;
        else if (!grounded) frame = 4;
        else if (fabsf(plVx) > 1.0f) frame = ((int)(animDist*(1.0f/9.0f))) & 3;
        else frame = 0;
        int slot = (face >= 0)? frame : (6 + frame);
        Rectangle src = { (float)(1 + slot*14), 13.0f, 12.0f, 16.0f };
        DrawTexturePro(atlas, src, (Rectangle){ floorf(plX - 6.0f), floorf(plY) - 16.0f, 12.0f, 16.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        if (shootFlash > 0.0f)
        {
            int mx = (int)floorf(plX + (float)face*7.0f), my = (int)floorf(plY - 9.0f);
            DrawRectangle(mx - 1, my - 1, 3, 3, (Color){ 255, 240, 160, 235 });
            DrawRectangle(mx + face*2 - 1, my - 1, 2, 2, (Color){ 255, 190, 90, 170 });
        }
    }

    EndMode2D();
}

/* ------------------------------------------------------------------------------------------
 * Lighting: torch point lights through the platform 2D lightmap (rlpsp_light2d).
 * The scene is rendered first, then a half-resolution colour lightmap (dark cave ambient +
 * additive warm torch falloffs) is multiplied over the frame. Every torch flickers with a
 * per-torch seed phase: radius, tint and light position all tremble like a burning flame.
 * ---------------------------------------------------------------------------------------- */

#if CAVE_LIGHTS
static PspLight2DTarget lightTarget;
static int lightReady = 0;
static Texture2D glowTex = { 0 };
#endif
#if defined(CAVE_TEST)
static float dbgLightR = 0.0f;
static int dbgLightG = 0, dbgLightB = 0;
#endif

#if CAVE_LIGHTS
static void buildGlowTexture(void)
{
    const int n = 64;
    Image img = GenImageColor(n, n, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
        {
            float dx = ((float)x + 0.5f)/(float)n*2.0f - 1.0f;
            float dy = ((float)y + 0.5f)/(float)n*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float a = (d >= 1.0f)? 0.0f : (1.0f - d);
            a = a*a;
            float core = (d < 0.4f)? (1.0f - d/0.4f) : 0.0f;
            p[y*n + x] = (Color){ 255,
                                  (unsigned char)clampf(148.0f + 92.0f*core, 0.0f, 255.0f),
                                  (unsigned char)clampf(56.0f + 122.0f*core, 0.0f, 255.0f),
                                  (unsigned char)(a*255.0f) };
        }
    glowTex = LoadTextureFromImage(img);
    SetTextureFilter(glowTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

static int buildFrameLights(float t, PspLight2D *lights)
{
    int n = 0;
    for (int i = 0; i < torchN; i++)
    {
        const Torch *th = &torches[i];
        float lx, ly, flick;
        float jx = 0.0f, jy = 0.0f;
        if (th->type == LIGHT_LAMP)
        {
            float ang = 0.30f*sinf(t*2.6f + th->phase) + 0.09f*sinf(t*5.6f + th->phase*1.7f);
            lx = th->ax + sinf(ang)*th->chain;
            ly = th->ay + cosf(ang)*th->chain;
            flick = 0.93f + 0.05f*sinf(t*10.3f + th->phase) + 0.035f*sinf(t*22.7f + th->phase*1.7f) +
                    0.025f*sinf(t*4.3f + th->phase*0.6f);
        }
        else
        {
            lx = th->wx; ly = th->wy;
            flick = 0.93f + 0.05f*sinf(t*9.7f + th->phase) + 0.035f*sinf(t*21.3f + th->phase*1.7f) +
                    0.025f*sinf(t*4.1f + th->phase*0.6f);
            jx = 3.0f*sinf(t*13.0f + th->phase*2.3f) + 1.5f*sinf(t*29.0f + th->phase);
            jy = 2.0f*sinf(t*11.0f + th->phase*1.3f);
        }
        float sx = (lx - camTX)*ZOOM + (VW*S*0.5f);
        float sy = (ly - camTY)*ZOOM + (VH*S*0.5f);
        float r = th->radius*flick;
        float k = clampf(flick, 0.80f, 1.06f);
        unsigned char gc = (unsigned char)clampf(180.0f*k, 0.0f, 255.0f);
        unsigned char bc = (unsigned char)clampf(96.0f*k, 0.0f, 255.0f);
#if defined(CAVE_TEST)
        if (i == 0) { dbgLightR = r; dbgLightG = gc; dbgLightB = bc; }
#endif
        if ((sx + r < -8.0f) || (sx - r > (float)(VW*S) + 8.0f) ||
            (sy + r < -8.0f) || (sy - r > (float)(VH*S) + 8.0f)) continue;
        lights[n].position = (Vector2){ sx + jx, sy + jy };
        lights[n].radius = r;
        lights[n].color = (Color){ 255, gc, bc, 255 };
        n++;
    }
    return n;
}
#endif

static void drawLighting(float t)
{
#if CAVE_LIGHTS
    if (!lightReady) return;
    const Color ambient = { 78, 84, 108, 255 };
    PspLight2D lights[TORCH_MAX];
    int n = buildFrameLights(t, lights);
    rlpspBeginLight2D(&lightTarget, ambient);
    rlpspDrawLight2D(&lightTarget, lights, n);
    rlpspEndLight2D(&lightTarget);
    if ((n > 0) && (glowTex.id != 0))
    {
        BeginBlendMode(BLEND_ADDITIVE);
        for (int i = 0; i < n; i++)
        {
            float r = lights[i].radius;
            unsigned char ga = (unsigned char)clampf(110.0f + (float)lights[i].color.g*0.35f, 0.0f, 190.0f);
            float gr = r*0.42f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, 64.0f, 64.0f },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, ga });
            gr = r*0.78f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, 64.0f, 64.0f },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*0.38f) });
        }
        EndBlendMode();
    }
#else
    (void)t;
#endif
}

/* ------------------------------------------------------------------------------------------
 * Audio: jump/collect SFX + background XM module (ME sequencer, royalty-free assets)
 * ---------------------------------------------------------------------------------------- */

static void audioInit(void)
{
    InitAudioDevice();
    if (!IsAudioDeviceReady())
    {
        TraceLog(LOG_WARNING, "CAVE audio device unavailable");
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
    TraceLog(LOG_INFO, "CAVE audio jump=%d coin=%d music=%d xmBytes=%d",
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

static void hudInit(void)
{
    Font font = GetFontDefault();
    if (font.texture.id == 0) return;
    hudTitleId = PSP_TextCacheCreate(font, "JUNGLE CAVE", (Vector2){ 16.0f, 10.0f }, 22.0f, 2.2f,
                                     (Color){ 255, 238, 184, 255 });
    hudSubId = PSP_TextCacheCreate(font, "SPELUNKY CAVE EXPLORER", (Vector2){ 17.0f, 34.0f }, 9.0f, 0.8f,
                                   (Color){ 224, 214, 170, 220 });
    hudCtrlId = PSP_TextCacheCreate(font, "LEFT/RIGHT RUN   X JUMP   SQUARE SHOOT   UP/DOWN CLIMB ROPE",
                                    (Vector2){ 16.0f, 255.0f }, 9.0f, 0.4f, (Color){ 236, 228, 196, 220 });
}

static void drawHud(float t, int frame)
{
    // title plate
    DrawRectangle(10, 6, 190, 44, (Color){ 8, 12, 20, 160 });
    DrawRectangleLines(10, 6, 190, 44, (Color){ 156, 142, 96, 150 });
    if (hudTitleId >= 0) PSP_TextCacheReplay(hudTitleId);
    if (hudSubId >= 0) PSP_TextCacheReplay(hudSubId);

    // status panel
    DrawRectangle(330, 6, 140, 58, (Color){ 8, 12, 20, 160 });
    DrawRectangleLines(330, 6, 140, 58, (Color){ 156, 142, 96, 130 });
    DrawText(TextFormat("CAVE %02d", levelNo), 340, 11, 10, (Color){ 255, 232, 176, 240 });
    DrawText(TextFormat("CHICKS %02d/%02d", chicksGot, chicksTotal), 340, 25, 10, (Color){ 250, 226, 140, 240 });
    DrawText(TextFormat("POTIONS %02d", potionsGot), 340, 39, 10, (Color){ 222, 178, 248, 235 });
    DrawText(TextFormat("%d FPS", GetFPS()), 420, 11, 10, (Color){ 210, 196, 156, 210 });

    // controls plate
    DrawRectangle(10, 251, 460, 17, (Color){ 8, 12, 20, 160 });
    DrawRectangleLines(10, 251, 460, 17, (Color){ 156, 142, 96, 100 });
    if (hudCtrlId >= 0) PSP_TextCacheReplay(hudCtrlId);

    // cave intro
    if ((levelMsgT < 1.2f) && !levelComplete)
    {
        int a = (int)(255.0f*clampf(levelMsgT/0.2f, 0.0f, 1.0f));
        DrawText(TextFormat("CAVE %d", levelNo), 188, 112, 20, (Color){ 255, 240, 190, (unsigned char)a });
    }

    // completion overlay
    if (levelComplete)
    {
        DrawRectangle(0, 88, VW*S, 96, (Color){ 6, 10, 18, 190 });
        DrawRectangleLines(52, 94, 376, 84, (Color){ 226, 196, 112, 190 });
        DrawText("ALL CHICKS FOUND!", 146, 102, 20, (Color){ 255, 232, 150, 255 });
        DrawText(TextFormat("CAVE %d COMPLETE   POTIONS %02d", levelNo, potionsGot), 130, 132, 10,
                 (Color){ 240, 230, 200, 240 });
        if (((frame/15) & 1) == 0)
            DrawText("X / START: NEXT CAVE", 164, 150, 10, (Color){ 255, 236, 180, 230 });
    }
    (void)t;
}

/* ------------------------------------------------------------------------------------------
 * Input
 * ---------------------------------------------------------------------------------------- */

#if !defined(CAVE_TEST)
static CaveInput readInput(void)
{
    CaveInput in = { 0 };
    in.left = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    in.right = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    in.up = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
    in.down = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
    in.jumpPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    in.jumpHeld = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    in.shootHeld = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
    in.nextPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) ||
                     IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
    return in;
}
#endif

#if defined(CAVE_TEST)
static CaveInput testInput(int frame)
{
    CaveInput in = { 0 };
    if ((frame >= 5) && (frame <= 8)) in.shootHeld = 1;                 // break tutorial pot
    if ((frame >= 20) && (frame <= 70)) in.right = 1;                   // grab potion, chick, pot drop
    if ((frame >= 75) && (frame <= 84)) in.left = 1;                    // back to rope column
    if ((frame >= 88) && (frame <= 135)) in.up = 1;                     // attach + climb rope
    if (frame == 140) { in.jumpPressed = 1; in.jumpHeld = 1; }          // jump off onto ledge
    if ((frame >= 140) && (frame <= 151)) in.right = 1;
    if ((frame >= 165) && (frame <= 185)) in.right = 1;                 // walk to wall on ledge
    if ((frame >= 195) && (frame <= 198)) in.shootHeld = 1;             // bullet dies on wall
    if ((frame >= 210) && (frame <= 227)) in.left = 1;                  // walk off ledge, fall
    if ((frame >= 255) && (frame <= 300)) in.up = 1;                    // re-attach + climb
    if ((frame >= 305) && (frame <= 308)) in.shootHeld = 1;             // bullet flies left
    if (frame == 315) { in.jumpPressed = 1; in.jumpHeld = 1; }          // jump off rope
    if (frame == 365) { in.jumpPressed = 1; in.jumpHeld = 1; }          // next cave (complete)
    if ((frame >= 400) && (frame <= 460)) in.right = 1;                 // walk in cave 2
    return in;
}

static void testForceCollectAll(void)
{
    for (int i = 0; i < chickN; i++)
    {
        if (chicks[i].taken) continue;
        chicks[i].taken = 1;
        chicksGot++;
    }
    TraceLog(LOG_INFO, "CAVE TEST force-collect chicks=%d/%d", chicksGot, chicksTotal);
}
#endif

/* ------------------------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------------------------- */

int main(void)
{
    InitWindow(VW*S, VH*S, "jungle cave");
    PSP_PROFILE_SELF_REPORT("psp_2d_jungle_cave");
#if defined(PSP_CLOCK_MHZ) && (PSP_CLOCK_MHZ > 0)
    scePowerSetClockFrequency(PSP_CLOCK_MHZ, PSP_CLOCK_MHZ, PSP_CLOCK_MHZ/2);
#endif
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);

    validateTemplates();
    buildAtlas();
    buildBackdropTextures();
    hudInit();
    audioInit();

    unsigned int seed = (unsigned int)((long long)(GetTime()*1000000.0))*2654435761u;
    seed ^= (unsigned int)(uintptr_t)&seed;
    seed ^= 0xC0FFEE11u;
    if (seed == 0u) seed = 1u;
    bootSeed = seed;
    levelNo = 1;
    caveGenerate(bootSeed);
    TraceLog(LOG_INFO, "CAVE boot seed=%08x", bootSeed);
#if CAVE_LIGHTS
    lightTarget = rlpspLoadLight2DTarget(CAVE_LIGHT_DOWNSCALE);
    lightReady = lightTarget.ready || (lightTarget.falloff.id != 0);
    buildGlowTexture();
    TraceLog(LOG_INFO, "CAVE lights ready=%d %dx%d downscale=%d fallback=%d lights=%d glow=%u",
             lightTarget.ready, lightTarget.width, lightTarget.height, lightTarget.downscale,
             (lightTarget.ready? 0 : 1), torchN, glowTex.id);
#endif

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;

    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        const float dt = 1.0f/60.0f;
        CaveInput in;
#if defined(CAVE_TEST)
        in = testInput(frame);
        if (frame == 340) testForceCollectAll();
#else
        in = readInput();
#endif
        updateGame(dt, &in);
        if (musicOk) UpdateMusicStream(bgm);

        float t = (float)frame/60.0f;

        BeginDrawing();
            ClearBackground((Color){ 5, 7, 12, 255 });
            drawBackdrop(t);
            drawWorld(t);
            drawLighting(t);
            drawHud(t, frame);
        EndDrawing();

#if defined(CAVE_TEST)
        if (((frame % 60) == 0) || (frame == 599))
            TraceLog(LOG_INFO, "CAVE TEST frame=%d pos=(%.1f,%.1f) ground=%d rope=%d chicks=%d/%d potions=%d pots=%d bullets=%d level=%d complete=%d l0=%.0f/%d,%d",
                     frame, plX, plY, grounded, onRope, chicksGot, chicksTotal, potionsGot, potsBroken,
                     bulletsActiveCount(), levelNo, levelComplete, dbgLightR, dbgLightG, dbgLightB);
#endif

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
    PspCountersDump("CAVE", frame);
#if CAVE_LIGHTS
    if (lightReady) rlpspUnloadLight2DTarget(&lightTarget);
    if (glowTex.id != 0) UnloadTexture(glowTex);
#endif
    for (int i = 0; i < 3; i++)
        if (bgLayer[i].id != 0) UnloadTexture(bgLayer[i]);
    audioClose();
    TraceLog(LOG_INFO, "DONE frames %d", frame);

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }
    return 0;
}
