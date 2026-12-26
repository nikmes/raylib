/*******************************************************************************************
*
*   psp_3d_pirate_seas - a 3D showpiece written for this port, not an upstream sample.
*
*   Pirate galleons and sloops sail across an open sunset sea. The scene combines the
*   native PSPGU feature set:
*     - Sculta-authored low-poly models (models/<name>.sculta -> gen_models.py -> models_data.h)
*       drawn through the baked/merged and instanced GE batch paths
*     - metallic-roughness PBR-style materials mapped onto the GE fixed-function pipeline:
*       per-slot albedo/metallic/roughness drive ambient, diffuse, specular (F0) and shininess
*       (roughness -> bounded Blinn-Phong exponent), plus a warm backlit emissive on sails and
*       a shared procedural surface-detail map (weathered grain/mottling/pores, box UVs);
*       the PSP GE has no programmable shaders
*     - Verlet cloth-simulated sails on the galleons and sloops: each rectangular sail is a
*       pinned 4x3 grid solved at ~30 Hz (structural + shear edges, gusty wind) and repacked
*       into its baked GE entry each update (rlpspBakedUpdate) so it draws through the fast
*       instanced GE path; the ship-far LOD keeps its static sails
*     - an animated, textured 3D ocean mesh with Gerstner (trochoidal) waves, horizontal
*       orbital displacement, analytic normals and Jacobian crest foam, updated every frame
*       with VFPU PSP_SinCos; buoyancy spring-damper dynamics move ships and buoys
*     - a close chase camera behind the lead galleon (pad orbit/zoom offsets stay on the
*       open-water side so other ships pass ahead and alongside)
*     - GE fixed-function lighting (warm sun key + cool camera-facing fill, cool ambient),
*       material specular, linear fog
*     - procedural 5650/8888 textures, textured/rippling Jolly Roger flags, 2D sky gradient,
*       drifting clouds, sun halo, distant birds, additive lantern/beacon glows
*     - cannon broadside particles (muzzle flash, smoke, foam wake billboards)
*     - weather cycle (22 s: clear sunset -> building storm -> storm -> clearing): darker
*       overcast sky/sea and cooled lighting, a **raymarched storm cloud deck** (fixed-point
*       volumetric slab march, 36x12 sky plate refreshed incrementally 2 rows/frame and
*       uploaded to a GE texture; replaces the 2D cloud quads while the storm builds),
*       fractal lightning (recursive midpoint-displacement main channel + recursive forks,
*       cached as segments and drawn with additive batched GL_LINES during the flash),
*       64 screen-space rain-streak lines,
*       3D raindrop ripple rings on the water surface (foam/ripple atlas, shared sprite
*       batch), deterministic lightning bolts with double-pulse flash and delayed thunder
*     - procedural ocean/wind/rain/thunder/cannon audio on the libmeaudio ME stream
*     - PSP_TextCache HUD labels, pad camera orbit/zoom, X/SQUARE fire, TRIANGLE reset
*
*   Build:
*       make                 600-frame capture run (deterministic frame-indexed animation)
*       make FRAMES=0        run until power-off
*       make VSYNC=0         uncapped (CPU work attribution)
*       make TRIG_VFPU=0     libm trig control
*       make USE_PSP_RAYMATH=0  raymath scalar control
*       make AUDIO=0         no ME audio stream
*       make PROF=1          per-pass microsecond profile in the STATS block
*
*   Controls:
*       D-pad / analog nub   orbit camera (left/right, up/down)
*       L / R triggers       zoom out / in
*       X (cross)            fire the lead galleon's broadside
*       SQUARE               fire the nearest sloop's broadside
*       TRIANGLE             reset camera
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
#include "rlgl.h"
#if defined(USE_PSP_RAYMATH)
    #include "psp_raymath.h"
#else
    #include "raymath.h"
#endif
#include "models_data.h"
#include "psp_counters.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_3d_pirate_seas", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

// PSP mesh bake path (rlpsp_mesh.c).
extern void pspGePack(Mesh *mesh, bool dynamic);
extern void *pspGeFind(unsigned int *key);
extern void pspGeRemove(unsigned int *key);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif
#ifndef PSP_TRIG_VFPU
    #define PSP_TRIG_VFPU 1
#endif
#ifndef AUDIO_ENABLE
    #define AUDIO_ENABLE 1
#endif

#if defined(PSP_PROFILE_PASSES)
static unsigned long long profAcc[16];
static double profT0;
static double profNow(void) { return (double)sceKernelGetSystemTimeWide()/1000000.0; }
#define PROF_T0() do { profT0 = profNow(); } while (0)
#define PROF_ADD(i) do { profAcc[i] += (unsigned long long)((profNow() - profT0)*1000000.0); } while (0)
#else
#define PROF_T0() ((void)0)
#define PROF_ADD(i) ((void)0)
#endif

#define VW 480
#define VH 272
#define PI_ 3.14159265358979f

// GE colours are 0xAABBGGRR, not raylib's RGBA.
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))

#define AUDIO_RATE 44100
#define AUDIO_BUF  2048

// World: +Y up, +Z forward (camera looks toward +Z), +X screen-right.
#define SUN_DIR_X (-0.80f)
#define SUN_DIR_Y ( 0.17f)
#define SUN_DIR_Z (-0.57f)

static inline float clampf(float x, float a, float b) { return (x < a)? a : ((x > b)? b : x); }
static inline float mixf(float a, float b, float t) { return a + (b - a)*t; }
static inline float smoothf(float e0, float e1, float x)
{
    float t = clampf((x - e0)/(e1 - e0), 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}

static inline void ast_sincos(float a, float *s, float *c)
{
#if PSP_TRIG_VFPU
    PSP_SinCos(a, s, c);
#else
    *s = sinf(a);
    *c = cosf(a);
#endif
}

static inline float ast_rsqrt(float x)
{
#if PSP_TRIG_VFPU
    float r;
    __asm__ volatile(
        "lv.s S000, 0(%1)\n"
        "vsqrt.s S000, S000\n"
        "vrcp.s S000, S000\n"
        "sv.s S000, 0(%0)\n"
        : : "r"(&r), "r"(&x) : "memory");
    return r;
#else
    return 1.0f/sqrtf(x);
#endif
}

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
        (unsigned char)(a.r + (b.r - a.r)*t),
        (unsigned char)(a.g + (b.g - a.g)*t),
        (unsigned char)(a.b + (b.b - a.b)*t),
        (unsigned char)(a.a + (b.a - a.a)*t)
    };
}

static inline unsigned char wByte(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 255.0f) return 255;
    return (unsigned char)(v + 0.5f);
}

// Weather state shared by the sky, lighting, sea/foam colours, rain overlay and audio.
// gStorm 0 = clear sunset, 1 = storm; gFlash is the current lightning flash 0..1.
static float gStorm = 0.0f, gFlash = 0.0f;
static float gBoltAlpha = 0.0f, gBoltX = 240.0f;
static int gBoltSeed = 0;
static int gBoltNew = 0;
static volatile int gAudioStormQ15 = 0;

/* ------------------------------------------------------------------------------------------
 * Generated textures
 * ---------------------------------------------------------------------------------------- */

static Texture2D texClouds;
static Texture2D texWater;
static Texture2D texGlow;
static Texture2D texSmoke;
static Texture2D texFoam;
static Texture2D texFlag;
static Texture2D texCrest;
static Texture2D texSand;
static Texture2D texDetail;
static Texture2D texStormClouds;

static Texture2D texFromRGBA(unsigned char *px, int w, int h, int pspFormat, int filter)
{
    Texture2D t = { 0 };
    if (px == NULL) return t;

    Image img = { 0 };
    img.data = px;
    img.width = w;
    img.height = h;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    PSP_SetTextureFormat(pspFormat);
    t = LoadTextureFromImage(img);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    free(px);

    if (t.id != 0)
    {
        SetTextureFilter(t, filter);
        SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    }
    return t;
}

// Horizontally tileable soft cloud band (alpha).
static Texture2D buildCloudTexture(void)
{
    const int W = 256, H = 64;
    unsigned char *px = (unsigned char *)calloc((size_t)W*H*4, 1);
    if (px == NULL) return (Texture2D){ 0 };

    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        float band = sinf(PI_*v);
        band *= band*(0.45f + 0.55f*band);
        for (int x = 0; x < W; x++)
        {
            float u = ((float)x + 0.5f)/(float)W;
            float f = 0.80f*sinf(2.0f*PI_*((float)1*u + 0.10f*v) + 0.2f)
                    + 0.55f*sinf(2.0f*PI_*((float)2*u - 0.35f*v) + 1.7f)
                    + 0.40f*sinf(2.0f*PI_*((float)3*u + 0.65f*v) + 4.1f)
                    + 0.28f*sinf(2.0f*PI_*((float)5*u - 0.90f*v) + 2.3f)
                    + 0.20f*sinf(2.0f*PI_*((float)8*u + 1.30f*v) + 5.1f);
            float a = smoothf(0.22f, 0.92f, f*band*1.25f + 0.12f*band);
            if (a < 0.02f) a = 0.0f;

            Color top = { 112, 98, 146, 255 };
            Color low = { 252, 178, 126, 255 };
            float t = smoothf(0.20f, 0.95f, v);
            float r = mixf((float)top.r, (float)low.r, t);
            float g = mixf((float)top.g, (float)low.g, t);
            float b = mixf((float)top.b, (float)low.b, t);
            r = mixf(r, 255.0f, 0.32f*a);
            g = mixf(g, 228.0f, 0.28f*a);
            b = mixf(b, 196.0f, 0.22f*a);

            int o = (y*W + x)*4;
            px[o + 0] = (unsigned char)r;
            px[o + 1] = (unsigned char)g;
            px[o + 2] = (unsigned char)b;
            px[o + 3] = (unsigned char)(a*255.0f);
        }
    }
    return texFromRGBA(px, W, H, PSP_TEXTURE_8888, TEXTURE_FILTER_BILINEAR);
}

// Tileable sunlit ocean texture.
static Texture2D buildWaterTexture(void)
{
    const int W = 128, H = 128;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };

    const Color deep = { 12, 50, 72, 255 };
    const Color mid  = { 48, 126, 144, 255 };
    const Color high = { 150, 208, 198, 255 };

    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        for (int x = 0; x < W; x++)
        {
            float u = ((float)x + 0.5f)/(float)W;
            float w = 0.50f
                    + 0.22f*sinf(2.0f*PI_*((float)2*u + 1.0f*v))
                    + 0.15f*sinf(2.0f*PI_*((float)4*u - 2.0f*v) + 1.3f)
                    + 0.10f*sinf(2.0f*PI_*((float)6*u + 3.0f*v) + 2.4f)
                    + 0.07f*sinf(2.0f*PI_*((float)9*u - 5.0f*v) + 0.5f)
                    + 0.05f*sinf(2.0f*PI_*((float)13*u + 7.0f*v) + 4.0f);
            float c = clampf(w, 0.0f, 1.0f);
            Color col;
            if (c < 0.5f) col = mixc(deep, mid, c*2.0f);
            else col = mixc(mid, high, (c - 0.5f)*2.0f);

            // fine crest streaks
            float crest = sinf(2.0f*PI_*((float)11*u + (float)4*v) + 0.9f)
                        * sinf(2.0f*PI_*((float)3*u - (float)2*v) + 2.1f);
            if (crest > 0.72f)
            {
                float k = (crest - 0.72f)/0.28f;
                col = mixc(col, (Color){ 214, 232, 218, 255 }, 0.45f*k);
            }
            int o = (y*W + x)*4;
            px[o + 0] = col.r;
            px[o + 1] = col.g;
            px[o + 2] = col.b;
            px[o + 3] = 255;
        }
    }

    Texture2D t = texFromRGBA(px, W, H, PSP_TEXTURE_5650, TEXTURE_FILTER_BILINEAR);
    if (t.id != 0) SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

static Texture2D buildGlowTexture(void)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        for (int x = 0; x < W; x++)
        {
            float dx = ((float)x + 0.5f)/(float)W*2.0f - 1.0f;
            float dy = ((float)y + 0.5f)/(float)H*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float a = (d >= 1.0f)? 0.0f : (1.0f - d);
            a = a*a*(0.35f + 0.65f*a);
            int o = (y*W + x)*4;
            px[o + 0] = 255;
            px[o + 1] = 255;
            px[o + 2] = 255;
            px[o + 3] = (unsigned char)(clampf(a*1.35f, 0.0f, 1.0f)*255.0f);
        }
    }
    return texFromRGBA(px, W, H, PSP_TEXTURE_8888, TEXTURE_FILTER_BILINEAR);
}

static Texture2D buildPuffTexture(int seed, int foam)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)calloc((size_t)W*H*4, 1);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        for (int x = 0; x < W; x++)
        {
            float dx = ((float)x + 0.5f)/(float)W*2.0f - 1.0f;
            float dy = ((float)y + 0.5f)/(float)H*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float n = 0.55f
                    + 0.25f*sinf((float)x*0.35f + (float)y*0.13f + (float)seed*1.7f)
                    + 0.20f*sinf((float)x*0.11f - (float)y*0.39f + 1.3f + (float)seed)
                    + 0.12f*sinf((float)x*0.63f + (float)y*0.57f + 0.7f);
            float a = clampf(1.0f - d/0.96f, 0.0f, 1.0f);
            if (foam) a = powf(a, 0.70f) * smoothf(0.30f, 0.70f, d) * 1.6f;
            else a = a*a*n;
            a = clampf(a, 0.0f, 1.0f);
            int o = (y*W + x)*4;
            px[o + 0] = 255;
            px[o + 1] = 255;
            px[o + 2] = 255;
            px[o + 3] = (unsigned char)(a*255.0f);
        }
    }
    return texFromRGBA(px, W, H, PSP_TEXTURE_8888, TEXTURE_FILTER_BILINEAR);
}

// Tileable lacy foam mask for the Jacobian crest foam overlay.
static Texture2D buildCrestTexture(void)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        for (int x = 0; x < W; x++)
        {
            float u = ((float)x + 0.5f)/(float)W;
            float n = 0.50f*sinf(2.0f*PI_*(2.0f*u + 1.0f*v) + 0.4f)
                    + 0.35f*sinf(2.0f*PI_*(3.0f*u - 2.0f*v) + 2.1f)
                    + 0.25f*sinf(2.0f*PI_*(5.0f*u + 3.0f*v) + 4.3f)
                    + 0.15f*sinf(2.0f*PI_*(8.0f*u - 5.0f*v) + 1.2f)
                    + 0.10f*sinf(2.0f*PI_*(13.0f*u + 7.0f*v) + 5.0f);
            float f = 0.5f + n*0.5f;
            float streak = 0.5f + 0.5f*sinf(2.0f*PI_*(4.0f*u + 0.35f*sinf(2.0f*PI_*2.0f*v)));
            // High threshold + fine ripples: mostly holes and thin lacy trails, so the
            // overlay reads as scattered foam rather than solid white patches.
            float ripple = 0.20f*sinf(2.0f*PI_*(17.0f*u + 11.0f*v) + 0.9f)
                         + 0.15f*sinf(2.0f*PI_*(22.0f*u - 14.0f*v) + 2.7f);
            float a = smoothf(0.36f, 0.80f, (f + ripple*0.5f)*0.72f + 0.28f*streak);
            if (a < 0.05f) a = 0.0f;
            int o = (y*W + x)*4;
            px[o + 0] = 236;
            px[o + 1] = 246;
            px[o + 2] = 244;
            px[o + 3] = (unsigned char)(clampf(a, 0.0f, 1.0f)*255.0f);
        }
    }
    Texture2D t = texFromRGBA(px, W, H, PSP_TEXTURE_8888, TEXTURE_FILTER_BILINEAR);
    if (t.id != 0) SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

static float segDist2(float px, float py, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay;
    float wx = px - ax, wy = py - ay;
    float t = clampf((wx*vx + wy*vy)/(vx*vx + vy*vy), 0.0f, 1.0f);
    float dx = px - (ax + vx*t), dy = py - (ay + vy*t);
    return sqrtf(dx*dx + dy*dy);
}

// Jolly Roger: black field, white skull and crossbones.
static Texture2D buildFlagTexture(void)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        for (int x = 0; x < W; x++)
        {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            float r = 8.0f, g = 8.0f, b = 12.0f;

            // subtle cloth weave
            float weave = 0.5f + 0.5f*sinf(fy*0.9f + fx*0.12f);
            r += 4.0f*weave; g += 4.0f*weave; b += 5.0f*weave;

            float d1 = segDist2(fx, fy, 12.0f, 51.0f, 52.0f, 21.0f);
            float d2 = segDist2(fx, fy, 12.0f, 21.0f, 52.0f, 51.0f);
            float bd = (d1 < d2)? d1 : d2;
            float bone = 1.0f - clampf(bd - 3.0f, 0.0f, 1.0f);
            // round bone ends
            {
                float e0 = sqrtf((fx - 12.0f)*(fx - 12.0f) + (fy - 51.0f)*(fy - 51.0f));
                float e1 = sqrtf((fx - 52.0f)*(fx - 52.0f) + (fy - 21.0f)*(fy - 21.0f));
                float e2 = sqrtf((fx - 12.0f)*(fx - 12.0f) + (fy - 21.0f)*(fy - 21.0f));
                float e3 = sqrtf((fx - 52.0f)*(fx - 52.0f) + (fy - 51.0f)*(fy - 51.0f));
                float ed = e0; if (e1 < ed) ed = e1; if (e2 < ed) ed = e2; if (e3 < ed) ed = e3;
                float endcap = clampf(5.2f - ed, 0.0f, 1.0f);
                if (endcap > bone) bone = endcap;
            }

            float hd = sqrtf((fx - 32.0f)*(fx - 32.0f) + (fy - 21.0f)*(fy - 21.0f));
            float head = clampf(12.5f - hd, 0.0f, 1.0f);
            float jaw = ((fx > 25.0f) && (fx < 39.0f) && (fy > 28.0f) && (fy < 43.0f))? 1.0f : 0.0f;
            float skull = (head > jaw)? head : jaw;
            // eyes
            float ed0 = sqrtf((fx - 27.0f)*(fx - 27.0f) + (fy - 20.0f)*(fy - 20.0f));
            float ed1 = sqrtf((fx - 37.0f)*(fx - 37.0f) + (fy - 20.0f)*(fy - 20.0f));
            if ((ed0 < 3.4f) || (ed1 < 3.4f)) skull = 0.0f;
            // nose
            if ((fy > 25.0f) && (fy < 29.0f) && (fabsf(fx - 32.0f) < (29.0f - fy)*0.55f)) skull = 0.0f;
            // teeth gaps
            if ((fy > 36.0f) && (fy < 43.5f) && ((fabsf(fx - 29.0f) < 1.0f) || (fabsf(fx - 32.0f) < 1.0f) || (fabsf(fx - 35.0f) < 1.0f))) skull = 0.0f;

            float mask = (bone > skull)? bone : skull;
            mask = clampf(mask, 0.0f, 1.0f);
            if (mask > 0.0f)
            {
                r = mixf(r, 238.0f, mask);
                g = mixf(g, 234.0f, mask);
                b = mixf(b, 218.0f, mask);
            }

            int o = (y*W + x)*4;
            px[o + 0] = (unsigned char)r;
            px[o + 1] = (unsigned char)g;
            px[o + 2] = (unsigned char)b;
            px[o + 3] = 255;
        }
    }
    return texFromRGBA(px, W, H, PSP_TEXTURE_5650, TEXTURE_FILTER_BILINEAR);
}

// Tileable sand / pebble seabed detail texture.
static Texture2D buildSandTexture(void)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        for (int x = 0; x < W; x++)
        {
            float u = ((float)x + 0.5f)/(float)W;
            float rip  = 0.5f + 0.5f*sinf(2.0f*PI_*(3.0f*u + 1.0f*v) + 0.8f);
            float rip2 = 0.5f + 0.5f*sinf(2.0f*PI_*(7.0f*u - 4.0f*v) + 2.1f);
            float tone = 0.84f + 0.17f*(rip - 0.5f) + 0.09f*(rip2 - 0.5f);
            float sp = sinf(2.0f*PI_*(13.0f*u + 5.0f*v)) * sinf(2.0f*PI_*(11.0f*v - 3.0f*u));
            float peb = smoothf(0.70f, 0.92f, sp);
            float speck = smoothf(0.90f, 0.99f, -sp);
            float r = 208.0f*tone, g = 190.0f*tone, b = 150.0f*tone;
            r = mixf(r, 120.0f, peb*0.55f);
            g = mixf(g, 112.0f, peb*0.55f);
            b = mixf(b, 100.0f, peb*0.55f);
            r = mixf(r, 240.0f, speck*0.5f);
            g = mixf(g, 232.0f, speck*0.5f);
            b = mixf(b, 205.0f, speck*0.5f);
            int o = (y*W + x)*4;
            px[o + 0] = (unsigned char)clampf(r, 0.0f, 255.0f);
            px[o + 1] = (unsigned char)clampf(g, 0.0f, 255.0f);
            px[o + 2] = (unsigned char)clampf(b, 0.0f, 255.0f);
            px[o + 3] = 255;
        }
    }
    Texture2D t = texFromRGBA(px, W, H, PSP_TEXTURE_5650, TEXTURE_FILTER_BILINEAR);
    if (t.id != 0) SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

// Tileable surface-detail map shared by all lit model parts (one GE texture bind per
// frame; each distinct texture bind costs ~80 us of GE/driver state). Weathered streaks,
// mottling and pores break up the flat albedo without needing per-material maps; per-slot
// UV scales give each material its own feature size. All harmonics use integer cycles.
static Texture2D buildDetailTexture(void)
{
    const int W = 64, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        for (int x = 0; x < W; x++)
        {
            float u = ((float)x + 0.5f)/(float)W;
            // directional grain / brushed streaks along U
            float g1 = 0.5f + 0.5f*sinf(2.0f*PI_*(v*14.0f + 0.45f*sinf(2.0f*PI_*(u + 0.13f))) + 0.9f);
            // broad mottling / stains
            float m1 = 0.5f + 0.30f*sinf(2.0f*PI_*(2.0f*u + v) + 0.5f)
                           + 0.20f*sinf(2.0f*PI_*(5.0f*u - 3.0f*v) + 2.2f);
            // sparse dark pores
            float sp = sinf(2.0f*PI_*(9.0f*u + 5.0f*v))*sinf(2.0f*PI_*(11.0f*v - 3.0f*u));
            float pore = smoothf(0.72f, 0.94f, sp);
            float val = 255.0f * (0.86f + 0.14f*g1) * (0.82f + 0.18f*clampf(m1, 0.0f, 1.0f)) * (1.0f - 0.30f*pore);
            int o = (y*W + x)*4;
            px[o + 0] = (unsigned char)clampf(val, 0.0f, 255.0f);
            px[o + 1] = (unsigned char)clampf(val*0.985f, 0.0f, 255.0f);
            px[o + 2] = (unsigned char)clampf(val*0.965f, 0.0f, 255.0f);
            px[o + 3] = 255;
        }
    }
    Texture2D t = texFromRGBA(px, W, H, PSP_TEXTURE_5650, TEXTURE_FILTER_BILINEAR);
    if (t.id != 0) SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

// Foam + ripple atlas (128x64 RGBA): left 64x64 soft foam puff (wake decals), right 64x64
// raindrop ripple ring (soft outer ring + inner ring). Sharing one texture lets ripple
// quads join the SPR_FOAM sprite batch: one GE draw instead of a fourth DrawMesh call.
static Texture2D buildFoamAtlasTexture(void)
{
    const int W = 128, H = 64;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return (Texture2D){ 0 };
    for (int y = 0; y < H; y++)
    {
        float v = ((float)y + 0.5f)/(float)H;
        for (int x = 0; x < W; x++)
        {
            unsigned char r = 255, g = 255, b = 255, a = 0;
            if (x < 64)
            {
                float u = ((float)x + 0.5f)/64.0f;
                float dx = u*2.0f - 1.0f, dy = v*2.0f - 1.0f;
                float d = sqrtf(dx*dx + dy*dy);
                float f = powf(clampf(1.0f - d/0.96f, 0.0f, 1.0f), 0.70f) * smoothf(0.30f, 0.70f, d) * 1.6f;
                a = (unsigned char)(clampf(f, 0.0f, 1.0f)*255.0f + 0.5f);
            }
            else
            {
                float u = ((float)(x - 64) + 0.5f)/64.0f;
                float dx = u*2.0f - 1.0f, dy = v*2.0f - 1.0f;
                float rr = sqrtf(dx*dx + dy*dy);
                float ring = smoothf(0.44f, 0.70f, rr)*(1.0f - smoothf(0.72f, 0.96f, rr));
                float inner = smoothf(0.18f, 0.40f, rr)*(1.0f - smoothf(0.42f, 0.58f, rr))*0.55f;
                float aa = clampf(ring + inner, 0.0f, 1.0f);
                r = 225; g = 236; b = 248;
                a = (unsigned char)(aa*255.0f + 0.5f);
            }
            int o = (y*W + x)*4;
            px[o + 0] = r;
            px[o + 1] = g;
            px[o + 2] = b;
            px[o + 3] = a;
        }
    }
    Texture2D t = texFromRGBA(px, W, H, PSP_TEXTURE_8888, TEXTURE_FILTER_BILINEAR);
    if (t.id != 0) SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}

// Raymarched storm deck: tileable 64x64 density field (2D fbm value noise, 3 octaves).
// The cloud volume is marched in fixed point over a horizontal slab between CLD_BASE and
// CLD_TOP metres: density comes from the 2D field (bilineaar, wind-drifted) times a vertical
// profile, accumulated front-to-back into a 40x12 sky plate that is uploaded every few
// frames and stretched over the sky by the GE bilinear filter.
#define CLD_TW 36
#define CLD_TH 12
#define CLD_STEPS 6
#define CLD_BASE 38.0f
#define CLD_TOP  105.0f
static unsigned char cloudDens[64*64];
static unsigned char cloudPix[CLD_TW*CLD_TH*4];

static void cloudInitDensity(void)
{
    static const float oct[3] = { 4.0f, 8.0f, 16.0f };
    static const float amp[3] = { 0.55f, 0.30f, 0.15f };
    for (int y = 0; y < 64; y++)
    {
        for (int x = 0; x < 64; x++)
        {
            float acc = 0.0f;
            for (int o = 0; o < 3; o++)
            {
                float fx = (float)x/64.0f*oct[o];
                float fy = (float)y/64.0f*oct[o];
                int ix = (int)fx, iy = (int)fy;
                float tx = fx - (float)ix, ty = fy - (float)iy;
                tx = tx*tx*(3.0f - 2.0f*tx);
                ty = ty*ty*(3.0f - 2.0f*ty);
                unsigned int seedx = (unsigned int)(o*37 + 11);
                float v00 = hf((unsigned)((ix & 7) + o*16), (unsigned)((iy & 7) + 3));
                float v10 = hf((unsigned)(((ix + 1) & 7) + o*16), (unsigned)((iy & 7) + 3));
                float v01 = hf((unsigned)((ix & 7) + o*16), (unsigned)(((iy + 1) & 7) + 3));
                float v11 = hf((unsigned)(((ix + 1) & 7) + o*16), (unsigned)(((iy + 1) & 7) + 3));
                (void)seedx;
                float a = v00 + (v10 - v00)*tx;
                float b = v01 + (v11 - v01)*tx;
                acc += (a + (b - a)*ty)*amp[o];
            }
            if (acc < 0.0f) acc = 0.0f;
            if (acc > 1.0f) acc = 1.0f;
            cloudDens[y*64 + x] = (unsigned char)(acc*255.0f + 0.5f);
        }
    }
}

static void cloudInitTexture(void)
{
    cloudInitDensity();
    memset(cloudPix, 0, sizeof(cloudPix));
    Image img = { 0 };
    img.data = cloudPix;
    img.width = CLD_TW;
    img.height = CLD_TH;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    texStormClouds = LoadTextureFromImage(img);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    if (texStormClouds.id != 0)
    {
        SetTextureFilter(texStormClouds, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(texStormClouds, TEXTURE_WRAP_CLAMP);
    }
}

static void buildTextures(void)
{
    texClouds = buildCloudTexture();
    if (texClouds.id != 0) SetTextureWrap(texClouds, TEXTURE_WRAP_REPEAT);
    texWater = buildWaterTexture();
    texGlow = buildGlowTexture();
    texSmoke = buildPuffTexture(3, 0);
    texFoam = buildFoamAtlasTexture();
    texCrest = buildCrestTexture();
    texSand = buildSandTexture();
    texFlag = buildFlagTexture();
    texDetail = buildDetailTexture();
    cloudInitTexture();
}

/* ------------------------------------------------------------------------------------------
 * Mesh helper + Sculta model parts
 * ---------------------------------------------------------------------------------------- */

#define MB_MAX_VERTS 65000

typedef struct {
    float *v;
    float *n;
    float *uv;
    unsigned short *idx;
    int vc, ic;
    int vcap, icap;
} MeshBuf;

static void mbGrowV(MeshBuf *b, int need)
{
    if (need <= b->vcap) return;
    int cap = (b->vcap == 0)? 256 : b->vcap;
    while (cap < need) cap *= 2;
    b->v = (float *)realloc(b->v, (size_t)cap*3*sizeof(float));
    b->n = (float *)realloc(b->n, (size_t)cap*3*sizeof(float));
    b->uv = (float *)realloc(b->uv, (size_t)cap*2*sizeof(float));
    b->vcap = cap;
}

static void mbGrowI(MeshBuf *b, int need)
{
    if (need <= b->icap) return;
    int cap = (b->icap == 0)? 512 : b->icap;
    while (cap < need) cap *= 2;
    b->idx = (unsigned short *)realloc(b->idx, (size_t)cap*sizeof(unsigned short));
    b->icap = cap;
}

static void mbVert(MeshBuf *b, float x, float y, float z,
                   float nx, float ny, float nz, float u, float v)
{
    if (b->vc >= MB_MAX_VERTS) return;
    mbGrowV(b, b->vc + 1);
    b->v[b->vc*3 + 0] = x; b->v[b->vc*3 + 1] = y; b->v[b->vc*3 + 2] = z;
    b->n[b->vc*3 + 0] = nx; b->n[b->vc*3 + 1] = ny; b->n[b->vc*3 + 2] = nz;
    b->uv[b->vc*2 + 0] = u; b->uv[b->vc*2 + 1] = v;
    b->vc++;
}

static Mesh mbFinish(MeshBuf *b)
{
    Mesh m = { 0 };
    if (b->vc == 0) return m;
    m.vertexCount = b->vc;
    m.triangleCount = b->ic/3;
    m.vertices = b->v;
    m.normals = b->n;
    m.texcoords = b->uv;
    m.indices = b->idx;
    b->v = NULL; b->n = NULL; b->uv = NULL; b->idx = NULL;
    b->vc = b->ic = b->vcap = b->icap = 0;
    return m;
}

static int bakeMesh(Mesh *mesh)
{
    if ((mesh == NULL) || (mesh->vertices == NULL)) return 0;
    pspGePack(mesh, false);
    unsigned int *key = (mesh->vboId != NULL)? mesh->vboId : (unsigned int *)mesh->vertices;
    return pspGeFind(key) != NULL;
}

typedef struct {
    const char *model;
    const char *slot;
    Mesh mesh;
    Material mat;
    Color color;        // slot albedo (also the unlit glow colour)
    Color pbrDiffuse;   // metallic-roughness -> GE model diffuse
    Color pbrSpec;      // metallic-roughness -> GE model specular (F0)
    Color pbrEmissive;  // fake backlit canvas glow for sails
    float pbrShininess; // roughness -> Blinn-Phong exponent (GU 4..64)
    float metal, rough;
    Vector3 center;
    int unlit;
    int baked;
} ModelPart;

static ModelPart mparts[SCULTA_MODEL_PART_COUNT];
static int mpartCount;

static void slotStyle(const char *slot, Color *c, int *unlit, float *metal, float *rough)
{
    *unlit = 0;
    *metal = 0.0f;
    *rough = 0.82f;
    if (!strcmp(slot, "wood_dark"))       { *c = (Color){  62,  36,  20, 255 }; *rough = 0.78f; }
    else if (!strcmp(slot, "wood_mid"))   { *c = (Color){ 106,  66,  36, 255 }; *rough = 0.76f; }
    else if (!strcmp(slot, "trim_red"))   { *c = (Color){ 172,  30,  24, 255 }; *rough = 0.55f; }
    else if (!strcmp(slot, "gold"))       { *c = (Color){ 228, 178,  62, 255 }; *metal = 0.95f; *rough = 0.26f; }
    else if (!strcmp(slot, "sail_cream")) { *c = (Color){ 240, 226, 190, 255 }; *rough = 0.92f; }
    else if (!strcmp(slot, "sail_red"))   { *c = (Color){ 170,  28,  22, 255 }; *rough = 0.92f; }
    else if (!strcmp(slot, "iron"))       { *c = (Color){ 104, 110, 124, 255 }; *metal = 0.90f; *rough = 0.34f; }
    else if (!strcmp(slot, "rope"))       { *c = (Color){  38,  28,  20, 255 }; *rough = 0.90f; }
    else if (!strcmp(slot, "glow"))       { *c = (Color){ 255, 198,  96, 255 }; *unlit = 1; }
    else if (!strcmp(slot, "sand"))       { *c = (Color){ 202, 172, 112, 255 }; *rough = 0.90f; }
    else if (!strcmp(slot, "rock_dark"))  { *c = (Color){  86,  80,  72, 255 }; *rough = 0.88f; }
    else if (!strcmp(slot, "rock_light")) { *c = (Color){ 116, 108,  94, 255 }; *rough = 0.86f; }
    else if (!strcmp(slot, "foliage"))    { *c = (Color){  50,  96,  42, 255 }; *rough = 0.84f; }
    else if (!strcmp(slot, "tower_stone")){ *c = (Color){ 124, 114, 100, 255 }; *rough = 0.82f; }
    else if (!strcmp(slot, "roof_dark"))  { *c = (Color){  54,  38,  30, 255 }; *rough = 0.80f; }
    else if (!strcmp(slot, "palm_trunk")) { *c = (Color){ 102,  70,  38, 255 }; *rough = 0.84f; }
    else if (!strcmp(slot, "palm_leaf"))  { *c = (Color){  52, 116,  46, 255 }; *rough = 0.86f; }
    else if (!strcmp(slot, "palm_leaf_dark")) { *c = (Color){ 34,  92,  38, 255 }; *rough = 0.88f; }
    else if (!strcmp(slot, "float_red"))  { *c = (Color){ 168,  30,  22, 255 }; *rough = 0.50f; }
    else                                  { *c = (Color){ 180, 180, 180, 255 }; }
}

static Color pbrScaleColor(Color c, float k)
{
    int r = (int)((float)c.r*k + 0.5f);
    int g = (int)((float)c.g*k + 0.5f);
    int b = (int)((float)c.b*k + 0.5f);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 };
}

// Per-slot detail UV scale (texture tiles per model metre) so each material family picks
// up the shared detail map at a sensible feature size.
static float slotUVScale(const char *slot)
{
    if (!strcmp(slot, "sail_cream") || !strcmp(slot, "sail_red") || !strcmp(slot, "rope")) return 0.4f;
    if (!strcmp(slot, "iron") || !strcmp(slot, "gold")) return 0.5f;
    if (!strcmp(slot, "foliage") || !strcmp(slot, "palm_leaf") || !strcmp(slot, "palm_leaf_dark")) return 0.667f;
    if (!strcmp(slot, "sand") || !strcmp(slot, "rock_dark") || !strcmp(slot, "rock_light") ||
        !strcmp(slot, "tower_stone")) return 0.4f;
    return 0.3125f;
}


/* ------------------------------------------------------------------------------------------
 * Cloth-simulated sails
 *
 * The Sculta export merges all cream (or red) sails of a ship into one mesh part, so the
 * part's connected components are clustered by overlapping X/Y/Z bounds into individual
 * sails. Each sail becomes a small Verlet cloth grid pinned along the top yard and at the
 * two bottom corners, resting in its original cambered shape and driven by gusty local
 * wind. The ship-far LOD keeps its static baked sails. Each frame the cloth is rebuilt into
 * two world-space meshes (cream / red) drawn with the shared detail map and the same
 * PBR-style material parameters as the baked model parts.
 * ---------------------------------------------------------------------------------------- */

#define SAIL_COLS  4
#define SAIL_ROWS  3
#define SAIL_N     (SAIL_COLS*SAIL_ROWS)
#define SAIL_EDGES 32
#define CLOTH_MODEL_MAX 8
#define CLOTH_MAX  (CLOTH_MODEL_MAX*4)
#define CLOTH_MAX_V (CLOTH_MODEL_MAX*SAIL_N)
#define CLOTH_MAX_I (CLOTH_MODEL_MAX*(SAIL_COLS - 1)*(SAIL_ROWS - 1)*6)

typedef struct {
    int model;               // 0 galleon, 1 sloop
    int red;
    int meshIdx;             // sail slot inside its (model, colour) mesh
    float phase;
    float rest[SAIL_N][3];   // rest positions relative to the part centre
    float pos[SAIL_N][3];
    float prev[SAIL_N][3];
    float gsin[SAIL_N], gcos[SAIL_N]; // per-particle gust phase (constant)
    unsigned int pinMask;
    int nEdges;
    unsigned char ea[SAIL_EDGES], eb[SAIL_EDGES];
    float elen[SAIL_EDGES];
} ClothSail;

typedef struct {
    Color ambient, diffuse, spec, emissive;
    float shininess;
} ClothMat;

static ClothSail clothSails[CLOTH_MAX];
static int clothSailCount;
static int clothCount[2][2];      // sails per (model, colour)
static float clothCenter[2][2][3]; // fixed model-space centre of each cloth mesh
static ClothMat clothMat[2];

static void clothAddEdge(ClothSail *s, int a, int b)
{
    if (s->nEdges >= SAIL_EDGES) return;
    float dx = s->rest[a][0] - s->rest[b][0];
    float dy = s->rest[a][1] - s->rest[b][1];
    float dz = s->rest[a][2] - s->rest[b][2];
    s->ea[s->nEdges] = (unsigned char)a;
    s->eb[s->nEdges] = (unsigned char)b;
    s->elen[s->nEdges] = sqrtf(dx*dx + dy*dy + dz*dz);
    s->nEdges++;
}

static int clothFindRoot(int *parent, int x)
{
    while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
    return x;
}

static void clothAddFromPart(const ScultaModelPart *p, int model, int red)
{
    int nv = p->vcount;
    if ((nv < 3) || (nv > 4096) || (p->icount < 3)) return;
    static int parent[4096];
    static int rid[4096];
    for (int i = 0; i < nv; i++) { parent[i] = i; rid[i] = -1; }
    for (int k = 0; k + 2 < p->icount; k += 3)
    {
        int a = p->indices[k], b = p->indices[k + 1], c = p->indices[k + 2];
        if ((a >= nv) || (b >= nv) || (c >= nv)) continue;
        int ra = clothFindRoot(parent, a);
        int rb = clothFindRoot(parent, b);
        int rc = clothFindRoot(parent, c);
        if (rb != ra) parent[rb] = ra;
        if (rc != ra) parent[rc] = ra;
    }
    enum { MAX_COMP = 48 };
    float cb[MAX_COMP][6];
    int nc = 0;
    for (int i = 0; i < nv; i++)
    {
        int r = clothFindRoot(parent, i);
        if (rid[r] < 0)
        {
            if (nc >= MAX_COMP) break;
            rid[r] = nc;
            float x = p->verts[i*3], y = p->verts[i*3 + 1], z = p->verts[i*3 + 2];
            cb[nc][0] = x; cb[nc][1] = x;
            cb[nc][2] = y; cb[nc][3] = y;
            cb[nc][4] = z; cb[nc][5] = z;
            nc++;
            continue;
        }
        int id = rid[r];
        float x = p->verts[i*3], y = p->verts[i*3 + 1], z = p->verts[i*3 + 2];
        if (x < cb[id][0]) cb[id][0] = x; if (x > cb[id][1]) cb[id][1] = x;
        if (y < cb[id][2]) cb[id][2] = y; if (y > cb[id][3]) cb[id][3] = y;
        if (z < cb[id][4]) cb[id][4] = z; if (z > cb[id][5]) cb[id][5] = z;
    }
    // Cluster components (front face, back face, rim strips) into whole sails by
    // overlapping bounds; distinct sails separate in Y and/or Z.
    float ag[16][6];
    int na = 0;
    for (int c = 0; c < nc; c++)
    {
        float x0 = cb[c][0], x1 = cb[c][1], y0 = cb[c][2], y1 = cb[c][3], z0 = cb[c][4], z1 = cb[c][5];
        float wx = x1 - x0, wy = y1 - y0, wz = z1 - z0;
        int hit = -1;
        for (int a = 0; a < na; a++)
        {
            float awx = ag[a][1] - ag[a][0], awy = ag[a][3] - ag[a][2], awz = ag[a][5] - ag[a][4];
            float ox = ((x1 < ag[a][1])? x1 : ag[a][1]) - ((x0 > ag[a][0])? x0 : ag[a][0]);
            float oy = ((y1 < ag[a][3])? y1 : ag[a][3]) - ((y0 > ag[a][2])? y0 : ag[a][2]);
            float oz = ((z1 < ag[a][5])? z1 : ag[a][5]) - ((z0 > ag[a][4])? z0 : ag[a][4]);
            float mwx = (wx < awx)? wx : awx;
            float mwy = (wy < awy)? wy : awy;
            float mwz = (wz < awz)? wz : awz;
            if ((mwx > 0.05f) && (mwy > 0.05f) && (ox > 0.6f*mwx) && (oy > 0.6f*mwy) && (oz > 0.3f*mwz))
            { hit = a; break; }
        }
        if (hit >= 0)
        {
            if (x0 < ag[hit][0]) ag[hit][0] = x0; if (x1 > ag[hit][1]) ag[hit][1] = x1;
            if (y0 < ag[hit][2]) ag[hit][2] = y0; if (y1 > ag[hit][3]) ag[hit][3] = y1;
            if (z0 < ag[hit][4]) ag[hit][4] = z0; if (z1 > ag[hit][5]) ag[hit][5] = z1;
        }
        else if (na < 16)
        {
            ag[na][0] = x0; ag[na][1] = x1; ag[na][2] = y0; ag[na][3] = y1;
            ag[na][4] = z0; ag[na][5] = z1;
            na++;
        }
    }
    for (int a = 0; a < na && clothSailCount < CLOTH_MAX; a++)
    {
        float x0 = ag[a][0], x1 = ag[a][1], y0 = ag[a][2], y1 = ag[a][3], z0 = ag[a][4], z1 = ag[a][5];
        float w = x1 - x0, h = y1 - y0, d = z1 - z0;
        if ((w < 0.4f) || (h < 0.4f)) continue;
        if (clothCount[model][red] >= CLOTH_MODEL_MAX) continue;
        float camber = d*0.92f - 0.04f;
        if (camber < 0.0f) camber = 0.0f;
        ClothSail *s = &clothSails[clothSailCount];
        memset(s, 0, sizeof(*s));
        s->model = model;
        s->red = red;
        s->meshIdx = clothCount[model][red]++;
        s->phase = (float)clothSailCount*1.73f;
        for (int j = 0; j < SAIL_ROWS; j++)
        {
            float v = (float)j/(float)(SAIL_ROWS - 1);
            float bell = 0.30f + 0.70f*4.0f*v*(1.0f - v);
            for (int i = 0; i < SAIL_COLS; i++)
            {
                float u = (float)i/(float)(SAIL_COLS - 1);
                int id = j*SAIL_COLS + i;
                float x = x0 + w*u;
                float y = y1 - h*v;
                float z = z0 + 0.04f + camber*4.0f*u*(1.0f - u)*bell;
                s->rest[id][0] = x; s->rest[id][1] = y; s->rest[id][2] = z;
                s->pos[id][0] = x;  s->pos[id][1] = y;  s->pos[id][2] = z;
                s->prev[id][0] = x; s->prev[id][1] = y; s->prev[id][2] = z;
                ast_sincos(x*2.1f + y*1.3f, &s->gsin[id], &s->gcos[id]);
                if ((j == 0) || ((j == SAIL_ROWS - 1) && ((i == 0) || (i == SAIL_COLS - 1))))
                    s->pinMask |= (1u << id);
            }
        }
        for (int j = 0; j < SAIL_ROWS; j++)
        {
            for (int i = 0; i < SAIL_COLS; i++)
            {
                int a = j*SAIL_COLS + i;
                if (i + 1 < SAIL_COLS) clothAddEdge(s, a, a + 1);
                if (j + 1 < SAIL_ROWS)
                {
                    clothAddEdge(s, a, a + SAIL_COLS);
                    if (i + 1 < SAIL_COLS) clothAddEdge(s, a, a + SAIL_COLS + 1);
                }
            }
        }
        clothSailCount++;
    }
}

static void loadScultaModels(void)
{
    for (int i = 0; i < SCULTA_MODEL_PART_COUNT; i++)
    {
        const ScultaModelPart *p = &scultaModelParts[i];
        MeshBuf b;
        memset(&b, 0, sizeof(b));
        float minx = p->verts[0], maxx = minx;
        float miny = p->verts[1], maxy = miny;
        float minz = p->verts[2], maxz = minz;
        for (int v = 1; v < p->vcount; v++)
        {
            float x = p->verts[v*3 + 0], y = p->verts[v*3 + 1], z = p->verts[v*3 + 2];
            if (x < minx) minx = x; if (x > maxx) maxx = x;
            if (y < miny) miny = y; if (y > maxy) maxy = y;
            if (z < minz) minz = z; if (z > maxz) maxz = z;
        }
        float cx = (minx + maxx)*0.5f, cy = (miny + maxy)*0.5f, cz = (minz + maxz)*0.5f;
        ModelPart *mp = &mparts[mpartCount];
        slotStyle(p->slot, &mp->color, &mp->unlit, &mp->metal, &mp->rough);
        float uvScale = slotUVScale(p->slot);
        if (mp->unlit) uvScale = 0.0f;
        for (int v = 0; v < p->vcount; v++)
        {
            float x = p->verts[v*3 + 0] - cx;
            float y = p->verts[v*3 + 1] - cy;
            float z = p->verts[v*3 + 2] - cz;
            float nx = p->norms[v*3 + 0], ny = p->norms[v*3 + 1], nz = p->norms[v*3 + 2];
            float ax = fabsf(nx), ay = fabsf(ny), az = fabsf(nz);
            float u, vv;
            if ((ay >= ax) && (ay >= az)) { u = x; vv = z; }
            else if (ax >= az) { u = z; vv = y; }
            else { u = x; vv = y; }
            mbVert(&b, x, y, z, nx, ny, nz, u*uvScale, vv*uvScale);
        }
        for (int k = 0; k < p->icount; k++)
        {
            mbGrowI(&b, b.ic + 1);
            b.idx[b.ic++] = p->indices[k];
        }
        mp->model = p->model;
        mp->slot = p->slot;
        mp->center = (Vector3){ cx, cy, cz };
        mp->mesh = mbFinish(&b);
        mp->mat = LoadMaterialDefault();
        mp->mat.maps[MATERIAL_MAP_DIFFUSE].texture.id = (mp->unlit)? 0u : texDetail.id;
        if (mp->unlit)
        {
            mp->pbrDiffuse = mp->color;
            mp->pbrSpec = (Color){ 0, 0, 0, 255 };
            mp->pbrEmissive = (Color){ 0, 0, 0, 255 };
            mp->pbrShininess = 0.0f;
            mp->mat.maps[MATERIAL_MAP_DIFFUSE].color = mp->color;
        }
        else
        {
            // Metallic-roughness -> GE fixed function, tuned for the dusk key+fill lights:
            //   ambient            = albedo * (1 - 0.80*metal)   (metals stay dark in shade)
            //   diffuse            = albedo * (1 - metal) * 0.85 (sun-lit energy after metal)
            //   specular (F0)      = albedo for bright metals, lifted for dark steel,
            //                        ~4% grey for smooth dielectrics, 0 for matte cloth/rock
            //   shininess          = 4 + 60*(1-rough)^2.2        (bounded, no r^-4 blow-up)
            //   emissive           = warm backlit tint on sails (fake transmission)
            float m = mp->metal, r = mp->rough;
            mp->mat.maps[MATERIAL_MAP_DIFFUSE].color = pbrScaleColor(mp->color, 1.0f - 0.55f*m);
            mp->pbrDiffuse = pbrScaleColor(mp->color, (1.0f - m)*0.50f);
            mp->pbrEmissive = (Color){ 0, 0, 0, 255 };
            if (m >= 0.5f)
            {
                int mx = mp->color.r;
                if (mp->color.g > mx) mx = mp->color.g;
                if (mp->color.b > mx) mx = mp->color.b;
                mp->pbrSpec = pbrScaleColor(mp->color, (mx < 160)? 1.30f : 1.00f);
            }
            else if (r >= 0.86f)
            {
                mp->pbrSpec = (Color){ 0, 0, 0, 255 };
            }
            else
            {
                int g = (int)(6.0f + 20.0f*(1.0f - r)*(1.0f - r));
                if (g > 255) g = 255;
                mp->pbrSpec = (Color){ (unsigned char)g, (unsigned char)g, (unsigned char)g, 255 };
            }
            float sh = 4.0f + 60.0f*powf(1.0f - clampf(r, 0.0f, 1.0f), 2.2f);
            if (sh < 4.0f) sh = 4.0f;
            if (sh > 64.0f) sh = 64.0f;
            mp->pbrShininess = sh;
            if (!strcmp(p->slot, "sail_cream") || !strcmp(p->slot, "sail_red"))
            {
                mp->pbrEmissive.r = (unsigned char)((float)mp->color.r*0.26f);
                mp->pbrEmissive.g = (unsigned char)((float)mp->color.g*0.17f);
                mp->pbrEmissive.b = (unsigned char)((float)mp->color.b*0.08f);
                mp->pbrEmissive.a = 255;
            }
        }
        if ((!strcmp(p->slot, "sail_cream") || !strcmp(p->slot, "sail_red")) &&
            (!strcmp(p->model, "galleon") || !strcmp(p->model, "sloop")))
        {
            int red = !strcmp(p->slot, "sail_red");
            ClothMat *cm = &clothMat[red];
            cm->ambient = mp->mat.maps[MATERIAL_MAP_DIFFUSE].color;
            cm->diffuse = mp->pbrDiffuse;
            cm->spec = mp->pbrSpec;
            cm->emissive = mp->pbrEmissive;
            cm->shininess = mp->pbrShininess;
            clothAddFromPart(p, !strcmp(p->model, "sloop"), red);
            free(mp->mesh.vertices);
            free(mp->mesh.normals);
            free(mp->mesh.texcoords);
            free(mp->mesh.indices);
            continue;
        }
        mpartCount++;
        mp->baked = bakeMesh(&mp->mesh);
    }
}

/* ------------------------------------------------------------------------------------------
 * Animated ocean
 *
 * Camera-aligned trapezoid grid: each frame the vertices are placed in world space from the
 * camera's horizontal forward/right basis, so every vertex stays inside the GE guard band
 * at any orbit yaw/pitch/zoom. The caller proves that with rlpspSetForceCleanHint, which
 * skips the driver's per-triangle software clip scan; nobody pays for clipping a mesh that
 * is already inside the frustum. World-space x/z drive the wave phases and UVs, so the
 * water does not swim when the camera turns.
 * ---------------------------------------------------------------------------------------- */

#define SEA_COLS 21
#define SEA_ROWS 13
#define SEA_N    (SEA_COLS*SEA_ROWS)
#define SEA_I    ((SEA_COLS - 1)*(SEA_ROWS - 1)*6)
#define WAVE_N   3

static const float waveDirX[WAVE_N] = {  0.80f, -0.35f,  0.58f };
static const float waveDirZ[WAVE_N] = {  0.60f,  0.94f, -0.81f };
static const float waveAmp[WAVE_N]  = {  0.55f,  0.30f,  0.12f };
static const float waveK[WAVE_N]    = {  0.3307f, 0.6614f, 1.3090f };
static const float waveW[WAVE_N]    = {  0.85f,  1.45f,  2.35f };
// Gerstner steepness: sum(Q*k*A) = 0.67 < 1 keeps the surface single-valued (no loops).
static const float waveSteep[WAVE_N] = { 1.25f, 1.25f, 1.25f };

#define SEA_HALF_K 0.97f
#define SUN_NX (-0.803f)
#define SUN_NY ( 0.171f)
#define SUN_NZ (-0.572f)

// Horizontal distances of the grid rows. Dense where the ships sail, geometric beyond.
static const float seaDist[SEA_ROWS] = {
    4.5f, 6.4f, 9.0f, 12.5f, 17.0f, 23.0f, 31.0f, 42.0f,
    56.0f, 75.0f, 100.0f, 220.0f, 400.0f
};

static float seaVerts[SEA_N*3];
static float seaUV[SEA_N*2];
static unsigned char seaColors[SEA_N*4];
static unsigned short seaIdx[SEA_I];
static Mesh seaMesh;
static Material waterMat;

// Sea floor: camera-aligned seabed grid (same first rows as the ocean grid) sampled from
// seaBedAt(). Drawn opaque before the transparent, depth-absorbed water surface.
#define FLR_COLS SEA_COLS
#define FLR_ROWS 8
#define FLR_N    (FLR_COLS*FLR_ROWS)
#define FLR_I    ((FLR_COLS - 1)*(FLR_ROWS - 1)*6)
static float flrVerts[FLR_N*3];
static float flrUV[FLR_N*2];
static unsigned char flrCol[FLR_N*4];
static float flrH[FLR_N];
static unsigned short flrIdx[FLR_I];
static Mesh flrMesh;
static Material flrMat;
static int flrTriCount;

// Jacobian crest foam: its own camera-aligned overlay grid, finer than the ocean mesh so
// the foaming crest triangles are small enough to read as lacy foam instead of big plates.
#define FOAM_COLS 15
#define FOAM_ROWS 12
#define FOAM_N    (FOAM_COLS*FOAM_ROWS)
#define FOAM_I    ((FOAM_COLS - 1)*(FOAM_ROWS - 1)*6)
static const float foamDist[FOAM_ROWS] = {
    4.5f, 5.5f, 6.7f, 8.2f, 10.0f, 12.2f, 14.8f, 18.0f,
    21.9f, 26.6f, 32.3f, 39.3f
};
static unsigned char foamGAlpha[FOAM_N];
static float foamGVerts[FOAM_N*3];
static float foamGUV[FOAM_N*2];
static float foamVerts[FOAM_N*3];
static float foamUV[FOAM_N*2];
static unsigned char foamCol[FOAM_N*4];
static unsigned short foamIdx[FOAM_I];
static Mesh foamMesh;
static Material foamMat;
static int foamTriCount;

static inline float seaFadeAt(float z)
{
    if (z <= 70.0f) return 1.0f;
    if (z >= 210.0f) return 0.0f;
    float t = (210.0f - z)*(1.0f/140.0f);
    return t*t*(3.0f - 2.0f*t);
}

// Procedural sea floor: dunes plus shallow sandbars / reef shelves so the depth
// absorption has clear turquoise shallows to show the sand through.
static float seaBedAt(float x, float z)
{
    float y = -5.6f;
    float s, c, sa;
    ast_sincos(x*0.13f + 1.1f, &s, &c);
    sa = s;
    ast_sincos(z*0.11f - 0.5f, &s, &c);
    y += 0.85f*sa*s;
    ast_sincos(x*0.06f + z*0.09f + 2.3f, &s, &c);
    y += 0.45f*s;

    float q, ir;
    q = ((x + 18.0f)*(x + 18.0f) + (z - 26.0f)*(z - 26.0f))*(1.0f/(9.0f*9.0f));
    ir = ast_rsqrt(1.0f + q*q); y += 3.0f*ir*ir;
    q = ((x + 46.0f)*(x + 46.0f) + (z - 40.0f)*(z - 40.0f))*(1.0f/(11.0f*11.0f));
    ir = ast_rsqrt(1.0f + q*q); y += 2.6f*ir*ir;
    q = ((x + 82.0f)*(x + 82.0f) + (z - 30.0f)*(z - 30.0f))*(1.0f/(12.0f*12.0f));
    ir = ast_rsqrt(1.0f + q*q); y += 2.8f*ir*ir;
    q = ((x + 47.0f)*(x + 47.0f) + (z - 59.2f)*(z - 59.2f))*(1.0f/(24.0f*24.0f));
    ir = ast_rsqrt(1.0f + q*q); y += 2.4f*ir*ir;
    if (y > -1.2f) y = -1.2f;
    return y;
}

// Height and orbital displacement of the Gerstner surface at world (x,z). The horizontal
// displacement orbits the surface point, so invert it with two fixed-point steps
// (amplitude < 1.3 m) and evaluate height/orbit at the base coordinate that lands on (x,z).
static void seaSampleAt(float x, float z, float t, float *hOut, float *oxOut, float *ozOut,
                        float *sxOut, float *szOut)
{
    float bx = x, bz = z;

    for (int it = 0; it < 2; it++)
    {
        float fade = seaFadeAt(bz);
        float ddx = 0.0f, ddz = 0.0f;
        for (int w = 0; w < WAVE_N; w++)
        {
            float ph = waveK[w]*(waveDirX[w]*bx + waveDirZ[w]*bz) - waveW[w]*t;
            float s, c;
            ast_sincos(ph, &s, &c);
            float qa = waveSteep[w]*waveAmp[w]*fade;
            ddx += qa*waveDirX[w]*c;
            ddz += qa*waveDirZ[w]*c;
        }
        bx = x - ddx;
        bz = z - ddz;
    }

    float h = 0.0f, ox = 0.0f, oz = 0.0f;
    float sx = 0.0f, sz = 0.0f;
    int wantSlope = (sxOut != NULL);
    float fade = seaFadeAt(bz);
    for (int w = 0; w < WAVE_N; w++)
    {
        float ph = waveK[w]*(waveDirX[w]*bx + waveDirZ[w]*bz) - waveW[w]*t;
        float s, c;
        ast_sincos(ph, &s, &c);
        h += waveAmp[w]*s;
        ox += waveSteep[w]*waveAmp[w]*waveDirX[w]*c;
        oz += waveSteep[w]*waveAmp[w]*waveDirZ[w]*c;
        if (wantSlope)
        {
            float kf = waveK[w]*waveAmp[w];
            sx += kf*waveDirX[w]*c;
            sz += kf*waveDirZ[w]*c;
        }
    }
    if (hOut != NULL) *hOut = h*fade;
    if (oxOut != NULL) *oxOut = ox*fade;
    if (ozOut != NULL) *ozOut = oz*fade;
    if (wantSlope)
    {
        *sxOut = sx*fade;
        *szOut = sz*fade;
    }
}

static float seaHeightAt(float x, float z, float t)
{
    float h = 0.0f;
    seaSampleAt(x, z, t, &h, NULL, NULL, NULL, NULL);
    return h;
}

static void seaInit(void)
{
    int k = 0;
    for (int j = 0; j < SEA_ROWS - 1; j++)
    {
        for (int i = 0; i < SEA_COLS - 1; i++)
        {
            int a = j*SEA_COLS + i;
            int b = a + 1;
            int c = a + SEA_COLS;
            int d = c + 1;
            seaIdx[k++] = (unsigned short)a;
            seaIdx[k++] = (unsigned short)c;
            seaIdx[k++] = (unsigned short)b;
            seaIdx[k++] = (unsigned short)b;
            seaIdx[k++] = (unsigned short)c;
            seaIdx[k++] = (unsigned short)d;
        }
    }

    memset(&seaMesh, 0, sizeof(seaMesh));
    seaMesh.vertexCount = SEA_N;
    seaMesh.triangleCount = SEA_I/3;
    seaMesh.vertices = seaVerts;
    seaMesh.texcoords = seaUV;
    seaMesh.colors = seaColors;
    seaMesh.indices = seaIdx;

    memset(&foamMesh, 0, sizeof(foamMesh));
    foamMesh.vertexCount = 0;
    foamMesh.triangleCount = 0;
    foamMesh.vertices = foamVerts;
    foamMesh.texcoords = foamUV;
    foamMesh.colors = foamCol;
    foamMesh.indices = foamIdx;
    foamMat = LoadMaterialDefault();
    foamMat.maps[MATERIAL_MAP_DIFFUSE].texture.id = texCrest.id;
    foamMat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 255 };
    foamTriCount = 0;

    memset(&flrMesh, 0, sizeof(flrMesh));
    flrMesh.vertexCount = FLR_N;
    flrMesh.triangleCount = 0;
    flrMesh.vertices = flrVerts;
    flrMesh.texcoords = flrUV;
    flrMesh.colors = flrCol;
    flrMesh.indices = flrIdx;
    flrMat = LoadMaterialDefault();
    flrMat.maps[MATERIAL_MAP_DIFFUSE].texture.id = texSand.id;
    flrMat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 255 };
    flrTriCount = 0;
}

static void seaUpdate(const Camera *cam, float t)
{
    float fx = cam->target.x - cam->position.x;
    float fz = cam->target.z - cam->position.z;
    float fl = fx*fx + fz*fz;
    if (fl < 1e-8f) { fx = 0.0f; fz = 1.0f; }
    else { fl = 1.0f/sqrtf(fl); fx *= fl; fz *= fl; }

    float rx = -fz, rz = fx;                      // right-perpendicular basis
    float cx = cam->position.x, cz = cam->position.z;
    float uvOffU = t*0.020f, uvOffV = -t*0.015f;
    const float invCols = 1.0f/(float)(SEA_COLS - 1);
    const float inv12 = 1.0f/12.0f;
    const float wR = 1.0f - 0.60f*gStorm + 0.48f*gFlash;
    const float wG = 1.0f - 0.55f*gStorm + 0.52f*gFlash;
    const float wB = 1.0f - 0.42f*gStorm + 0.58f*gFlash;

    for (int j = 0; j < SEA_ROWS; j++)
    {
        float d = seaDist[j];
        float bx = cx + fx*d;
        float bz = cz + fz*d;
        float hw = d*SEA_HALF_K;
        float rxw = rx*hw, rzw = rz*hw;
        float fade = seaFadeAt(bz);
        // Optical path per metre of depth along the view ray, from the row's ray slope.
        float camH = cam->position.y - 0.3f;
        if (camH < 1.5f) camH = 1.5f;
        float invVf = sqrtf(d*d + camH*camH)/camH;

        // Per-wave row constants for the Gerstner displacement and its two partial
        // derivatives: phase(u) = basePh + u*stepU, S = sin, C = cos.
        float basePh[WAVE_N], stepU[WAVE_N];
        float ampF[WAVE_N], dispX[WAVE_N], dispZ[WAVE_N];
        float txxC[WAVE_N], txzC[WAVE_N], tzzC[WAVE_N], tyxC[WAVE_N], tyzC[WAVE_N];
        for (int w = 0; w < WAVE_N; w++)
        {
            float k = waveK[w], dx = waveDirX[w], dz = waveDirZ[w];
            float a = waveAmp[w]*fade;
            float sk = waveSteep[w]*k*a;
            basePh[w] = k*(dx*bx + dz*bz) - waveW[w]*t;
            stepU[w] = k*(dx*rxw + dz*rzw);
            ampF[w] = a;
            dispX[w] = waveSteep[w]*a*dx;
            dispZ[w] = waveSteep[w]*a*dz;
            txxC[w] = sk*dx*dx;
            txzC[w] = sk*dx*dz;
            tzzC[w] = sk*dz*dz;
            tyxC[w] = k*a*dx;
            tyzC[w] = k*a*dz;
        }

        for (int i = 0; i < SEA_COLS; i++)
        {
            int idx = j*SEA_COLS + i;
            float u = (float)i*invCols*2.0f - 1.0f;
            float x = bx + rxw*u;
            float z = bz + rzw*u;

            float h = 0.0f, ox = 0.0f, oz = 0.0f;
            float txx = 1.0f, txz = 0.0f, tzz = 1.0f, tyx = 0.0f, tyz = 0.0f;
            for (int w = 0; w < WAVE_N; w++)
            {
                float s, c;
                ast_sincos(basePh[w] + u*stepU[w], &s, &c);
                h += ampF[w]*s;
                ox += dispX[w]*c;
                oz += dispZ[w]*c;
                txx -= txxC[w]*s;
                txz -= txzC[w]*s;
                tzz -= tzzC[w]*s;
                tyx += tyxC[w]*c;
                tyz += tyzC[w]*c;
            }

            // N = normalize(cross(dP/dz, dP/dx)) with
            //   dP/dx = (txx, tyx, txz), dP/dz = (txz, tyz, tzz).
            float nx = tyz*txz - tzz*tyx;
            float ny = tzz*txx - txz*txz;
            float nz = txz*tyx - tyz*txx;
            float inv = ast_rsqrt(nx*nx + ny*ny + nz*nz);
            float nxw = nx*inv, nyw = ny*inv, nzw = nz*inv;

            float *v = &seaVerts[idx*3];
            v[0] = x + ox;
            v[1] = h;
            v[2] = z + oz;

            float *uv = &seaUV[idx*2];
            uv[0] = x*inv12 + uvOffU;
            uv[1] = z*inv12 + uvOffV;

            // Sea floor + Beer-Lambert absorption along the view ray. The floor height is
            // sampled on the undisplaced base grid (shared with the floor mesh below).
            unsigned char *sc = &seaColors[idx*4];
            if (j < FLR_ROWS)
            {
                float floorY = seaBedAt(x, z);
                float depth = h - floorY;
                if (depth < 0.25f) depth = 0.25f;
                float path = depth*invVf;
                float trans = 1.0f/(1.0f + 0.045f*path + 0.0016f*path*path);
                float alpha = 1.0f - trans;
                if (alpha > 0.985f) alpha = 0.985f;

                float ndl = nxw*SUN_NX + nyw*SUN_NY + nzw*SUN_NZ;
                if (ndl < 0.0f) ndl = 0.0f;
                float shade = 0.82f + 0.46f*ndl;
                float ab = clampf(path*0.028f, 0.0f, 1.0f);

                sc[0] = wByte(clampf(shade*(1.00f - 0.48f*ab)*0.95f, 0.0f, 1.0f)*255.0f*wR);
                sc[1] = wByte(clampf(shade*(1.00f - 0.21f*ab)*0.98f, 0.0f, 1.0f)*255.0f*wG);
                sc[2] = wByte(clampf(shade*(1.00f - 0.04f*ab)*1.00f, 0.0f, 1.0f)*255.0f*wB);
                sc[3] = (unsigned char)(alpha*255.0f);

                float *fv = &flrVerts[idx*3];
                fv[0] = x;
                fv[1] = floorY;
                fv[2] = z;
                flrH[idx] = floorY;
                float *fuv = &flrUV[idx*2];
                fuv[0] = x*(1.0f/4.0f);
                fuv[1] = z*(1.0f/4.0f);
                float fsh = 0.88f + 0.12f*clampf((floorY + 6.0f)*(1.0f/4.5f), 0.0f, 1.0f);
                unsigned char *fc = &flrCol[idx*4];
                fc[0] = wByte(fsh*245.0f*wR);
                fc[1] = wByte(fsh*245.0f*wG);
                fc[2] = wByte(fsh*245.0f*wB);
                fc[3] = 255;
            }
            else
            {
                // Deep/far rows: optically opaque; skip floor sampling and keep a deep tint.
                float ndl = nxw*SUN_NX + nyw*SUN_NY + nzw*SUN_NZ;
                if (ndl < 0.0f) ndl = 0.0f;
                float shade = 0.82f + 0.46f*ndl;
                sc[0] = wByte(clampf(shade*0.72f, 0.0f, 1.0f)*255.0f*wR);
                sc[1] = wByte(clampf(shade*0.90f, 0.0f, 1.0f)*255.0f*wG);
                sc[2] = wByte(clampf(shade*1.00f, 0.0f, 1.0f)*255.0f*wB);
                sc[3] = 251;
            }

        }
    }

    // Only draw seabed triangles that are shallow enough to show through the water.
    int ft = 0;
    for (int j = 0; j < FLR_ROWS - 1; j++)
    {
        for (int i = 0; i < FLR_COLS - 1; i++)
        {
            int a = j*FLR_COLS + i;
            int b = a + 1;
            int c = a + FLR_COLS;
            int d = c + 1;
            float mh = flrH[a];
            if (flrH[b] > mh) mh = flrH[b];
            if (flrH[c] > mh) mh = flrH[c];
            if (flrH[d] > mh) mh = flrH[d];
            if (mh < -4.35f) continue;
            flrIdx[ft++] = (unsigned short)a;
            flrIdx[ft++] = (unsigned short)c;
            flrIdx[ft++] = (unsigned short)b;
            flrIdx[ft++] = (unsigned short)b;
            flrIdx[ft++] = (unsigned short)c;
            flrIdx[ft++] = (unsigned short)d;
        }
    }
    flrTriCount = ft/3;
    flrMesh.triangleCount = flrTriCount;
}

// Crest foam overlay: camera-aligned camera-space grid in Gerstner base space, converted to
// displaced surface vertices with the Jacobian foam strength per vertex. Only foaming
// triangles are compacted into the draw mesh (the same base-space evaluation the ocean
// grid uses, without normals, floor or colour work).
static void foamUpdate(const Camera *cam, float t)
{
    float fx = cam->target.x - cam->position.x;
    float fz = cam->target.z - cam->position.z;
    float fl = fx*fx + fz*fz;
    if (fl < 1e-8f) { fx = 0.0f; fz = 1.0f; }
    else { fl = 1.0f/sqrtf(fl); fx *= fl; fz *= fl; }

    float rx = -fz, rz = fx;
    float cx = cam->position.x, cz = cam->position.z;
    const float invCols = 1.0f/(float)(FOAM_COLS - 1);
    const float inv5 = 1.0f/5.0f;
    const unsigned char fR = wByte(236.0f*(1.0f - 0.45f*gStorm + 0.45f*gFlash));
    const unsigned char fG = wByte(246.0f*(1.0f - 0.42f*gStorm + 0.50f*gFlash));
    const unsigned char fB = wByte(244.0f*(1.0f - 0.34f*gStorm + 0.55f*gFlash));

    for (int j = 0; j < FOAM_ROWS; j++)
    {
        float d = foamDist[j];
        float bx = cx + fx*d;
        float bz = cz + fz*d;
        float hw = d*SEA_HALF_K;
        float rxw = rx*hw, rzw = rz*hw;
        float fade = seaFadeAt(bz);
        // Foam fades out well before the fogged horizon so distant specks cost nothing.
        float foamFade = (d <= 28.0f)? 1.0f : clampf((42.0f - d)/14.0f, 0.0f, 1.0f);

        float basePh[WAVE_N], stepU[WAVE_N];
        float ampF[WAVE_N], dispX[WAVE_N], dispZ[WAVE_N];
        float txxC[WAVE_N], txzC[WAVE_N], tzzC[WAVE_N];
        for (int w = 0; w < WAVE_N; w++)
        {
            float k = waveK[w], dx = waveDirX[w], dz = waveDirZ[w];
            float a = waveAmp[w]*fade;
            float sk = waveSteep[w]*k*a;
            basePh[w] = k*(dx*bx + dz*bz) - waveW[w]*t;
            stepU[w] = k*(dx*rxw + dz*rzw);
            ampF[w] = a;
            dispX[w] = waveSteep[w]*a*dx;
            dispZ[w] = waveSteep[w]*a*dz;
            txxC[w] = sk*dx*dx;
            txzC[w] = sk*dx*dz;
            tzzC[w] = sk*dz*dz;
        }

        for (int i = 0; i < FOAM_COLS; i++)
        {
            int idx = j*FOAM_COLS + i;
            float u = (float)i*invCols*2.0f - 1.0f;
            float x = bx + rxw*u;
            float z = bz + rzw*u;

            float h = 0.0f, ox = 0.0f, oz = 0.0f;
            float txx = 1.0f, txz = 0.0f, tzz = 1.0f;
            for (int w = 0; w < WAVE_N; w++)
            {
                float s, c;
                ast_sincos(basePh[w] + u*stepU[w], &s, &c);
                h += ampF[w]*s;
                ox += dispX[w]*c;
                oz += dispZ[w]*c;
                txx -= txxC[w]*s;
                txz -= txzC[w]*s;
                tzz -= tzzC[w]*s;
            }

            float wx = x + ox, wz = z + oz;
            float *v = &foamGVerts[idx*3];
            v[0] = wx;
            v[1] = h + 0.10f;
            v[2] = wz;
            float *uv = &foamGUV[idx*2];
            uv[0] = wx*inv5 + t*0.022f;
            uv[1] = wz*inv5 - t*0.018f;

            unsigned char fa = 0;
            if (foamFade > 0.0f)
            {
                float jac = txx*tzz - txz*txz;
                if (jac < 0.84f)
                {
                    float foam = smoothf(0.84f, 0.44f, jac)*foamFade;
                    foam *= 1.45f;
                    if (foam > 1.0f) foam = 1.0f;
                    if (foam >= 0.004f) fa = (unsigned char)(foam*255.0f);
                }
            }
            foamGAlpha[idx] = fa;
        }
    }

    // Compact to the foaming triangles only (integer byte test, no float compare).
    static unsigned short fmap[FOAM_N];
    int fk = 0, fvN = 0;
    memset(fmap, 0xFF, sizeof(fmap));
    for (int j = 0; j < FOAM_ROWS - 1; j++)
    {
        for (int i = 0; i < FOAM_COLS - 1; i++)
        {
            int a = j*FOAM_COLS + i;
            int b = a + 1;
            int c = a + FOAM_COLS;
            int e = c + 1;
            const int tri[2][3] = { { a, c, b }, { b, c, e } };
            for (int k = 0; k < 2; k++)
            {
                unsigned char f = foamGAlpha[tri[k][0]];
                if (foamGAlpha[tri[k][1]] > f) f = foamGAlpha[tri[k][1]];
                if (foamGAlpha[tri[k][2]] > f) f = foamGAlpha[tri[k][2]];
                if (f <= 1) continue;
                for (int q = 0; q < 3; q++)
                {
                    int id = tri[k][q];
                    unsigned int m = fmap[id];
                    if (m == 0xFFFFu)
                    {
                        m = (unsigned int)fvN++;
                        fmap[id] = (unsigned short)m;
                        const float *gv = &foamGVerts[id*3];
                        float *fv = &foamVerts[m*3];
                        fv[0] = gv[0];
                        fv[1] = gv[1];
                        fv[2] = gv[2];
                        const float *guv = &foamGUV[id*2];
                        float *fuv = &foamUV[m*2];
                        fuv[0] = guv[0];
                        fuv[1] = guv[1];
                        unsigned char *cl = &foamCol[m*4];
                        cl[0] = fR;
                        cl[1] = fG;
                        cl[2] = fB;
                        cl[3] = foamGAlpha[id];
                    }
                    foamIdx[fk++] = (unsigned short)m;
                }
            }
        }
    }
    foamTriCount = fk/3;
    foamMesh.vertexCount = fvN;
    foamMesh.triangleCount = foamTriCount;
}

/* ------------------------------------------------------------------------------------------
 * Ships, palette, camera and world transforms
 * ---------------------------------------------------------------------------------------- */

#define SHIP_N 5

typedef struct {
    const char *model;
    float x0, z0;       // x0 = loop half-span (off-screen at +/-x0), z0 = lane depth
    float dx, dz;       // unit heading (-X across the view; +Z model forward)
    float speed;
    float scale;
    float phase;
    float start;        // loop offset along the lane, 0..2*x0
    int fireFrames[3];
} ShipDef;

// Every ship sails across the view on a fixed-depth lane and wraps from one off-screen
// edge to the other, so a continuous run never empties out and the wrap is never visible.
static ShipDef shipDefs[SHIP_N] = {
    { "galleon",    46.0f,  26.0f, -1.0f, 0.0f, 1.25f, 1.00f, 0.0f,  38.0f, { 140, 500, 574 } },
    { "sloop",      62.0f,  43.0f, -1.0f, 0.0f, 1.55f, 0.95f, 1.3f,  95.0f, { 300, 545, -1 } },
    { "sloop",      56.0f,  36.0f, -1.0f, 0.0f, 1.15f, 0.90f, 2.1f,  62.0f, { 420, -1, -1 } },
    { "ship_far",  125.0f,  75.0f, -1.0f, 0.0f, 2.00f, 1.05f, 3.0f, 145.7f, { -1, -1, -1 } },
    { "ship_far",  138.0f,  90.0f, -1.0f, 0.0f, 1.60f, 0.85f, 4.0f, 135.0f, { -1, -1, -1 } },
};

static Matrix shipXf[SHIP_N];
static Vector3 shipPos[SHIP_N];
static float shipHeading[SHIP_N];
static Matrix galleonXf[SHIP_N];
static Matrix sloopXf[SHIP_N];
static Matrix farXf[SHIP_N];
static int galleonN, sloopN, farN;

// Buoyancy state per floating body: heave/pitch/roll with spring-damper dynamics.
static float shipHeave[SHIP_N], shipHeaveV[SHIP_N];
static float shipPitch[SHIP_N], shipPitchV[SHIP_N];
static float shipRoll[SHIP_N], shipRollV[SHIP_N];
static int shipDynReady;

#define ISLAND_N 2
#define VEG_N 18
#define ROCK_N 4
#define BUOY_N 2
// x, z, scale, yaw. Main island sits between the sloop lane (z=43) and the far lane
// (z=75); the far low-poly island lies on the near side of the galleon lane (z=-8, clear
// of every lane), close enough that the 42..150 m fog leaves it detailed instead of a
// flat fog-coloured silhouette.
static const float islandDef[ISLAND_N][4] = {
    {  -47.0f,  59.2f, 1.80f, 0.35f },
    {  -72.0f,  -8.0f, 3.00f, 1.10f },
};
static const int islandModel[ISLAND_N] = { 0, 1 };   // 0 = island, 1 = island_low
static Matrix islandXf[ISLAND_N];
static Matrix vegXf[VEG_N];                          // palm_low / tree_low instances
static int vegModel[VEG_N];                          // 0 = palm_low, 1 = tree_low
static int vegN;
static Matrix rockXf[ROCK_N];
static Matrix buoyXf[BUOY_N];
static float buoyX[BUOY_N] = { -9.0f, 7.5f };
static float buoyZ[BUOY_N] = { 16.0f, 29.0f };
static float buoyPhase[BUOY_N] = { 0.7f, 2.6f };
static float buoyHeave[BUOY_N], buoyHeaveV[BUOY_N];
static float buoyPitch[BUOY_N], buoyPitchV[BUOY_N];
static float buoyRoll[BUOY_N], buoyRollV[BUOY_N];
static int buoyDynReady;

static inline float buoySpring(float *x, float *v, float target, float k, float c, float dt)
{
    float acc = k*(target - *x) - c*(*v);
    *v += acc*dt;
    *x += (*v)*dt;
    return *x;
}

// Position on the wrapping lane `back` seconds before t (unwrapped across the recent edge so
// wakes trail off the edge instead of jumping when the ship wraps).
static void shipPosAtBack(const ShipDef *s, float t, float back, float *x, float *z)
{
    float L = 2.0f*s->x0;
    float u = fmodf(s->start + s->speed*t, L);
    u -= s->speed*back;
    if (u < 0.0f) u += L;
    *x = s->x0 - u;
    *z = s->z0;
}

static void shipPosAt(const ShipDef *s, float t, float *x, float *z)
{
    shipPosAtBack(s, t, 0.0f, x, z);
}

// Island / plantation placement (geometry instanced at load into merged per-material
// parts: the driver's DrawMeshInstanced costs one GU draw per instance, and the GE vertex
// path has ~2-3k lit vertices of headroom, so many small instances are merged once instead
// of being submitted per frame). Sources: full island (main), island_low (far skyline),
// palm_low (60 verts) for plantation rows and tall palms, tree_low (120 verts) for
// broadleaf trees.
static void addVeg(int model, const Matrix *islandMat, float lx, float ly, float lz,
                   float sc, float yaw)
{
    if (vegN >= VEG_N) return;
    Matrix m = MatrixScale(sc, sc, sc);
    m = MatrixMultiply(m, MatrixRotateY(yaw));
    m = MatrixMultiply(m, MatrixTranslate(lx, ly, lz));
    vegXf[vegN] = MatrixMultiply(m, *islandMat);
    vegModel[vegN] = model;
    vegN++;
}

static void setupIslands(void)
{
    for (int k = 0; k < ISLAND_N; k++)
    {
        float s = islandDef[k][2];
        islandXf[k] = MatrixMultiply(MatrixScale(s, s, s),
                      MatrixMultiply(MatrixRotateY(islandDef[k][3]),
                                     MatrixTranslate(islandDef[k][0], 0.0f, islandDef[k][1])));
    }
    vegN = 0;

    // Main island plantation: two neat rows of three small palms on the sand plateau.
    for (int row = 0; row < 2; row++)
    {
        for (int col = 0; col < 3; col++)
        {
            float lx = -2.2f + (float)col*1.5f;
            float lz = 2.8f + (float)row*1.2f;
            float sc = 0.55f + 0.10f*hf((unsigned)(row*5 + col), 501u);
            float yaw = 0.12f*(hf((unsigned)(row*7 + col), 503u)*2.0f - 1.0f);
            addVeg(0, &islandXf[0], lx, 0.52f, lz, sc, yaw);
        }
    }
    // Main island: tall palms around the outer ring.
    addVeg(0, &islandXf[0], -4.5f, 0.30f, 1.2f, 1.05f, 0.4f);
    addVeg(0, &islandXf[0],  4.6f, 0.30f, 0.9f, 0.95f, 2.1f);
    addVeg(0, &islandXf[0],  0.2f, 0.34f, -4.9f, 0.90f, 5.0f);
    // Main island: two broadleaf trees.
    addVeg(1, &islandXf[0], -4.9f, 0.26f, 3.8f, 0.95f, 1.1f);
    addVeg(1, &islandXf[0],  4.7f, 0.26f, 3.4f, 1.05f, 2.6f);

    // Far island: two tall palms and two broadleaf trees (kept below the tower top).
    addVeg(0, &islandXf[1], -3.6f, 0.50f, 3.0f, 1.15f, 0.6f);
    addVeg(0, &islandXf[1],  3.0f, 0.50f, 3.4f, 1.25f, 3.3f);
    addVeg(1, &islandXf[1], -2.0f, 0.55f, -2.4f, 1.05f, 0.9f);
    addVeg(1, &islandXf[1],  2.7f, 0.55f, -1.8f, 1.15f, 2.4f);
}

// Replace every part of targetModel with the combined world-space geometry of the source
// instances (source models' parts are matched by material slot; slots missing from a
// source contribute nothing). The target keeps its own material parameters and one baked
// draw per part.
static void mergeModelInstances(const char *targetModel, const Matrix *xf, const int *srcIds,
                                const char *const *srcModelNames, int count)
{
    if (count <= 0) return;
    for (int i = 0; i < mpartCount; i++)
    {
        ModelPart *tp = &mparts[i];
        if (strcmp(tp->model, targetModel) != 0) continue;
        Mesh *tm = &tp->mesh;
        int oldVc = tm->vertexCount;
        int oldTris = tm->triangleCount;
        // first pass: total vertex / triangle counts from matching source parts
        int totV = 0, totI = 0;
        for (int k = 0; k < count; k++)
        {
            const char *sn = srcModelNames[srcIds[k]];
            for (int j = 0; j < mpartCount; j++)
            {
                const ModelPart *sp = &mparts[j];
                if ((strcmp(sp->model, sn) != 0) || (strcmp(sp->slot, tp->slot) != 0)) continue;
                totV += sp->mesh.vertexCount;
                totI += sp->mesh.triangleCount*3;
            }
        }
        float *nv = (totV > 0)? (float *)malloc((size_t)totV*3*sizeof(float)) : NULL;
        float *nn = (totV > 0)? (float *)malloc((size_t)totV*3*sizeof(float)) : NULL;
        float *nu = (totV > 0)? (float *)malloc((size_t)totV*2*sizeof(float)) : NULL;
        unsigned short *ni = (totI > 0)? (unsigned short *)malloc((size_t)totI*sizeof(unsigned short)) : NULL;
        if ((totV > 0) && ((nv == NULL) || (nn == NULL) || (nu == NULL) || (ni == NULL)))
        {
            free(nv); free(nn); free(nu); free(ni);
            continue;
        }
        int vo = 0, io = 0;
        for (int k = 0; k < count; k++)
        {
            const char *sn = srcModelNames[srcIds[k]];
            for (int j = 0; j < mpartCount; j++)
            {
                const ModelPart *sp = &mparts[j];
                if ((strcmp(sp->model, sn) != 0) || (strcmp(sp->slot, tp->slot) != 0)) continue;
                const Mesh *sm = &sp->mesh;
                int vc = sm->vertexCount, ic = sm->triangleCount*3;
                Matrix lm = MatrixMultiply(MatrixTranslate(sp->center.x, sp->center.y, sp->center.z), xf[k]);
                for (int v = 0; v < vc; v++)
                {
                    float x = sm->vertices[v*3 + 0], y = sm->vertices[v*3 + 1], z = sm->vertices[v*3 + 2];
                    nv[vo*3 + 0] = lm.m0*x + lm.m4*y + lm.m8*z + lm.m12;
                    nv[vo*3 + 1] = lm.m1*x + lm.m5*y + lm.m9*z + lm.m13;
                    nv[vo*3 + 2] = lm.m2*x + lm.m6*y + lm.m10*z + lm.m14;
                    float nx = sm->normals[v*3 + 0], ny = sm->normals[v*3 + 1], nz = sm->normals[v*3 + 2];
                    float wx = lm.m0*nx + lm.m4*ny + lm.m8*nz;
                    float wy = lm.m1*nx + lm.m5*ny + lm.m9*nz;
                    float wz = lm.m2*nx + lm.m6*ny + lm.m10*nz;
                    float inv = ast_rsqrt(wx*wx + wy*wy + wz*wz + 1e-8f);
                    nn[vo*3 + 0] = wx*inv;
                    nn[vo*3 + 1] = wy*inv;
                    nn[vo*3 + 2] = wz*inv;
                    nu[vo*2 + 0] = sm->texcoords[v*2 + 0];
                    nu[vo*2 + 1] = sm->texcoords[v*2 + 1];
                    vo++;
                }
                for (int q = 0; q < ic; q++)
                    ni[io++] = (unsigned short)(sm->indices[q] + (vo - vc));
            }
        }
        if (oldVc > 0)
        {
            pspGeRemove((unsigned int *)tm->vertices);
            free(tm->vertices);
            free(tm->normals);
            free(tm->texcoords);
            free(tm->indices);
        }
        (void)oldTris;
        tm->vertices = nv;
        tm->normals = nn;
        tm->texcoords = nu;
        tm->indices = ni;
        tm->vertexCount = totV;
        tm->triangleCount = totI/3;
        tp->center = (Vector3){ 0.0f, 0.0f, 0.0f };
        tp->baked = (totV > 0)? bakeMesh(tm) : 0;
    }
}

static void updateWorldTransforms(float t, float dt)
{
    galleonN = 0;
    sloopN = 0;
    farN = 0;
    for (int i = 0; i < SHIP_N; i++)
    {
        const ShipDef *s = &shipDefs[i];
        float x, z;
        shipPosAt(s, t, &x, &z);
        float yaw = atan2f(s->dx, s->dz) + 0.035f*sinf(t*0.37f + s->phase);
        shipHeading[i] = yaw;

        // Sample the wave surface under the hull: bow/stern drive pitch, port/starboard
        // drive roll, and the five points feed the heave target. The centre sample also
        // returns the Gerstner orbital surge/sway the hull partly follows.
        float fx = s->dx, fz = s->dz;
        float rx = fz, rz = -fx;                    // ship right (local -X for +Z forward)
        float hMid, orbX, orbZ;
        seaSampleAt(x, z, t, &hMid, &orbX, &orbZ, NULL, NULL);
        float hBow = seaHeightAt(x + fx*4.6f, z + fz*4.6f, t);
        float hStern = seaHeightAt(x - fx*5.2f, z - fz*5.2f, t);
        float hRight = seaHeightAt(x + rx*1.9f, z + rz*1.9f, t);
        float hLeft = seaHeightAt(x - rx*1.9f, z - rz*1.9f, t);

        float targetHeave = (hBow + hStern + hLeft + hRight + 2.0f*hMid)*(1.0f/6.0f);
        float targetPitch = atan2f(hBow - hStern, 9.8f);
        float targetRoll = atan2f(hLeft - hRight, 3.8f);

        if (!shipDynReady)
        {
            shipHeave[i] = targetHeave; shipHeaveV[i] = 0.0f;
            shipPitch[i] = targetPitch; shipPitchV[i] = 0.0f;
            shipRoll[i] = targetRoll;   shipRollV[i] = 0.0f;
        }
        buoySpring(&shipHeave[i], &shipHeaveV[i], targetHeave, 10.0f, 3.6f, dt);
        buoySpring(&shipPitch[i], &shipPitchV[i], targetPitch, 8.0f, 2.8f, dt);
        buoySpring(&shipRoll[i], &shipRollV[i], targetRoll, 8.0f, 2.8f, dt);
        if (shipPitch[i] > 0.5f) shipPitch[i] = 0.5f;
        if (shipPitch[i] < -0.5f) shipPitch[i] = -0.5f;
        if (shipRoll[i] > 0.5f) shipRoll[i] = 0.5f;
        if (shipRoll[i] < -0.5f) shipRoll[i] = -0.5f;

        float swayX = orbX*0.55f, swayZ = orbZ*0.55f;
        float px = x + swayX, pz = z + swayZ;
        shipPos[i] = (Vector3){ px, shipHeave[i], pz };

        Matrix m = MatrixScale(s->scale, s->scale, s->scale);
        m = MatrixMultiply(m, MatrixRotateY(yaw));
        m = MatrixMultiply(m, MatrixRotateX(shipPitch[i]));
        m = MatrixMultiply(m, MatrixRotateZ(shipRoll[i]));
        m = MatrixMultiply(m, MatrixTranslate(px, shipHeave[i], pz));
        shipXf[i] = m;

        if (!strcmp(s->model, "galleon")) galleonXf[galleonN++] = m;
        else if (!strcmp(s->model, "ship_far")) farXf[farN++] = m;
        else sloopXf[sloopN++] = m;
    }
    shipDynReady = 1;

    // Sea rocks.
    static const float rockPos[ROCK_N][4] = {
        { -22.0f, 46.0f, 2.4f, 0.6f }, { -36.0f, 60.0f, 3.0f, 2.2f },
        { -58.0f, 40.0f, 1.7f, 4.0f }, {  -8.0f, 52.0f, 2.0f, 1.4f },
    };
    for (int i = 0; i < ROCK_N; i++)
    {
        float sc = rockPos[i][2];
        float y = 0.10f*sinf(t*0.5f + (float)i);
        rockXf[i] = MatrixMultiply(MatrixScale(sc, sc, sc),
                                   MatrixMultiply(MatrixRotateY(rockPos[i][3]),
                                                  MatrixTranslate(rockPos[i][0], y, rockPos[i][1])));
    }

    // Channel buoys: light bodies, so a stiffer/underdamped buoyancy spring.
    for (int i = 0; i < BUOY_N; i++)
    {
        float x = buoyX[i], z = buoyZ[i];
        float h, orbX, orbZ, slopeX, slopeZ;
        seaSampleAt(x, z, t, &h, &orbX, &orbZ, &slopeX, &slopeZ);
        float targetPitch = slopeZ;
        float targetRoll = -slopeX;

        if (!buoyDynReady)
        {
            buoyHeave[i] = h; buoyHeaveV[i] = 0.0f;
            buoyPitch[i] = targetPitch; buoyPitchV[i] = 0.0f;
            buoyRoll[i] = targetRoll;   buoyRollV[i] = 0.0f;
        }
        buoySpring(&buoyHeave[i], &buoyHeaveV[i], h, 16.0f, 3.0f, dt);
        buoySpring(&buoyPitch[i], &buoyPitchV[i], targetPitch, 11.0f, 2.4f, dt);
        buoySpring(&buoyRoll[i], &buoyRollV[i], targetRoll, 11.0f, 2.4f, dt);
        if (buoyPitch[i] > 0.45f) buoyPitch[i] = 0.45f;
        if (buoyPitch[i] < -0.45f) buoyPitch[i] = -0.45f;
        if (buoyRoll[i] > 0.45f) buoyRoll[i] = 0.45f;
        if (buoyRoll[i] < -0.45f) buoyRoll[i] = -0.45f;

        Matrix m = MatrixRotateY(0.4f*(float)i + 0.10f*sinf(t*0.9f + buoyPhase[i]));
        m = MatrixMultiply(m, MatrixRotateX(buoyPitch[i]));
        m = MatrixMultiply(m, MatrixRotateZ(buoyRoll[i]));
        m = MatrixMultiply(m, MatrixTranslate(x + orbX*0.85f, buoyHeave[i], z + orbZ*0.85f));
        buoyXf[i] = m;
    }
    buoyDynReady = 1;
}

// Close chase camera behind the lead galleon. The pad offsets orbit/zoom around the stern
// anchor; the yaw clamp keeps the lens on the open-water side of the lane so the other ships
// pass ahead rather than through the near plane.
static void updateChaseCamera(Camera *cam, float t, float dt, float userYaw, float userPitch, float userZoom)
{
    const ShipDef *s = &shipDefs[0];
    Vector3 sp = shipPos[0];
    float fwdX = s->dx, fwdZ = s->dz;
    float behindX = -fwdX, behindZ = -fwdZ;
    float sideX = fwdZ, sideZ = -fwdX;

    float az = -0.16f + userYaw;
    float el = 0.19f + userPitch;
    if (el < 0.06f) el = 0.06f;
    if (el > 0.60f) el = 0.60f;
    float dist = 24.0f*userZoom;
    float ce = cosf(el), se = sinf(el);
    float ca = cosf(az), sa = sinf(az);
    float dirX = behindX*ca + sideX*sa;
    float dirZ = behindZ*ca + sideZ*sa;

    Vector3 anchor = { sp.x + fwdX*1.0f, sp.y + 3.2f, sp.z + fwdZ*1.0f };
    Vector3 desired = { anchor.x + dirX*dist*ce,
                        anchor.y + dist*se,
                        anchor.z + dirZ*dist*ce };
    Vector3 look = { sp.x + fwdX*4.5f, sp.y + 4.5f, sp.z + fwdZ*4.5f };

    float wh = seaHeightAt(desired.x, desired.z, t);
    if (desired.y < wh + 1.6f) desired.y = wh + 1.6f;

    static Vector3 cs, ct;
    static int camInit = 0;
    if (!camInit) { cs = desired; ct = look; camInit = 1; }
    else
    {
        float jx = desired.x - cs.x, jz = desired.z - cs.z;
        if ((jx*jx + jz*jz) > 400.0f) { cs = desired; ct = look; }  // lane wrap: cut
        else
        {
            float k = 7.0f*dt;
            if (k > 1.0f) k = 1.0f;
            cs.x += (desired.x - cs.x)*k;
            cs.y += (desired.y - cs.y)*k;
            cs.z += (desired.z - cs.z)*k;
            ct.x += (look.x - ct.x)*k;
            ct.y += (look.y - ct.y)*k;
            ct.z += (look.z - ct.z)*k;
        }
    }
    cam->position = cs;
    cam->target = ct;
}

// Draw all parts of a model with a given lit/unlit state.
static void drawModel(const char *model, const Matrix *xf, int count, int wantUnlit)
{
    if (count <= 0) return;
    for (int i = 0; i < mpartCount; i++)
    {
        const ModelPart *mp = &mparts[i];
        if (strcmp(mp->model, model) != 0) continue;
        if (mp->unlit != wantUnlit) continue;
        if (mp->mesh.triangleCount <= 0) continue;
        if (!wantUnlit)
        {
            rlpspMaterial(GE_RGBA(0, 0, 0, 255),
                          GE_RGBA(mp->pbrDiffuse.r, mp->pbrDiffuse.g, mp->pbrDiffuse.b, 255),
                          GE_RGBA(mp->pbrSpec.r, mp->pbrSpec.g, mp->pbrSpec.b, 255),
                          GE_RGBA(mp->pbrEmissive.r, mp->pbrEmissive.g, mp->pbrEmissive.b, 255),
                          mp->pbrShininess);
        }
        Matrix tmp[64];
        int off = 0;
        while (off < count)
        {
            int n = count - off;
            if (n > 64) n = 64;
            for (int k = 0; k < n; k++)
                tmp[k] = MatrixMultiply(MatrixTranslate(mp->center.x, mp->center.y, mp->center.z), xf[off + k]);
            DrawMeshInstanced(mp->mesh, mp->mat, tmp, n);
            off += n;
        }
    }
}

/* ------------------------------------------------------------------------------------------
 * Cloth sails: Verlet grid solve + world-space mesh rebuild/draw
 * ---------------------------------------------------------------------------------------- */

static float clothVerts[2][2][CLOTH_MAX_V*3];
static float clothNorms[2][2][CLOTH_MAX_V*3];
static float clothUVs[2][2][CLOTH_MAX_V*2];
static unsigned short clothIdx[2][2][CLOTH_MAX_I];
static Mesh clothMesh[2][2];
static Material clothMeshMat[2];

static void clothFillMesh(int m, int c)
{
    const int n = clothCount[m][c];
    if (n <= 0) return;
    float *V = clothVerts[m][c], *N = clothNorms[m][c], *U = clothUVs[m][c];
    const float mx = clothCenter[m][c][0], my = clothCenter[m][c][1], mz = clothCenter[m][c][2];
    for (int sI = 0; sI < clothSailCount; sI++)
    {
        const ClothSail *s = &clothSails[sI];
        if ((s->model != m) || (s->red != c)) continue;
        int base = s->meshIdx*SAIL_N;
        for (int j = 0; j < SAIL_ROWS; j++)
        {
            for (int i = 0; i < SAIL_COLS; i++)
            {
                int id = j*SAIL_COLS + i;
                int vi = base + id;
                V[vi*3 + 0] = s->pos[id][0] - mx;
                V[vi*3 + 1] = s->pos[id][1] - my;
                V[vi*3 + 2] = s->pos[id][2] - mz;
                int i0 = (i > 0)? i - 1 : i;
                int i1 = (i < SAIL_COLS - 1)? i + 1 : i;
                int j0 = (j > 0)? j - 1 : j;
                int j1 = (j < SAIL_ROWS - 1)? j + 1 : j;
                const float *pu0 = s->pos[j*SAIL_COLS + i0];
                const float *pu1 = s->pos[j*SAIL_COLS + i1];
                const float *pv0 = s->pos[j0*SAIL_COLS + i];
                const float *pv1 = s->pos[j1*SAIL_COLS + i];
                float dux = pu1[0] - pu0[0], duy = pu1[1] - pu0[1], duz = pu1[2] - pu0[2];
                float dvx = pv1[0] - pv0[0], dvy = pv1[1] - pv0[1], dvz = pv1[2] - pv0[2];
                float nx = dvy*duz - dvz*duy;
                float ny = dvz*dux - dvx*duz;
                float nz = dvx*duy - dvy*dux;
                float il = ast_rsqrt(nx*nx + ny*ny + nz*nz + 1e-12f);
                N[vi*3 + 0] = nx*il;
                N[vi*3 + 1] = ny*il;
                N[vi*3 + 2] = nz*il;
                U[vi*2 + 0] = s->rest[id][0]*0.4f;
                U[vi*2 + 1] = s->rest[id][1]*0.4f;
            }
        }
    }
    clothMesh[m][c].vertexCount = n*SAIL_N;
    clothMesh[m][c].triangleCount = n*(SAIL_COLS - 1)*(SAIL_ROWS - 1)*2;
}

static void clothInitMeshes(void)
{
    for (int m = 0; m < 2; m++)
    {
        for (int c = 0; c < 2; c++)
        {
            float mn[3] = { 1e9f, 1e9f, 1e9f }, mxv[3] = { -1e9f, -1e9f, -1e9f };
            for (int sI = 0; sI < clothSailCount; sI++)
            {
                const ClothSail *s = &clothSails[sI];
                if ((s->model != m) || (s->red != c)) continue;
                for (int id = 0; id < SAIL_N; id++)
                    for (int k = 0; k < 3; k++)
                    {
                        float v = s->rest[id][k];
                        if (v < mn[k]) mn[k] = v;
                        if (v > mxv[k]) mxv[k] = v;
                    }
            }
            for (int k = 0; k < 3; k++)
                clothCenter[m][c][k] = (mn[k] <= mxv[k])? (mn[k] + mxv[k])*0.5f : 0.0f;
        }
    }
    for (int c = 0; c < 2; c++)
    {
        clothMeshMat[c] = LoadMaterialDefault();
        clothMeshMat[c].maps[MATERIAL_MAP_DIFFUSE].texture.id = texDetail.id;
        clothMeshMat[c].maps[MATERIAL_MAP_DIFFUSE].color = clothMat[c].ambient;
    }
    for (int m = 0; m < 2; m++)
    {
        for (int c = 0; c < 2; c++)
        {
            Mesh *mesh = &clothMesh[m][c];
            memset(mesh, 0, sizeof(Mesh));
            mesh->vertices = clothVerts[m][c];
            mesh->normals = clothNorms[m][c];
            mesh->texcoords = clothUVs[m][c];
            mesh->indices = clothIdx[m][c];
            int ic = 0;
            for (int k = 0; k < clothCount[m][c]; k++)
            {
                int base = k*SAIL_N;
                for (int j = 0; j < SAIL_ROWS - 1; j++)
                {
                    for (int i = 0; i < SAIL_COLS - 1; i++)
                    {
                        int a = base + j*SAIL_COLS + i;
                        int b = a + 1;
                        int cc = a + SAIL_COLS;
                        int d = cc + 1;
                        clothIdx[m][c][ic++] = (unsigned short)a;
                        clothIdx[m][c][ic++] = (unsigned short)cc;
                        clothIdx[m][c][ic++] = (unsigned short)b;
                        clothIdx[m][c][ic++] = (unsigned short)b;
                        clothIdx[m][c][ic++] = (unsigned short)cc;
                        clothIdx[m][c][ic++] = (unsigned short)d;
                    }
                }
            }
            mesh->vertexCount = clothCount[m][c]*SAIL_N;
            mesh->triangleCount = ic/3;
            if (clothCount[m][c] > 0) clothFillMesh(m, c);
        }
    }
}

static int clothDirty = 1;
static float clothAccDt;

static void clothUpdate(float t, float dt)
{
    if ((clothSailCount <= 0) || (dt <= 0.0f)) return;
    clothAccDt += dt;
    if (clothAccDt < 0.024f) return;
    dt = clothAccDt;
    clothAccDt = 0.0f;
    if (dt > 0.04f) dt = 0.04f;
    clothDirty = 1;
    float dt2 = dt*dt;
    for (int sI = 0; sI < clothSailCount; sI++)
    {
        ClothSail *s = &clothSails[sI];
        float sw1, cw1, sw2, cw2, sga, cga, sg1, cg1, sg2, cg2;
        ast_sincos(t*1.35f + s->phase, &sw1, &cw1);
        ast_sincos(t*3.3f + s->phase*2.1f, &sw2, &cw2);
        ast_sincos(t*4.3f + s->phase, &sga, &cga);
        ast_sincos(t*2.2f + s->phase*1.3f, &sg1, &cg1);
        ast_sincos(t*2.7f + s->phase*0.7f, &sg2, &cg2);
        (void)cw1; (void)cw2; (void)cg1; (void)cg2;
        float wind = 7.5f + 2.6f*sw1 + 1.2f*sw2;
        float ax0 = 1.6f*sg1;
        float ay0 = -0.7f + 0.8f*sg2;
        for (int id = 0; id < SAIL_N; id++)
        {
            if (s->pinMask & (1u << id))
            {
                s->pos[id][0] = s->rest[id][0];
                s->pos[id][1] = s->rest[id][1];
                s->pos[id][2] = s->rest[id][2];
                s->prev[id][0] = s->rest[id][0];
                s->prev[id][1] = s->rest[id][1];
                s->prev[id][2] = s->rest[id][2];
                continue;
            }
            float px = s->pos[id][0], py = s->pos[id][1], pz = s->pos[id][2];
            float qx = s->prev[id][0], qy = s->prev[id][1], qz = s->prev[id][2];
            float gust = 0.75f + 0.25f*(sga*s->gcos[id] + cga*s->gsin[id]);
            float nx = px + (px - qx)*0.965f + ax0*gust*dt2;
            float ny = py + (py - qy)*0.965f + ay0*gust*dt2;
            float nz = pz + (pz - qz)*0.965f + wind*gust*dt2;
            if (nx > s->rest[id][0] + 1.2f) nx = s->rest[id][0] + 1.2f;
            else if (nx < s->rest[id][0] - 0.8f) nx = s->rest[id][0] - 0.8f;
            if (ny > s->rest[id][1] + 0.8f) ny = s->rest[id][1] + 0.8f;
            else if (ny < s->rest[id][1] - 1.0f) ny = s->rest[id][1] - 1.0f;
            if (nz > s->rest[id][2] + 1.6f) nz = s->rest[id][2] + 1.6f;
            else if (nz < s->rest[id][2] - 1.4f) nz = s->rest[id][2] - 1.4f;
            s->prev[id][0] = px; s->prev[id][1] = py; s->prev[id][2] = pz;
            s->pos[id][0] = nx;  s->pos[id][1] = ny;  s->pos[id][2] = nz;
        }
        for (int it = 0; it < 1; it++)
        {
            for (int e = 0; e < s->nEdges; e++)
            {
                int a = s->ea[e], b = s->eb[e];
                int pa = (int)((s->pinMask >> a) & 1u);
                int pb = (int)((s->pinMask >> b) & 1u);
                if (pa && pb) continue;
                float dx = s->pos[a][0] - s->pos[b][0];
                float dy = s->pos[a][1] - s->pos[b][1];
                float dz = s->pos[a][2] - s->pos[b][2];
                float d2 = dx*dx + dy*dy + dz*dz;
                if (d2 < 1e-8f) continue;
                float inv = ast_rsqrt(d2);
                float corr = 1.0f - s->elen[e]*inv;
                if (pa)
                {
                    s->pos[b][0] += dx*corr; s->pos[b][1] += dy*corr; s->pos[b][2] += dz*corr;
                }
                else if (pb)
                {
                    s->pos[a][0] -= dx*corr; s->pos[a][1] -= dy*corr; s->pos[a][2] -= dz*corr;
                }
                else
                {
                    float h = corr*0.5f;
                    s->pos[a][0] -= dx*h; s->pos[a][1] -= dy*h; s->pos[a][2] -= dz*h;
                    s->pos[b][0] += dx*h; s->pos[b][1] += dy*h; s->pos[b][2] += dz*h;
                }
            }
        }
    }
}

static void clothFillAllMeshes(void)
{
    for (int m = 0; m < 2; m++)
        for (int c = 0; c < 2; c++)
        {
            if (clothCount[m][c] <= 0) continue;
            clothFillMesh(m, c);
            rlpspBakedUpdate(&clothMesh[m][c]);
        }
}

static void drawClothSails(void)
{
    if (clothSailCount <= 0) return;
    if (clothDirty)
    {
        clothFillAllMeshes();
        clothDirty = 0;
    }
    for (int c = 0; c < 2; c++)
    {
        if ((clothCount[0][c] + clothCount[1][c]) <= 0) continue;
        clothMeshMat[c].maps[MATERIAL_MAP_DIFFUSE].color = clothMat[c].ambient;
        clothMeshMat[c].maps[MATERIAL_MAP_DIFFUSE].texture.id = texDetail.id;
        rlpspMaterial(GE_RGBA(clothMat[c].ambient.r, clothMat[c].ambient.g, clothMat[c].ambient.b, 255),
                      GE_RGBA(clothMat[c].diffuse.r, clothMat[c].diffuse.g, clothMat[c].diffuse.b, 255),
                      GE_RGBA(clothMat[c].spec.r, clothMat[c].spec.g, clothMat[c].spec.b, 255),
                      GE_RGBA(clothMat[c].emissive.r, clothMat[c].emissive.g, clothMat[c].emissive.b, 255),
                      clothMat[c].shininess);
        for (int m = 0; m < 2; m++)
        {
            if (clothCount[m][c] <= 0) continue;
            const Matrix *xf = (m == 0)? galleonXf : sloopXf;
            int n = (m == 0)? galleonN : sloopN;
            Matrix tmp[SHIP_N];
            if (n > SHIP_N) n = SHIP_N;
            for (int k = 0; k < n; k++)
                tmp[k] = MatrixMultiply(MatrixTranslate(clothCenter[m][c][0], clothCenter[m][c][1],
                                                        clothCenter[m][c][2]), xf[k]);
            if (n > 0) DrawMeshInstanced(clothMesh[m][c], clothMeshMat[c], tmp, n);
        }
    }
}

/* ------------------------------------------------------------------------------------------
 * Dynamic pirate flags (textured, rippling) - updated and drawn per ship
 * ---------------------------------------------------------------------------------------- */

#define FLAG_COLS 7
#define FLAG_ROWS 3
#define FLAG_N (FLAG_COLS*FLAG_ROWS)
#define FLAG_I ((FLAG_COLS - 1)*(FLAG_ROWS - 1)*6)

static float flagVerts[FLAG_N*3];
static float flagNorms[FLAG_N*3];
static float flagUV[FLAG_N*2];
static unsigned short flagIdx[FLAG_I];
static Mesh flagMesh;
static Material flagMat;

static void flagInit(void)
{
    int k = 0;
    for (int r = 0; r < FLAG_ROWS; r++)
    {
        for (int c = 0; c < FLAG_COLS; c++)
        {
            int i = r*FLAG_COLS + c;
            flagUV[i*2 + 0] = (float)c/(float)(FLAG_COLS - 1);
            flagUV[i*2 + 1] = (float)r/(float)(FLAG_ROWS - 1);
            flagNorms[i*3 + 0] = 0.0f;
            flagNorms[i*3 + 1] = 0.0f;
            flagNorms[i*3 + 2] = 1.0f;
        }
    }
    for (int r = 0; r < FLAG_ROWS - 1; r++)
    {
        for (int c = 0; c < FLAG_COLS - 1; c++)
        {
            int a = r*FLAG_COLS + c;
            int b = a + 1;
            int d = a + FLAG_COLS;
            int e = d + 1;
            flagIdx[k++] = (unsigned short)a;
            flagIdx[k++] = (unsigned short)d;
            flagIdx[k++] = (unsigned short)b;
            flagIdx[k++] = (unsigned short)b;
            flagIdx[k++] = (unsigned short)d;
            flagIdx[k++] = (unsigned short)e;
        }
    }
    memset(&flagMesh, 0, sizeof(flagMesh));
    flagMesh.vertexCount = FLAG_N;
    flagMesh.triangleCount = FLAG_I/3;
    flagMesh.vertices = flagVerts;
    flagMesh.animVertices = flagVerts;
    flagMesh.normals = flagNorms;
    flagMesh.animNormals = flagNorms;
    flagMesh.texcoords = flagUV;
    flagMesh.indices = flagIdx;

    flagMat = LoadMaterialDefault();
    flagMat.maps[MATERIAL_MAP_DIFFUSE].texture.id = texFlag.id;
    flagMat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 255 };
}

static void flagUpdate(float t, float phase)
{
    for (int r = 0; r < FLAG_ROWS; r++)
    {
        float v = (float)r/(float)(FLAG_ROWS - 1);
        for (int c = 0; c < FLAG_COLS; c++)
        {
            float u = (float)c/(float)(FLAG_COLS - 1);
            int i = r*FLAG_COLS + c;
            float amp = 0.08f + 0.85f*u;
            float s1, c1, s2, c2;
            ast_sincos(u*5.4f - t*7.2f + phase, &s1, &c1);
            ast_sincos(v*2.6f + u*3.8f - t*5.4f + phase*1.7f, &s2, &c2);
            flagVerts[i*3 + 0] = 0.17f*s1*amp + 0.05f*s2;
            flagVerts[i*3 + 1] = 0.0f - v*1.55f - 0.12f*u*u;
            flagVerts[i*3 + 2] = 0.0f - u*2.25f + 0.08f*c1*amp;
        }
    }
}

/* ------------------------------------------------------------------------------------------
 * FX: cannons, smoke, flashes, foam wake
 * ---------------------------------------------------------------------------------------- */

#define FX_MAX 192
typedef enum { FX_SMOKE = 0, FX_FLASH = 1 } FxType;

typedef struct {
    int active;
    int type;
    Vector3 pos;
    Vector3 vel;
    float age, life;
    float size0, size1;
    float rot, rotVel;
    Color color;
} Fx;

static Fx fx[FX_MAX];
static int fxCount;

static void fxSpawn(int type, Vector3 pos, Vector3 vel, float life, float size0, float size1, Color color)
{
    for (int i = 0; i < FX_MAX; i++)
    {
        if (fx[i].active) continue;
        Fx *p = &fx[i];
        memset(p, 0, sizeof(*p));
        p->active = 1;
        p->type = type;
        p->pos = pos;
        p->vel = vel;
        p->age = 0.0f;
        p->life = life;
        p->size0 = size0;
        p->size1 = size1;
        p->color = color;
        p->rot = hf((unsigned)i, 31)*6.283f;
        p->rotVel = (hf((unsigned)i, 32) - 0.5f)*0.8f;
        if (i >= fxCount) fxCount = i + 1;
        return;
    }
}

static void fxUpdate(float dt)
{
    for (int i = 0; i < fxCount; i++)
    {
        Fx *p = &fx[i];
        if (!p->active) continue;
        p->age += dt;
        if (p->age >= p->life) { p->active = 0; continue; }
        p->pos.x += p->vel.x*dt;
        p->pos.y += p->vel.y*dt;
        p->pos.z += p->vel.z*dt;
        if (p->type == FX_SMOKE)
        {
            p->vel.x *= 0.985f;
            p->vel.z *= 0.985f;
            p->vel.y = p->vel.y*0.985f + 0.35f*dt;
        }
        p->rot += p->rotVel*dt;
    }
}

/* ------------------------------------------------------------------------------------------
 * Procedural audio: ocean surf + wind + cannon booms on the ME stream
 * ---------------------------------------------------------------------------------------- */

static int16_t sinTab[256];

static void initAudioTables(void)
{
    for (int i = 0; i < 256; i++)
        sinTab[i] = (int16_t)(sinf(6.2831853f*(float)i/256.0f)*32767.0f);
}

#if AUDIO_ENABLE
static int16_t audioBuf[AUDIO_BUF];
static unsigned int audioSeed = 0x9e3779b9u;
static int32_t surfLp1, surfLp2, surfLow;
static int32_t windLp, boomLp;
static uint32_t surfPh, swellPh, windPh, windPh2, boomPh, boomPh2;
static int32_t boomEnvL, boomEnv2;
static int pendingBooms, boomGap;
static int pendingThunder;
static int32_t thunderLp1, thunderLp2, thunderEnv;
static uint32_t thunSubPh;

#define AUDIO_PHASE_INC(f) ((uint32_t)((f)*(4294967296.0f/(float)AUDIO_RATE)))
#define AUDIO_MULQ(a, b) (((int32_t)(a)*(int32_t)(b)) >> 15)

static inline int16_t audioSin(uint32_t ph)
{
    return sinTab[(ph >> 24) & 255u];
}

static void audioTriggerCannon(void)
{
    pendingBooms += 2;
}

static void audioTriggerThunder(void)
{
    pendingThunder = 1;
}

// Fixed-point Q15 mixer: integer filters/oscillators keep the soft-float CPU out of the
// inner loop, which measured ~6.9 ms per 4096-sample buffer as floats against <1 ms here.
static void fillAudioBuffer(void)
{
    const uint32_t incSurf = AUDIO_PHASE_INC(0.13f);
    const uint32_t incSwell = AUDIO_PHASE_INC(0.62f);
    const uint32_t incWind = AUDIO_PHASE_INC(0.07f);
    const uint32_t incWind2 = AUDIO_PHASE_INC(0.19f);
    const uint32_t incHz = AUDIO_PHASE_INC(1.0f);
    const int gapSamples = (int)(0.13f*(float)AUDIO_RATE);
    const int32_t stq = gAudioStormQ15;
    const int32_t windGain = 9500 + ((stq * 3200) >> 15);
    const int32_t rainGain = (stq * 3200) >> 15;

    for (int i = 0; i < AUDIO_BUF; i++)
    {
        audioSeed = audioSeed*1664525u + 1013904223u;
        int32_t w = (int32_t)(audioSeed >> 16) - 32768;

        // surf: two lowpass bands + slow low band, modulated by two table oscillators
        surfLp1 += (w - surfLp1) >> 7;
        surfLp2 += (w - surfLp2) >> 5;
        surfLow += (w - surfLow) >> 10;
        surfPh += incSurf;
        swellPh += incSwell;
        int32_t sw = 14746 + ((10813*audioSin(surfPh)) >> 15)
                           + ((5243*audioSin(swellPh + (57u << 24))) >> 15);
        int32_t s = (surfLp1 >> 3) + (surfLp2 >> 2) + (surfLp2 >> 4)
                  + (surfLow >> 1) + (surfLow >> 2);
        s = AUDIO_MULQ(s, sw);
        s -= s >> 5;

        // wind: slow whoosh from high-passed noise
        windLp += (w - windLp) >> 8;
        int32_t hp = w - windLp;
        windPh += incWind;
        windPh2 += incWind2;
        int32_t wm = 14746 + ((11469*audioSin(windPh)) >> 15)
                           + ((6554*audioSin(windPh2)) >> 15);
        int32_t wind = AUDIO_MULQ(hp >> 1, wm) << 1;
        wind = (wind * 44) >> 8;

        // rain hiss: high-passed noise scaled by the storm level (32-bit product fits)
        int32_t rain = (rainGain > 0)? ((hp * rainGain) >> 15) : 0;

        // cannons: two staggered low booms
        if ((pendingBooms > 0) && (boomGap <= 0))
        {
            if (boomEnvL < 1000) { boomEnvL = 32768; boomPh = 0; boomLp = 0; }
            else if (boomEnv2 < 1000) { boomEnv2 = 32768; boomPh2 = 0; }
            pendingBooms--;
            boomGap = gapSamples;
        }
        if (boomGap > 0) boomGap--;

        int32_t boom = 0;
        if (boomEnvL > 32)
        {
            uint32_t freq = 46u + ((uint32_t)((42*boomEnvL) >> 15));
            boomPh += incHz*freq;
            boomLp += (w - boomLp) >> 4;
            int32_t term = ((audioSin(boomPh)*3) >> 2) + boomLp + (boomLp >> 3);
            boom += AUDIO_MULQ(term, boomEnvL);
            boomEnvL -= (boomEnvL >> 13) + (boomEnvL >> 14);
        }
        if (boomEnv2 > 32)
        {
            uint32_t freq = 40u + ((uint32_t)((38*boomEnv2) >> 15));
            boomPh2 += incHz*freq;
            int32_t osc = (audioSin(boomPh2)*563) >> 10;
            boom += AUDIO_MULQ(osc, boomEnv2);
            boomEnv2 -= boomEnv2 >> 13;
        }

        // thunder: low-passed rumble with a decaying sub oscillator, long tail
        if ((pendingThunder > 0) && (thunderEnv < 400))
        {
            pendingThunder = 0;
            thunderEnv = 32768;
            thunderLp1 = 0;
            thunderLp2 = 0;
            thunSubPh = 0;
        }
        int32_t thun = 0;
        if (thunderEnv > 24)
        {
            static int32_t thunderHold;
            if ((i & 3) == 0)
            {
                thunderLp1 += (w - thunderLp1) >> 3;
                thunderLp2 += (thunderLp1 - thunderLp2) >> 4;
                uint32_t freq = 26u + (uint32_t)((34 * thunderEnv) >> 15);
                thunSubPh += (incHz*freq) << 2;
                int32_t term = ((audioSin(thunSubPh)*2) >> 2) + thunderLp2 + (thunderLp2 >> 2);
                thunderHold = AUDIO_MULQ(term, thunderEnv);
                thunderEnv -= (thunderEnv >> 7) + (thunderEnv >> 8);
            }
            thun = thunderHold;
        }

        int32_t v = ((s * 17000) >> 15) + ((wind * windGain) >> 15) + ((boom * 31130) >> 15)
                  + ((rain * 9000) >> 15) + ((thun * 12000) >> 15);
        if (v > 32000) v = 32000;
        if (v < -32000) v = -32000;
        audioBuf[i] = (int16_t)v;
    }
}
#else
static void audioTriggerCannon(void) { }
static void audioTriggerThunder(void) { }
#endif

/* ------------------------------------------------------------------------------------------
 * Weather: deterministic 22 s cycle (calm sunset -> build -> storm -> clear), lightning
 * strikes with thunder, and a scrolled two/three layer rain overlay.
 * ---------------------------------------------------------------------------------------- */

static float gWeatherPrevT = -1.0f;
static float gBoltAge = 99.0f;
static float gThunderDelay = 0.0f;
static int gThunderPending = 0;

static void weatherUpdate(float t, float dt)
{
    float phase = fmodf(t, 22.0f);
    if (phase < 0.0f) phase += 22.0f;
    int cycle = (int)(t/22.0f);
    if (cycle < 0) cycle = 0;
    float s = smoothf(1.5f, 4.5f, phase) * (1.0f - smoothf(11.5f, 15.0f, phase));
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    gStorm = s;

    static const float strikePh[5] = { 5.2f, 6.45f, 7.9f, 9.3f, 10.7f };
    float cycleBase = (float)cycle * 22.0f;
    if (gWeatherPrevT < 0.0f) gWeatherPrevT = t;
    for (int k = 0; k < 5; k++)
    {
        float ts = strikePh[k] + 0.35f*hf((unsigned)(cycle*5 + k), 17u);
        float absT = cycleBase + ts;
        if ((gWeatherPrevT < absT) && (t >= absT))
        {
            gFlash = 1.0f;
            gBoltAge = 0.0f;
            gBoltX = 55.0f + 370.0f*hf((unsigned)(cycle*31 + k), 3u);
            gBoltSeed = cycle*97 + k*13 + 7;
            gBoltNew = 1;
            gThunderPending = 1;
            gThunderDelay = 0.12f + 0.55f*hf((unsigned)(cycle*7 + k), 43u);
        }
    }
    gWeatherPrevT = t;

    if (gFlash > 0.0f)
    {
        gFlash -= dt*6.5f;
        if (gFlash < 0.0f) gFlash = 0.0f;
    }
    if (gBoltAge < 0.20f)
    {
        float prev = gBoltAge;
        gBoltAge += dt;
        if ((prev < 0.075f) && (gBoltAge >= 0.075f) && (gBoltAge > dt)) gFlash = 0.70f;
    }
    gBoltAlpha = (gBoltAge < 0.13f)? (1.0f - gBoltAge/0.13f) : 0.0f;

    if (gThunderPending)
    {
        gThunderDelay -= dt;
        if (gThunderDelay <= 0.0f)
        {
            gThunderPending = 0;
            audioTriggerThunder();
        }
    }
    gAudioStormQ15 = (int)(gStorm*32768.0f);
}

// Raymarch a stripe of the storm cloud plate (CLD_TH rows over 6 frames = 10 Hz) and
// upload the finished plate. Fixed-point march with bilinear 2D density lookups; camera
// basis and drift snapshot once per cycle so rows of a plate agree.
static int cloudRow = CLD_TH;
static int cloudCycle = 0;
static float cFwd[3], cRight[3], cUp[3], cCam[3];
static float cTime, cStorm;
static int32_t cDriftX, cDriftZ;

static void cloudUpdatePlate(const Camera *cam, float t)
{
#if defined(NO_WEATHER)
    (void)cam; (void)t;
    return;
#else
    if (gStorm <= 0.15f) { cloudRow = CLD_TH; return; }
    if (texStormClouds.id == 0) return;

    if (cloudRow >= CLD_TH)
    {
        cloudRow = 0;
        cloudCycle++;
        cTime = t;
        cStorm = gStorm;
        float fx = cam->target.x - cam->position.x;
        float fy = cam->target.y - cam->position.y;
        float fz = cam->target.z - cam->position.z;
        float fl = fx*fx + fy*fy + fz*fz;
        if (fl < 1e-8f) { fx = 0.0f; fy = 0.0f; fz = 1.0f; }
        else { fl = 1.0f/sqrtf(fl); fx *= fl; fy *= fl; fz *= fl; }
        float rx = fz, ry = 0.0f, rz = -fx;
        float rl = sqrtf(rx*rx + rz*rz);
        if (rl < 1e-6f) { rx = 1.0f; rz = 0.0f; }
        else { rx /= rl; rz /= rl; }
        float ux = ry*rz - rz*fy;
        float uy = rz*fx - rx*fz;
        float uz = rx*fy - ry*fx;
        // verify screen handedness once against the live projection
        Vector3 base = { cam->position.x + fx*20.0f, cam->position.y + fy*20.0f, cam->position.z + fz*20.0f };
        Vector2 p0 = GetWorldToScreen(base, *cam);
        Vector2 pr = GetWorldToScreen((Vector3){ base.x + rx*5.0f, base.y + ry*5.0f, base.z + rz*5.0f }, *cam);
        Vector2 pu = GetWorldToScreen((Vector3){ base.x + ux*5.0f, base.y + uy*5.0f, base.z + uz*5.0f }, *cam);
        if (pr.x < p0.x) { rx = -rx; ry = -ry; rz = -rz; }
        if (pu.y > p0.y) { ux = -ux; uy = -uy; uz = -uz; }
        cFwd[0] = fx; cFwd[1] = fy; cFwd[2] = fz;
        cRight[0] = rx; cRight[1] = ry; cRight[2] = rz;
        cUp[0] = ux; cUp[1] = uy; cUp[2] = uz;
        cCam[0] = cam->position.x; cCam[1] = cam->position.y; cCam[2] = cam->position.z;
        float wind = 3.0f + 3.5f*cStorm;
        cDriftX = (int32_t)(cTime*wind*256.0f);
        cDriftZ = (int32_t)(cTime*wind*0.35f*256.0f);
    }

    static const unsigned char prof[CLD_STEPS] = { 20, 185, 255, 255, 200, 55 };
    const float tanY = 0.4663f;
    const float tanX = 0.8229f;
    const int thresh = (int)(202.0f - 112.0f*cStorm);
    int rowsEnd = cloudRow + 2;
    if (rowsEnd > CLD_TH) rowsEnd = CLD_TH;
    for (int iy = cloudRow; iy < rowsEnd; iy++)
    {
        float sy = ((float)iy + 0.5f)/(float)CLD_TH*150.0f;
        float ndcY = (1.0f - 2.0f*sy/(float)VH)*tanY;
        float bx = cFwd[0] + cUp[0]*ndcY;
        float by = cFwd[1] + cUp[1]*ndcY;
        float bz = cFwd[2] + cUp[2]*ndcY;
        for (int ix = 0; ix < CLD_TW; ix++)
        {
            int o = (iy*CLD_TW + ix)*4;
            float uu = ((float)ix + 0.5f)/(float)CLD_TW;
            float ndcX = (2.0f*uu - 1.0f)*tanX;
            float dy = by + cRight[1]*ndcX;
            cloudPix[o + 0] = 0; cloudPix[o + 1] = 0; cloudPix[o + 2] = 0; cloudPix[o + 3] = 0;
            if (dy <= 0.03f) continue;
            float dx = bx + cRight[0]*ndcX;
            float dz = bz + cRight[2]*ndcX;
            float t0 = (CLD_BASE - cCam[1])/dy;
            float t1 = (CLD_TOP - cCam[1])/dy;
            if (t0 < 25.0f) t0 = 25.0f;
            if (t1 > 600.0f) t1 = 600.0f;
            if (t1 <= t0 + 4.0f) continue;
            float dt = (t1 - t0)/(float)CLD_STEPS;
            int32_t qx = (int32_t)((cCam[0] + dx*t0)*256.0f);
            int32_t qy = (int32_t)((cCam[1] + dy*t0)*256.0f);
            int32_t qz = (int32_t)((cCam[2] + dz*t0)*256.0f);
            int32_t sx = (int32_t)(dx*dt*256.0f);
            int32_t sy2 = (int32_t)(dy*dt*256.0f);
            int32_t sz = (int32_t)(dz*dt*256.0f);
            int32_t A = 0, R = 0, G = 0, B = 0, T = 255;
            for (int st = 0; st < CLD_STEPS; st++)
            {
                int32_t nxp = qx + cDriftX;
                int32_t nzp = qz + cDriftZ;
                int gx = (nxp >> 10) & 63;
                int gz = (nzp >> 10) & 63;
                int fx2 = (nxp >> 2) & 255;
                int fz2 = (nzp >> 2) & 255;
                int gx1 = (gx + 1) & 63;
                int gz1 = (gz + 1) & 63;
                int v00 = cloudDens[(gz << 6) | gx];
                int v10 = cloudDens[(gz << 6) | gx1];
                int v01 = cloudDens[(gz1 << 6) | gx];
                int v11 = cloudDens[(gz1 << 6) | gx1];
                int vt = v00 + (((v10 - v00)*fx2) >> 8);
                int vb = v01 + (((v11 - v01)*fx2) >> 8);
                int val = vt + (((vb - vt)*fz2) >> 8);
                int ds = (val*prof[st]) >> 8;
                int dd = ds - thresh;
                if (dd > 0)
                {
                    if (dd > 96) dd = 96;
                    int add = (T*dd*7) >> 10;
                    if (add > T) add = T;
                    if (add > 0)
                    {
                        int lum = 46 + ((ds*112) >> 8);
                        int cr = (lum*214) >> 8;
                        int cg = (lum*232) >> 8;
                        int cb = lum;
                        if (cb > 255) cb = 255;
                        R += (add*cr) >> 8;
                        G += (add*cg) >> 8;
                        B += (add*cb) >> 8;
                        A += add;
                        T -= add;
                        if (T < 6) break;
                    }
                }
                qx += sx; qy += sy2; qz += sz;
            }
            if (A > 4)
            {
                int r = (R*256)/A, g = (G*256)/A, b = (B*256)/A;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                cloudPix[o + 0] = (unsigned char)r;
                cloudPix[o + 1] = (unsigned char)g;
                cloudPix[o + 2] = (unsigned char)b;
                cloudPix[o + 3] = (unsigned char)A;
            }
        }
    }
    cloudRow = rowsEnd;
    if (cloudRow >= CLD_TH)
    {
        UpdateTexture(texStormClouds, cloudPix);
        cloudRow = CLD_TH;
    }
#endif
}

// Fractal lightning: each strike is generated once (recursive midpoint-displacement main
// channel with recursive child forks, amplitudes shrinking with depth), cached as line
// segments, then drawn for its short flash lifetime with additive batched GL_LINES
// (blue glow pass + white-blue core). Cheap per frame: only cached segment endpoints are
// re-emitted, no per-frame recursion or trig.
#define BOLT_MAX_SEG 160
typedef struct { float x0, y0, x1, y1; unsigned char bright; } BoltSeg;
static BoltSeg boltSegs[BOLT_MAX_SEG];
static int boltSegCount;
static unsigned int boltRng;

static float boltRand(void)
{
    boltRng = boltRng*1664525u + 1013904223u;
    return (float)((boltRng >> 9) & 0x7FFF)*(2.0f/32767.0f) - 1.0f;
}

static void boltEmit(float x0, float y0, float x1, float y1, int depth, float disp,
                     unsigned char bright, int forks)
{
    if (boltSegCount >= BOLT_MAX_SEG) return;
    if (depth <= 0)
    {
        BoltSeg *sg = &boltSegs[boltSegCount++];
        sg->x0 = x0; sg->y0 = y0; sg->x1 = x1; sg->y1 = y1;
        sg->bright = bright;
        return;
    }
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx*dx + dy*dy;
    float inv = ast_rsqrt(len2 + 1e-3f);
    float len = len2*inv;
    float nx = -dy*inv, ny = dx*inv;
    float off = boltRand()*disp;
    float mx = (x0 + x1)*0.5f + nx*off;
    float my = (y0 + y1)*0.5f + ny*off;
    if (mx < 6.0f) mx = 6.0f;
    if (mx > (float)VW - 6.0f) mx = (float)VW - 6.0f;
    if (my < -6.0f) my = -6.0f;
    if (my > (float)VH - 6.0f) my = (float)VH - 6.0f;
    boltEmit(x0, y0, mx, my, depth - 1, disp*0.52f, bright, forks);
    boltEmit(mx, my, x1, y1, depth - 1, disp*0.52f, bright, forks);
    if ((forks > 0) && (depth >= 2) && (boltRand() > 0.30f))
    {
        float sgn = (boltRand() >= 0.0f)? 1.0f : -1.0f;
        float bx = nx*sgn*0.85f + dx*inv*0.25f;
        float by = ny*sgn*0.85f + dy*inv*0.25f + 0.55f;
        float bl = bx*bx + by*by;
        float binv = ast_rsqrt(bl + 1e-4f);
        bx *= binv; by *= binv;
        float blen = len*(0.55f + 0.35f*(boltRand()*0.5f + 0.5f));
        float ex = mx + bx*blen;
        float ey = my + by*blen;
        if (ey > (float)VH - 4.0f) ey = (float)VH - 4.0f;
        if (ex < 6.0f) ex = 6.0f;
        if (ex > (float)VW - 6.0f) ex = (float)VW - 6.0f;
        unsigned char b2 = (unsigned char)((bright*72)/100);
        if (b2 < 50) b2 = 50;
        boltEmit(mx, my, ex, ey, (depth > 2)? 2 : 1, blen*0.26f, b2, forks - 1);
    }
}

static void boltGenerate(int hy)
{
    boltSegCount = 0;
    boltRng = (unsigned int)gBoltSeed*2654435761u + 0x9e3779b9u;
    float topY = -10.0f;
    float endY = (float)hy + 6.0f;
    if (endY < 40.0f) endY = 40.0f;
    float endX = gBoltX + 0.35f*boltRand()*140.0f;
    if (endX < 36.0f) endX = 36.0f;
    if (endX > (float)VW - 36.0f) endX = (float)VW - 36.0f;
    boltEmit(gBoltX, topY, endX, endY, 5, 36.0f, 255, 2);
}

static void drawLightningBolt(int hy)
{
    if (gBoltNew)
    {
        boltGenerate(hy);
        gBoltNew = 0;
    }
    if ((gBoltAlpha <= 0.01f) || (boltSegCount <= 0)) return;
    const Color core = { 228, 238, 255, 0 };
    const Color glow = { 110, 140, 215, 0 };
    BeginBlendMode(BLEND_ADDITIVE);
    rlBegin(RL_LINES);
    for (int i = 0; i < boltSegCount; i++)
    {
        const BoltSeg *sg = &boltSegs[i];
        int ba = (int)((float)sg->bright*gBoltAlpha + 0.5f);
        if (ba <= 3) continue;
        if (sg->bright > 150)
        {
            int ga = (int)((float)ba*0.38f);
            rlColor4ub(glow.r, glow.g, glow.b, (unsigned char)ga);
            rlVertex2f(sg->x0 - 2.0f, sg->y0); rlVertex2f(sg->x1 - 2.0f, sg->y1);
            rlVertex2f(sg->x0 + 2.0f, sg->y0); rlVertex2f(sg->x1 + 2.0f, sg->y1);
        }
        rlColor4ub(core.r, core.g, core.b, (unsigned char)ba);
        rlVertex2f(sg->x0, sg->y0); rlVertex2f(sg->x1, sg->y1);
        if (sg->bright > 150)
        {
            rlVertex2f(sg->x0 - 1.0f, sg->y0); rlVertex2f(sg->x1 - 1.0f, sg->y1);
            rlVertex2f(sg->x0 + 1.0f, sg->y0); rlVertex2f(sg->x1 + 1.0f, sg->y1);
        }
    }
    rlEnd();
    EndBlendMode();
}

#define RAIN_N 64
static float rainX[RAIN_N], rainY[RAIN_N], rainSpd[RAIN_N], rainDX[RAIN_N], rainDY[RAIN_N], rainA[RAIN_N];
static int rainInit = 0;

static void drawWeatherOverlay(float t, float dt)
{
#if defined(NO_WEATHER)
    (void)t; (void)dt;
    return;
#else
    (void)t;
    if (gStorm <= 0.02f) return;
    if (!rainInit)
    {
        rainInit = 1;
        for (int i = 0; i < RAIN_N; i++)
        {
            rainX[i] = -10.0f + hf((unsigned)i, 201u)*(float)(VW + 20);
            rainY[i] = -12.0f + hf((unsigned)i, 203u)*(float)(VH + 24);
            rainSpd[i] = 430.0f + 330.0f*hf((unsigned)i, 207u);
            float len = 8.0f + 10.0f*hf((unsigned)i, 211u);
            rainDX[i] = len*(-0.22f);
            rainDY[i] = len;
            rainA[i] = 70.0f + 100.0f*hf((unsigned)i, 213u);
        }
    }
    float sp = gStorm;
    for (int i = 0; i < RAIN_N; i++)
    {
        float dy = rainSpd[i]*dt;
        rainY[i] += dy;
        rainX[i] += dy*(-0.22f);
        if (rainY[i] > (float)VH + 12.0f)
        {
            rainY[i] -= (float)VH + 24.0f;
            rainX[i] = -10.0f + hf((unsigned)i + 977u, (unsigned)(t*3.0f))*(float)(VW + 20);
        }
        if (rainX[i] < -10.0f) rainX[i] += (float)VW + 20.0f;
    }
    rlBegin(RL_LINES);
    for (int i = 0; i < RAIN_N; i++)
    {
        float a = rainA[i]*sp;
        if (a < 4.0f) continue;
        float x0 = rainX[i], y0 = rainY[i];
        float x1 = x0 + rainDX[i], y1 = y0 + rainDY[i];
        rlColor4ub(190, 208, 238, (unsigned char)(a + 0.5f));
        rlVertex2f(x0, y0);
        rlVertex2f(x1, y1);
    }
    rlEnd();
#endif
}

/* ------------------------------------------------------------------------------------------
 * Sky, glows, HUD
 * ---------------------------------------------------------------------------------------- */

static float gCloudScroll;

static void drawSky(const Camera *cam, float t, int *horizonY)
{
    Vector3 fwd = Vector3Subtract(cam->target, cam->position);
    fwd.y = 0.0f;
    if ((fabsf(fwd.x) + fabsf(fwd.z)) < 1e-5f) { fwd.z = 1.0f; }
    fwd = Vector3Normalize(fwd);
    Vector3 hp = Vector3Add(cam->position, Vector3Scale(fwd, 400.0f));
    Vector2 h = GetWorldToScreen(hp, *cam);
    int hy = (int)(h.y + 0.5f);
    if (hy < 0) hy = 0;
    if (hy > VH) hy = VH;
    *horizonY = hy;

    float fl = gFlash;
    Color cTop = mixc((Color){  16,  22,  62, 255 }, (Color){   8,   9,  16, 255 }, gStorm);
    Color cHi  = mixc((Color){  64,  54, 112, 255 }, (Color){  20,  24,  34, 255 }, gStorm);
    Color cMid = mixc((Color){ 158,  82, 110, 255 }, (Color){  44,  48,  60, 255 }, gStorm);
    Color cLow = mixc((Color){ 246, 132,  86, 255 }, (Color){  64,  68,  80, 255 }, gStorm);
    Color cHor = mixc((Color){ 255, 190, 118, 255 }, (Color){  86,  90, 100, 255 }, gStorm);
    if (fl > 0.0f)
    {
        int fr = (int)(62.0f*fl), fg = (int)(72.0f*fl), fb = (int)(92.0f*fl);
        cTop.r = wByte((float)cTop.r + fr); cTop.g = wByte((float)cTop.g + fg); cTop.b = wByte((float)cTop.b + fb);
        cHi.r  = wByte((float)cHi.r  + fr); cHi.g  = wByte((float)cHi.g  + fg); cHi.b  = wByte((float)cHi.b  + fb);
        cMid.r = wByte((float)cMid.r + fr); cMid.g = wByte((float)cMid.g + fg); cMid.b = wByte((float)cMid.b + fb);
        cLow.r = wByte((float)cLow.r + fr); cLow.g = wByte((float)cLow.g + fg); cLow.b = wByte((float)cLow.b + fb);
        cHor.r = wByte((float)cHor.r + fr); cHor.g = wByte((float)cHor.g + fg); cHor.b = wByte((float)cHor.b + fb);
    }

    int y1 = (int)((float)hy*0.42f);
    int y2 = (int)((float)hy*0.72f);
    int y3 = (int)((float)hy*0.88f);
    DrawRectangleGradientV(0, 0, VW, y1, cTop, cHi);
    DrawRectangleGradientV(0, y1, VW, y2 - y1, cHi, cMid);
    DrawRectangleGradientV(0, y2, VW, y3 - y2, cMid, cLow);
    DrawRectangleGradientV(0, y3, VW, hy - y3, cLow, cHor);
    {
        // Below the horizon the 3D sea covers the frame; a deep-teal backdrop sits behind
        // the transparent water so non-shallow areas read as deep ocean, not sky.
        Color cDeep = mixc((Color){ 24, 76, 98, 255 }, (Color){ 14, 22, 30, 255 }, gStorm);
        if (fl > 0.0f)
        {
            cDeep.r = wByte((float)cDeep.r + 42.0f*fl);
            cDeep.g = wByte((float)cDeep.g + 52.0f*fl);
            cDeep.b = wByte((float)cDeep.b + 68.0f*fl);
        }
        int hband = 16;
        if (hy >= VH) hband = 0;
        if ((hy + hband) > VH) hband = VH - hy;
        if (hband > 0) DrawRectangleGradientV(0, hy, VW, hband, cHor, cDeep);
        if ((VH - hy - hband) > 0) DrawRectangle(0, hy + hband, VW, VH - hy - hband, cDeep);
    }

    // drifting clouds in two layers (tileable texture, wrapped horizontally)
    gCloudScroll = t;
    float swayX = -0.022f*sinf(t*0.20f);            // gentle camera drift compensation
    float cloud2dA = 1.0f - gStorm*4.0f;
    if ((texClouds.id != 0) && (cloud2dA > 0.04f))
    {
        // One wrapped 512-wide quad per layer: the source window slides through the
        // repeating 256x64 texture, so the cost is one alpha quad per cloud deck.
        for (int layer = 0; layer < 2; layer++)
        {
            float speed = (layer == 0)? 5.0f : 8.5f;
            float h = (layer == 0)? 112.0f : 78.0f;
            float yTop = (float)hy - ((layer == 0)? 116.0f : 80.0f);
            float scroll = gCloudScroll*speed + swayX*900.0f + (float)layer*140.0f;
            float sx = fmodf(scroll, 256.0f);
            if (sx < 0.0f) sx += 256.0f;
            Color calmt = (layer == 0)? (Color){ 210, 170, 190, 120 } : (Color){ 255, 206, 170, 150 };
            Color stormt = (layer == 0)? (Color){ 44, 48, 60, 215 } : (Color){ 72, 76, 90, 230 };
            Color tint = mixc(calmt, stormt, gStorm);
            tint.a = (unsigned char)((float)tint.a*cloud2dA + 0.5f);
            if (fl > 0.0f)
            {
                tint.r = wByte((float)tint.r + 54.0f*fl);
                tint.g = wByte((float)tint.g + 62.0f*fl);
                tint.b = wByte((float)tint.b + 78.0f*fl);
            }
            Rectangle src = { sx, 0.0f, 256.0f, 64.0f };
            Rectangle dst = { -16.0f, yTop, 512.0f, h };
            DrawTexturePro(texClouds, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
        }
    }

    // raymarched storm deck plate (rows 0..150 of the sky, clipped at the horizon)
#if !defined(NO_WEATHER)
    if ((gStorm > 0.10f) && (texStormClouds.id != 0))
    {
        int skyH = (hy < 150)? hy : 150;
        if (skyH > 4)
        {
            Rectangle src = { 0.0f, 0.0f, (float)CLD_TW, (float)CLD_TH*(float)skyH/150.0f };
            Rectangle dst = { 0.0f, 0.0f, (float)VW, (float)skyH };
            float fa = (gStorm - 0.10f)*3.6f;
            if (fa > 1.0f) fa = 1.0f;
            Color tint = { 255, 255, 255, (unsigned char)(fa*255.0f + 0.5f) };
            DrawTexturePro(texStormClouds, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
        }
    }
#endif

    // sun halo + disc, projected from the world sun direction
    Vector3 sunDir = { SUN_DIR_X, SUN_DIR_Y, SUN_DIR_Z };
    sunDir = Vector3Normalize(sunDir);
    Vector3 sunWorld = Vector3Add(cam->position, Vector3Scale(sunDir, 400.0f));
    Vector2 sp = GetWorldToScreen(sunWorld, *cam);
    float sunVis = 1.0f - gStorm;
    if ((sunVis > 0.05f) && (sp.x > -160.0f) && (sp.x < (float)VW + 160.0f) && (sp.y > -160.0f) && (sp.y < (float)VH + 160.0f))
    {
        if (texGlow.id != 0)
        {
            Rectangle src = { 0.0f, 0.0f, 64.0f, 64.0f };
            BeginBlendMode(BLEND_ADDITIVE);
            DrawTexturePro(texGlow, src, (Rectangle){ sp.x - 105.0f, sp.y - 105.0f, 210.0f, 210.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 148, 70, (unsigned char)(76.0f*sunVis) });
            DrawTexturePro(texGlow, src, (Rectangle){ sp.x - 52.0f, sp.y - 52.0f, 104.0f, 104.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 196, 120, (unsigned char)(150.0f*sunVis) });
            DrawTexturePro(texGlow, src, (Rectangle){ sp.x - 26.0f, sp.y - 26.0f, 52.0f, 52.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 238, 196, (unsigned char)(230.0f*sunVis) });
            EndBlendMode();
        }
        DrawCircle((int)sp.x, (int)sp.y, 11, (Color){ 255, 244, 214, (unsigned char)(255.0f*sunVis) });
        DrawCircle((int)sp.x, (int)sp.y, 7, (Color){ 255, 252, 236, (unsigned char)(255.0f*sunVis) });
    }

    // distant birds near the horizon (shelter in the storm)
    for (int i = 0; i < ((gStorm < 0.45f)? 4 : 0); i++)
    {
        float bx = fmodf(hf((unsigned)i, 2101)*560.0f + t*(9.0f + 3.0f*hf((unsigned)i, 2102)), 560.0f) - 40.0f;
        float by = (float)hy - 34.0f - 46.0f*hf((unsigned)i, 2103) + 6.0f*sinf(t*0.8f + (float)i*1.7f);
        float flap = sinf(t*7.0f + (float)i*1.3f);
        float span = 4.0f + 2.0f*hf((unsigned)i, 2105);
        int bxI = (int)bx, byI = (int)by;
        DrawLineEx((Vector2){ (float)bxI - span, byI - flap*2.0f }, (Vector2){ (float)bxI, byI }, 1.2f, (Color){ 42, 28, 42, 200 });
        DrawLineEx((Vector2){ (float)bxI, byI }, (Vector2){ (float)bxI + span, byI - flap*2.0f }, 1.2f, (Color){ 42, 28, 42, 200 });
    }

    drawLightningBolt(hy);
}

static void drawGlowSprite(float x, float y, float radiusPx, Color color)
{
    if ((texGlow.id == 0) || (radiusPx < 0.5f)) return;
    DrawTexturePro(texGlow, (Rectangle){ 0.0f, 0.0f, 64.0f, 64.0f },
                   (Rectangle){ x - radiusPx, y - radiusPx, radiusPx*2.0f, radiusPx*2.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, color);
}

static void drawWorldGlows(const Camera *cam, float t)
{
    BeginBlendMode(BLEND_ADDITIVE);

    // Ship lanterns and the beacon / buoys.
    for (int i = 0; i < SHIP_N; i++)
    {
        const ShipDef *s = &shipDefs[i];
        if (!strcmp(s->model, "ship_far")) continue;
        float scale = s->scale;
        int isGalleon = !strcmp(s->model, "galleon");
        Vector3 local[3];
        int glows = 0;
        if (isGalleon)
        {
            local[glows++] = (Vector3){ 0.0f, 2.42f, -5.92f };
            local[glows++] = (Vector3){ 1.12f, 2.08f, 3.10f };
            local[glows++] = (Vector3){ -1.12f, 2.08f, 3.10f };
        }
        else
        {
            local[glows++] = (Vector3){ 0.0f, 1.86f, -4.06f };
        }
        for (int k = 0; k < glows; k++)
        {
            Vector3 l = Vector3Scale(local[k], scale);
            Vector3 wp = Vector3Transform(l, shipXf[i]);
            Vector2 sp = GetWorldToScreen(wp, *cam);
            if ((sp.x < -40.0f) || (sp.x > (float)VW + 40.0f) || (sp.y < -40.0f) || (sp.y > (float)VH + 40.0f)) continue;
            float dist = Vector3Distance(wp, cam->position);
            float rpx = (291.7f/dist)*(isGalleon ? 2.6f : 1.9f);
            if (rpx > 60.0f) rpx = 60.0f;
            float flick = 0.85f + 0.15f*sinf(t*5.3f + (float)i*1.9f + (float)k);
            drawGlowSprite(sp.x, sp.y, rpx*flick*1.5f, (Color){ 255, 162, 70, 42 });
            drawGlowSprite(sp.x, sp.y, rpx*flick*0.8f, (Color){ 255, 206, 128, 135 });
        }
    }

    // Island beacons.
    for (int k = 0; k < ISLAND_N; k++)
    {
        Vector3 l = { 0.60f, 8.20f, -0.80f };
        Vector3 wp = Vector3Transform(l, islandXf[k]);
        Vector2 sp = GetWorldToScreen(wp, *cam);
        if ((sp.x > -40.0f) && (sp.x < (float)VW + 40.0f) && (sp.y > -40.0f) && (sp.y < (float)VH + 40.0f))
        {
            float dist = Vector3Distance(wp, cam->position);
            float rpx = (291.7f/dist)*(1.76f*islandDef[k][2]);
            if (rpx > 48.0f) rpx = 48.0f;
            float flick = 0.88f + 0.12f*sinf(t*4.1f + (float)k);
            drawGlowSprite(sp.x, sp.y, rpx*flick*1.6f, (Color){ 255, 150, 60, 40 });
            drawGlowSprite(sp.x, sp.y, rpx*flick*0.8f, (Color){ 255, 214, 140, 130 });
        }
    }

    // Buoy lamps.
    for (int i = 0; i < BUOY_N; i++)
    {
        Vector3 l = { 0.0f, 2.02f, 0.0f };
        Vector3 wp = Vector3Transform(l, buoyXf[i]);
        Vector2 sp = GetWorldToScreen(wp, *cam);
        if ((sp.x > -40.0f) && (sp.x < (float)VW + 40.0f) && (sp.y > -40.0f) && (sp.y < (float)VH + 40.0f))
        {
            float dist = Vector3Distance(wp, cam->position);
            float rpx = (291.7f/dist)*1.5f;
            if (rpx > 40.0f) rpx = 40.0f;
            float flick = 0.8f + 0.2f*sinf(t*6.2f + (float)i*2.1f);
            drawGlowSprite(sp.x, sp.y, rpx*flick*1.5f, (Color){ 255, 140, 60, 42 });
            drawGlowSprite(sp.x, sp.y, rpx*flick*0.8f, (Color){ 255, 200, 120, 120 });
        }
    }

    // Muzzle flash bloom.
    for (int i = 0; i < fxCount; i++)
    {
        Fx *p = &fx[i];
        if (!p->active || (p->type != FX_FLASH)) continue;
        float u = p->age/p->life;
        Vector2 sp = GetWorldToScreen(p->pos, *cam);
        if ((sp.x < -80.0f) || (sp.x > (float)VW + 80.0f) || (sp.y < -80.0f) || (sp.y > (float)VH + 80.0f)) continue;
        float dist = Vector3Distance(p->pos, cam->position);
        float rpx = (291.7f/dist)*mixf(p->size0, p->size1, u)*1.4f;
        if (rpx > 130.0f) rpx = 130.0f;
        int a = (int)(235.0f*(1.0f - u));
        drawGlowSprite(sp.x, sp.y, rpx*1.5f, (Color){ 255, 130, 50, (unsigned char)(a/4) });
        drawGlowSprite(sp.x, sp.y, rpx*0.85f, (Color){ 255, 228, 168, (unsigned char)a });
    }

    EndBlendMode();
}

/* ------------------------------------------------------------------------------------------
 * HUD
 * ---------------------------------------------------------------------------------------- */

static int hudTitleId = -1;
static int hudControlsId = -1;
static int hudSubtitleId = -1;

static void hudInit(void)
{
    Font font = GetFontDefault();
    if (font.texture.id == 0) return;
    hudTitleId = PSP_TextCacheCreate(font, "PIRATE SEAS", (Vector2){ 14.0f, 10.0f }, 22.0f, 2.5f,
                                     (Color){ 255, 232, 188, 255 });
    hudSubtitleId = PSP_TextCacheCreate(font, "OPEN SEA  ·  DUSK RUN", (Vector2){ 15.5f, 36.0f }, 10.0f, 1.5f,
                                        (Color){ 246, 206, 156, 220 });
    hudControlsId = PSP_TextCacheCreate(font, "D-PAD CAMERA   L/R ZOOM   X FIRE   TRI RESET", (Vector2){ 14.0f, 251.0f }, 10.0f, 0.5f,
                                        (Color){ 238, 226, 200, 220 });
}

static void drawHud(const Camera *cam, float t, int frame)
{
    (void)cam;
    (void)t;
    (void)frame;
    if (hudTitleId >= 0)
    {
        DrawRectangle(8, 7, 156, 48, (Color){ 8, 10, 22, 150 });
        DrawRectangleLines(8, 7, 156, 48, (Color){ 214, 156, 92, 130 });
    }
    if (hudTitleId >= 0) PSP_TextCacheReplay(hudTitleId);
    if (hudSubtitleId >= 0) PSP_TextCacheReplay(hudSubtitleId);

    // dynamic status line (top-right)
    DrawRectangle(VW - 132, 7, 122, 30, (Color){ 8, 10, 22, 140 });
    DrawRectangleLines(VW - 132, 7, 122, 30, (Color){ 214, 156, 92, 110 });
    DrawText(TextFormat("%d FPS", GetFPS()), VW - 124, 12, 10, (Color){ 255, 224, 172, 235 });
    DrawText(TextFormat("SHIPS %d", SHIP_N), VW - 124, 24, 10, (Color){ 236, 212, 176, 215 });

    // controls line (bottom-left)
    DrawRectangle(8, 247, 312, 20, (Color){ 8, 10, 22, 150 });
    DrawRectangleLines(8, 247, 312, 20, (Color){ 214, 156, 92, 100 });
    if (hudControlsId >= 0) PSP_TextCacheReplay(hudControlsId);

    // small compass at bottom-right
    int cx = VW - 30, cy = VH - 30;
    DrawCircleLines(cx, cy, 16, (Color){ 226, 194, 146, 160 });
    DrawCircleLines(cx, cy, 1, (Color){ 226, 194, 146, 200 });
    DrawLineEx((Vector2){ (float)cx, (float)cy - 13 }, (Vector2){ (float)cx, (float)cy + 13 }, 1.0f,
               (Color){ 226, 194, 146, 130 });
    DrawLineEx((Vector2){ (float)cx - 13, (float)cy }, (Vector2){ (float)cx + 13, (float)cy }, 1.0f,
               (Color){ 226, 194, 146, 130 });
    float heading = atan2f(cam->target.x - cam->position.x, cam->target.z - cam->position.z);
    float hx = (float)cx + sinf(heading)*11.0f;
    float hy = (float)cy - cosf(heading)*11.0f;
    DrawLineEx((Vector2){ (float)cx - sinf(heading)*5.0f, (float)cy + cosf(heading)*5.0f }, (Vector2){ hx, hy }, 2.0f,
               (Color){ 255, 190, 110, 230 });
    DrawText("N", cx - 3, cy - 28, 10, (Color){ 236, 212, 176, 200 });
}

/* ------------------------------------------------------------------------------------------
 * Dynamic 3D sprite batches (camera-facing / flat-on-water textured billboards)
 * ---------------------------------------------------------------------------------------- */

#define SPR_MAX 256
enum { SPR_FOAM = 0, SPR_SMOKE = 1, SPR_GLOW = 2, SPR_TYPE_N = 3 };

static float sprV[SPR_TYPE_N][SPR_MAX*6*3];
static float sprUV[SPR_TYPE_N][SPR_MAX*6*2];
static unsigned char sprC[SPR_TYPE_N][SPR_MAX*6*4];
static int sprN[SPR_TYPE_N];
static Mesh sprMesh[SPR_TYPE_N];
static Material sprMat[SPR_TYPE_N];
static Vector3 sprRight, sprUp, sprUpCam;
static float sprU0 = 0.0f, sprU1 = 1.0f, sprV0 = 0.0f, sprV1 = 1.0f;

static void sprInit(void)
{
    memset(sprN, 0, sizeof(sprN));
    for (int t = 0; t < SPR_TYPE_N; t++)
    {
        memset(&sprMesh[t], 0, sizeof(Mesh));
        sprMesh[t].vertices = sprV[t];
        sprMesh[t].texcoords = sprUV[t];
        sprMesh[t].colors = sprC[t];
        sprMat[t] = LoadMaterialDefault();
        sprMat[t].maps[MATERIAL_MAP_DIFFUSE].texture.id =
            (t == SPR_FOAM)? texFoam.id : ((t == SPR_SMOKE)? texSmoke.id : texGlow.id);
        sprMat[t].maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 255 };
    }
}

static void sprBegin(const Camera *cam)
{
    for (int i = 0; i < SPR_TYPE_N; i++) sprN[i] = 0;
    sprU0 = 0.0f; sprU1 = 1.0f; sprV0 = 0.0f; sprV1 = 1.0f;
    Matrix view = MatrixLookAt(cam->position, cam->target, cam->up);
    sprRight = (Vector3){ view.m0, view.m4, view.m8 };
    float l = sqrtf(sprRight.x*sprRight.x + sprRight.y*sprRight.y + sprRight.z*sprRight.z);
    if (l > 1e-6f) sprRight = Vector3Scale(sprRight, 1.0f/l);
    sprUp = (Vector3){ 0.0f, 1.0f, 0.0f };
    sprUpCam = (Vector3){ view.m1, view.m5, view.m9 };
    float lu = sqrtf(sprUpCam.x*sprUpCam.x + sprUpCam.y*sprUpCam.y + sprUpCam.z*sprUpCam.z);
    if (lu > 1e-6f) sprUpCam = Vector3Scale(sprUpCam, 1.0f/lu);
}

static void sprEmit(int type, const Vector3 p[4], Color col)
{
    static const float uvs[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
    float uu0 = sprU0, uu1 = sprU1, vv0 = sprV0, vv1 = sprV1;
    static const int ord[6] = { 0, 1, 2, 0, 2, 3 };
    if (sprN[type] >= SPR_MAX) return;
    int base = sprN[type]*6;
    for (int k = 0; k < 6; k++)
    {
        int c = ord[k];
        float *v = &sprV[type][(base + k)*3];
        v[0] = p[c].x; v[1] = p[c].y; v[2] = p[c].z;
        float *uv = &sprUV[type][(base + k)*2];
        uv[0] = (uvs[c][0] == 0.0f)? uu0 : uu1;
        uv[1] = (uvs[c][1] == 1.0f)? vv0 : vv1;
        unsigned char *cl = &sprC[type][(base + k)*4];
        cl[0] = col.r; cl[1] = col.g; cl[2] = col.b; cl[3] = col.a;
    }
    sprN[type]++;
}

static void sprAddBillboard(int type, Vector3 pos, float w, float h, float rot, Color col)
{
    float cr = cosf(rot), sr = sinf(rot);
    Vector3 uy = (type == SPR_GLOW)? sprUpCam : sprUp;
    Vector3 ax = Vector3Add(Vector3Scale(sprRight, cr), Vector3Scale(uy, sr));
    Vector3 ay = Vector3Add(Vector3Scale(uy, cr), Vector3Scale(sprRight, -sr));
    float hw = w*0.5f, hh = h*0.5f;
    Vector3 p[4];
    p[0] = Vector3Add(pos, Vector3Add(Vector3Scale(ax, -hw), Vector3Scale(ay, -hh)));
    p[1] = Vector3Add(pos, Vector3Add(Vector3Scale(ax,  hw), Vector3Scale(ay, -hh)));
    p[2] = Vector3Add(pos, Vector3Add(Vector3Scale(ax,  hw), Vector3Scale(ay,  hh)));
    p[3] = Vector3Add(pos, Vector3Add(Vector3Scale(ax, -hw), Vector3Scale(ay,  hh)));
    sprEmit(type, p, col);
}

static void sprAddFlat(int type, Vector3 pos, float w, float d, float yaw, Color col)
{
    float cr = cosf(yaw), sr = sinf(yaw);
    Vector3 ax = { cr, 0.0f, sr };
    Vector3 az = { -sr, 0.0f, cr };
    float hw = w*0.5f, hd = d*0.5f;
    Vector3 p[4];
    p[0] = Vector3Add(pos, Vector3Add(Vector3Scale(ax, -hw), Vector3Scale(az, -hd)));
    p[1] = Vector3Add(pos, Vector3Add(Vector3Scale(ax,  hw), Vector3Scale(az, -hd)));
    p[2] = Vector3Add(pos, Vector3Add(Vector3Scale(ax,  hw), Vector3Scale(az,  hd)));
    p[3] = Vector3Add(pos, Vector3Add(Vector3Scale(ax, -hw), Vector3Scale(az,  hd)));
    sprEmit(type, p, col);
}

static void sprRender(void)
{
    for (int t = 0; t < SPR_TYPE_N; t++)
    {
        if (sprN[t] <= 0) continue;
        sprMesh[t].vertexCount = sprN[t]*6;
        sprMesh[t].triangleCount = sprN[t]*2;
        Matrix id = MatrixIdentity();
        if (t == SPR_FOAM)
        {
            BeginBlendMode(BLEND_ALPHA);
            PSP_SetDepthBias(0.4f, 10.0f);
            DrawMesh(sprMesh[t], sprMat[t], id);
            PSP_SetDepthBias(0.0f, 0.0f);
            EndBlendMode();
        }
        else if (t == SPR_SMOKE)
        {
            BeginBlendMode(BLEND_ALPHA);
            DrawMesh(sprMesh[t], sprMat[t], id);
            EndBlendMode();
        }
        else
        {
            BeginBlendMode(BLEND_ADDITIVE);
            DrawMesh(sprMesh[t], sprMat[t], id);
            EndBlendMode();
        }
    }
}

#define RIPPLE_MAX 12
typedef struct { float x, z, y, age, life, maxR; } Ripple;
static Ripple ripples[RIPPLE_MAX];
static int rippleCount;
static float rippleAccum;
static int rippleSeed;
static int rippleFrame;

// Raindrop impacts on the sea surface: expanding, fading ring decals (3D flat-on-water
// sprites with the same depth bias as the foam wakes). Spawning is deterministic from a
// counter seed so captures repeat; storm level drives the rate and brightness.
static void rippleAdd(const Camera *cam, float t, float dt)
{
    rippleFrame++;
    for (int i = 0; i < rippleCount; )
    {
        ripples[i].age += dt;
        if (ripples[i].age >= ripples[i].life)
        {
            ripples[i] = ripples[--rippleCount];
            continue;
        }
        i++;
    }
    if (gStorm > 0.15f)
    {
        rippleAccum += dt*(10.0f + 6.0f*gStorm);
        while ((rippleAccum >= 1.0f) && (rippleCount < RIPPLE_MAX))
        {
            rippleAccum -= 1.0f;
            unsigned int sd = (unsigned int)(rippleSeed++);
            float fx = cam->target.x - cam->position.x;
            float fz = cam->target.z - cam->position.z;
            float fl = fx*fx + fz*fz;
            if (fl < 1e-6f) { fx = 0.0f; fz = 1.0f; }
            else { fl = 1.0f/sqrtf(fl); fx *= fl; fz *= fl; }
            float rx = -fz, rz = fx;
            float d = 6.5f + 20.0f*hf(sd, 301u);
            float u = (hf(sd, 303u)*2.0f - 1.0f)*0.52f;
            Ripple *r = &ripples[rippleCount++];
            r->x = cam->position.x + fx*d + rx*d*u;
            r->z = cam->position.z + fz*d + rz*d*u;
            r->y = seaHeightAt(r->x, r->z, t) + 0.36f;
            r->age = 0.0f;
            r->life = 0.62f + 0.45f*hf(sd, 307u);
            r->maxR = 0.60f + 0.80f*hf(sd, 311u);
        }
        if (rippleAccum > 2.0f) rippleAccum = 2.0f;
    }
    int refresh = ((rippleFrame % 8) == 0);
    sprU0 = 0.5f; sprU1 = 1.0f; sprV0 = 0.0f; sprV1 = 1.0f;
    for (int i = 0; i < rippleCount; i++)
    {
        Ripple *r = &ripples[i];
        if (refresh) r->y = seaHeightAt(r->x, r->z, t) + 0.36f;
        float u = r->age/r->life;
        float rad = r->maxR*(0.22f + 0.78f*u);
        float a = (1.0f - u)*125.0f*(0.65f + 0.35f*gStorm);
        if (a < 5.0f) continue;
        Color c = { 210, 228, 250, (unsigned char)(a + 0.5f) };
        Vector3 p[4] = {
            { r->x - rad, r->y, r->z - rad }, { r->x + rad, r->y, r->z - rad },
            { r->x + rad, r->y, r->z + rad }, { r->x - rad, r->y, r->z + rad }
        };
        sprEmit(SPR_FOAM, p, c);
    }
    sprU0 = 0.0f; sprU1 = 1.0f; sprV0 = 0.0f; sprV1 = 1.0f;
}

static void buildFxSprites(const Camera *cam, float t, float dt)
{
    sprBegin(cam);
    rippleAdd(cam, t, dt);

    // foam wakes and bow spray (flat-on-water decals with depth bias)
    for (int i = 0; i < SHIP_N; i++)
    {
        const ShipDef *s = &shipDefs[i];
        if (!strcmp(s->model, "ship_far")) continue;
        int isGalleon = !strcmp(s->model, "galleon");
        float sc = s->scale;
        float sternLen = (isGalleon? 6.4f : 4.4f)*sc;
        int puffs = isGalleon? 7 : 5;
        for (int k = 0; k < puffs; k++)
        {
            float life = 1.9f;
            float age = fmodf(t + (float)k*life/(float)puffs + s->phase*0.37f, life);
            float px0, pz0;
            shipPosAtBack(s, t, age, &px0, &pz0);
            float u = age/life;
            float bx = px0 - s->dx*(sternLen + age*(1.1f + 0.25f*s->speed));
            float bz = pz0 - s->dz*(sternLen + age*(1.1f + 0.25f*s->speed));
            float sideOff = (k & 1)? 1.0f : -1.0f;
            bx += s->dz*sideOff*(0.9f + 1.4f*u)*sc;
            bz -= s->dx*sideOff*(0.9f + 1.4f*u)*sc;
            float wy = seaHeightAt(bx, bz, t) + 0.07f;
            float size = (0.9f + 1.7f*u)*sc;
            int a = (int)((1.0f - u)*(1.0f - u)*155.0f);
            if (a < 6) continue;
            Color tint = { 214, 232, 230, (unsigned char)a };
            sprAddFlat(SPR_FOAM, (Vector3){ bx, wy, bz }, size*2.2f, size*1.4f,
                       atan2f(s->dx, s->dz) + 0.25f*(float)k, tint);
        }
        for (int k = 0; k < 3; k++)
        {
            float life = 1.15f;
            float age = fmodf(t + (float)k*life/3.0f + s->phase*0.53f, life);
            float px0, pz0;
            shipPosAtBack(s, t, age, &px0, &pz0);
            float bowLen = (isGalleon? 5.2f : 3.5f)*sc;
            float u = age/life;
            float bx = px0 + s->dx*(bowLen + age*0.35f);
            float bz = pz0 + s->dz*(bowLen + age*0.35f);
            float sideOff = (k & 1)? 1.0f : -1.0f;
            bx += s->dz*sideOff*(0.9f + 0.7f*u)*sc;
            bz -= s->dx*sideOff*(0.9f + 0.7f*u)*sc;
            float wy = seaHeightAt(bx, bz, t) + 0.08f;
            float size = (0.65f + 0.95f*u)*sc;
            int a = (int)((1.0f - u)*175.0f);
            if (a < 8) continue;
            Color tint = { 228, 242, 240, (unsigned char)a };
            sprAddFlat(SPR_FOAM, (Vector3){ bx, wy, bz }, size*1.7f, size*1.15f,
                       atan2f(s->dx, s->dz) + 0.5f*(float)k, tint);
        }
    }

    // smoke puffs, sorted back to front
    {
        int order[FX_MAX];
        float depth[FX_MAX];
        int n = 0;
        for (int i = 0; i < fxCount; i++)
        {
            Fx *p = &fx[i];
            if (!p->active || (p->type != FX_SMOKE)) continue;
            if ((p->age/p->life) < 0.06f) continue;
            Vector3 d = Vector3Subtract(p->pos, cam->position);
            order[n] = i;
            depth[n] = d.x*d.x + d.y*d.y + d.z*d.z;
            n++;
        }
        for (int i = 1; i < n; i++)
        {
            int idx = order[i];
            float dep = depth[i];
            int j = i - 1;
            while ((j >= 0) && (depth[j] < dep))
            {
                order[j + 1] = order[j];
                depth[j + 1] = depth[j];
                j--;
            }
            order[j + 1] = idx;
            depth[j + 1] = dep;
        }
        for (int k = 0; k < n; k++)
        {
            Fx *p = &fx[order[k]];
            float u = p->age/p->life;
            float size = mixf(p->size0, p->size1, u);
            int a = (int)((1.0f - u)*(1.0f - u)*195.0f);
            if (a < 5) continue;
            Color tint = { p->color.r, p->color.g, p->color.b, (unsigned char)a };
            sprAddBillboard(SPR_SMOKE, p->pos, size*1.7f, size*1.7f, p->rot, tint);
        }
    }

    // additive muzzle flashes
    for (int i = 0; i < fxCount; i++)
    {
        Fx *p = &fx[i];
        if (!p->active || (p->type != FX_FLASH)) continue;
        float u = p->age/p->life;
        float size = mixf(p->size0, p->size1, u);
        int a = (int)((1.0f - u)*245.0f);
        Color tint = { 255, 210, 140, (unsigned char)a };
        sprAddBillboard(SPR_GLOW, p->pos, size*2.6f, size*2.6f, 0.0f, tint);
    }
}

/* ------------------------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------------------------- */

static void fireBroadside(int shipIndex, float t, int frameNo, const Camera *cam, int audioOk)
{
    if ((shipIndex < 0) || (shipIndex >= SHIP_N)) return;
    const ShipDef *s = &shipDefs[shipIndex];
    Matrix m = shipXf[shipIndex];
    Vector3 pos = shipPos[shipIndex];
    int isGalleon = !strcmp(s->model, "galleon");

    // Choose the broadside side that faces the camera.
    Vector3 sideP = Vector3Transform((Vector3){ 2.3f, 0.0f, 0.0f }, m);
    Vector3 sideDir = Vector3Normalize(Vector3Subtract(sideP, pos));
    Vector3 toCam = Vector3Subtract(cam->position, pos);
    float side = (Vector3DotProduct(sideDir, toCam) >= 0.0f)? 1.0f : -1.0f;

    float fwdX = s->dx, fwdZ = s->dz;
    float sideX = fwdZ*side, sideZ = -fwdX*side;
    float scale = s->scale;

    float mz[3];
    int nc = 0;
    if (isGalleon) { mz[0] = 2.4f; mz[1] = 0.3f; mz[2] = -1.85f; nc = 3; }
    else           { mz[0] = 1.15f; mz[1] = -1.15f; nc = 2; }

    for (int k = 0; k < nc; k++)
    {
        Vector3 local = { side*2.2f*scale, 1.14f*scale, mz[k]*scale };
        Vector3 wp = Vector3Transform(local, m);
        Vector3 outDir = { sideX, 0.0f, sideZ };
        Vector3 fwd = { fwdX, 0.0f, fwdZ };

        // muzzle flash
        fxSpawn(FX_FLASH,
                (Vector3){ wp.x + outDir.x*0.35f, wp.y + 0.08f, wp.z + outDir.z*0.35f },
                (Vector3){ outDir.x*(5.0f + (float)k), 0.4f, outDir.z*(5.0f + (float)k) },
                0.13f, 1.05f, 1.9f, (Color){ 255, 220, 150, 255 });

        // smoke puffs
        for (int j = 0; j < 2; j++)
        {
            unsigned int id = (unsigned)(k*7 + j*13 + (unsigned)frameNo);
            float jx = (hf(id, 301) - 0.5f)*0.5f;
            float jz = (hf(id, 303) - 0.5f)*0.5f;
            Vector3 sp = { wp.x + outDir.x*(0.35f + 0.25f*(float)j) + fwd.x*jx,
                           wp.y + 0.10f + 0.25f*hf(id, 304) + 0.08f*(float)j,
                           wp.z + outDir.z*(0.35f + 0.25f*(float)j) + fwd.z*jz };
            Vector3 sv = { outDir.x*(2.6f + 1.8f*hf(id, 307)) + s->dx*s->speed,
                           0.45f + 0.65f*hf(id, 308),
                           outDir.z*(2.6f + 1.8f*hf(id, 309)) + s->dz*s->speed };
            unsigned char g = (unsigned char)(150 + 50*hf(id, 310));
            fxSpawn(FX_SMOKE, sp, sv, 1.7f + 0.9f*hf(id, 311), 0.55f, 2.4f + 0.8f*hf(id, 312),
                    (Color){ g, g, (unsigned char)(g - 6), 255 });
        }
    }

    // keep the event deterministic for scheduled fires; manual fires add a little jitter
    if (audioOk) audioTriggerCannon();
    TraceLog(LOG_INFO, "PIRATE fire ship=%d cannons=%d t=%.2f", shipIndex, nc, (double)t);
}

int main(void)
{
    InitWindow(VW, VH, "pirate seas");
    PSP_PROFILE_SELF_REPORT("psp_3d_pirate_seas");
#if defined(USE_PSP_RAYMATH)
    PSP_RaymathInit();
#endif
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);
    rlDisableBackfaceCulling();
    rlpspEnableCulling(0);

    buildTextures();
    loadScultaModels();
    clothInitMeshes();
    clothFillAllMeshes();
    setupIslands();
    {
        static const char *const islandSrc[2] = { "island", "island_low" };
        static const char *const vegSrc[2] = { "palm_low", "tree_low" };
        mergeModelInstances("island", islandXf, islandModel, islandSrc, ISLAND_N);
        mergeModelInstances("palm", vegXf, vegModel, vegSrc, vegN);
    }
    initAudioTables();
    seaInit();
    flagInit();
    sprInit();
    hudInit();

    waterMat = LoadMaterialDefault();
    waterMat.maps[MATERIAL_MAP_DIFFUSE].texture.id = texWater.id;
    waterMat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 255 };

    int audioOk = 0;
#if AUDIO_ENABLE
    InitAudioDevice();
    AudioStream oceanStream = { 0 };
    if (IsAudioDeviceReady())
    {
        SetAudioStreamBufferSizeDefault(AUDIO_BUF);
        oceanStream = LoadAudioStream(AUDIO_RATE, 16, 1);
        if (oceanStream.buffer != NULL)
        {
            PlayAudioStream(oceanStream);
            audioOk = 1;
            TraceLog(LOG_INFO, "PIRATE audio ready ocean+cannons stream=%dHz", AUDIO_RATE);
        }
        else TraceLog(LOG_WARNING, "PIRATE audio stream creation failed");
    }
    else TraceLog(LOG_WARNING, "PIRATE audio device unavailable");
#endif

    rlpspEnableLighting(1);
    rlpspEnableFog(1);

    TraceLog(LOG_INFO, "PIRATE init models=%d parts=%d cloth=%d tex clouds=%dx%d water=%dx%d glow=%u smoke=%u foam=%u flag=%u crest=%u sand=%u",
             SCULTA_MODEL_PART_COUNT, mpartCount, clothSailCount,
             texClouds.width, texClouds.height, texWater.width, texWater.height,
             (unsigned)texGlow.id, (unsigned)texSmoke.id, (unsigned)texFoam.id, (unsigned)texFlag.id,
             (unsigned)texCrest.id, (unsigned)texSand.id);

    Camera camera = { 0 };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 50.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    float userYaw = 0.0f, userPitch = 0.0f, userZoom = 1.0f;

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
    int lastFireFrame[SHIP_N];
    for (int i = 0; i < SHIP_N; i++) lastFireFrame[i] = -9999;

    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        float t = (float)frame/60.0f;
        const float dt = 1.0f/60.0f;

        PROF_T0();
        // ---- input ----
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) userYaw -= 1.1f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) userYaw += 1.1f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) userPitch += 0.55f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) userPitch -= 0.55f*dt;
        float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
        float ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        if (fabsf(ax) > 0.15f) userYaw += ax*1.4f*dt;
        if (fabsf(ay) > 0.15f) userPitch -= ay*0.7f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)) userZoom += 0.8f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) userZoom -= 0.8f*dt;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP))
        {
            userYaw = 0.0f; userPitch = 0.0f; userZoom = 1.0f;
        }
        // Chase-camera orbit stays on the open-water side of the hero lane.
        userYaw = clampf(userYaw, -0.60f, 0.15f);
        userPitch = clampf(userPitch, -0.10f, 0.35f);
        userZoom = clampf(userZoom, 0.80f, 1.55f);

        // ---- world / animation update ----
        weatherUpdate(t, dt);
        updateWorldTransforms(t, dt);
#if !defined(NO_CLOTH)
        clothUpdate(t, dt);
#endif
        PROF_ADD(0);
        PROF_T0();
        updateChaseCamera(&camera, t, dt, userYaw, userPitch, userZoom);
        cloudUpdatePlate(&camera, t);
        PROF_ADD(14);
        PROF_T0();
        seaUpdate(&camera, t);
#if !defined(NO_FOAM)
        foamUpdate(&camera, t);
#endif
        PROF_ADD(13);
        PROF_T0();
        fxUpdate(dt);

        // scheduled broadsides (deterministic)
        for (int i = 0; i < SHIP_N; i++)
            for (int k = 0; k < 3; k++)
            {
                int ff = shipDefs[i].fireFrames[k];
                if ((ff == frame) && (lastFireFrame[i] != frame))
                {
                    lastFireFrame[i] = frame;
                    fireBroadside(i, t, frame, &camera, audioOk);
                }
            }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN))
        {
            lastFireFrame[0] = frame;
            fireBroadside(0, t, frame, &camera, audioOk);
        }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT))
        {
            lastFireFrame[1] = frame;
            fireBroadside(1, t, frame, &camera, audioOk);
        }

#if AUDIO_ENABLE
        if (audioOk && IsAudioStreamProcessed(oceanStream))
        {
            fillAudioBuffer();
            UpdateAudioStream(oceanStream, audioBuf, AUDIO_BUF);
        }
#endif

        PROF_ADD(1);
        PROF_T0();
        // ---- render ----
        BeginDrawing();
            rlDisableDepthTest();
            ClearBackground((Color){ 10, 14, 32, 255 });
            int horizonY = 110;
            PROF_ADD(2);
            PROF_T0();
#if !defined(NO_SKY)
            drawSky(&camera, t, &horizonY);
#endif
            PROF_ADD(3);
            PROF_T0();
#if defined(NO_3D)
            if (1) { }
            else
#endif
            BeginMode3D(camera);
                rlDisableTexture();
                // Cool, dim scene ambient + strong warm sun + cool sky fill so lit and shadow
                // sides separate instead of washing out under flat ambient. Storm weather
                // darkens and cools the rig; lightning flashes add a cold white pulse.
                {
                    float st = gStorm, fl = gFlash;
                    float sr = 1.0f - 0.85f*st;
                    rlpspLightAmbient(GE_RGBA(wByte(178.0f*(1.0f - 0.55f*st) + 48.0f*fl),
                                              wByte(164.0f*(1.0f - 0.52f*st) + 55.0f*fl),
                                              wByte(156.0f*(1.0f - 0.42f*st) + 70.0f*fl), 255));
                    // GE lighting is evaluated in view space: rotate the world sun direction
                    // into camera space so it stays fixed as the chase camera turns.
                    Matrix view = MatrixLookAt(camera.position, camera.target, camera.up);
                    Vector3 sd = Vector3Normalize((Vector3){ SUN_DIR_X, SUN_DIR_Y, SUN_DIR_Z });
                    Vector3 lv = {
                        view.m0*sd.x + view.m4*sd.y + view.m8*sd.z,
                        view.m1*sd.x + view.m5*sd.y + view.m9*sd.z,
                        view.m2*sd.x + view.m6*sd.y + view.m10*sd.z
                    };
                    rlpspLight(0, 1, lv.x, lv.y, lv.z,
                               GE_RGBA(wByte(255.0f*sr + 95.0f*fl), wByte(196.0f*sr + 105.0f*fl),
                                       wByte(128.0f*sr + 120.0f*fl), 255),
                               GE_RGBA(wByte(255.0f*sr + 105.0f*fl), wByte(220.0f*sr + 112.0f*fl),
                                       wByte(176.0f*sr + 124.0f*fl), 255), 1.0f, 0.0f, 0.0f);
                    // Soft camera-facing fill: keeps sunset-backlit hulls readable while the
                    // low sun still models the top/sun-side faces.
                    rlpspLight(1, 1, 0.0f, 0.0f, 1.0f,
                               GE_RGBA(wByte(150.0f*(1.0f - 0.55f*st) + 62.0f*fl),
                                       wByte(128.0f*(1.0f - 0.50f*st) + 68.0f*fl),
                                       wByte(96.0f*(1.0f - 0.35f*st) + 82.0f*fl), 255),
                               GE_RGBA(wByte(80.0f*(1.0f - 0.60f*st)), wByte(68.0f*(1.0f - 0.60f*st)),
                                       wByte(52.0f*(1.0f - 0.50f*st)), 255), 1.0f, 0.0f, 0.0f);
                }
                rlpspEnableLighting(1);
                rlpspEnableFog(1);
                rlpspFog(42.0f, 150.0f,
                         GE_RGBA(wByte(255.0f*(1.0f - 0.62f*gStorm) + 45.0f*gFlash),
                                 wByte(176.0f*(1.0f - 0.58f*gStorm) + 52.0f*gFlash),
                                 wByte(112.0f*(1.0f - 0.48f*gStorm) + 65.0f*gFlash), 255));

                PROF_ADD(15);
                PROF_T0();
#if !defined(NO_WATER)
                // Unlit vertex-coloured passes: opaque seabed, then depth-absorbed
                // transparent water over it, then the Jacobian crest foam.
                rlpspEnableLighting(0);
#if !defined(NO_FLOOR)
                if (flrTriCount > 0)
                {
                    rlpspSetForceCleanHint(1);
                    DrawMesh(flrMesh, flrMat, MatrixIdentity());
                    rlpspSetForceCleanHint(0);
                }
#endif
                BeginBlendMode(BLEND_ALPHA);
                rlpspSetForceCleanHint(1);
                DrawMesh(seaMesh, waterMat, MatrixIdentity());
                rlpspSetForceCleanHint(0);
#if !defined(NO_FOAM)
                if (foamTriCount > 0)
                {
                    PSP_SetDepthBias(0.05f, 4.0f);
                    rlpspSetForceCleanHint(1);
                    DrawMesh(foamMesh, foamMat, MatrixIdentity());
                    rlpspSetForceCleanHint(0);
                    PSP_SetDepthBias(0.0f, 0.0f);
                }
#endif
                EndBlendMode();
                rlpspEnableLighting(1);
                PROF_ADD(8);
                PROF_T0();
#endif

                // ships, island, palms, buoys, rocks (lit, per-part PBR materials)
#if !defined(NO_MODELS)
                drawModel("galleon", galleonXf, galleonN, 0);
                drawModel("sloop", sloopXf, sloopN, 0);
                drawModel("ship_far", farXf, farN, 0);
                {
                    Matrix id = MatrixIdentity();
                    drawModel("island", &id, 1, 0);
                    drawModel("palm", &id, 1, 0);
                }
                drawModel("buoy", buoyXf, BUOY_N, 0);
                drawModel("rock", rockXf, ROCK_N, 0);
#if !defined(NO_CLOTH)
                drawClothSails();
#endif
#endif
                PROF_ADD(9);
                PROF_T0();

                // unlit emissive bits (lanterns, windows, beacon)
                rlpspEnableLighting(0);
#if !defined(NO_MODELS)
                drawModel("galleon", galleonXf, galleonN, 1);
                drawModel("sloop", sloopXf, sloopN, 1);
                {
                    Matrix id = MatrixIdentity();
                    drawModel("island", &id, 1, 1);
                }
                drawModel("buoy", buoyXf, BUOY_N, 1);
#endif

                PROF_ADD(10);
                PROF_T0();
                // rippling Jolly Roger flags
#if !defined(NO_FLAGS)
                for (int i = 0; i < SHIP_N; i++)
                {
                    const ShipDef *s = &shipDefs[i];
                    if (!strcmp(s->model, "ship_far")) continue;
                    int isGalleon = !strcmp(s->model, "galleon");
                    float fs = isGalleon? 1.0f : 0.72f;
                    flagUpdate(t, s->phase*1.3f);
                    Vector3 mast = isGalleon? (Vector3){ 0.0f, 12.15f, -0.25f }
                                            : (Vector3){ 0.0f, 9.05f, -0.85f };
                    Matrix local = MatrixMultiply(MatrixScale(fs, fs, fs),
                                                  MatrixTranslate(mast.x, mast.y, mast.z));
                    Matrix fm = MatrixMultiply(local, shipXf[i]);
                    DrawMesh(flagMesh, flagMat, fm);
                }
#endif

                PROF_ADD(11);
                PROF_T0();
                // foam wakes, smoke puffs, muzzle flashes
#if !defined(NO_FX)
                buildFxSprites(&camera, t, dt);
                sprRender();
#endif
                PROF_ADD(12);
                PROF_T0();

                rlpspEnableLighting(1);
            EndMode3D();

            PROF_ADD(4);
            PROF_T0();
#if !defined(NO_SKY)
            drawWorldGlows(&camera, t);
#endif
            drawWeatherOverlay(t, dt);
            PROF_ADD(5);
            PROF_T0();
#if !defined(NO_HUD)
            drawHud(&camera, t, frame);
#endif
            PROF_ADD(6);
            PROF_T0();
        EndDrawing();
            PROF_ADD(7);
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
#if defined(PSP_PROFILE_PASSES)
    {
        const char *pn[16] = { "in_world", "upd_rest", "begin", "sky", "3d", "glows", "hud", "enddraw",
                               "water", "models_lit", "models_unl", "flags", "fx", "sea_upd", "camera", "lights" };
        char line[512]; int off = 0;
        off += snprintf(line + off, sizeof(line) - (size_t)off, "PROF us/frame:");
        for (int i = 0; i < 16; i++)
            off += snprintf(line + off, sizeof(line) - (size_t)off, " %s=%llu", pn[i], profAcc[i]/(unsigned long long)((frame > 0)? frame : 1));
        TraceLog(LOG_INFO, "%s", line);
    }
#endif
    TraceLog(LOG_INFO, "STATS frames=%d vsync=%d avg_ms=%.3f fps=%.2f",
             frame, VSYNC, avgMs, (avgMs > 0.0001)? 1000.0/avgMs : 0.0);
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frame, frameAvg,
             (frameAvg > 0.0)? 1000.0/frameAvg : 0.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", frame, frameAvg - swapAvg, swapAvg);
    PspCountersDump("PIRATE", frame);
    TraceLog(LOG_INFO, "DONE frames %d", frame);

#if AUDIO_ENABLE
    if (audioOk)
    {
        UnloadAudioStream(oceanStream);
        CloseAudioDevice();
    }
#endif

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }

    return 0;
}
