/*
 * psp_3d_storm_street_ortho - the 2D storm street composition rebuilt as a 3D
 * side-view diorama under an orthographic camera.
 *
 * All street objects are 3D Sculta models (models/ via gen_models.py): raised
 * sidewalk, road slabs, trees, lamps, bus stop, pedestrians, traffic and the red
 * car, arranged in three parallax depth layers like the 2D demo. The camera looks
 * along -Z with a 20 degree downward pitch and orthographic projection, 1 world
 * unit = 1 virtual 240x136 pixel, so the screen layout matches psp_2d_storm_street
 * while every object has real 3D geometry, depth and GE lighting. Sky/moon/clouds
 * texture and rain/fog/lightning overlays are the same 2D pixel-art passes as the
 * other two storm demos.
 *
 * Controls: D-pad Left/Right shift the car; L/R triggers increase speed.
 *
 * Build:
 *   make                  default 600-frame capture run
 *   make FRAMES=0         run until power-off
 *   make VSYNC=0          uncapped
 */

#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "psp_counters.h"
#include "models_data.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_3d_storm_street_ortho", 0, 1, 1);

// PSP mesh bake path (rlpsp_mesh.cpp): pre-bake once so DrawMeshInstanced's thin
// baked entry has data without first routing through DrawMesh's merge run.
extern void pspGePack(Mesh *mesh, bool dynamic);
extern void *pspGeFind(unsigned int *key);

typedef struct me_audio me_audio;
extern me_audio *raudio_meaudio_debug_handle(void);
extern int me_seq_load(me_audio *audio, const void *mod_bytes, uint32_t bytes);
extern int me_seq_start(me_audio *audio);
extern int me_seq_stop(me_audio *audio);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
#define FRAMES 600
#endif
#ifndef VSYNC
#define VSYNC 1
#endif

#define VW 480
#define VH 272
#define S 1

#define CHUNK 64.0f
#define WHEEL_R 0.32f

#define AUDIO_RATE 44100
#define AUDIO_BUF 4096

#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))

static int16_t audioBuf[AUDIO_BUF];
static float sinTab[256];
static unsigned int audioSeed = 0x9e3779b9u;
static float rainLp1 = 0.0f, rainLp2 = 0.0f;
static unsigned int rainPhase1 = 0, rainPhase2 = 0;
static int thunderSample = 999999;
static float thunderEnv = 0.0f, thunderCrackEnv = 1.0f;
static float thunderDecayA = 1.0f, thunderDecayB = 1.0f;
static float thunderLow = 0.0f, thunderLow2 = 0.0f;
static unsigned int thunderPhaseA = 0, thunderPhaseB = 0;
static int thunderPending = 0;
static float audioDcX = 0.0f, audioDcY = 0.0f;

static inline void vr(int x, int y, int w, int h, Color c)
{
    DrawRectangle(x*S, y*S, w*S, h*S, c);
}

static inline void dr(float x, float y, float w, float h, Color c)
{
    DrawRectangleRec((Rectangle){ x*(float)S, y*(float)S, w*(float)S, h*(float)S }, c);
}

static unsigned int hash32(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float hf(unsigned int a, unsigned int b)
{
    unsigned int x = (a*0x9e3779b1u) ^ (b*0x85ebca6bu + 0x165667b1u);
    return (float)(hash32(x) & 0x00FFFFFFu)/16777215.0f;
}

static Color mixc(Color a, Color b, float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return (Color){
        (unsigned char)(a.r + (b.r - a.r)*t),
        (unsigned char)(a.g + (b.g - a.g)*t),
        (unsigned char)(a.b + (b.b - a.b)*t),
        255
    };
}

static inline float storm_sinf(float x) { return sinf(x); }
static inline float storm_cosf(float x) { return cosf(x); }

/* ---------------- audio (same stream + module loader as psp_2d_storm_street) ---------------- */

static void initAudioTables(void)
{
    for (int i = 0; i < 256; i++)
        sinTab[i] = sinf(6.28318530718f*(float)i/256.0f);
}

static void fillAudioBuffer(void)
{
    const unsigned int incRain1 = (unsigned int)(0.12f*4294967296.0f/(float)AUDIO_RATE);
    const unsigned int incRain2 = (unsigned int)(0.372f*4294967296.0f/(float)AUDIO_RATE);
    const unsigned int incA = (unsigned int)(42.0f*4294967296.0f/(float)AUDIO_RATE);
    const unsigned int incB = (unsigned int)(67.0f*4294967296.0f/(float)AUDIO_RATE);
    const int thAttack = (int)(0.06f*(float)AUDIO_RATE);
    const int thCrackLen = (int)(0.35f*(float)AUDIO_RATE);
    const int thMax = (int)(2.8f*(float)AUDIO_RATE);
    const int thFade = (int)(0.25f*(float)AUDIO_RATE);

    for (int i = 0; i < AUDIO_BUF; i++)
    {
        audioSeed = audioSeed*1664525u + 1013904223u;
        float white = (float)((int)(audioSeed >> 8) - 0x800000)/8388608.0f;

        rainLp1 += (white - rainLp1)*0.32f;
        rainLp2 += (rainLp1 - rainLp2)*0.05f;
        rainPhase1 += incRain1;
        rainPhase2 += incRain2;
        float swell = 0.78f + 0.18f*sinTab[(rainPhase1 >> 24) & 255]
                             + 0.06f*sinTab[(rainPhase2 >> 24) & 255];
        float raindrop = (white - rainLp1*0.85f)*0.12f + rainLp1*0.16f + rainLp2*0.55f;
        float s = raindrop*swell*0.7f;

        if (thunderPending)
        {
            thunderPending = 0;
            thunderSample = 0;
            thunderEnv = 0.0f;
            thunderCrackEnv = 1.0f;
            thunderDecayA = 1.0f;
            thunderDecayB = 1.0f;
            thunderLow = 0.0f;
            thunderLow2 = 0.0f;
            thunderPhaseA = 0;
            thunderPhaseB = 0;
        }
        if (thunderSample < thMax)
        {
            if (thunderSample < thAttack)
                thunderEnv = (float)thunderSample/(float)thAttack;
            else
                thunderEnv *= 0.999975f;
            thunderCrackEnv *= 0.99987f;
            thunderDecayA *= 0.999968f;
            thunderDecayB *= 0.999955f;

            thunderLow += (white - thunderLow)*0.015f;
            thunderLow2 += (thunderLow - thunderLow2)*0.015f;
            thunderPhaseA += incA;
            thunderPhaseB += incB;

            float crack = 0.0f;
            if (thunderSample < thCrackLen)
                crack = (white*0.7f + (white - rainLp1)*0.5f)*thunderCrackEnv;
            float rumble = thunderLow2*9.0f
                         + sinTab[(thunderPhaseA >> 24) & 255]*0.16f*thunderDecayA
                         + sinTab[(thunderPhaseB >> 24) & 255]*0.09f*thunderDecayB;
            float fade = 1.0f;
            if (thunderSample > thMax - thFade)
                fade = (float)(thMax - thunderSample)/(float)thFade;
            s += (rumble + crack*0.45f)*thunderEnv*fade;
            thunderSample++;
        }

        {
            float y = s - audioDcX + 0.995f*audioDcY;
            audioDcX = s;
            audioDcY = y;
            s = y;
        }

        if (s > 0.98f) s = 0.98f;
        else if (s < -0.98f) s = -0.98f;
        audioBuf[i] = (int16_t)(s*32767.0f);
    }
}

/* ---------------- storm schedule (same as the 2D demo) ---------------- */

typedef struct StormInfo {
    float flash;
    int active;
    int id;
    int y1;
    int x0;
} StormInfo;

static StormInfo stormAt(float t)
{
    StormInfo st = { 0.0f, 0, 0, 0, 0 };
    if (t < 0.0f) return st;

    float start = 0.8f;
    int idx = 0;
    while (start <= t)
    {
        float next = start + 6.5f + hf((unsigned)idx, 520)*9.0f;
        if (t < next) break;
        start = next;
        idx++;
    }

    float dt = t - start;
    if (dt < 0.0f || dt > 0.20f) return st;

    float f;
    if (dt < 0.045f) f = 1.0f;
    else if (dt < 0.10f) f = 0.55f;
    else f = 0.22f;

    f *= 0.82f + 0.18f*(0.5f + 0.5f*storm_sinf(dt*230.0f));
    if (f < 0.02f) return st;

    st.active = 1;
    st.id = idx;
    st.flash = f;
    st.x0 = 34 + (int)(hf((unsigned)st.id, 501)*172.0f);
    st.y1 = 56 + (int)(hf((unsigned)st.id, 502)*24.0f);
    return st;
}

typedef struct BusFlicker {
    float level;
    float jx, jy;
} BusFlicker;

static BusFlicker busAt(float t)
{
    BusFlicker b;
    b.level = 0.91f + 0.025f*storm_sinf(t*2.3f) + 0.015f*storm_sinf(t*7.7f);
    b.level += (hf((unsigned)((int)(t*4.0f)), 601) - 0.5f)*0.025f;
    b.jx = 0.12f*storm_sinf(t*1.9f);
    b.jy = 0.07f*storm_sinf(t*2.8f);

    const float period = 4.4f;
    int slot = (int)(t / period);
    float local = t - (float)slot*period;
    if (hf((unsigned)slot, 610) < 0.72f)
    {
        float start = 0.8f + hf((unsigned)slot, 611)*2.5f;
        float dur = 0.16f + hf((unsigned)slot, 612)*0.16f;
        float dt = local - start;
        if (dt >= 0.0f && dt < dur)
        {
            int k = (int)(dt*42.0f);
            float n = hf((unsigned)(slot*97 + k), 613);
            if (n < 0.28f) b.level = 0.20f;
            else b.level = 0.52f + 0.38f*n;
            b.jx += (hf((unsigned)(slot*97 + k), 614) - 0.5f)*1.4f;
            b.jy += (hf((unsigned)(slot*97 + k), 615) - 0.5f)*0.8f;
        }
    }

    if (b.level < 0.04f) b.level = 0.04f;
    if (b.level > 1.0f) b.level = 1.0f;
    return b;
}

static float lampBlink(float t)
{
    float ph = fmodf(t, 3.0f);
    if (ph < 0.0f) ph += 3.0f;
    if (ph < 0.10f) return 0.0f;
    if (ph < 0.125f) return 0.35f;
    return 1.0f;
}

/* ---------------- sky, moon, clouds, lightning, rain (2D overlay) ---------------- */

/* ---------------- sky, moon, clouds, lightning, rain (native 480x272 overlay) ---------------- */

#define MOON_X 374
#define MOON_Y 54
#define MOON_R 18

static signed char moonHalf[2*MOON_R + 1];
static signed char cresL0[2*MOON_R + 1], cresL1[2*MOON_R + 1];
static signed char cresR0[2*MOON_R + 1], cresR1[2*MOON_R + 1];

#define MOON_HALO_BANDS 6
static const int moonHaloR[MOON_HALO_BANDS] = { 64, 56, 48, 38, 30, 22 };
static signed char moonHaloHalf[MOON_HALO_BANDS][2*64 + 1];

static void initMoonTables(void)
{
    for (int dy = -MOON_R; dy <= MOON_R; dy++)
        moonHalf[dy + MOON_R] = (signed char)sqrtf((float)(MOON_R*MOON_R - dy*dy));

    for (int dy = -MOON_R; dy <= MOON_R; dy++)
    {
        int i = dy + MOON_R;
        cresL0[i] = 0; cresL1[i] = -1;
        cresR0[i] = 0; cresR1[i] = 0;
        int d0 = -moonHalf[i], d1 = moonHalf[i];
        float sdy = (float)dy + 4.0f;
        float r2 = 16.8f*16.8f;
        if (sdy*sdy < r2)
        {
            float sw = sqrtf(r2 - sdy*sdy);
            int s0 = (int)(-7.0f - sw);
            int s1 = (int)(-7.0f + sw);
            int l1 = (d1 < s0)? d1 : s0;
            if (l1 >= d0) { cresL0[i] = (signed char)d0; cresL1[i] = (signed char)l1; }
            int r0 = (d0 > s1)? d0 : s1;
            if (d1 > r0) { cresR0[i] = (signed char)r0; cresR1[i] = (signed char)d1; }
        }
        else
        {
            cresL0[i] = (signed char)d0; cresL1[i] = (signed char)d1;
        }
    }

    for (int b = 0; b < MOON_HALO_BANDS; b++)
    {
        int r = moonHaloR[b];
        for (int dy = -64; dy <= 64; dy++)
        {
            int inside = r*r - dy*dy;
            moonHaloHalf[b][dy + 64] = (inside > 0)? (signed char)sqrtf((float)inside) : 0;
        }
    }
}

static Texture2D skyTexture;
static Texture2D cloudTexture;

static void pixRect(unsigned char *px, int W, int H, int x, int y, int w, int h, Color c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;

    int a = c.a;
    for (int yy = y; yy < y + h; yy++)
    {
        unsigned char *row = px + (yy*W + x)*4;
        for (int xx = 0; xx < w; xx++, row += 4)
        {
            if (a >= 255)
            {
                row[0] = c.r; row[1] = c.g; row[2] = c.b; row[3] = 255;
            }
            else
            {
                row[0] = (unsigned char)((c.r*a + row[0]*(255 - a))/255);
                row[1] = (unsigned char)((c.g*a + row[1]*(255 - a))/255);
                row[2] = (unsigned char)((c.b*a + row[2]*(255 - a))/255);
                row[3] = 255;
            }
        }
    }
}

static void pixRectWrap(unsigned char *px, int W, int H, int x, int y, int w, int h, Color c)
{
    while (x < 0) x += W;
    while (x >= W) x -= W;
    if (x + w <= W) { pixRect(px, W, H, x, y, w, h, c); return; }
    pixRect(px, W, H, x, y, W - x, h, c);
    pixRect(px, W, H, 0, y, w - (W - x), h, c);
}

static void buildSkyTexture(void)
{
    int W = VW, H = VH;
    unsigned char *px = (unsigned char *)malloc((size_t)W*H*4);
    if (px == NULL) return;

    pixRect(px, W, H, 0, 0, W, H, (Color){ 34,33,49, 255 });
    pixRect(px, W, H, 0, 0, W, 64, (Color){ 16,18,29, 255 });
    pixRect(px, W, H, 0, 64, W, 56, (Color){ 23,24,39, 255 });
    pixRect(px, W, H, 0, 120, W, 68, (Color){ 34,33,49, 255 });

    const int mx = MOON_X, my = MOON_Y;
    for (int b = 0; b < MOON_HALO_BANDS; b++)
    {
        int r = moonHaloR[b];
        unsigned char a = (unsigned char)(5 + b*2);
        for (int dy = -r; dy <= r; dy++)
        {
            int half = moonHaloHalf[b][dy + 64];
            if (half <= 0) continue;
            pixRect(px, W, H, mx - half, my + dy, half*2 + 1, 1,
                    (Color){ 186, 170, 136, a });
        }
    }
    for (int dy = -MOON_R; dy <= MOON_R; dy++)
    {
        int i = dy + MOON_R;
        if (cresL1[i] >= cresL0[i])
        {
            int x0 = cresL0[i], x1 = cresL1[i];
            pixRect(px, W, H, mx + x0, my + dy, x1 - x0 + 1, 1,
                    (Color){ 204,200,168, 255 });
            pixRect(px, W, H, mx + x1, my + dy, 1, 1, (Color){ 170, 158, 130, 160 });
        }
        if (cresR1[i] > cresR0[i])
        {
            int x0 = cresR0[i], x1 = cresR1[i];
            int w = x1 - x0;
            pixRect(px, W, H, mx + x0, my + dy, 1, 1, (Color){ 188, 176, 146, 210 });
            if (w > 1)
                pixRect(px, W, H, mx + x0 + 1, my + dy, w - 1, 1, (Color){ 214,210,184, 255 });
            pixRect(px, W, H, mx + x1, my + dy, 1, 1, (Color){ 174, 162, 134, 160 });
        }
    }
    pixRect(px, W, H, mx + 8, my - 4, 4, 2, (Color){ 204, 194, 168, 255 });
    pixRect(px, W, H, mx + 10, my + 4, 4, 4, (Color){ 200, 190, 164, 255 });
    pixRect(px, W, H, mx + 6, my + 10, 4, 2, (Color){ 206, 196, 170, 255 });

    Image img = { 0 };
    img.data = px;
    img.width = W;
    img.height = H;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    skyTexture = LoadTextureFromImage(img);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    free(px);
}

static void buildCloudTexture(void)
{
    const int W = 512, H = 100;
    unsigned char *px = (unsigned char *)calloc((size_t)W*H*4, 1);
    if (px == NULL) return;

    const Color body = (Color){ 32,34,50, 255 };
    const Color top  = (Color){ 46,50,68, 255 };
    const Color base = (Color){ 25,27,42, 255 };

    for (int i = 0; i < 7; i++)
    {
        float vcw = 30.0f + hf((unsigned)i, 704)*40.0f;
        float vch = 5.0f + hf((unsigned)i, 705)*5.0f;
        float vcx = 8.0f + hf((unsigned)i, 701)*200.0f;
        float vcy = 4.0f + hf((unsigned)i, 703)*30.0f;
        float cw = vcw*2.0f, ch = vch*2.0f;
        float cx = vcx*2.0f, cy = vcy*2.0f;

        int rows = (int)(ch*2.0f);
        for (int r = 0; r < rows; r++)
        {
            float p = ((float)r + 0.5f)/(float)rows;
            float w = cw*(0.45f + 0.55f*storm_sinf(p*3.14159f));
            float y = cy + ch - ((float)r + 0.5f)*0.5f - 0.5f;
            Color c = (p > 0.75f)? top : ((p < 0.25f)? base : body);
            pixRectWrap(px, W, H, (int)(cx + (cw - w)*0.5f + 0.5f), (int)(y + 0.5f),
                        (int)(w + 0.5f), 1, c);
        }
        for (int b = 0; b < 2; b++)
        {
            float bw = vcw*(0.34f + 0.10f*(float)b)*2.0f;
            float bx = (vcx + (b == 0? 0.20f : 0.46f)*vcw)*2.0f;
            float by = (vcy - 0.6f - 0.7f*(float)b)*2.0f;
            for (int r = 0; r < 8; r++)
            {
                float p = ((float)r + 0.5f)/8.0f;
                float w = bw*(0.5f + 0.5f*storm_sinf(p*3.14159f*0.85f + 0.25f));
                pixRectWrap(px, W, H, (int)(bx + (bw - w)*0.5f + 0.5f),
                            (int)(by + (float)r*1.5f + 0.5f), (int)(w + 0.5f), 1,
                            (r >= 4)? top : body);
            }
        }
    }

    Image img = { 0 };
    img.data = px;
    img.width = W;
    img.height = H;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    PSP_SetTextureFormat(PSP_TEXTURE_5551);
    cloudTexture = LoadTextureFromImage(img);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    free(px);
}

static float gCloudScroll = 0.0f;

static void drawSkyTextured(float t)
{
    (void)t;
    if (skyTexture.id != 0)
        DrawTextureEx(skyTexture, (Vector2){ 0.0f, 0.0f }, 0.0f, 1.0f, WHITE);

    if (cloudTexture.id != 0)
    {
        float x0 = -fmodf(gCloudScroll, 512.0f);
        DrawTextureEx(cloudTexture, (Vector2){ x0, 0.0f }, 0.0f, 1.0f, WHITE);
        DrawTextureEx(cloudTexture, (Vector2){ x0 + 512.0f, 0.0f }, 0.0f, 1.0f, WHITE);
    }
}

static void drawThunderGlow(const StormInfo *st)
{
    if (!st->active || st->flash <= 0.02f) return;
    int f = (int)(255.0f*st->flash);
    if (f > 255) f = 255;
    unsigned int id = (unsigned)st->id;
    int x = st->x0*2;
    vr(0, 0, VW, VH, (Color){ 160, 212, 224, (unsigned char)(f*0.14f) });
    int w = (30 + (int)(hf(id, 791)*26.0f))*2;
    vr(x - w/2, 8, w, 6, (Color){ 154, 206, 216, (unsigned char)(f*0.26f) });
    vr(x - w/2 + 14, 16, w - 20, 6, (Color){ 136, 190, 200, (unsigned char)(f*0.21f) });
    vr(x - w/2 - 16, 24, w + 32, 4, (Color){ 118, 172, 184, (unsigned char)(f*0.16f) });
    vr(x - 104, 32, 208, 3, (Color){ 102, 156, 168, (unsigned char)(f*0.10f) });
    vr(x - 68, 168, 136, 10, (Color){ 142, 194, 204, (unsigned char)(f*0.16f) });
    vr(x - 116, 178, 232, 6, (Color){ 122, 172, 184, (unsigned char)(f*0.10f) });
    int fx = (16 + (int)(hf(id, 792)*200.0f))*2;
    vr(fx - 44, 40, 88, 8, (Color){ 134, 186, 198, (unsigned char)(f*0.12f) });
    vr(fx - 68, 50, 136, 5, (Color){ 114, 166, 180, (unsigned char)(f*0.08f) });
}

static void drawLightning(const StormInfo *st)
{
    if (!st->active || st->flash <= 0.03f) return;
    int x = st->x0*2;
    int y = 8;
    int yEnd = st->y1*2;
    unsigned int id = (unsigned)st->id;
    int bright = (int)(255.0f*st->flash);
    if (bright > 255) bright = 255;
    Color core = { (unsigned char)bright, (unsigned char)(bright*0.98f), (unsigned char)bright, 255 };
    Color glow = { (unsigned char)(bright*0.45f), (unsigned char)(bright*0.55f), (unsigned char)bright, 230 };
    while (y < yEnd)
    {
        int step = 6 + (int)(hf(id*100u + (unsigned)y, 781)*8.0f);
        int nx = x + (int)((hf(id*100u + (unsigned)y, 782) - 0.5f)*22.0f);
        if (nx < 16) nx = 16;
        if (nx > VW - 16) nx = VW - 16;
        for (int yy = y; yy < y + step && yy < yEnd; yy++)
        {
            int xx = x + (nx - x)*(yy - y)/step;
            vr(xx, yy, 1, 1, core);
            if (st->flash > 0.35f)
            {
                vr(xx - 1, yy, 1, 1, glow);
                vr(xx + 1, yy, 1, 1, glow);
            }
        }
        if ((y > (yEnd / 3)) && hf(id, 783) > 0.35f && (y % 14) == 0)
        {
            int bx = nx, by = y + step;
            for (int k = 0; k < 5 && by < yEnd - 8; k++)
            {
                bx += (int)((hf(id*17u + (unsigned)k, 784) - 0.5f)*16.0f);
                by += 6;
                vr(bx, by, 1, 4, glow);
                if (k < 3) vr(bx, by, 1, 2, core);
            }
        }
        x = nx;
        y += step;
    }
}

static void drawRain(float t)
{
    for (int i = 0; i < 260; i++)
    {
        unsigned int id = (unsigned)i;
        float rx = hf(id, 761);
        float sp = (155.0f + 95.0f*hf(id, 763))*2.0f;
        float wind = (14.0f + 20.0f*hf(id, 764))*2.0f;
        float hitY = (96.0f + 38.0f*hf(id, 765))*2.0f;
        float startY = -44.0f;
        float fallT = (hitY - startY)/sp;
        float totalT = fallT + 0.30f;
        float tt = fmodf(t + hf(id, 766)*totalT, totalT);
        float xh = fmodf(rx*600.0f + wind*(t - (tt > fallT? (tt - fallT) : 0.0f)) + 60.0f, 600.0f) - 60.0f;

        if (tt < fallT)
        {
            float p = tt/fallT;
            float y = startY + p*(hitY - startY);
            float fade = 1.0f;
            if (p > 0.70f) fade = 1.0f - (p - 0.70f)/0.30f*0.82f;
            int len = 2 + (i % 3);
            if (p > 0.88f) len = 1 + (i % 2);
            float baseA = ((i % 5) == 0)? 130.0f : ((i % 5) == 1? 105.0f : ((i % 5) == 2? 88.0f : 118.0f));
            float alpha = baseA*fade;
            if (alpha < 4.0f) continue;
            Color c = ((i % 5) == 0)? (Color){ 194, 236, 240, (unsigned char)alpha } :
                      ((i % 5) == 1)? (Color){ 166, 214, 220, (unsigned char)alpha } :
                      ((i % 5) == 2)? (Color){ 144, 190, 198, (unsigned char)alpha } :
                                      (Color){ 178, 224, 230, (unsigned char)alpha };
            int py = (int)y;
            int h = len*3;
            int px = (int)(xh + (wind/sp)*(float)(h*0.5f));
            vr(px, py, 1, h, c);
        }
        else
        {
            float s = tt - fallT;
            float u = s/0.30f;
            if (u > 1.0f) continue;
            int ix = (int)xh;
            int iy = (int)hitY;
            int a = (int)((1.0f - u)*185.0f);
            if (a < 5) continue;
            int hw = 2 + (int)(u*9.0f);
            vr(ix - hw, iy, 1, 1, (Color){ 158, 208, 214, (unsigned char)(a*0.75f) });
            vr(ix + hw, iy, 1, 1, (Color){ 158, 208, 214, (unsigned char)(a*0.75f) });
            if (u < 0.55f)
                vr(ix - 1, iy, 3, 1, (Color){ 214, 244, 248, (unsigned char)a });
            float rise = storm_sinf(u*3.14159f);
            if (u < 0.75f)
            {
                int h = 1 + (int)(rise*6.0f);
                vr(ix, iy - h, 1, 3, (Color){ 190, 232, 238, (unsigned char)a });
            }
        }
    }
}

static void drawMist(float t, float flash)
{
    Color base = mixc((Color){ 108, 160, 170, 255 },
                      (Color){ 208, 236, 240, 255 }, flash*0.82f);

    for (int r = 0; r < 18; r++)
    {
        int y = 160 + r*2;
        int off = (int)(t*(7.0f + (float)r*0.8f)) % 600;
        int a = (int)(26.0f + 14.0f*hf((unsigned)(r % 10), 901) + 32.0f*flash);
        if (a > 190) a = 190;
        for (int k = -1; k <= 1; k++)
        {
            int x = k*600 + 24 - off + (int)(hf((unsigned)((r % 10) + 19), 903)*104.0f);
            int w = 300 + (int)(hf((unsigned)((r % 10) + 19), 904)*220.0f);
            vr(x, y, w, 2, (Color){ base.r, base.g, base.b, (unsigned char)a });
        }
    }

    for (int r = 0; r < 10; r++)
    {
        int y = 226 + r*4;
        int off = (int)(t*(4.0f + (float)r*1.0f)) % 560;
        int a = (int)(18.0f + 10.0f*hf((unsigned)((r % 5) + 40), 905) + 26.0f*flash);
        if (a > 160) a = 160;
        for (int k = -1; k <= 1; k++)
        {
            int x = k*560 + 36 - off + (int)(hf((unsigned)((r % 5) + 50), 906)*80.0f);
            int w = 360 + (int)(hf((unsigned)((r % 5) + 50), 907)*160.0f);
            vr(x, y, w, 2, (Color){ base.r, base.g, base.b, (unsigned char)a });
        }
    }

    for (int i = 0; i < 36; i++)
    {
        unsigned int id = (unsigned)i;
        float sp = (5.0f + 28.0f*hf(id, 910))*2.0f;
        int x = (int)(hf(id, 911)*560.0f + t*sp);
        x %= 600; if (x < 0) x += 600; x -= 60;
        int y = 192 + (int)(hf(id, 912)*72.0f);
        int w = (10 + (int)(hf(id, 913)*22.0f))*2;
        int h = 2;
        int a = (int)(24.0f + 20.0f*hf(id, 914) + 28.0f*flash);
        if (a > 165) a = 165;
        vr(x, y, w, h, (Color){ base.r, base.g, base.b, (unsigned char)a });
        vr(x + 8, y + h, w > 24? w - 16 : 6, 1,
           (Color){ base.r, base.g, base.b, (unsigned char)(a*2/3) });
    }

    for (int i = 0; i < 14; i++)
    {
        unsigned int id = (unsigned)i;
        int x = (int)((hf(id, 920)*240.0f + 40.0f*hf(id, 921))*2.0f);
        int y = 104 + (int)(hf(id, 922)*92.0f);
        int a = (int)(14.0f + 12.0f*hf(id, 923) + 22.0f*flash);
        if (a > 120) a = 120;
        vr(x, y, (18 + (int)(hf(id, 924)*24.0f))*2, 2,
           (Color){ base.r, base.g, base.b, (unsigned char)a });
    }
}

/* ---------------- mesh builder ---------------- */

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

static void mbTri(MeshBuf *b, int a, int c, int d)
{
    if (b->vc == 0) return;
    mbGrowI(b, b->ic + 3);
    b->idx[b->ic++] = (unsigned short)a;
    b->idx[b->ic++] = (unsigned short)c;
    b->idx[b->ic++] = (unsigned short)d;
}

static void mbAddBox(MeshBuf *b, float cx, float cy, float cz,
                     float sx, float sy, float sz)
{
    if (b->vc + 24 > MB_MAX_VERTS) return;
    float x0 = cx - sx*0.5f, x1 = cx + sx*0.5f;
    float y0 = cy - sy*0.5f, y1 = cy + sy*0.5f;
    float z0 = cz - sz*0.5f, z1 = cz + sz*0.5f;

    static const signed char fx[24] = {
        0,1,1,0,  0,0,1,1,  0,0,1,1,  0,1,1,0,  1,1,1,1,  0,0,0,0
    };
    static const signed char fy[24] = {
        0,0,1,1,  0,1,1,0,  1,1,1,1,  0,0,0,0,  0,1,1,0,  0,0,1,1
    };
    static const signed char fz[24] = {
        1,1,1,1,  0,0,0,0,  0,1,1,0,  0,0,1,1,  0,0,1,1,  0,1,1,0
    };
    static const signed char fn[6][3] = {
        { 0, 0, 1}, { 0, 0,-1}, { 0, 1, 0},
        { 0,-1, 0}, { 1, 0, 0}, {-1, 0, 0}
    };

    int base = b->vc;
    for (int i = 0; i < 24; i++)
    {
        int face = i / 4;
        mbVert(b,
               fx[i]? x1 : x0,
               fy[i]? y1 : y0,
               fz[i]? z1 : z0,
               (float)fn[face][0], (float)fn[face][1], (float)fn[face][2],
               0.0f, 0.0f);
    }
    for (int f = 0; f < 6; f++)
    {
        int o = base + f*4;
        mbTri(b, o, o + 1, o + 2);
        mbTri(b, o, o + 2, o + 3);
    }
}

static void mbAddQuad(MeshBuf *b, float x0, float y0, float z0,
                      float x1, float y1, float z1,
                      float x2, float y2, float z2,
                      float x3, float y3, float z3,
                      float nx, float ny, float nz)
{
    if (b->vc + 4 > MB_MAX_VERTS) return;
    int o = b->vc;
    mbVert(b, x0, y0, z0, nx, ny, nz, 0.0f, 0.0f);
    mbVert(b, x1, y1, z1, nx, ny, nz, 0.0f, 0.0f);
    mbVert(b, x2, y2, z2, nx, ny, nz, 0.0f, 0.0f);
    mbVert(b, x3, y3, z3, nx, ny, nz, 0.0f, 0.0f);
    mbTri(b, o, o + 1, o + 2);
    mbTri(b, o, o + 2, o + 3);
}

static void mbAddCone(MeshBuf *b, float cx, float yTop, float cz, float rTop,
                      float yBot, float rBot, int sides)
{
    const float stepA = 6.2831853f/(float)sides;
    for (int i = 0; i < sides; i++)
    {
        float a0 = (float)i*stepA;
        float a1 = (float)(i + 1)*stepA;
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        float ac = cosf((a0 + a1)*0.5f), as = sinf((a0 + a1)*0.5f);
        mbAddQuad(b,
                  cx + c0*rTop, yTop, cz + s0*rTop,
                  cx + c1*rTop, yTop, cz + s1*rTop,
                  cx + c1*rBot, yBot, cz + s1*rBot,
                  cx + c0*rBot, yBot, cz + s0*rBot,
                  ac, 0.25f, as);
    }
}

static void mbAddDisc(MeshBuf *b, float cx, float y, float cz,
                      float rx, float rz, int sides)
{
    if (b->vc + sides + 2 > MB_MAX_VERTS) return;
    int center = b->vc;
    mbVert(b, cx, y, cz, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    int ring = b->vc;
    const float stepA = 6.2831853f/(float)sides;
    for (int i = 0; i < sides; i++)
    {
        float a = (float)i*stepA;
        mbVert(b, cx + cosf(a)*rx, y, cz + sinf(a)*rz, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    }
    for (int i = 0; i < sides; i++)
        mbTri(b, center, ring + i, ring + ((i + 1)%sides));
}

static Mesh mbFinishCentered(MeshBuf *b, Vector3 *centerOut)
{
    Mesh m = { 0 };
    if (centerOut != NULL) *centerOut = (Vector3){ 0.0f, 0.0f, 0.0f };
    if (b->vc == 0) return m;

    float minx = b->v[0], maxx = minx;
    float miny = b->v[1], maxy = miny;
    float minz = b->v[2], maxz = minz;
    for (int i = 1; i < b->vc; i++)
    {
        float x = b->v[i*3], y = b->v[i*3+1], z = b->v[i*3+2];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
        if (z < minz) minz = z;
        if (z > maxz) maxz = z;
    }
    float cx = (minx + maxx)*0.5f, cy = (miny + maxy)*0.5f, cz = (minz + maxz)*0.5f;
    for (int i = 0; i < b->vc; i++)
    {
        b->v[i*3 + 0] -= cx;
        b->v[i*3 + 1] -= cy;
        b->v[i*3 + 2] -= cz;
    }
    if (centerOut != NULL) *centerOut = (Vector3){ cx, cy, cz };

    m.vertexCount = b->vc;
    m.triangleCount = b->ic/3;
    m.vertices = b->v;
    m.texcoords = b->uv;
    m.normals = b->n;
    m.indices = b->idx;
    b->v = NULL; b->n = NULL; b->uv = NULL; b->idx = NULL;
    b->vc = b->ic = b->vcap = b->icap = 0;
    return m;
}

/* ---------------- Sculta model assets ---------------- */

static const ScultaModelPart *scultaFindPart(const char *model, const char *slot)
{
    for (int i = 0; i < SCULTA_MODEL_PART_COUNT; i++)
    {
        if ((strcmp(scultaModelParts[i].model, model) == 0) &&
            (strcmp(scultaModelParts[i].slot, slot) == 0))
            return &scultaModelParts[i];
    }
    return NULL;
}

static void mbAppendSculta(MeshBuf *b, const ScultaModelPart *p,
                           float tx, float ty, float tz, float yaw, float scale)
{
    if ((p == NULL) || (b->vc + p->vcount > MB_MAX_VERTS)) return;
    int base = b->vc;
    float c = cosf(yaw), s = sinf(yaw);
    for (int i = 0; i < p->vcount; i++)
    {
        float x = p->verts[i*3 + 0]*scale;
        float y = p->verts[i*3 + 1]*scale;
        float z = p->verts[i*3 + 2]*scale;
        float nx = p->norms[i*3 + 0];
        float ny = p->norms[i*3 + 1];
        float nz = p->norms[i*3 + 2];
        float rx = x*c + z*s;
        float rz = -x*s + z*c;
        float rnx = nx*c + nz*s;
        float rnz = -nx*s + nz*c;
        float nl = sqrtf(rnx*rnx + ny*ny + rnz*rnz);
        if (nl > 1e-6f) { rnx /= nl; ny /= nl; rnz /= nl; }
        mbVert(b, rx + tx, y + ty, rz + tz, rnx, ny, rnz, 0.0f, 0.0f);
    }
    for (int k = 0; k + 2 < p->icount; k += 3)
        mbTri(b, base + p->indices[k], base + p->indices[k + 1], base + p->indices[k + 2]);
}

/* ---------------- orthographic side-view world ---------------- */

#define FG_PERIOD 320
#define FAR_PERIOD 240
#define MID_PERIOD 240
#define SCROLL_SPEED 42.0f
#define CAR_SCREEN_X 86.0f

#define VIEW_CX 120.0f
#define VIEW_CY 68.0f
#define CAM_C 0.9396926f
#define CAM_S 0.3420201f
#define Y_SW 2.8f
#define Z_ROAD_NEAR 14.0f
#define Z_CURB -50.0f
#define Z_SW_BACK -98.0f
#define TREE_Z -86.0f
#define LAMP_Z -88.0f
#define BUS_Z -82.5f

static inline float wyAt(float vy, float z)
{
    return VIEW_CY + (VIEW_CY - vy + z*CAM_S)/CAM_C;
}

static inline float vzAt(float vy, float yBase)
{
    return (vy - VIEW_CY - (VIEW_CY - yBase)*CAM_C)/CAM_S;
}

static Color scaleRgb(Color c, float f)
{
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return (Color){ (unsigned char)(c.r*f), (unsigned char)(c.g*f),
                    (unsigned char)(c.b*f), c.a };
}

static Material makeMat(Color c)
{
    Material m = LoadMaterialDefault();
    m.maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
    m.maps[MATERIAL_MAP_DIFFUSE].color = c;
    return m;
}

enum {
    P_SIDEWALK, P_SIDEWALK_LINE, P_SIDEWALK_SEAM, P_SIDEWALK_GRIME,
    P_CURB, P_CURB_DARK, P_ROAD_LIGHT, P_ROAD_DARK, P_ROAD_EDGE,
    P_MARKING, P_PUDDLE, P_PUDDLE_HI, P_DRAIN, P_DRAIN_BAR,
    P_MANHOLE, P_MANHOLE_DARK,
    P_TREE_TRUNK, P_LEAF_DARK, P_LEAF_LIGHT,
    P_LAMP_METAL, P_LAMP_HEAD_STEADY, P_LAMP_HEAD_BLINK,
    P_BUS_FRAME, P_BUS_GLASS, P_BUS_BENCH, P_BUS_SIGN, P_BUS_PALE, P_BUS_TUBE,
    P_LAMP_CONE_STEADY, P_LAMP_CONE_BLINK, P_LAMP_POOL_STEADY, P_LAMP_POOL_BLINK,
    P_BUS_CONE, P_BUS_POOL,
    P_SKY_BLDG_A, P_SKY_BLDG_B, P_SKY_BLDG_C, P_SKY_TRIM,
    P_WINDOW_LIT, P_WINDOW_DARK,
    P_MID_HEDGE, P_MID_HEDGE_HI, P_MID_TRUNK, P_MID_WALL, P_MID_TRIM,
    P_MID_WINDOW_LIT, P_MID_WINDOW_DARK,
    P_COUNT
};

typedef struct {
    Material mat;
    Color color;
    int unlit;
    int additive;
} PartDef;

static PartDef parts[P_COUNT];

static void partInit(int id, Color c, int unlit, int additive)
{
    parts[id].color = c;
    parts[id].unlit = unlit;
    parts[id].additive = additive;
    parts[id].mat = makeMat(c);
}

static void setPartAlpha(int id, float mult)
{
    Color base = parts[id].color;
    float a = (float)base.a*mult;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    parts[id].mat.maps[MATERIAL_MAP_DIFFUSE].color =
        (Color){ base.r, base.g, base.b, (unsigned char)a };
}

/* ---------------- layer tiles ---------------- */

typedef struct {
    MeshBuf mb;
    Mesh mesh;
    Vector3 center;
    int hasMesh;
    int baked;
} TilePart;

typedef struct {
    TilePart p[P_COUNT];
} TileSet;

static TileSet farTile, midTile, frontTile;

static void tileAddBox(TileSet *ts, int part, float cx, float cy, float cz,
                       float sx, float sy, float sz)
{
    mbAddBox(&ts->p[part].mb, cx, cy, cz, sx, sy, sz);
}

static void tileAppendModel(TileSet *ts, int part, const char *model, const char *slot,
                            float tx, float ty, float tz, float yaw, float scale)
{
    const ScultaModelPart *p = scultaFindPart(model, slot);
    if (p != NULL) mbAppendSculta(&ts->p[part].mb, p, tx, ty, tz, yaw, scale);
}

static void mbAddEllipsoid(MeshBuf *b, float cx, float cy, float cz,
                           float rx, float ry, float rz, int segs, int rings)
{
    if (b->vc + segs*(rings + 1) > MB_MAX_VERTS) return;
    for (int r = 0; r < rings; r++)
    {
        float lat0 = -1.5707963f + 3.14159265f*(float)r/(float)rings;
        float lat1 = -1.5707963f + 3.14159265f*(float)(r + 1)/(float)rings;
        float c0 = cosf(lat0), s0 = sinf(lat0);
        float c1 = cosf(lat1), s1 = sinf(lat1);
        for (int s = 0; s < segs; s++)
        {
            float lon0 = 6.2831853f*(float)s/(float)segs;
            float lon1 = 6.2831853f*(float)(s + 1)/(float)segs;
            float cl0 = cosf(lon0), sl0 = sinf(lon0);
            float cl1 = cosf(lon1), sl1 = sinf(lon1);
            int base = b->vc;
            mbVert(b, cx + rx*c0*cl0, cy + ry*s0, cz + rz*c0*sl0, c0*cl0, s0, c0*sl0, 0, 0);
            mbVert(b, cx + rx*c0*cl1, cy + ry*s0, cz + rz*c0*sl1, c0*cl1, s0, c0*sl1, 0, 0);
            mbVert(b, cx + rx*c1*cl1, cy + ry*s1, cz + rz*c1*sl1, c1*cl1, s1, c1*sl1, 0, 0);
            mbVert(b, cx + rx*c1*cl0, cy + ry*s1, cz + rz*c1*sl0, c1*cl0, s1, c1*sl0, 0, 0);
            mbTri(b, base, base + 1, base + 2);
            mbTri(b, base, base + 2, base + 3);
        }
    }
}

static void finishTile(TileSet *ts)
{
    for (int i = 0; i < P_COUNT; i++)
    {
        if (ts->p[i].mb.vc == 0) continue;
        ts->p[i].mesh = mbFinishCentered(&ts->p[i].mb, &ts->p[i].center);
        ts->p[i].hasMesh = 1;
    }
}

/* ---------------- world layers ---------------- */

static void buildFarTile(void)
{
    static const int widths[9] = { 24, 20, 32, 26, 22, 30, 28, 32, 26 };
    const int bpart[3] = { P_SKY_BLDG_A, P_SKY_BLDG_B, P_SKY_BLDG_C };
    const float zFront = -104.0f;
    const float depth = 6.0f;
    const float baseVy = 68.0f + (68.0f - 0.0f)*CAM_C + zFront*CAM_S;

    int x = 0;
    for (int b = 0; b < 9; b++)
    {
        int w = widths[b];
        int h = 22 + (int)(hf((unsigned)b, 712)*34.0f);
        int top = 96 - h;
        float H = (baseVy - (float)top)/CAM_C;

        tileAddBox(&farTile, bpart[b % 3],
                   (float)x + (float)w*0.5f, H*0.5f, zFront - depth*0.5f,
                   (float)w, H, depth);
        tileAddBox(&farTile, P_SKY_TRIM,
                   (float)x + (float)w*0.5f, H + 0.5f/CAM_C, zFront - depth*0.5f,
                   (float)w, 1.0f/CAM_C, depth + 0.2f);

        for (int wy = top + 4; wy < 92; wy += 6)
        {
            for (int wx = x + 3; wx < x + w - 2; wx += 4)
            {
                int lit = hf((unsigned)(b*37 + (wy << 4) + wx), 713) > 0.66f;
                float y0 = wyAt((float)wy + 2.0f, zFront + 0.05f);
                float y1 = wyAt((float)wy, zFront + 0.05f);
                mbAddQuad(&farTile.p[lit? P_WINDOW_LIT : P_WINDOW_DARK].mb,
                          (float)wx, y0, zFront + 0.05f,
                          (float)wx + 2.0f, y0, zFront + 0.05f,
                          (float)wx + 2.0f, y1, zFront + 0.05f,
                          (float)wx, y1, zFront + 0.05f,
                          0.0f, 0.0f, 1.0f);
            }
        }
        x += w;
    }
}

static void buildMidTile(void)
{
    const float zMid = -100.0f;
    const float baseVy = 68.0f + (68.0f - Y_SW)*CAM_C + zMid*CAM_S;

    /* low hedge wall strips at the layer base */
    tileAddBox(&midTile, P_MID_HEDGE, 120.0f, Y_SW + 1.6f/CAM_C,
               zMid + 0.3f, 240.0f, 3.2f/CAM_C, 2.0f);
    tileAddBox(&midTile, P_MID_HEDGE_HI, 120.0f, Y_SW + 0.5f/CAM_C,
               zMid + 1.5f, 240.0f, 1.0f/CAM_C, 0.8f);

    /* bushes: low-poly 3D ellipsoids with a trunk down to the pavement line */
    for (int i = 0; i < 6; i++)
    {
        int lx = 10 + (int)(hf((unsigned)i, 801)*222.0f);
        int cy = 77 + (int)(hf((unsigned)i, 802)*9.0f);
        int rw = 12 + (int)(hf((unsigned)i, 803)*10.0f);
        int rh = 9 + (int)(hf((unsigned)i, 804)*8.0f);
        float bx = (float)lx + (float)rw*0.5f;
        float bvy = (float)cy + (float)rh*0.5f;
        float bz = zMid - 0.6f;
        float by = wyAt(bvy, bz);
        mbAddEllipsoid(&midTile.p[P_MID_HEDGE].mb, bx, by, bz,
                       (float)rw*0.5f, (float)rh*0.5f/CAM_C, (float)rw*0.36f, 6, 4);
        mbAddEllipsoid(&midTile.p[P_MID_HEDGE_HI].mb, bx + 0.8f, by + 0.5f, bz + 1.5f,
                       (float)rw*0.30f, (float)rh*0.28f/CAM_C, (float)rw*0.22f, 6, 3);
        float yb = by - (float)rh*0.5f/CAM_C*0.8f;
        tileAddBox(&midTile, P_MID_TRUNK, bx, (Y_SW + yb)*0.5f, bz,
                   1.4f, (yb > Y_SW)? (yb - Y_SW) : 0.2f, 1.4f);
    }

    /* three small houses from the Sculta building models */
    for (int i = 0; i < 3; i++)
    {
        int lx = 24 + i*86 + (int)(hf((unsigned)i, 805)*14.0f);
        int hw = 20 + (int)(hf((unsigned)i, 806)*12.0f);
        const char *style = (i == 0)? "building_1" : ((i == 1)? "building_3" : "building_1");
        float scale = (float)hw/7.0f;
        float tx = (float)lx + (float)hw*0.5f;
        tileAppendModel(&midTile, P_MID_WALL, style, "wall",
                        tx, Y_SW, zMid + 0.5f, 1.5707963f, scale);
        tileAppendModel(&midTile, P_MID_TRIM, style, "trim",
                        tx, Y_SW, zMid + 0.5f, 1.5707963f, scale);
        tileAppendModel(&midTile, P_MID_WINDOW_LIT, style, "window",
                        tx, Y_SW, zMid + 0.5f, 1.5707963f, scale);
        tileAppendModel(&midTile, P_MID_WINDOW_DARK, style, "pane_dark",
                        tx, Y_SW, zMid + 0.5f, 1.5707963f, scale);
    }
    (void)baseVy;
}

static void buildFrontTile(void)
{
    /* Road and pavement as real 3D slabs: camera pitch turns their z depth into
       the screen-space bands the 2D version paints with rectangles. */
    float zSplit = (124.0f - (68.0f + 68.0f*CAM_C))/CAM_S;

    tileAddBox(&frontTile, P_ROAD_LIGHT, 160.0f, -0.25f, (Z_CURB + zSplit)*0.5f,
               320.0f, 0.5f, zSplit - Z_CURB);
    tileAddBox(&frontTile, P_ROAD_DARK, 160.0f, -0.25f, (zSplit + Z_ROAD_NEAR)*0.5f,
               320.0f, 0.5f, Z_ROAD_NEAR - zSplit);
    tileAddBox(&frontTile, P_ROAD_EDGE, 160.0f, 0.015f, Z_CURB + 0.7f,
               320.0f, 0.03f, 1.4f);

    tileAddBox(&frontTile, P_CURB, 160.0f, Y_SW*0.5f, Z_CURB - 1.0f,
               320.0f, Y_SW, 2.0f);
    tileAddBox(&frontTile, P_CURB_DARK, 160.0f, 0.2f, Z_CURB + 0.08f,
               320.0f, 0.5f, 0.16f);
    tileAddBox(&frontTile, P_SIDEWALK, 160.0f, Y_SW - 0.25f,
               (Z_CURB - 2.0f + Z_SW_BACK)*0.5f,
               320.0f, 0.5f, (Z_CURB - 2.0f) - Z_SW_BACK);

    float zLine = vzAt(104.0f, Y_SW);
    tileAddBox(&frontTile, P_SIDEWALK_LINE, 160.0f, Y_SW + 0.015f, zLine,
               320.0f, 0.03f, 1.6f);
    for (int x = 8; x < 320; x += 16)
    {
        tileAddBox(&frontTile, P_SIDEWALK_SEAM, (float)x, Y_SW + 0.015f,
                   (Z_CURB - 2.0f + Z_SW_BACK)*0.5f,
                   0.9f, 0.03f, (Z_CURB - 2.0f) - Z_SW_BACK);
    }
    for (int i = 0; i < 30; i++)
    {
        int x = (int)(hf((unsigned)i, 721)*316.0f);
        float vy = 98.0f + hf((unsigned)i, 722)*13.0f;
        float z = vzAt(vy, Y_SW);
        if (z < Z_SW_BACK + 1.0f || z > Z_CURB - 3.0f) continue;
        tileAddBox(&frontTile, P_SIDEWALK_GRIME, (float)x + 0.5f,
                   Y_SW + 0.015f, z, 1.0f + (float)(i & 1), 0.03f, 1.5f);
    }

    /* road markings, drain, manhole */
    for (int x = 14; x < 300; x += 54)
    {
        float z = vzAt(127.0f, 0.0f);
        tileAddBox(&frontTile, P_MARKING, (float)x + 13.0f, 0.02f, z,
                   26.0f, 0.04f, 2.0f/CAM_S);
    }
    tileAddBox(&frontTile, P_DRAIN, 97.0f, 1.6f, Z_CURB - 0.15f, 10.0f, 1.7f, 0.25f);
    for (int i = 0; i < 4; i++)
        tileAddBox(&frontTile, P_DRAIN_BAR, 93.0f + (float)i*2.0f, 1.6f,
                   Z_CURB + 0.03f, 0.8f, 1.7f, 0.15f);

    {
        float z = vzAt(124.5f, 0.0f);
        mbAddDisc(&frontTile.p[P_MANHOLE].mb, 189.0f, 0.03f, z,
                  7.0f, 10.25f, 12);
        mbAddDisc(&frontTile.p[P_MANHOLE_DARK].mb, 189.0f, 0.04f, z,
                  5.0f, 7.3f, 12);
    }

    /* puddles as flat 3D discs on the pavement/road surfaces */
    {
        float zs1 = vzAt(107.5f, Y_SW);
        mbAddDisc(&frontTile.p[P_PUDDLE].mb, 112.0f, Y_SW + 0.025f, zs1,
                  9.0f, 2.9f, 10);
        mbAddDisc(&frontTile.p[P_PUDDLE_HI].mb, 112.0f, Y_SW + 0.035f, zs1 - 0.8f,
                  5.0f, 1.1f, 10);

        float zr1 = vzAt(121.5f, 0.0f);
        mbAddDisc(&frontTile.p[P_PUDDLE].mb, 148.0f, 0.025f, zr1,
                  14.0f, 4.4f, 12);
        mbAddDisc(&frontTile.p[P_PUDDLE_HI].mb, 148.0f, 0.035f, zr1 - 1.2f,
                  7.0f, 1.4f, 12);

        float zr2 = vzAt(132.0f, 0.0f);
        mbAddDisc(&frontTile.p[P_PUDDLE].mb, 43.0f, 0.025f, zr2,
                  13.0f, 2.9f, 12);

        float zr3 = vzAt(118.0f, 0.0f);
        mbAddDisc(&frontTile.p[P_PUDDLE].mb, 220.0f, 0.025f, zr3,
                  10.0f, 2.9f, 12);
    }

    /* trees, lamps and the bus shelter, all real Sculta 3D models */
    const float treeScale = 10.5f;
    for (int ti = 0; ti < 2; ti++)
    {
        float tx = (ti == 0)? 26.0f : 218.0f;
        unsigned seed = (ti == 0)? 1u : 2u;
        float yaw = hf(seed, 731)*6.2831853f;
        tileAppendModel(&frontTile, P_TREE_TRUNK, "tree", "trunk",
                        tx, Y_SW, TREE_Z, yaw, treeScale);
        tileAppendModel(&frontTile, P_LEAF_DARK, "tree", "leaf_dark",
                        tx, Y_SW, TREE_Z, yaw, treeScale);
        tileAppendModel(&frontTile, P_LEAF_LIGHT, "tree", "leaf_light",
                        tx, Y_SW, TREE_Z, yaw, treeScale);
    }

    const float lampScale = 11.0f;
    const float lampXs[3] = { 70.0f, 198.0f, 288.0f };
    const float lampDirs[3] = { 1.0f, -1.0f, -1.0f };
    const int blinkIdx = 1;
    for (int li = 0; li < 3; li++)
    {
        float tx = lampXs[li];
        float yaw = (lampDirs[li] > 0.0f)? 3.14159265f : 0.0f;
        tileAppendModel(&frontTile, P_LAMP_METAL, "lamp", "metal",
                        tx, Y_SW, LAMP_Z, yaw, lampScale);
        int lensPart = (li == blinkIdx)? P_LAMP_HEAD_BLINK : P_LAMP_HEAD_STEADY;
        tileAppendModel(&frontTile, lensPart, "lamp", "lens",
                        tx, Y_SW, LAMP_Z, yaw, lampScale);

        float headX = tx + lampDirs[li]*1.04f*lampScale;
        float headY = Y_SW + 3.405f*lampScale;
        /* The model lens sits under the housing, hidden by the downward ortho
           camera; add a visible 3D light face on the housing's camera side. */
        tileAddBox(&frontTile, lensPart, headX, headY, LAMP_Z + 1.95f,
                   4.4f, 1.6f, 0.5f);
        int conePart = (li == blinkIdx)? P_LAMP_CONE_BLINK : P_LAMP_CONE_STEADY;
        int poolPart = (li == blinkIdx)? P_LAMP_POOL_BLINK : P_LAMP_POOL_STEADY;
        mbAddCone(&frontTile.p[conePart].mb, headX, headY - 0.6f, LAMP_Z,
                  2.0f, Y_SW, 23.0f, 6);
        mbAddDisc(&frontTile.p[poolPart].mb, headX, 0.08f, vzAt(125.0f, 0.0f),
                  10.0f, 6.0f, 12);
    }

    const float busScale = 11.0f;
    const float busTx = 129.5f;
    tileAppendModel(&frontTile, P_BUS_FRAME, "bus_stop", "frame",
                    busTx, Y_SW, BUS_Z, 1.5707963f, busScale);
    tileAppendModel(&frontTile, P_BUS_GLASS, "bus_stop", "glass",
                    busTx, Y_SW, BUS_Z, 1.5707963f, busScale);
    tileAppendModel(&frontTile, P_BUS_BENCH, "bus_stop", "bench",
                    busTx, Y_SW, BUS_Z, 1.5707963f, busScale);
    /* 2D-style bus sign on the right of the shelter, built as 3D boxes so its
       face points at the camera instead of edge-on along the street. */
    {
        float sx = busTx + 28.5f;
        float sz = BUS_Z + 0.8f;
        tileAddBox(&frontTile, P_BUS_FRAME, sx, Y_SW + 18.1f, sz,
                   2.0f, 36.2f, 1.2f);
        tileAddBox(&frontTile, P_BUS_SIGN, sx, Y_SW + 30.3f, sz + 0.4f,
                   13.0f, 11.7f, 1.2f);
        tileAddBox(&frontTile, P_BUS_PALE, sx, Y_SW + 29.8f, sz + 1.1f,
                   7.0f, 4.2f, 0.4f);
    }
    /* glowing tube strip at the shelter's camera-side roof edge (the model tube is
       hidden under the roof from the raised ortho camera). */
    tileAddBox(&frontTile, P_BUS_TUBE, busTx, Y_SW + 2.3f*busScale, BUS_Z + 2.1f,
               22.0f, 1.4f, 0.5f);
    {
        float tubeZ = BUS_Z - 0.7f*busScale;
        float tubeY = Y_SW + 2.3f*busScale;
        mbAddCone(&frontTile.p[P_BUS_CONE].mb, busTx, tubeY - 0.4f, tubeZ,
                  5.0f, Y_SW, 21.0f, 6);
        mbAddDisc(&frontTile.p[P_BUS_POOL].mb, busTx, Y_SW + 0.06f,
                  vzAt(109.5f, Y_SW), 8.0f, 4.0f, 12);
    }
}

/* ---------------- tracked car motion ---------------- */

typedef struct {
    float jx, jy, bob, gshift, tear;
    int glitch;
} CarMotion;

static CarMotion carMotion(float t)
{
    CarMotion m;
    m.bob = 0.36f*storm_sinf(t*12.3f) + 0.15f*storm_sinf(t*21.7f + 1.3f);
    m.jx  = 0.42f*storm_sinf(t*8.6f) + 0.18f*storm_sinf(t*17.4f + 0.6f);
    m.jy  = 0.16f*storm_sinf(t*15.1f + 2.1f);
    m.glitch = 0;
    m.gshift = 0.0f;
    m.tear = 0.0f;

    const float gp = 2.8f;
    int gslot = (int)(t/gp);
    float gl = t - (float)gslot*gp;
    if (hf((unsigned)gslot, 934) < 0.65f)
    {
        float gs = 0.35f + hf((unsigned)gslot, 935)*1.7f;
        float gd = 0.08f + hf((unsigned)gslot, 936)*0.08f;
        if (gl >= gs && gl < gs + gd)
        {
            float env = 1.0f - (gl - gs)/gd;
            m.glitch = 1;
            m.gshift = (hf((unsigned)(gslot*131 + (int)((gl - gs)*60.0f)), 937) - 0.5f)*3.0f*env;
            m.tear = hf((unsigned)(gslot*131 + (int)((gl - gs)*60.0f)), 938);
        }
    }
    return m;
}

/* ---------------- dynamic model templates ---------------- */

typedef struct {
    Mesh mesh;
    Vector3 center;
    int baked;
} ModelPart;

static int bakeMesh(Mesh *mesh)
{
    if ((mesh == NULL) || (mesh->vertices == NULL)) return 0;
    pspGePack(mesh, false);
    unsigned int *key = (mesh->vboId != NULL)? mesh->vboId : (unsigned int *)mesh->vertices;
    return pspGeFind(key) != NULL;
}

static ModelPart buildModelPartEx(const char *model, const char *slot, float yaw, float scale,
                                  float ystretch)
{
    ModelPart mp = { 0 };
    MeshBuf b;
    memset(&b, 0, sizeof(b));
    const ScultaModelPart *p = scultaFindPart(model, slot);
    if (p != NULL) mbAppendSculta(&b, p, 0.0f, 0.0f, 0.0f, yaw, scale);
    mp.mesh = mbFinishCentered(&b, &mp.center);
    if ((ystretch != 1.0f) && (mp.mesh.vertices != NULL))
    {
        mp.center.y *= ystretch;
        for (int i = 0; i < mp.mesh.vertexCount; i++)
            mp.mesh.vertices[i*3 + 1] *= ystretch;
    }
    if (mp.mesh.vertices != NULL) mp.baked = bakeMesh(&mp.mesh);
    return mp;
}

static ModelPart buildModelPart(const char *model, const char *slot, float yaw, float scale)
{
    return buildModelPartEx(model, slot, yaw, scale, 1.0f);
}

static void drawModelPart(const ModelPart *mp, Material *mat, Matrix base, int unbaked)
{
    if (mp->mesh.vertices == NULL) return;
    Matrix tf = MatrixMultiply(MatrixTranslate(mp->center.x, mp->center.y, mp->center.z), base);
    if (!mp->baked || unbaked)
        DrawMesh(mp->mesh, *mat, tf);
    else
    {
        Matrix t = tf;
        DrawMeshInstanced(mp->mesh, *mat, &t, 1);
    }
}

static void drawUnitBox(Mesh *mesh, int *baked, Material *mat, Matrix base,
                        float cx, float cy, float cz, float sx, float sy, float sz)
{
    Matrix local = MatrixMultiply(MatrixScale(sx, sy, sz), MatrixTranslate(cx, cy, cz));
    Matrix tf = MatrixMultiply(local, base);
    if (*baked) DrawMeshInstanced(*mesh, *mat, &tf, 1);
    else DrawMesh(*mesh, *mat, tf);
}

/* ---------------- cars ---------------- */

typedef struct {
    float scale;
    float widthPx;
    Color body;
} CarDef;

static const CarDef carDefs[7] = {
    { 9.88f, 42.0f, {  88, 110, 176, 255 } },  // 0 sedan
    { 9.88f, 42.0f, { 198, 170,  54, 255 } },  // 1 taxi
    { 8.45f, 41.0f, {  76, 108, 118, 255 } },  // 2 van
    { 9.28f, 32.0f, {  62, 128,  86, 255 } },  // 3 compact
    { 7.75f, 62.0f, { 186, 156,  96, 255 } },  // 4 bus
    { 8.28f, 48.0f, { 132, 136, 144, 255 } },  // 5 box truck
    { 10.35f, 44.0f, { 178,  46,  42, 255 } }, // 6 player red
};

static const char *carModelNames[7] = {
    "car_sedan", "car_taxi", "car_van", "car_compact", "car_bus", "car_truck", "car_player"
};

typedef struct {
    ModelPart body, trim, glass, lights, tails;
    Material bodyMat;
} CarModel;

static CarModel carModels[7];
static Material matCarTrim, matCarGlass, matCarHead, matCarTail;
static Material matSmoke, matBeam, matGlitchCyan, matGlitchRed;
static Material matPedCoat[5], matPedPants[5], matPedSkin[5], matPedUmb[5];
static Material matHair;

static const float carYStretch[7] = { 1.45f, 1.30f, 1.40f, 1.60f, 1.10f, 1.08f, 1.50f };

static void buildCarModel(CarModel *cm, int kind)
{
    const char *model = carModelNames[kind];
    float s = carDefs[kind].scale;
    float ys = carYStretch[kind];
    cm->body = buildModelPartEx(model, "body", 1.5707963f, s, ys);
    cm->trim = buildModelPartEx(model, "trim", 1.5707963f, s, ys);
    cm->glass = buildModelPartEx(model, "glass", 1.5707963f, s, ys);
    cm->lights = buildModelPartEx(model, "headlight", 1.5707963f, s, ys);
    cm->tails = buildModelPartEx(model, "taillight", 1.5707963f, s, ys);
    cm->bodyMat = makeMat(carDefs[kind].body);
}

static void drawCarLit(CarModel *cm, float x, float y, float z)
{
    Matrix base = MatrixTranslate(x, y, z);
    drawModelPart(&cm->body, &cm->bodyMat, base, 0);
    drawModelPart(&cm->trim, &matCarTrim, base, 0);
    drawModelPart(&cm->glass, &matCarGlass, base, 0);
}

static void drawCarLights(CarModel *cm, float x, float y, float z)
{
    Matrix base = MatrixTranslate(x, y, z);
    drawModelPart(&cm->lights, &matCarHead, base, 0);
    drawModelPart(&cm->tails, &matCarTail, base, 0);
}

/* ---------------- pedestrians ---------------- */

typedef struct {
    float side;
    float base;
    float dir;
    float speed;
    float phase;
    float feetY;
    int idle;
    int umbrella;
    Color coat, pants, skin, umb;
} PedDef;

static const PedDef peds[] = {
    { -1.0f,  34.0f,  1.0f,  9.5f, 0.3f, 110.5f, 0, 1, { 116,  58,  52, 255 }, { 54, 40, 44, 255 },
      { 184, 150, 128, 255 }, { 150,  96,  58, 255 } },
    {  1.0f, 122.0f, -1.0f,  8.5f, 1.7f, 106.5f, 0, 0, {  58,  86, 104, 255 }, { 40, 44, 54, 255 },
      { 176, 142, 120, 255 }, {   0,   0,   0, 255 } },
    { -1.0f, 216.0f,  1.0f,  8.0f, 2.9f, 110.5f, 0, 1, {  48,  78,  84, 255 }, { 44, 38, 42, 255 },
      { 190, 158, 134, 255 }, {  70, 112, 118, 255 } },
    {  1.0f, 272.0f, -1.0f, 10.0f, 4.1f, 106.5f, 0, 0, {  86,  90,  66, 255 }, { 52, 44, 46, 255 },
      { 172, 138, 116, 255 }, {   0,   0,   0, 255 } },
    {  1.0f, 136.0f,  0.0f,  0.0f, 5.4f, 110.5f, 1, 1, {  62,  90,  98, 255 }, { 42, 40, 48, 255 },
      { 186, 154, 130, 255 }, { 132,  86,  62, 255 } },
};

#define PED_COUNT ((int)(sizeof(peds)/sizeof(peds[0])))
#define PED_SCALE 10.8f

enum { PEDM_PANTS, PEDM_COAT, PEDM_SKIN, PEDM_HAIR, PEDM_UMBRELLA, PEDM_COUNT };
static const char *pedModelSlots[PEDM_COUNT] = { "pants", "coat", "skin", "hair", "umbrella" };
static ModelPart pedParts[PEDM_COUNT];

static void drawPedestriansLit(float t, float camFrontX)
{
    for (int k = -1; k <= 1; k++)
    {
        float shift = (float)k*FG_PERIOD - camFrontX;
        if (shift >= 240.0f || shift + FG_PERIOD <= 0.0f) continue;
        for (int i = 0; i < PED_COUNT; i++)
        {
            const PedDef *p = &peds[i];
            float x = p->base;
            if (!p->idle)
            {
                x = fmodf(p->base + p->dir*p->speed*t, (float)FG_PERIOD);
                if (x < 0.0f) x += (float)FG_PERIOD;
            }
            float wx = shift + x;
            if (wx < -20.0f || wx > 260.0f) continue;

            float cycle = p->idle? 0.0f : (t*(4.6f + fabsf(p->speed)*0.18f) + p->phase);
            float bob = p->idle? 0.0f : fabsf(storm_sinf(cycle*2.0f))*0.65f;
            float z = vzAt(p->feetY, Y_SW);
            float wy = Y_SW + bob/CAM_C;
            float yaw = (p->dir < 0.0f)? -1.5707963f : 1.5707963f;
            Matrix base = MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(wx, wy, z));

            Material *mats[5] = {
                &matPedPants[i], &matPedCoat[i], &matPedSkin[i], &matHair, &matPedUmb[i]
            };
            drawModelPart(&pedParts[PEDM_PANTS], mats[0], base, 0);
            drawModelPart(&pedParts[PEDM_COAT], mats[1], base, 0);
            drawModelPart(&pedParts[PEDM_SKIN], mats[2], base, 0);
            drawModelPart(&pedParts[PEDM_HAIR], mats[3], base, 0);
            if (p->umbrella) drawModelPart(&pedParts[PEDM_UMBRELLA], mats[4], base, 0);
        }
    }
}

/* ---------------- traffic (screen-space x, same rules as the 2D demo) ---------------- */

#define TRAFFIC_COUNT 6
#define TRAFFIC_ONSCREEN_MAX 3
#define TRAFFIC_SCREEN_W 240.0f

typedef struct {
    float x;
    float speed;
    float yOff;
    float phase;
    int kind;
    int parked;
    int entryLeft;
    float dwell;
    float stopCooldown;
    float wheel;
    float bob;
} TrafficCar;

static TrafficCar traffic[TRAFFIC_COUNT];
static float trafficSpawnTimer = 0.0f;
static int trafficNextToSpawn = 0;

static float trafficWidth(int kind)
{
    switch (kind)
    {
        case 3: return 32.0f;
        case 4: return 62.0f;
        case 5: return 48.0f;
        default: return 42.0f;
    }
}

static float trafficFront(int kind)
{
    switch (kind)
    {
        case 3: return 28.0f;
        case 2: return 41.0f;
        case 4: return 60.0f;
        case 5: return 46.0f;
        default: return 42.0f;
    }
}

static void initTraffic(void)
{
    static const struct {
        float x, speed, yOff; int kind, parked, entryLeft;
    } defs[TRAFFIC_COUNT] = {
        { 174.0f, 50.0f, -4.0f, 1, 0, 1 },
        {  24.0f, 47.0f, -8.0f, 0, 0, 1 },
        { -38.0f, 68.0f, -3.0f, 3, 0, 1 },
        {   0.0f, 28.0f, -7.0f, 4, 1, 0 },
        {   0.0f, 34.0f, -6.0f, 5, 1, 0 },
        {   0.0f, 31.0f, -7.0f, 2, 1, 0 },
    };
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        traffic[i].x = defs[i].x;
        traffic[i].speed = defs[i].speed;
        traffic[i].yOff = defs[i].yOff;
        traffic[i].kind = defs[i].kind;
        traffic[i].parked = defs[i].parked;
        traffic[i].entryLeft = defs[i].entryLeft;
        traffic[i].phase = (float)i*1.37f;
        traffic[i].dwell = 0.0f;
        traffic[i].stopCooldown = 0.0f;
        traffic[i].wheel = traffic[i].phase;
        traffic[i].bob = 0.0f;
    }
    trafficSpawnTimer = 0.0f;
    trafficNextToSpawn = 3;
}

static void updateTraffic(float camFrontX, float scrollSpeed, float dt)
{
    if (trafficSpawnTimer > 0.0f) trafficSpawnTimer -= dt;

    float stopX = fmodf(130.0f - camFrontX, (float)FG_PERIOD);
    if (stopX < 0.0f) stopX += (float)FG_PERIOD;
    if (stopX > 240.0f) stopX -= (float)FG_PERIOD;

    int active = 0;
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        TrafficCar *c = &traffic[i];
        if (c->parked) continue;
        active++;

        if (c->stopCooldown > 0.0f) c->stopCooldown -= dt;

        float w = trafficWidth(c->kind);
        float rel = c->speed - scrollSpeed;
        int dwelling = 0;

        if (c->kind == 4)
        {
            if (c->dwell > 0.0f)
            {
                c->dwell -= dt;
                rel = -scrollSpeed;
                dwelling = 1;
                if (c->dwell <= 0.0f)
                {
                    c->dwell = 0.0f;
                    c->stopCooldown = 5.0f;
                }
            }
            else if ((c->stopCooldown <= 0.0f) && (stopX > 0.0f) && (stopX < 230.0f) &&
                     (stopX <= c->x + 44.0f) && (stopX >= c->x + 16.0f))
            {
                c->dwell = 1.6f;
                rel = -scrollSpeed;
                dwelling = 1;
            }
        }

        c->wheel += (dwelling? 0.0f : c->speed)*0.55f*dt;
        c->x += rel*dt;

        if (rel >= 0.0f)
        {
            if (c->x >= TRAFFIC_SCREEN_W)
            {
                c->parked = 1;
                c->entryLeft = 1;
                c->dwell = 0.0f;
            }
        }
        else
        {
            if (c->x + w <= 0.0f)
            {
                c->parked = 1;
                c->entryLeft = 0;
                c->dwell = 0.0f;
            }
        }
        if (!c->parked && ((c->x < -90.0f) || (c->x > 300.0f)))
        {
            c->parked = 1;
            c->entryLeft = (c->x > 0.0f)? 1 : 0;
            c->dwell = 0.0f;
        }
    }

    if ((active < TRAFFIC_ONSCREEN_MAX) && (trafficSpawnTimer <= 0.0f))
    {
        for (int t = 0; t < TRAFFIC_COUNT; t++)
        {
            int idx = (trafficNextToSpawn + t) % TRAFFIC_COUNT;
            TrafficCar *c = &traffic[idx];
            if (!c->parked) continue;
            float w = trafficWidth(c->kind);
            int fromLeft = (c->speed >= scrollSpeed);
            c->entryLeft = fromLeft;
            c->x = fromLeft? (-w - 2.0f) : (TRAFFIC_SCREEN_W + 2.0f);
            c->parked = 0;
            c->dwell = 0.0f;
            c->stopCooldown = 0.0f;
            trafficNextToSpawn = (idx + 1) % TRAFFIC_COUNT;
            trafficSpawnTimer = 0.9f;
            break;
        }
    }
}

static int trafficOnScreen(const TrafficCar *c)
{
    return (!c->parked) && (c->x < TRAFFIC_SCREEN_W) &&
           (c->x + trafficWidth(c->kind) > 0.0f);
}

static float trafficZ(const TrafficCar *c)
{
    return vzAt(134.0f + c->yOff, 0.0f);
}

static float trafficCenterX(const TrafficCar *c)
{
    return c->x + trafficWidth(c->kind)*0.5f;
}

/* ---------------- additive beams, exhaust, glitch ---------------- */

static ModelPart beamPlayer, beamTraffic, smokeBox;

static void buildBeamMesh(ModelPart *mp, float len, float halfH, float halfD)
{
    MeshBuf b;
    memset(&b, 0, sizeof(b));
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    float bx = len;
    float p[4][3] = {
        { bx,  halfH,  halfD }, { bx, -halfH,  halfD },
        { bx, -halfH, -halfD }, { bx,  halfH, -halfD }
    };
    int apex = b.vc;
    mbVert(&b, ax, ay, az, 0, 0, 1, 0, 0);
    int ring = b.vc;
    for (int i = 0; i < 4; i++) mbVert(&b, p[i][0], p[i][1], p[i][2], 0, 0, 1, 0, 0);
    for (int i = 0; i < 4; i++)
    {
        mbTri(&b, apex, ring + i, ring + ((i + 1) % 4));
    }
    mbTri(&b, ring, ring + 1, ring + 2);
    mbTri(&b, ring, ring + 2, ring + 3);
    *mp = (ModelPart){ 0 };
    mp->mesh = mbFinishCentered(&b, &mp->center);
    if (mp->mesh.vertices != NULL) mp->baked = bakeMesh(&mp->mesh);
}

static void drawExhaust(float t, float x, float y, float z)
{
    for (int i = 0; i < 8; i++)
    {
        unsigned int id = (unsigned)i;
        float life = 1.05f + 0.40f*hf(id, 951);
        float age = fmodf(t + hf(id, 952)*life*1.1f, life);
        float u = age/life;
        float px = x - 23.0f - age*(26.0f + 14.0f*hf(id, 953)) + storm_sinf(age*7.0f + (float)i)*1.6f;
        float pvy = 128.0f - age*(8.0f + 6.0f*hf(id, 954)) - u*3.0f + storm_cosf(age*5.0f + (float)i)*1.0f;
        float sz = 1.8f + u*(5.0f + 2.2f*hf(id, 955));
        float fade = 1.0f - u;
        fade = fade*fade*(0.6f + 0.4f*fade);
        int a = (int)(fade*170.0f*(0.62f + 0.38f*hf(id, 956)));
        if (a < 4) continue;
        float zs = z - 12.0f;
        float wy = wyAt(pvy, zs);
        matSmoke.maps[MATERIAL_MAP_DIFFUSE].color =
            (Color){ 198, 210, 214, (unsigned char)a };
        Matrix base = MatrixTranslate(px, wy, zs);
        drawUnitBox(&smokeBox.mesh, &smokeBox.baked, &matSmoke, base,
                    0.0f, 0.0f, 0.0f, sz, sz*0.8f/CAM_C, sz);
    }
}

static void drawGlitch(const CarMotion *cm, float x, float y, float z)
{
    if (!cm->glitch) return;
    float sx = x + cm->gshift;
    matGlitchCyan.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 90, 230, 255, 90 };
    matGlitchRed.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 80, 120, 80 };
    Matrix b1 = MatrixTranslate(sx, y + 10.5f/CAM_C, z + 2.0f);
    drawUnitBox(&smokeBox.mesh, &smokeBox.baked, &matGlitchCyan, b1,
                0.0f, 0.0f, 0.0f, 43.0f, 2.0f/CAM_C, 0.6f);
    Matrix b2 = MatrixTranslate(x + 4.0f, y + 1.5f/CAM_C, z + 2.0f);
    drawUnitBox(&smokeBox.mesh, &smokeBox.baked, &matGlitchRed, b2,
                0.0f, 0.0f, 0.0f, 41.0f, 2.0f/CAM_C, 0.6f);
    float sliceY = y + (1.0f + cm->tear*2.0f)/CAM_C;
    matGlitchCyan.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 130, 214, 220, 120 };
    Matrix b3 = MatrixTranslate(sx + 1.0f, sliceY, z + 2.2f);
    drawUnitBox(&smokeBox.mesh, &smokeBox.baked, &matGlitchCyan, b3,
                0.0f, 0.0f, 0.0f, 40.0f, 1.5f/CAM_C, 0.5f);
}

/* ---------------- draw passes ---------------- */

static void drawTilePart(const TilePart *tp, Material *mat, float shiftX)
{
    if (!tp->hasMesh) return;
    Vector3 c = tp->center;
    Matrix tf = MatrixTranslate(c.x + shiftX, c.y, c.z);
    if (!tp->baked) DrawMesh(tp->mesh, *mat, tf);
    else
    {
        Matrix t = tf;
        DrawMeshInstanced(tp->mesh, *mat, &t, 1);
    }
}

static void drawLayer(TileSet *ts, int period, float camX, int pass, float blink, float busLevel)
{
    for (int k = -1; k <= 1; k++)
    {
        float shift = (float)k*period - camX;
        if (shift >= 240.0f || shift + period <= 0.0f) continue;
        for (int i = 0; i < P_COUNT; i++)
        {
            TilePart *tp = &ts->p[i];
            if (!tp->hasMesh) continue;
            int add = parts[i].additive;
            int lit = !parts[i].unlit;
            if (pass == 0 && (add || !lit)) continue;
            if (pass == 1 && (add || lit)) continue;
            if (pass == 2 && !add) continue;
            if (pass == 2 && (i == P_LAMP_CONE_BLINK || i == P_LAMP_POOL_BLINK) && blink < 0.02f) continue;
            if (pass == 2 && (i == P_BUS_CONE || i == P_BUS_POOL) && busLevel < 0.04f) continue;
            drawTilePart(tp, &parts[i].mat, shift);
        }
    }
}

static void drawTrafficLit(float t)
{
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        const TrafficCar *c = &traffic[i];
        if (!trafficOnScreen(c)) continue;
        float z = trafficZ(c);
        float y = c->bob/CAM_C;
        drawCarLit(&carModels[c->kind], trafficCenterX(c), y, z);
    }
}

static void drawTrafficUnlit(float t)
{
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        const TrafficCar *c = &traffic[i];
        if (!trafficOnScreen(c)) continue;
        float z = trafficZ(c);
        float y = c->bob/CAM_C;
        drawCarLights(&carModels[c->kind], trafficCenterX(c), y, z);
    }
}

static void drawTrafficBeams(float t)
{
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        const TrafficCar *c = &traffic[i];
        if (!trafficOnScreen(c)) continue;
        float z = trafficZ(c);
        float y = c->bob/CAM_C;
        float hx = c->x + trafficFront(c->kind);
        float hy = wyAt(121.5f + c->yOff, z) + y;
        Matrix base = MatrixTranslate(hx, hy, z);
        drawModelPart(&beamTraffic, &matBeam, base, 0);
    }
}

static void drawPlayerBeam(const CarMotion *cm, float x, float y, float z)
{
    float hx = x + 2.165f*carDefs[6].scale;
    float hy = y + 0.67f*carDefs[6].scale;
    Matrix base = MatrixTranslate(hx, hy, z);
    drawModelPart(&beamPlayer, &matBeam, base, 0);
}

/* ---------------- setup ---------------- */

static void initParts(void)
{
    partInit(P_SIDEWALK,      (Color){ 100, 142, 148, 255 }, 0, 0);
    partInit(P_SIDEWALK_LINE, (Color){  92, 130, 136, 255 }, 0, 0);
    partInit(P_SIDEWALK_SEAM, (Color){  86, 126, 132, 255 }, 0, 0);
    partInit(P_SIDEWALK_GRIME,(Color){  86, 126, 130, 255 }, 0, 0);
    partInit(P_CURB,          (Color){ 142, 184, 186, 255 }, 0, 0);
    partInit(P_CURB_DARK,     (Color){  48,  68,  76, 255 }, 0, 0);
    partInit(P_ROAD_LIGHT,    (Color){  62,  98, 104, 255 }, 0, 0);
    partInit(P_ROAD_DARK,     (Color){  52,  84,  90, 255 }, 0, 0);
    partInit(P_ROAD_EDGE,     (Color){  74, 110, 114, 255 }, 0, 0);
    partInit(P_MARKING,       (Color){ 188, 196, 164, 255 }, 0, 0);
    partInit(P_PUDDLE,        (Color){  64, 108, 118, 255 }, 0, 0);
    partInit(P_PUDDLE_HI,     (Color){  94, 138, 148, 255 }, 0, 0);
    partInit(P_DRAIN,         (Color){  38,  50,  58, 255 }, 0, 0);
    partInit(P_DRAIN_BAR,     (Color){  22,  32,  38, 255 }, 0, 0);
    partInit(P_MANHOLE,       (Color){  42,  62,  68, 255 }, 0, 0);
    partInit(P_MANHOLE_DARK,  (Color){  30,  46,  52, 255 }, 0, 0);
    partInit(P_TREE_TRUNK,    (Color){  56,  72,  64, 255 }, 0, 0);
    partInit(P_LEAF_DARK,     (Color){  22,  62,  60, 255 }, 0, 0);
    partInit(P_LEAF_LIGHT,    (Color){  44, 110,  98, 255 }, 0, 0);
    partInit(P_LAMP_METAL,    (Color){  48,  66,  72, 255 }, 0, 0);
    partInit(P_LAMP_HEAD_STEADY, (Color){ 255, 228, 160, 255 }, 1, 0);
    partInit(P_LAMP_HEAD_BLINK,  (Color){ 255, 228, 160, 255 }, 1, 0);
    partInit(P_BUS_FRAME,     (Color){  32,  46,  54, 255 }, 0, 0);
    partInit(P_BUS_GLASS,     (Color){  56, 108, 116, 255 }, 0, 0);
    partInit(P_BUS_BENCH,     (Color){ 104,  90,  70, 255 }, 0, 0);
    partInit(P_BUS_SIGN,      (Color){  44,  88, 108, 255 }, 0, 0);
    partInit(P_BUS_PALE,      (Color){ 198, 224, 232, 255 }, 0, 0);
    partInit(P_BUS_TUBE,      (Color){ 255, 166,  80, 255 }, 1, 0);
    partInit(P_LAMP_CONE_STEADY, (Color){ 255, 176,  84,  54 }, 1, 1);
    partInit(P_LAMP_CONE_BLINK,  (Color){ 255, 176,  84,  54 }, 1, 1);
    partInit(P_LAMP_POOL_STEADY, (Color){ 255, 176,  84,  45 }, 1, 1);
    partInit(P_LAMP_POOL_BLINK,  (Color){ 255, 176,  84,  45 }, 1, 1);
    partInit(P_BUS_CONE,      (Color){ 255, 166,  80,  38 }, 1, 1);
    partInit(P_BUS_POOL,      (Color){ 255, 166,  80,  48 }, 1, 1);
    partInit(P_SKY_BLDG_A,    (Color){  58,  96, 104, 255 }, 0, 0);
    partInit(P_SKY_BLDG_B,    (Color){  52,  86,  94, 255 }, 0, 0);
    partInit(P_SKY_BLDG_C,    (Color){  64, 102, 110, 255 }, 0, 0);
    partInit(P_SKY_TRIM,      (Color){  44,  74,  82, 255 }, 0, 0);
    partInit(P_WINDOW_LIT,    (Color){ 255, 242, 196, 255 }, 0, 0);
    partInit(P_WINDOW_DARK,   (Color){  22,  44,  50, 255 }, 0, 0);
    partInit(P_MID_HEDGE,     (Color){  34,  72,  72, 255 }, 0, 0);
    partInit(P_MID_HEDGE_HI,  (Color){  44,  88,  86, 255 }, 0, 0);
    partInit(P_MID_TRUNK,     (Color){  44,  62,  68, 255 }, 0, 0);
    partInit(P_MID_WALL,      (Color){  56,  90,  98, 255 }, 0, 0);
    partInit(P_MID_TRIM,      (Color){  42,  72,  80, 255 }, 0, 0);
    partInit(P_MID_WINDOW_LIT,(Color){ 255, 235, 180, 255 }, 0, 0);
    partInit(P_MID_WINDOW_DARK,(Color){  22,  40,  46, 255 }, 0, 0);
}

int main(void)
{
    InitWindow(480, 272, "storm street 3d ortho");
    PSP_PROFILE_SELF_REPORT("psp_3d_storm_street_ortho");
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);
    rlDisableBackfaceCulling();

    initAudioTables();
    initMoonTables();
    buildSkyTexture();
    buildCloudTexture();
    InitAudioDevice();
    bool audioReady = IsAudioDeviceReady();
    AudioStream rainStream = { 0 };
    if (audioReady)
    {
        SetAudioStreamBufferSizeDefault(AUDIO_BUF);
        rainStream = LoadAudioStream(AUDIO_RATE, 16, 1);
        if (rainStream.buffer != NULL)
        {
            PlayAudioStream(rainStream);
            TraceLog(LOG_INFO, "STORM3DO audio ready rain+thunder stream=%dHz", AUDIO_RATE);
        }
        else
        {
            audioReady = false;
            TraceLog(LOG_WARNING, "STORM3DO audio stream creation failed");
        }
    }
    else TraceLog(LOG_WARNING, "STORM3DO audio device unavailable");

    int modLoaded = 0;
    me_audio *meHandle = NULL;
    if (audioReady)
    {
        meHandle = raudio_meaudio_debug_handle();
        FILE *mf = NULL;
        {
            static const char *mod_paths[] = {
                "host0:/suspense.mod",
                "suspense.mod",
                "ms0:/PSP/GAME/psp_3d_storm_street_ortho/suspense.mod"
            };
            for (unsigned pi = 0; pi < sizeof(mod_paths)/sizeof(mod_paths[0]) && mf == NULL; pi++)
                mf = fopen(mod_paths[pi], "rb");
        }
        if ((meHandle != NULL) && (mf != NULL))
        {
            fseek(mf, 0, SEEK_END);
            long modBytes = ftell(mf);
            fseek(mf, 0, SEEK_SET);
            if ((modBytes > 0) && (modBytes <= 512*1024))
            {
                unsigned char *modBuf = (unsigned char *)malloc((size_t)modBytes);
                if ((modBuf != NULL) && (fread(modBuf, 1, (size_t)modBytes, mf) == (size_t)modBytes))
                {
                    if (modBytes > 1084)
                    {
                        int songLen = modBuf[950];
                        int pats = 0;
                        for (int i = 0; i < songLen; i++)
                        {
                            int pat = modBuf[952 + i] + 1;
                            if (pat > pats) pats = pat;
                        }
                        long sampleStart = 1084L + (long)pats*1024L;
                        for (long i = sampleStart; i < modBytes; i++)
                            modBuf[i] = (unsigned char)(((signed char)modBuf[i]) >> 2);
                    }
                    int lrc = me_seq_load(meHandle, modBuf, (uint32_t)modBytes);
                    int src = (lrc == 0)? me_seq_start(meHandle) : -1;
                    if ((lrc == 0) && (src == 0))
                    {
                        modLoaded = 1;
                        TraceLog(LOG_INFO, "STORM3DO mod seq ready suspense.mod bytes=%ld", modBytes);
                    }
                    else TraceLog(LOG_WARNING, "STORM3DO mod seq failed load=%d start=%d", lrc, src);
                }
                free(modBuf);
            }
            fclose(mf);
        }
        else if (mf != NULL) fclose(mf);
        else TraceLog(LOG_WARNING, "STORM3DO mod file missing suspense.mod");
    }

    initParts();

    buildFarTile();
    buildMidTile();
    buildFrontTile();
    finishTile(&farTile);
    finishTile(&midTile);
    finishTile(&frontTile);
    for (int i = 0; i < P_COUNT; i++)
    {
        if (farTile.p[i].hasMesh) farTile.p[i].baked = bakeMesh(&farTile.p[i].mesh);
        if (midTile.p[i].hasMesh) midTile.p[i].baked = bakeMesh(&midTile.p[i].mesh);
        if (frontTile.p[i].hasMesh) frontTile.p[i].baked = bakeMesh(&frontTile.p[i].mesh);
    }

    for (int k = 0; k < 7; k++) buildCarModel(&carModels[k], k);
    matCarTrim = makeMat((Color){ 26, 30, 36, 255 });
    matCarGlass = makeMat((Color){ 22, 38, 46, 255 });
    matCarHead = makeMat((Color){ 255, 232, 168, 255 });
    matCarTail = makeMat((Color){ 255, 86, 70, 255 });
    matSmoke = makeMat((Color){ 198, 210, 214, 110 });
    matBeam = makeMat((Color){ 255, 214, 140, 55 });
    matGlitchCyan = makeMat((Color){ 90, 230, 255, 90 });
    matGlitchRed = makeMat((Color){ 255, 80, 120, 80 });
    matHair = makeMat((Color){ 20, 26, 30, 255 });
    for (int i = 0; i < PED_COUNT; i++)
    {
        matPedCoat[i] = makeMat(peds[i].coat);
        matPedPants[i] = makeMat(peds[i].pants);
        matPedSkin[i] = makeMat(peds[i].skin);
        matPedUmb[i] = makeMat(peds[i].umb);
    }
    for (int k = 0; k < PEDM_COUNT; k++)
        pedParts[k] = buildModelPart("pedestrian", pedModelSlots[k], 0.0f, PED_SCALE);

    buildBeamMesh(&beamPlayer, 34.0f, 7.0f, 1.2f);
    buildBeamMesh(&beamTraffic, 12.0f, 3.5f, 0.8f);
    {
        MeshBuf b;
        memset(&b, 0, sizeof(b));
        mbAddBox(&b, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
        smokeBox.mesh = mbFinishCentered(&b, &smokeBox.center);
        smokeBox.baked = bakeMesh(&smokeBox.mesh);
    }

    initTraffic();

    rlpspEnableLighting(1);
    rlpspEnableFog(1);
    rlpspMaterial(GE_RGBA(0, 0, 0, 255), GE_RGBA(30, 30, 30, 255),
                  GE_RGBA(10, 10, 10, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
    rlpspLight(0, 1, -0.35f, 0.85f, 0.40f, GE_RGBA(42, 46, 50, 255),
               GE_RGBA(22, 26, 30, 255), 0.0f, 0.0f, 0.0f);

    Camera camera = { 0 };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 136.0f;
    camera.projection = CAMERA_ORTHOGRAPHIC;
    camera.target = (Vector3){ VIEW_CX, VIEW_CY, 0.0f };
    camera.position = (Vector3){ VIEW_CX, VIEW_CY + 60.0f*CAM_S, 60.0f*CAM_C };

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
    float scroll = 0.0f;
    float scrollSpeed = SCROLL_SPEED;
    float carScreenX = CAR_SCREEN_X;
    int lastThunderSound = -1;

    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        float t = (float)frame/60.0f;
        const float dt = 1.0f/60.0f;

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
            IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1))
        {
            scrollSpeed += 5.0f;
            if (scrollSpeed > 180.0f) scrollSpeed = 180.0f;
            TraceLog(LOG_INFO, "STORM3DO speed %.0f", (double)scrollSpeed);
        }

        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) carScreenX -= 85.0f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) carScreenX += 85.0f*dt;
        if (carScreenX < 12.0f) carScreenX = 12.0f;
        if (carScreenX > 190.0f) carScreenX = 190.0f;

        scroll += scrollSpeed*dt;
        float camFrontX = fmodf(scroll, (float)FG_PERIOD);
        float camFarX = fmodf(scroll*0.25f, (float)FAR_PERIOD);
        float camMidX = fmodf(scroll*0.50f, (float)MID_PERIOD);
        gCloudScroll = camFarX * 2.0f;

        updateTraffic(camFrontX, scrollSpeed, dt);
        for (int i = 0; i < TRAFFIC_COUNT; i++)
            traffic[i].bob = 0.22f*storm_sinf(t*(10.0f + (float)traffic[i].kind) + traffic[i].phase);

        StormInfo storm = stormAt(t);
        BusFlicker bus = busAt(t);
        float blink = lampBlink(t);
        CarMotion cm = carMotion(t);

        if (storm.active && storm.id != lastThunderSound)
        {
            lastThunderSound = storm.id;
            thunderPending = 1;
            TraceLog(LOG_INFO, "STORM3DO thunder id=%d flash=%.2f", storm.id, storm.flash);
        }
        if (audioReady && IsAudioStreamProcessed(rainStream))
        {
            fillAudioBuffer();
            UpdateAudioStream(rainStream, audioBuf, AUDIO_BUF);
        }

        Color amb = mixc((Color){ 88, 100, 106, 255 }, (Color){ 235, 245, 250, 255 },
                         storm.flash*0.9f);
        Color fogC = mixc((Color){ 20, 32, 38, 255 }, (Color){ 170, 200, 210, 255 },
                          storm.flash*0.85f);

        setPartAlpha(P_LAMP_CONE_BLINK, blink);
        setPartAlpha(P_LAMP_POOL_BLINK, blink);
        setPartAlpha(P_BUS_CONE, bus.level);
        setPartAlpha(P_BUS_POOL, bus.level);
        parts[P_LAMP_HEAD_BLINK].mat.maps[MATERIAL_MAP_DIFFUSE].color =
            mixc((Color){ 64, 74, 70, 255 }, (Color){ 255, 228, 160, 255 }, blink);
        parts[P_BUS_TUBE].mat.maps[MATERIAL_MAP_DIFFUSE].color =
            scaleRgb(parts[P_BUS_TUBE].color, 0.35f + 0.65f*bus.level);

        float carX = carScreenX + carDefs[6].widthPx*0.5f +
                     cm.jx + (cm.glitch? cm.gshift*0.35f : 0.0f);
        float carY = (cm.bob + cm.jy)/CAM_C;
        float carZ = vzAt(134.0f, 0.0f);

        BeginDrawing();
            rlDisableDepthTest();
            ClearBackground((Color){ 22, 26, 42, 255 });
            drawSkyTextured(t);

            BeginMode3D(camera);
                rlDisableTexture();
                rlpspLightAmbient(GE_RGBA(amb.r, amb.g, amb.b, 255));
                rlpspFog(130.0f, 260.0f, GE_RGBA(fogC.r, fogC.g, fogC.b, 255));

                /* lit opaque pass */
                rlpspEnableLighting(1);
                drawLayer(&farTile, FAR_PERIOD, camFarX, 0, blink, bus.level);
                drawLayer(&midTile, MID_PERIOD, camMidX, 0, blink, bus.level);
                drawLayer(&frontTile, FG_PERIOD, camFrontX, 0, blink, bus.level);
                drawTrafficLit(t);
                drawCarLit(&carModels[6], carX, carY, carZ);
                drawPedestriansLit(t, camFrontX);

                /* unlit opaque pass: windows, lamps, signs, lights */
                rlpspEnableLighting(0);
                drawLayer(&farTile, FAR_PERIOD, camFarX, 1, blink, bus.level);
                drawLayer(&midTile, MID_PERIOD, camMidX, 1, blink, bus.level);
                drawLayer(&frontTile, FG_PERIOD, camFrontX, 1, blink, bus.level);
                drawTrafficUnlit(t);
                drawCarLights(&carModels[6], carX, carY, carZ);

                /* alpha pass: exhaust smoke and glitch slices */
                BeginBlendMode(BLEND_ALPHA);
                drawExhaust(t, carX, carY, carZ);
                drawGlitch(&cm, carX, carY, carZ);
                EndBlendMode();

                /* additive pass: light cones, pools and headlight beams */
                BeginBlendMode(BLEND_ADDITIVE);
                rlDisableDepthTest();
                drawLayer(&frontTile, FG_PERIOD, camFrontX, 2, blink, bus.level);
                drawTrafficBeams(t);
                drawPlayerBeam(&cm, carX, carY, carZ);
                rlEnableDepthTest();
                EndBlendMode();
            EndMode3D();

            drawRain(t);
            drawMist(t, storm.flash);
            drawThunderGlow(&storm);
            if (storm.active)
            {
                drawLightning(&storm);
                if (storm.flash > 0.10f)
                {
                    unsigned char fa = (unsigned char)(55.0f*storm.flash);
                    vr(4, 115, 232, 1, (Color){ 150, 200, 210, fa });
                    vr(14, 130, 40, 1, (Color){ 130, 180, 194, fa });
                }
            }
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
    PspCountersDump("STORM3DO", frame);
    TraceLog(LOG_INFO, "DONE frames %d", frame);
    if (modLoaded && (meHandle != NULL)) (void)me_seq_stop(meHandle);
    if (audioReady)
    {
        UnloadAudioStream(rainStream);
        CloseAudioDevice();
    }

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }

    return 0;
}
