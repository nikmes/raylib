/*
 * psp_3d_storm_street - 3D rainy night street with 2D lighting mood (P7-style demo).
 *
 * A separate 3D companion to psp_2d_storm_street. Same suspense.mod music, same
 * rain/thunder sound stream, the same storm schedule, fog, moon, clouds, orange street
 * lamps, flickering bus-stop light, red car, traffic, pedestrians and colour palette.
 *
 * The street is built from merged 3D meshes and drawn with the native PSPGU 3D path
 * (DrawMesh with GE lighting/fog); the car and traffic are small merged box models.
 * The sky, clouds, moon, lightning, rain and thunder glow are 2D overlays using the
 * original virtual 240x136 pixel coordinates scaled 2x.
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
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_3d_storm_street", 0, 1, 1);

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

#define VW 240
#define VH 136
#define S 2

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
    return (float)(hash32(a*2654435761u + b*2246822519u) & 0xFFFFFFu)/16777215.0f;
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

#define MOON_X 187
#define MOON_Y 27
#define MOON_R 9

static signed char moonHalf[2*MOON_R + 1];
static signed char cresL0[2*MOON_R + 1], cresL1[2*MOON_R + 1];
static signed char cresR0[2*MOON_R + 1], cresR1[2*MOON_R + 1];

#define MOON_HALO_BANDS 6
static const int moonHaloR[MOON_HALO_BANDS] = { 32, 28, 24, 19, 15, 11 };
static signed char moonHaloHalf[MOON_HALO_BANDS][2*32 + 1];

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
        float sdy = (float)dy + 2.0f;
        float r2 = 8.4f*8.4f;
        if (sdy*sdy < r2)
        {
            float sw = sqrtf(r2 - sdy*sdy);
            int s0 = (int)(-3.5f - sw);
            int s1 = (int)(-3.5f + sw);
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
        for (int dy = -32; dy <= 32; dy++)
        {
            int inside = r*r - dy*dy;
            moonHaloHalf[b][dy + 32] = (inside > 0)? (signed char)sqrtf((float)inside) : 0;
        }
    }
}

/* ---------------- pre-rendered 2D sky / moon / cloud textures ---------------- */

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

    pixRect(px, W, H, 0, 0, W, H, (Color){ 54, 52, 76, 255 });
    pixRect(px, W, H, 0, 0, W, 32, (Color){ 28, 32, 50, 255 });
    pixRect(px, W, H, 0, 32, W, 28, (Color){ 38, 40, 62, 255 });
    pixRect(px, W, H, 0, 60, W, 34, (Color){ 54, 52, 76, 255 });

    const int mx = MOON_X, my = MOON_Y;
    for (int b = 0; b < MOON_HALO_BANDS; b++)
    {
        int r = moonHaloR[b];
        unsigned char a = (unsigned char)(5 + b*2);
        for (int dy = -r; dy <= r; dy++)
        {
            int half = moonHaloHalf[b][dy + 32];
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
                    (Color){ 224, 212, 180, 255 });
            pixRect(px, W, H, mx + x1, my + dy, 1, 1, (Color){ 170, 158, 130, 160 });
        }
        if (cresR1[i] > cresR0[i])
        {
            int x0 = cresR0[i], x1 = cresR1[i];
            int w = x1 - x0;
            pixRect(px, W, H, mx + x0, my + dy, 1, 1, (Color){ 188, 176, 146, 210 });
            if (w > 1)
                pixRect(px, W, H, mx + x0 + 1, my + dy, w - 1, 1, (Color){ 232, 222, 194, 255 });
            pixRect(px, W, H, mx + x1, my + dy, 1, 1, (Color){ 174, 162, 134, 160 });
        }
    }
    pixRect(px, W, H, mx + 4, my - 2, 2, 1, (Color){ 204, 194, 168, 255 });
    pixRect(px, W, H, mx + 5, my + 2, 2, 2, (Color){ 200, 190, 164, 255 });
    pixRect(px, W, H, mx + 3, my + 5, 2, 1, (Color){ 206, 196, 170, 255 });

    Image img = { 0 };
    img.data = px;
    img.width = W;
    img.height = H;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    skyTexture = LoadTextureFromImage(img);
    free(px);
}

static void buildCloudTexture(void)
{
    const int W = 256, H = 50;
    unsigned char *px = (unsigned char *)calloc((size_t)W*H*4, 1);
    if (px == NULL) return;

    const Color body = { 44, 48, 68, 255 };
    const Color top  = { 62, 66, 88, 255 };
    const Color base = { 34, 38, 56, 255 };

    for (int i = 0; i < 7; i++)
    {
        float cw = 30.0f + hf((unsigned)i, 704)*40.0f;
        float ch = 5.0f + hf((unsigned)i, 705)*5.0f;
        float cx = 8.0f + hf((unsigned)i, 701)*200.0f;
        float cy = 4.0f + hf((unsigned)i, 703)*30.0f;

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
            float bw = cw*(0.34f + 0.10f*(float)b);
            float bx = cx + (b == 0? 0.20f : 0.46f)*cw;
            float by = cy - 0.6f - 0.7f*(float)b;
            for (int r = 0; r < 4; r++)
            {
                float p = ((float)r + 0.5f)/4.0f;
                float w = bw*(0.5f + 0.5f*storm_sinf(p*3.14159f*0.85f + 0.25f));
                pixRectWrap(px, W, H, (int)(bx + (bw - w)*0.5f + 0.5f),
                            (int)(by + (float)r*0.75f + 0.5f), (int)(w + 0.5f), 1,
                            (r >= 2)? top : body);
            }
        }
    }

    Image img = { 0 };
    img.data = px;
    img.width = W;
    img.height = H;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    cloudTexture = LoadTextureFromImage(img);
    free(px);
}

static void drawSkyTextured(float t)
{
    if (skyTexture.id != 0)
        DrawTextureEx(skyTexture, (Vector2){ 0.0f, 0.0f }, 0.0f, (float)S, WHITE);

    if (cloudTexture.id != 0)
    {
        float off = fmodf(t*2.0f, 256.0f);
        DrawTextureEx(cloudTexture, (Vector2){ (off - 256.0f)*(float)S, 0.0f },
                      0.0f, (float)S, WHITE);
        DrawTextureEx(cloudTexture, (Vector2){ off*(float)S, 0.0f },
                      0.0f, (float)S, WHITE);
    }
}

static void drawThunderGlow(const StormInfo *st)
{
    if (!st->active || st->flash <= 0.02f) return;

    int f = (int)(255.0f*st->flash);
    if (f > 255) f = 255;
    unsigned int id = (unsigned)st->id;
    int x = st->x0;

    vr(0, 0, VW, VH, (Color){ 160, 212, 224, (unsigned char)(f*0.14f) });

    int w = 30 + (int)(hf(id, 791)*26.0f);
    vr(x - w/2, 4, w, 4, (Color){ 154, 206, 216, (unsigned char)(f*0.26f) });
    vr(x - w/2 + 7, 8, w - 10, 4, (Color){ 136, 190, 200, (unsigned char)(f*0.21f) });
    vr(x - w/2 - 8, 12, w + 16, 3, (Color){ 118, 172, 184, (unsigned char)(f*0.16f) });
    vr(x - 52, 16, 104, 2, (Color){ 102, 156, 168, (unsigned char)(f*0.10f) });

    int fx = 16 + (int)(hf(id, 792)*200.0f);
    vr(fx - 22, 20, 44, 5, (Color){ 134, 186, 198, (unsigned char)(f*0.12f) });
    vr(fx - 34, 25, 68, 3, (Color){ 114, 166, 180, (unsigned char)(f*0.08f) });
}

static void drawLightning(const StormInfo *st)
{
    if (!st->active || st->flash <= 0.03f) return;

    int x = st->x0;
    int y = 4;
    int yEnd = st->y1;
    unsigned int id = (unsigned)st->id;
    int bright = (int)(255.0f*st->flash);
    if (bright > 255) bright = 255;

    Color core = { (unsigned char)bright, (unsigned char)(bright*0.98f), (unsigned char)bright, 255 };
    Color glow = { (unsigned char)(bright*0.45f), (unsigned char)(bright*0.55f), (unsigned char)bright, 230 };

    while (y < yEnd)
    {
        int step = 3 + (int)(hf(id*100u + (unsigned)y, 781)*4.0f);
        int nx = x + (int)((hf(id*100u + (unsigned)y, 782) - 0.5f)*11.0f);
        if (nx < 8) nx = 8;
        if (nx > VW - 8) nx = VW - 8;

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

        if ((y > (yEnd / 3)) && hf(id, 783) > 0.35f && (y % 7) == 0)
        {
            int bx = nx, by = y + step;
            for (int k = 0; k < 5 && by < yEnd - 4; k++)
            {
                bx += (int)((hf(id*17u + (unsigned)k, 784) - 0.5f)*8.0f);
                by += 3;
                vr(bx, by, 1, 2, glow);
                if (k < 3) vr(bx, by, 1, 1, core);
            }
        }

        x = nx;
        y += step;
    }
}

static void drawRain(float t)
{
    for (int i = 0; i < 120; i++)
    {
        unsigned int id = (unsigned)i;
        float rx = hf(id, 761);
        float sp = 155.0f + 95.0f*hf(id, 763);
        float wind = 14.0f + 20.0f*hf(id, 764);
        float hitY = 96.0f + 38.0f*hf(id, 765);
        float startY = -22.0f;
        float fallT = (hitY - startY)/sp;
        float totalT = fallT + 0.30f;
        float tt = fmodf(t + hf(id, 766)*totalT, totalT);

        float xh = fmodf(rx*300.0f + wind*(t - (tt > fallT? (tt - fallT) : 0.0f)) + 30.0f, 300.0f) - 30.0f;

        if (tt < fallT)
        {
            float p = tt/fallT;
            float y = startY + p*(hitY - startY);
            float fade = 1.0f;
            if (p > 0.70f) fade = 1.0f - (p - 0.70f)/0.30f*0.82f;
            int len = 1 + (i % 2);
            if (p > 0.88f) len = 1;
            float baseA = ((i % 5) == 0)? 130.0f : ((i % 5) == 1? 105.0f : ((i % 5) == 2? 88.0f : 118.0f));
            float alpha = baseA*fade;
            if (alpha < 4.0f) continue;
            Color c = ((i % 5) == 0)? (Color){ 194, 236, 240, (unsigned char)alpha } :
                      ((i % 5) == 1)? (Color){ 166, 214, 220, (unsigned char)alpha } :
                      ((i % 5) == 2)? (Color){ 144, 190, 198, (unsigned char)alpha } :
                                      (Color){ 178, 224, 230, (unsigned char)alpha };
            int px = (int)xh;
            int py = (int)y;
            for (int k = 0; k < len; k++)
                vr(px + (int)((wind/sp)*(float)(k*2)), py + k*2, 1, 2, c);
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
            int hw = 1 + (int)(u*4.5f);
            vr(ix - hw, iy, 1, 1, (Color){ 158, 208, 214, (unsigned char)(a*0.75f) });
            vr(ix + hw, iy, 1, 1, (Color){ 158, 208, 214, (unsigned char)(a*0.75f) });
            if (u < 0.55f)
                vr(ix, iy, 2, 1, (Color){ 214, 244, 248, (unsigned char)a });
            float rise = storm_sinf(u*3.14159f);
            if (u < 0.75f)
            {
                int h = 1 + (int)(rise*3.0f);
                vr(ix, iy - h, 1, 2, (Color){ 190, 232, 238, (unsigned char)a });
                if (rise > 0.35f)
                {
                    vr(ix - 2, iy - (int)(rise*2.0f), 1, 1, (Color){ 176, 220, 226, (unsigned char)(a*0.8f) });
                    vr(ix + 2, iy - (int)(rise*2.0f), 1, 1, (Color){ 176, 220, 226, (unsigned char)(a*0.8f) });
                }
            }
        }
    }
}

static void drawMist(float t, float flash)
{
    Color base = mixc((Color){ 108, 160, 170, 255 },
                      (Color){ 208, 236, 240, 255 }, flash*0.82f);
    for (int r = 0; r < 5; r++)
    {
        int y = 96 + r*4;
        int off = (int)(t*(2.0f + (float)r*0.5f)) % 280;
        int a = (int)(10.0f + 6.0f*hf((unsigned)(r + 40), 905) + 20.0f*flash);
        if (a > 120) a = 120;
        for (int k = -1; k <= 1; k++)
        {
            int x = k*280 + 18 - off + (int)(hf((unsigned)(r + 50), 906)*40.0f);
            int w = 180 + (int)(hf((unsigned)(r + 50), 907)*80.0f);
            vr(x, y, w, 2, (Color){ base.r, base.g, base.b, (unsigned char)a });
        }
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

/* ---------------- static world parts ---------------- */

enum {
    P_ROAD,
    P_PUDDLE,
    P_SIDEWALK,
    P_CURB,
    P_MARKING,
    P_BLDG_A,
    P_BLDG_B,
    P_BLDG_C,
    P_WINDOW_DARK,
    P_WINDOW_LIT,
    P_TRUNK,
    P_LEAF_DARK,
    P_LEAF_MID,
    P_LEAF_LIGHT,
    P_METAL_DARK,
    P_METAL_HI,
    P_FRAME,
    P_GLASS,
    P_BENCH,
    P_SIGN_BLUE,
    P_SIGN_PALE,
    P_LAMP_HEAD_STEADY,
    P_LAMP_HEAD_BLINK,
    P_LAMP_CONE_STEADY,
    P_LAMP_CONE_BLINK,
    P_LAMP_POOL_STEADY,
    P_LAMP_POOL_BLINK,
    P_BUS_TUBE,
    P_BUS_CONE,
    P_BUS_POOL,
    P_COUNT
};

#define CELL_SIZE 8.0f
#define CELLS 8

typedef struct {
    Material mat;
    Color color;
    int unlit;
    int additive;
} PartDef;

typedef struct {
    MeshBuf mb;
    Mesh mesh;
    Vector3 center;
    int hasMesh;
    int baked;
} CellPart;

static PartDef parts[P_COUNT];
static CellPart cellParts[CELLS][P_COUNT];

static Material makeMat(Color c)
{
    Material m = LoadMaterialDefault();
    m.maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
    m.maps[MATERIAL_MAP_DIFFUSE].color = c;
    return m;
}

static void partInit(int id, Color c, int unlit, int additive)
{
    parts[id].color = c;
    parts[id].unlit = unlit;
    parts[id].additive = additive;
    parts[id].mat = makeMat(c);
}

static int cellForZ(float z)
{
    int c = (int)(z/CELL_SIZE);
    if (c < 0) c = 0;
    if (c >= CELLS) c = CELLS - 1;
    return c;
}

// Static world geometry is split into 16 m z-cells so each mesh's AABB stays inside
// the frustum guard band (clean path, one GE draw) or is culled; one huge chunk mesh
// would be dirty every frame and pay software clipping on all its triangles.
static void addStaticBox(int id, float cx, float cy, float cz,
                         float sx, float sy, float sz)
{
    float z0 = cz - sz*0.5f;
    float z1 = cz + sz*0.5f;
    if (z0 < 0.0f) z0 = 0.0f;
    if (z1 > CHUNK) z1 = CHUNK;

    while (z0 < z1 - 1e-4f)
    {
        int c = cellForZ(z0);
        float bound = (float)(c + 1)*CELL_SIZE;
        float ze = (z1 < bound)? z1 : bound;
        mbAddBox(&cellParts[c][id].mb, cx, cy, (z0 + ze)*0.5f, sx, sy, ze - z0);
        z0 = ze;
    }
}

static void addStaticCone(int id, float cx, float yTop, float cz, float rTop,
                          float yBot, float rBot)
{
    int c = cellForZ(cz);
    mbAddCone(&cellParts[c][id].mb, cx, yTop, cz, rTop, yBot, rBot, 6);
}

static void addStaticPool(int id, float cx, float y, float cz, float rx, float rz)
{
    int c = cellForZ(cz);
    mbAddDisc(&cellParts[c][id].mb, cx, y, cz, rx, rz, 12);
    mbAddDisc(&cellParts[c][id].mb, cx, y + 0.002f, cz, rx*0.55f, rz*0.55f, 12);
}

static void addLamp(float side, float z, int blinking)
{
    float poleX = side*3.95f;
    float headX = side*2.90f;
    int headPart = blinking? P_LAMP_HEAD_BLINK : P_WINDOW_LIT;
    int conePart = blinking? P_LAMP_CONE_BLINK : P_LAMP_CONE_STEADY;
    int poolPart = blinking? P_LAMP_POOL_BLINK : P_LAMP_POOL_STEADY;

    addStaticBox(P_METAL_DARK, poleX, 1.94f, z, 0.14f, 3.60f, 0.14f);
    addStaticBox(P_METAL_DARK, poleX, 0.30f, z, 0.30f, 0.32f, 0.30f);
    addStaticBox(P_METAL_DARK, (poleX + headX)*0.5f, 3.68f, z, 1.10f, 0.10f, 0.10f);
    addStaticBox(P_METAL_DARK, headX, 3.60f, z, 0.52f, 0.14f, 0.36f);
    addStaticBox(headPart, headX, 3.51f, z, 0.40f, 0.06f, 0.27f);
    addStaticCone(conePart, headX, 3.48f, z, 0.16f, 0.16f, 1.55f);
    addStaticPool(poolPart, headX, 0.05f, z, 2.0f, 2.6f);
}

static void addTree(float side, float z, unsigned int seed)
{
    float x = side*5.05f;
    float h = 2.0f + hf(seed, 741)*0.8f;
    addStaticBox(P_TRUNK, x, 0.14f + h*0.5f, z, 0.26f, h, 0.26f);
    addStaticBox(P_TRUNK, x + side*0.18f, 0.14f + h - 0.25f, z, 0.36f, 0.10f, 0.34f);

    for (int k = 0; k < 6; k++)
    {
        float ox = (hf(seed*31u + (unsigned)k, 742) - 0.5f)*1.9f;
        float oy = 1.55f + (hf(seed*31u + (unsigned)k, 743) - 0.5f)*1.1f;
        float oz = (hf(seed*31u + (unsigned)k, 744) - 0.5f)*1.5f;
        float sx = 0.7f + hf(seed*31u + (unsigned)k, 745)*0.7f;
        float sy = 0.65f + hf(seed*31u + (unsigned)k, 746)*0.55f;
        float sz = 0.7f + hf(seed*31u + (unsigned)k, 747)*0.6f;
        addStaticBox(P_LEAF_DARK, x + ox, 0.14f + h + oy*0.55f, z + oz, sx, sy, sz);
    }
    for (int k = 0; k < 4; k++)
    {
        float ox = (hf(seed*47u + (unsigned)k, 748) - 0.5f)*1.5f;
        float oy = (hf(seed*47u + (unsigned)k, 749) - 0.5f)*0.9f;
        float oz = (hf(seed*47u + (unsigned)k, 750) - 0.5f)*1.2f;
        float sx = 0.5f + hf(seed*47u + (unsigned)k, 751)*0.55f;
        float sy = 0.45f + hf(seed*47u + (unsigned)k, 752)*0.45f;
        float sz = 0.5f + hf(seed*47u + (unsigned)k, 753)*0.5f;
        addStaticBox(P_LEAF_DARK, x + ox, 0.14f + h + 0.45f + oy*0.6f, z + oz, sx, sy, sz);
    }
    for (int k = 0; k < 3; k++)
    {
        float ox = (hf(seed*59u + (unsigned)k, 754) - 0.5f)*1.1f;
        float oy = (hf(seed*59u + (unsigned)k, 755) - 0.5f)*0.6f;
        float oz = (hf(seed*59u + (unsigned)k, 756) - 0.5f)*1.0f;
        addStaticBox(P_LEAF_LIGHT, x + ox, 0.14f + h + 0.85f + oy, z + oz,
                     0.42f, 0.38f, 0.42f);
    }
}

static void buildWorld(void)
{
    /* Road, pavement and markings span the whole periodic chunk. */
    addStaticBox(P_ROAD, 0.0f, -0.10f, 32.0f, 7.2f, 0.20f, CHUNK);
    addStaticBox(P_SIDEWALK, 4.9f, 0.07f, 32.0f, 2.6f, 0.14f, CHUNK);
    addStaticBox(P_SIDEWALK, -4.9f, 0.07f, 32.0f, 2.6f, 0.14f, CHUNK);
    addStaticBox(P_SIDEWALK, 3.67f, 0.08f, 32.0f, 0.14f, 0.16f, CHUNK);
    addStaticBox(P_SIDEWALK, -3.67f, 0.08f, 32.0f, 0.14f, 0.16f, CHUNK);

    for (int i = 0; i < 10; i++)
        addStaticBox(P_MARKING, 0.0f, 0.02f, 2.0f + (float)i*6.4f, 0.12f, 0.02f, 1.5f);

#if defined(DEBUG_ROAD)
    return;
#endif
    for (int i = 0; i < 5; i++)
    {
        float px = (hf((unsigned)i, 721) - 0.5f)*5.0f;
        float pz = 4.0f + hf((unsigned)i, 722)*56.0f;
        addStaticBox(P_PUDDLE, px, 0.028f, pz,
                     1.0f + hf((unsigned)i, 723)*1.8f, 0.01f,
                     1.6f + hf((unsigned)i, 724)*2.2f);
    }

#if !defined(NO_BLDG)
    /* Buildings on both sides with lit/unlit window grids. */
    static const float blocks[5][2] = {
        { 1.0f, 9.0f }, { 11.5f, 20.5f }, { 23.0f, 33.0f }, { 35.5f, 46.0f }, { 48.5f, 58.5f }
    };
    for (int s = 0; s < 2; s++)
    {
        float side = (s == 0)? 1.0f : -1.0f;
        for (int b = 0; b < 5; b++)
        {
            unsigned int seed = (unsigned int)(s*100 + b*7 + 3);
            float z0 = blocks[b][0];
            float z1 = blocks[b][1];
            float depth = 3.4f + hf(seed, 711)*1.8f;
            float height = 4.6f + hf(seed, 712)*4.6f;
            float zc = (z0 + z1)*0.5f;
            float zl = (z1 - z0) - 0.5f;
            int bpart = (hf(seed, 713) < 0.5f)? P_BLDG_A : P_BLDG_B;
            addStaticBox(bpart, side*(6.6f + depth*0.5f), height*0.5f, zc,
                         depth, height, zl);

            for (float wy = 2.25f; wy < height - 0.7f; wy += 1.75f)
            {
                for (float wz = z0 + 1.2f; wz < z1 - 0.9f; wz += 2.15f)
                {
                    unsigned int ws = seed*37u + (unsigned)(wy*17.0f) + (unsigned)(wz*29.0f);
                    if (hf(ws, 714) > 0.63f)
                        addStaticBox(P_WINDOW_LIT, side*6.57f, wy, wz, 0.06f, 0.58f, 0.78f);
                }
            }
        }
    }

#endif
#if !defined(NO_TREE)
    /* Trees on the pavements. */
    addTree(-1.0f, 12.0f, 1u);
    addTree(-1.0f, 28.0f, 2u);
    addTree(-1.0f, 52.0f, 3u);
    addTree(1.0f, 8.0f, 4u);
    addTree(1.0f, 30.0f, 5u);
    addTree(1.0f, 49.0f, 6u);

#endif
#if !defined(NO_MISC)
    /* Street lamps: left steady, right one blinking (same behaviour as the 2D demo). */
    addLamp(-1.0f, 6.0f, 0);
    addLamp(-1.0f, 38.0f, 0);
    addLamp(1.0f, 22.0f, 1);
    addLamp(1.0f, 54.0f, 0);

    /* Bus stop on the right pavement around z=40. */
    const float bsz = 40.0f;
    addStaticBox(P_METAL_DARK, 4.30f, 1.39f, bsz - 1.9f, 0.12f, 2.50f, 0.12f);
    addStaticBox(P_METAL_DARK, 4.30f, 1.39f, bsz + 1.9f, 0.12f, 2.50f, 0.12f);
    addStaticBox(P_METAL_DARK, 5.65f, 1.39f, bsz - 1.9f, 0.12f, 2.50f, 0.12f);
    addStaticBox(P_METAL_DARK, 5.65f, 1.39f, bsz + 1.9f, 0.12f, 2.50f, 0.12f);
    addStaticBox(P_METAL_DARK, 5.00f, 2.68f, bsz, 1.80f, 0.12f, 4.40f);
    addStaticBox(P_GLASS, 5.70f, 1.45f, bsz, 0.05f, 1.80f, 4.00f);
    addStaticBox(P_GLASS, 5.00f, 1.45f, bsz - 1.90f, 1.30f, 1.80f, 0.05f);
    addStaticBox(P_BENCH, 5.15f, 0.52f, bsz, 0.60f, 0.10f, 2.20f);
    addStaticBox(P_METAL_DARK, 5.15f, 0.30f, bsz - 0.85f, 0.50f, 0.44f, 0.10f);
    addStaticBox(P_METAL_DARK, 5.15f, 0.30f, bsz + 0.85f, 0.50f, 0.44f, 0.10f);
    addStaticBox(P_BENCH, 5.46f, 0.86f, bsz, 0.08f, 0.52f, 2.20f);

    addStaticBox(P_METAL_DARK, 4.45f, 1.41f, 35.8f, 0.09f, 2.54f, 0.09f);
    addStaticBox(P_SIGN_BLUE, 4.45f, 2.25f, 35.76f, 0.95f, 0.85f, 0.07f);
    addStaticBox(P_WINDOW_LIT, 4.45f, 2.36f, 35.71f, 0.58f, 0.18f, 0.03f);
    addStaticBox(P_WINDOW_LIT, 4.45f, 2.08f, 35.71f, 0.58f, 0.12f, 0.03f);

    /* Bus-stop tube light and additive glow (dynamic brightness). */
    addStaticBox(P_BUS_TUBE, 5.00f, 2.56f, bsz, 0.18f, 0.06f, 2.40f);
    addStaticCone(P_BUS_CONE, 5.00f, 2.54f, bsz, 0.14f, 0.17f, 1.45f);
    addStaticPool(P_BUS_POOL, 5.00f, 0.165f, bsz, 1.55f, 2.10f);
#endif
}

static void finishParts(void)
{
    for (int c = 0; c < CELLS; c++)
    {
        for (int i = 0; i < P_COUNT; i++)
        {
            if (cellParts[c][i].mb.vc == 0) continue;
            cellParts[c][i].mesh = mbFinishCentered(&cellParts[c][i].mb, &cellParts[c][i].center);
            cellParts[c][i].hasMesh = 1;

            Mesh *m = &cellParts[c][i].mesh;
            float minx=1e9f,maxx=-1e9f,miny=1e9f,maxy=-1e9f,minz=1e9f,maxz=-1e9f;
            for (int v = 0; v < m->vertexCount; v++)
            {
                float x = m->vertices[v*3], y = m->vertices[v*3+1], z = m->vertices[v*3+2];
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
                if (z < minz) minz = z;
                if (z > maxz) maxz = z;
            }
            int bad = 0;
            for (int q = 0; q < m->triangleCount*3; q++)
                if (m->indices[q] >= m->vertexCount) bad++;
            if (bad || maxx > 25.0f || minx < -25.0f || maxy > 15.0f || minz < -0.1f || maxz > 65.0f)
                TraceLog(LOG_WARNING, "BADMESH c=%d p=%d v=%d t=%d badIdx=%d bounds=(%.1f..%.1f, %.1f..%.1f, %.1f..%.1f)",
                         c, i, m->vertexCount, m->triangleCount, bad,
                         (double)minx, (double)maxx, (double)miny, (double)maxy,
                         (double)minz, (double)maxz);
        }
    }
}

typedef struct {
    int cell;
    Matrix mat;
    int near;
} CellDraw;

static CellDraw cellDraws[32];
static int cellDrawCount;

static void buildCellDraws(float staticOff)
{
    cellDrawCount = 0;
    for (int c = 0; c < CELLS; c++)
    {
        float base = (float)c*CELL_SIZE + staticOff;
        for (int k = -1; k <= 2; k++)
        {
            float z0 = base + (float)k*CHUNK;
            float z1 = z0 + CELL_SIZE;
            if ((z1 < -3.5f) || (z0 > 64.0f)) continue;
            if (cellDrawCount >= 32) break;
            cellDraws[cellDrawCount].cell = c;
            cellDraws[cellDrawCount].mat = MatrixTranslate(0.0f, 0.0f, staticOff + (float)k*CHUNK);
            // Cells that may reach the guard-band edge near the camera keep the software
            // clipper; cells at least 2.8 m in front take the thin baked path.
            cellDraws[cellDrawCount].near = (z0 < -4.0f);
            cellDrawCount++;
        }
    }
}

static int bakeMesh(Mesh *mesh)
{
    if ((mesh == NULL) || (mesh->vertices == NULL)) return 0;
    pspGePack(mesh, false);
    unsigned int *key = (mesh->vboId != NULL)? mesh->vboId : (unsigned int *)mesh->vertices;
    return pspGeFind(key) != NULL;
}

/* ---------------- cars ---------------- */

typedef struct {
    float w, l, h;
    int bus, truck;
    Color body;
} CarSpec;

static const CarSpec carSpecs[7] = {
    { 1.80f, 4.20f, 1.35f, 0, 0, {  88, 110, 176, 255 } }, // 0 sedan
    { 1.80f, 4.20f, 1.35f, 0, 0, { 198, 170,  54, 255 } }, // 1 taxi
    { 1.90f, 4.80f, 1.90f, 0, 0, {  76, 108, 118, 255 } }, // 2 van
    { 1.70f, 3.40f, 1.25f, 0, 0, {  62, 128,  86, 255 } }, // 3 compact
    { 2.30f, 8.20f, 2.80f, 1, 0, { 186, 156,  96, 255 } }, // 4 bus
    { 2.20f, 6.20f, 2.60f, 0, 1, { 132, 136, 144, 255 } }, // 5 box truck
    { 1.85f, 4.20f, 1.32f, 0, 0, { 178,  46,  42, 255 } }, // 6 player red
};

typedef struct {
    Mesh body, trim, glass, lights, tails;
    Vector3 bodyC, trimC, glassC, lightsC, tailsC;
    Material bodyMat;
    int baked[5];
} CarModel;

static CarModel carModels[7];
static Material matCarTrim, matCarGlass, matCarHead, matCarTail, matSmoke;

static void buildCarModel(CarModel *cm, int kind)
{
    const CarSpec *sp = &carSpecs[kind];
    float W = sp->w, L = sp->l, H = sp->h;
    MeshBuf body, trim, glass, lights, tails;
    memset(&body, 0, sizeof(body));
    memset(&trim, 0, sizeof(trim));
    memset(&glass, 0, sizeof(glass));
    memset(&lights, 0, sizeof(lights));
    memset(&tails, 0, sizeof(tails));

    if (sp->bus)
    {
        float bh = H - 0.50f;
        mbAddBox(&body, 0.0f, 0.35f + bh*0.5f, 0.0f, W, bh, L);
        mbAddBox(&trim, 0.0f, 0.32f, L*0.5f + 0.02f, W*0.96f, 0.22f, 0.12f);
        mbAddBox(&trim, 0.0f, 0.32f, -L*0.5f - 0.02f, W*0.96f, 0.22f, 0.12f);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            mbAddBox(&trim, (float)sx*(W*0.5f + 0.01f), H*0.63f, -L*0.05f,
                     0.05f, 0.68f, L*0.74f);
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.05f), WHEEL_R + 0.06f, L*0.30f,
                     0.26f, 0.72f, 0.82f);
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.05f), WHEEL_R + 0.06f, -L*0.30f,
                     0.26f, 0.72f, 0.82f);
            mbAddBox(&lights, (float)sx*(W*0.32f), 0.72f, L*0.5f + 0.02f,
                     0.32f, 0.16f, 0.06f);
            mbAddBox(&tails, (float)sx*(W*0.36f), 0.82f, -L*0.5f - 0.02f,
                     0.28f, 0.18f, 0.06f);
        }
        mbAddBox(&trim, 0.0f, H*0.64f, L*0.5f + 0.01f, W*0.82f, 0.72f, 0.05f);
        mbAddBox(&trim, 0.0f, H*0.64f, -L*0.5f - 0.01f, W*0.76f, 0.64f, 0.05f);
        mbAddBox(&trim, 0.0f, H*0.92f, 0.0f, 0.6f, 0.20f, 1.4f);
    }
    else if (sp->truck)
    {
        float cabH = H*0.62f;
        mbAddBox(&body, 0.0f, 0.35f + (H - 0.55f)*0.5f, -L*0.16f,
                 W, H - 0.55f, L*0.62f);
        mbAddBox(&body, 0.0f, 0.35f + cabH*0.5f, L*0.31f, W*0.95f, cabH, L*0.28f);
        mbAddBox(&trim, 0.0f, 0.32f, L*0.46f, W*0.97f, 0.20f, 0.12f);
        mbAddBox(&trim, 0.0f, 0.32f, -L*0.48f, W*0.97f, 0.20f, 0.12f);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.04f), WHEEL_R + 0.06f, L*0.30f,
                     0.26f, 0.72f, 0.82f);
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.04f), WHEEL_R + 0.06f, -L*0.30f,
                     0.26f, 0.72f, 0.82f);
            mbAddBox(&lights, (float)sx*(W*0.32f), 0.64f, L*0.46f + 0.02f,
                     0.30f, 0.15f, 0.06f);
            mbAddBox(&tails, (float)sx*(W*0.36f), 0.72f, -L*0.48f - 0.02f,
                     0.26f, 0.16f, 0.06f);
            mbAddBox(&trim, (float)sx*(W*0.485f), 0.35f + cabH*0.62f, L*0.31f,
                     0.04f, cabH*0.34f, L*0.13f);
        }
        mbAddBox(&trim, 0.0f, 0.35f + cabH*0.64f, L*0.45f + 0.01f,
                 W*0.76f, cabH*0.38f, 0.05f);
    }
    else
    {
        float lowerTop = 0.25f + (H - 0.25f)*0.55f;
        mbAddBox(&body, 0.0f, (0.25f + lowerTop)*0.5f, 0.0f,
                 W, lowerTop - 0.25f, L);
        float gh = H - 0.06f - lowerTop;
        mbAddBox(&trim, 0.0f, lowerTop + gh*0.5f, -L*0.06f, W*0.86f, gh, L*0.50f);
        mbAddBox(&body, 0.0f, H - 0.03f, -L*0.06f, W*0.88f, 0.07f, L*0.52f);
        mbAddBox(&trim, 0.0f, 0.36f, L*0.5f + 0.01f, W*0.96f, 0.16f, 0.08f);
        mbAddBox(&trim, 0.0f, 0.36f, -L*0.5f - 0.01f, W*0.96f, 0.16f, 0.08f);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.04f), WHEEL_R, L*0.30f,
                     0.22f, 0.64f, 0.68f);
            mbAddBox(&trim, (float)sx*(W*0.5f - 0.04f), WHEEL_R, -L*0.30f,
                     0.22f, 0.64f, 0.68f);
            mbAddBox(&lights, (float)sx*(W*0.32f), lowerTop - 0.13f, L*0.5f + 0.02f,
                     0.26f, 0.13f, 0.05f);
            mbAddBox(&tails, (float)sx*(W*0.33f), lowerTop - 0.10f, -L*0.5f - 0.02f,
                     0.24f, 0.12f, 0.05f);
        }
    }

    cm->body = mbFinishCentered(&body, &cm->bodyC);
    cm->trim = mbFinishCentered(&trim, &cm->trimC);
    cm->glass = mbFinishCentered(&glass, &cm->glassC);
    cm->lights = mbFinishCentered(&lights, &cm->lightsC);
    cm->tails = mbFinishCentered(&tails, &cm->tailsC);
    cm->bodyMat = makeMat(sp->body);
}

/* ---------------- pedestrians ---------------- */

typedef struct {
    float side;
    float baseZ;
    float dir;
    float speed;
    float phase;
    int idle;
    int umbrella;
    Color coat, pants, skin, umb;
} PedDef;

static const PedDef peds[] = {
    { -1.0f, 12.0f,  1.0f, 1.15f, 0.3f, 0, 1, { 116,  58,  52, 255 }, { 54, 40, 44, 255 },
      { 184, 150, 128, 255 }, { 150,  96,  58, 255 } },
    {  1.0f, 18.0f, -1.0f, 1.40f, 1.7f, 0, 0, {  58,  86, 104, 255 }, { 40, 44, 54, 255 },
      { 176, 142, 120, 255 }, {   0,   0,   0, 255 } },
    { -1.0f, 34.0f,  1.0f, 1.05f, 2.9f, 0, 1, {  48,  78,  84, 255 }, { 44, 38, 42, 255 },
      { 190, 158, 134, 255 }, {  70, 112, 118, 255 } },
    {  1.0f, 56.0f, -1.0f, 1.25f, 4.1f, 0, 0, {  86,  90,  66, 255 }, { 52, 44, 46, 255 },
      { 172, 138, 116, 255 }, {   0,   0,   0, 255 } },
    {  1.0f, 40.0f,  0.0f, 0.00f, 5.4f, 1, 1, {  62,  90,  98, 255 }, { 42, 40, 48, 255 },
      { 186, 154, 130, 255 }, { 132,  86,  62, 255 } },
};

#define PED_COUNT ((int)(sizeof(peds)/sizeof(peds[0])))

static Material pedMatCoat[PED_COUNT];
static Material pedMatPants[PED_COUNT];
static Material pedMatSkin[PED_COUNT];
static Material pedMatUmb[PED_COUNT];
static Material matHair;
static Mesh unitCube;
static Mesh headPoolMesh;
static Material headPoolMat;
static int headPoolBaked = 0;

/* ---------------- dynamic state ---------------- */

typedef struct CarMotion {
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

typedef struct TrafficCar {
    int active;
    int kind;
    float speed;
    float lane;
    float z;
    float x;
    float phase;
    float dwell;
    float cooldown;
} TrafficCar;

#define TRAFFIC_SLOTS 6
static TrafficCar traffic[TRAFFIC_SLOTS];
static float trafficSpawnTimer = 0.0f;
static unsigned int trafficSpawnCount = 0;

static float trafficSpeed(int kind)
{
    switch (kind)
    {
        case 3: return 15.5f;
        case 1: return 8.8f;
        case 0: return 8.4f;
        case 2: return 8.0f;
        case 4: return 6.4f;
        case 5: return 7.2f;
        default: return 8.2f;
    }
}

static void initTraffic(void)
{
    for (int i = 0; i < TRAFFIC_SLOTS; i++) memset(&traffic[i], 0, sizeof(traffic[i]));

    static const struct { int active, kind; float lane, z, phase; } init[TRAFFIC_SLOTS] = {
        { 1, 1,  1.75f,  24.0f, 0.4f },
        { 1, 0, -1.75f,  40.0f, 1.3f },
        { 1, 3, -1.75f, -12.0f, 2.2f },
        { 0, 4,  1.75f,   0.0f, 3.1f },
        { 0, 5,  1.75f,   0.0f, 4.0f },
        { 0, 2, -1.75f,   0.0f, 5.2f },
    };
    for (int i = 0; i < TRAFFIC_SLOTS; i++)
    {
        traffic[i].active = init[i].active;
        traffic[i].kind = init[i].kind;
        traffic[i].speed = trafficSpeed(init[i].kind);
        traffic[i].lane = init[i].lane;
        traffic[i].x = init[i].lane;
        traffic[i].z = init[i].z;
        traffic[i].phase = init[i].phase;
    }
    trafficSpawnTimer = 0.0f;
    trafficSpawnCount = 0;
}

static void updateTraffic(float scrollSpeed, float dt, float stopZ)
{
    if (trafficSpawnTimer > 0.0f) trafficSpawnTimer -= dt;

    int active = 0;
    for (int i = 0; i < TRAFFIC_SLOTS; i++)
    {
        TrafficCar *c = &traffic[i];
        if (!c->active) continue;
        active++;
        if (c->cooldown > 0.0f) c->cooldown -= dt;

        int dwelling = 0;
        if (c->kind == 4)
        {
            if (c->dwell > 0.0f)
            {
                c->dwell -= dt;
                c->z = stopZ;
                dwelling = 1;
                if (c->dwell <= 0.0f)
                {
                    c->dwell = 0.0f;
                    c->cooldown = 5.0f;
                }
            }
            else if ((c->cooldown <= 0.0f) && (stopZ > 2.0f) && (stopZ < 34.0f) &&
                     (fabsf(stopZ - c->z) < 4.0f))
            {
                c->dwell = 1.6f;
                c->z = stopZ;
                dwelling = 1;
            }
        }
        if (!dwelling)
            c->z += (c->speed - scrollSpeed)*dt;

        if ((c->z < -18.0f) || (c->z > 58.0f))
            c->active = 0;
    }

    if ((active < 3) && (trafficSpawnTimer <= 0.0f))
    {
        for (int i = 0; i < TRAFFIC_SLOTS; i++)
        {
            TrafficCar *c = &traffic[i];
            if (c->active) continue;
            int fromBehind = (c->speed > scrollSpeed + 0.5f) && (c->kind != 4);
            c->z = fromBehind? -12.0f : (30.0f + hf(trafficSpawnCount, 1110)*10.0f);
            c->lane = (c->kind == 4)? 1.75f : ((trafficSpawnCount & 1)? -1.75f : 1.75f);
            c->x = c->lane;
            c->active = 1;
            c->dwell = 0.0f;
            c->cooldown = 0.0f;
            trafficSpawnTimer = 0.9f;
            trafficSpawnCount++;
            break;
        }
    }
}

/* ---------------- drawing helpers ---------------- */

static Matrix boxMatrix(Matrix base, float cx, float cy, float cz,
                        float sx, float sy, float sz)
{
    Matrix local = MatrixMultiply(MatrixScale(sx, sy, sz), MatrixTranslate(cx, cy, cz));
    return MatrixMultiply(local, base);
}

// First draw bakes the mesh through DrawMesh; every later draw uses the thin baked
// batch entry, which skips the merge-run builder and the per-mesh guard-band classifier.
static void drawMeshFast(Mesh *mesh, Material *mat, Matrix transform, int *baked)
{
    if (*baked)
    {
        DrawMeshInstanced(*mesh, *mat, &transform, 1);
    }
    else
    {
        DrawMesh(*mesh, *mat, transform);
    }
}

// A near cell keeps DrawMesh's exact classifier + software clip instead of trusting the GE.
static void drawCellMesh(int cell, int i, Matrix transform, int nearCell)
{
    Vector3 c = cellParts[cell][i].center;
    Matrix tf = MatrixMultiply(MatrixTranslate(c.x, c.y, c.z), transform);
    if (nearCell || !cellParts[cell][i].baked)
        DrawMesh(cellParts[cell][i].mesh, parts[i].mat, tf);
    else
        DrawMeshInstanced(cellParts[cell][i].mesh, parts[i].mat, &tf, 1);
}

static int unitCubeBaked = 0;

static void drawCar(CarModel *cm, Matrix base)
{
    Matrix mb = MatrixMultiply(MatrixTranslate(cm->bodyC.x, cm->bodyC.y, cm->bodyC.z), base);
    Matrix mt = MatrixMultiply(MatrixTranslate(cm->trimC.x, cm->trimC.y, cm->trimC.z), base);
    drawMeshFast(&cm->body, &cm->bodyMat, mb, &cm->baked[0]);
    drawMeshFast(&cm->trim, &matCarTrim, mt, &cm->baked[1]);
}

static void drawCarLights(CarModel *cm, Matrix base)
{
    Matrix ml = MatrixMultiply(MatrixTranslate(cm->lightsC.x, cm->lightsC.y, cm->lightsC.z), base);
    Matrix mt = MatrixMultiply(MatrixTranslate(cm->tailsC.x, cm->tailsC.y, cm->tailsC.z), base);
    drawMeshFast(&cm->lights, &matCarHead, ml, &cm->baked[3]);
    drawMeshFast(&cm->tails, &matCarTail, mt, &cm->baked[4]);
}

static Color scaleRgb(Color c, float f)
{
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return (Color){
        (unsigned char)(c.r*f), (unsigned char)(c.g*f), (unsigned char)(c.b*f), 255
    };
}

static void setPartAlpha(int id, float mult)
{
    Color base = parts[id].color;
    float a = (float)base.a*mult;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    Color c = { base.r, base.g, base.b, (unsigned char)a };
    parts[id].mat.maps[MATERIAL_MAP_DIFFUSE].color = c;
}

static void drawPed(const PedDef *p, float t, float staticOff, float stopZ)
{
    float x = p->side*5.02f;
    float z;
    if (p->idle)
        z = stopZ - 1.2f;
    else
        z = fmodf(p->baseZ + p->dir*p->speed*t + staticOff + 16.0f, CHUNK) - 16.0f;

    if (z < -3.0f || z > 54.0f) return;

    float cycle = p->idle? 0.0f : (t*(4.6f + fabsf(p->speed)*0.18f) + p->phase);
    float swing = p->idle? 0.0f : storm_sinf(cycle);
    float bob = p->idle? 0.0f : fabsf(storm_sinf(cycle*2.0f))*0.025f;
    float yaw = (p->dir >= 0.0f)? 0.0f : 3.14159f;

    Matrix base = MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(x, 0.14f + bob, z));

    {
        Matrix lm = boxMatrix(base, 0.0f, 0.31f, swing*0.10f, 0.38f, 0.62f, 0.24f);
        drawMeshFast(&unitCube, &pedMatPants[p - peds], lm, &unitCubeBaked);
    }
    {
        Matrix lm = boxMatrix(base, 0.0f, 0.96f, 0.0f, 0.50f, 0.68f, 0.32f);
        drawMeshFast(&unitCube, &pedMatCoat[p - peds], lm, &unitCubeBaked);
    }
    {
        Matrix lm = boxMatrix(base, 0.0f, 1.44f, 0.0f, 0.30f, 0.32f, 0.27f);
        drawMeshFast(&unitCube, &pedMatSkin[p - peds], lm, &unitCubeBaked);
    }
    if (p->umbrella)
    {
        Matrix lm = boxMatrix(base, 0.22f, 2.08f, 0.0f, 1.10f, 0.10f, 1.10f);
        drawMeshFast(&unitCube, &pedMatUmb[p - peds], lm, &unitCubeBaked);
    }
}

static void drawExhaust(const CarMotion *cm, float carX, float t)
{
    float baseZ = -carSpecs[6].l*0.5f - 0.15f;
    for (int i = 0; i < 5; i++)
    {
        unsigned int id = (unsigned)i;
        float life = 0.85f + 0.3f*hf(id, 951);
        float age = fmodf(t + hf(id, 952)*life, life);
        float u = age/life;
        float px = carX + 0.03f*cm->jx + storm_sinf(age*6.0f + (float)i)*0.12f;
        float py = 0.42f + age*(0.7f + 0.4f*hf(id, 953));
        float pz = baseZ - age*(2.2f + 1.0f*hf(id, 954));
        float sz = 0.14f + u*(0.32f + 0.16f*hf(id, 955));
        int a = (int)((1.0f - u)*(1.0f - u)*95.0f);
        if (a < 4) continue;
        matSmoke.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 198, 210, 214, (unsigned char)a };
        Matrix m = MatrixTranslate(px, py, pz);
        Matrix bm = boxMatrix(m, 0.0f, 0.0f, 0.0f, sz, sz*0.8f, sz);
        drawMeshFast(&unitCube, &matSmoke, bm, &unitCubeBaked);
    }
}

int main(void)
{
    InitWindow(480, 272, "storm street 3d");
    PSP_PROFILE_SELF_REPORT("psp_3d_storm_street");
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
            TraceLog(LOG_INFO, "STORM3D audio ready rain+thunder stream=%dHz", AUDIO_RATE);
        }
        else
        {
            audioReady = false;
            TraceLog(LOG_WARNING, "STORM3D audio stream creation failed");
        }
    }
    else TraceLog(LOG_WARNING, "STORM3D audio device unavailable");

    int modLoaded = 0;
    me_audio *meHandle = NULL;
    if (audioReady)
    {
        meHandle = raudio_meaudio_debug_handle();
        FILE *mf = fopen("host0:/suspense.mod", "rb");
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
                        TraceLog(LOG_INFO, "STORM3D mod seq ready suspense.mod bytes=%ld", modBytes);
                    }
                    else TraceLog(LOG_WARNING, "STORM3D mod seq failed load=%d start=%d", lrc, src);
                }
                free(modBuf);
            }
            fclose(mf);
        }
        else if (mf != NULL) fclose(mf);
        else TraceLog(LOG_WARNING, "STORM3D mod file missing suspense.mod");
    }

    /* Static world parts. */
    partInit(P_ROAD,          (Color){  52,  84,  90, 255 }, 0, 0);
    partInit(P_PUDDLE,        (Color){  68, 112, 122, 255 }, 0, 0);
    partInit(P_SIDEWALK,      (Color){ 100, 142, 148, 255 }, 0, 0);
    partInit(P_CURB,          (Color){ 142, 184, 186, 255 }, 0, 0);
    partInit(P_MARKING,       (Color){ 188, 196, 164, 255 }, 0, 0);
    partInit(P_BLDG_A,        (Color){  58,  96, 104, 255 }, 0, 0);
    partInit(P_BLDG_B,        (Color){  52,  86,  94, 255 }, 0, 0);
    partInit(P_BLDG_C,        (Color){  64, 102, 110, 255 }, 0, 0);
    partInit(P_WINDOW_DARK,   (Color){  22,  44,  50, 255 }, 0, 0);
    partInit(P_WINDOW_LIT,    (Color){ 255, 242, 196, 255 }, 1, 0);
    partInit(P_TRUNK,         (Color){  56,  72,  64, 255 }, 0, 0);
    partInit(P_LEAF_DARK,     (Color){  22,  62,  60, 255 }, 0, 0);
    partInit(P_LEAF_MID,      (Color){  32,  84,  78, 255 }, 0, 0);
    partInit(P_LEAF_LIGHT,    (Color){  44, 110,  98, 255 }, 0, 0);
    partInit(P_METAL_DARK,    (Color){  48,  66,  72, 255 }, 0, 0);
    partInit(P_METAL_HI,      (Color){  76, 100, 106, 255 }, 0, 0);
    partInit(P_FRAME,         (Color){  32,  46,  54, 255 }, 0, 0);
    partInit(P_GLASS,         (Color){  56, 108, 116, 255 }, 0, 0);
    partInit(P_BENCH,         (Color){ 104,  90,  70, 255 }, 0, 0);
    partInit(P_SIGN_BLUE,     (Color){  44,  88, 108, 255 }, 0, 0);
    partInit(P_SIGN_PALE,     (Color){ 198, 224, 232, 255 }, 1, 0);
    partInit(P_LAMP_HEAD_STEADY, (Color){ 255, 228, 160, 255 }, 1, 0);
    partInit(P_LAMP_HEAD_BLINK,  (Color){ 255, 228, 160, 255 }, 1, 0);
    partInit(P_LAMP_CONE_STEADY, (Color){ 255, 176,  84,  46 }, 1, 1);
    partInit(P_LAMP_CONE_BLINK,  (Color){ 255, 176,  84,  46 }, 1, 1);
    partInit(P_LAMP_POOL_STEADY, (Color){ 255, 176,  84,  62 }, 1, 1);
    partInit(P_LAMP_POOL_BLINK,  (Color){ 255, 176,  84,  62 }, 1, 1);
    partInit(P_BUS_TUBE,      (Color){ 255, 166,  80, 255 }, 1, 0);
    partInit(P_BUS_CONE,      (Color){ 255, 166,  80,  38 }, 1, 1);
    partInit(P_BUS_POOL,      (Color){ 255, 166,  80,  48 }, 1, 1);

    buildWorld();
    finishParts();

    for (int k = 0; k < 7; k++) buildCarModel(&carModels[k], k);
    matCarTrim  = makeMat((Color){  26,  30,  36, 255 });
    matCarGlass = makeMat((Color){  22,  38,  46, 255 });
    matCarHead  = makeMat((Color){ 255, 232, 168, 255 });
    matCarTail  = makeMat((Color){ 255,  86,  70, 255 });
    matSmoke    = makeMat((Color){ 198, 210, 214, 110 });

    for (int i = 0; i < PED_COUNT; i++)
    {
        pedMatCoat[i]  = makeMat(peds[i].coat);
        pedMatPants[i] = makeMat(peds[i].pants);
        pedMatSkin[i]  = makeMat(peds[i].skin);
        pedMatUmb[i]   = makeMat(peds[i].umb);
    }
    matHair = makeMat((Color){ 20, 26, 30, 255 });

    unitCube = GenMeshCube(1.0f, 1.0f, 1.0f);
    {
        MeshBuf hb;
        memset(&hb, 0, sizeof(hb));
        mbAddDisc(&hb, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 14);
        headPoolMesh = mbFinishCentered(&hb, NULL);
    }
    headPoolMat = makeMat((Color){ 255, 214, 140, 44 });

    for (int c = 0; c < CELLS; c++)
        for (int i = 0; i < P_COUNT; i++)
            if (cellParts[c][i].hasMesh) cellParts[c][i].baked = bakeMesh(&cellParts[c][i].mesh);
    for (int k = 0; k < 7; k++)
    {
        carModels[k].baked[0] = bakeMesh(&carModels[k].body);
        carModels[k].baked[1] = bakeMesh(&carModels[k].trim);
        carModels[k].baked[2] = bakeMesh(&carModels[k].glass);
        carModels[k].baked[3] = bakeMesh(&carModels[k].lights);
        carModels[k].baked[4] = bakeMesh(&carModels[k].tails);
    }
    unitCubeBaked = bakeMesh(&unitCube);
    headPoolBaked = bakeMesh(&headPoolMesh);

    initTraffic();

    rlpspEnableLighting(1);
    rlpspEnableFog(1);
    rlpspMaterial(GE_RGBA(0, 0, 0, 255), GE_RGBA(70, 70, 70, 255),
                  GE_RGBA(35, 35, 35, 255), GE_RGBA(0, 0, 0, 255), 0.0f);
    rlpspLight(0, 1, -0.35f, 0.85f, 0.40f, GE_RGBA(120, 130, 150, 255),
               GE_RGBA(30, 34, 42, 255), 0.0f, 0.0f, 0.0f);

    Camera camera = { 0 };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 55.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
    float scroll = 0.0f;
    float scrollSpeed = 12.0f;
    float carX = 0.0f;
    float carYaw = 0.0f;
    int lastThunderSound = -1;

    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        float t = (float)frame/60.0f;
        const float dt = 1.0f/60.0f;

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
            IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1))
        {
            scrollSpeed += 1.5f;
            if (scrollSpeed > 36.0f) scrollSpeed = 36.0f;
            TraceLog(LOG_INFO, "STORM3D speed %.1f", (double)scrollSpeed);
        }

        float steer = 0.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) steer -= 1.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) steer += 1.0f;
        carX += steer*5.5f*dt;
        if (carX < -2.35f) carX = -2.35f;
        if (carX > 2.35f) carX = 2.35f;
        carYaw += (steer*0.11f - carYaw)*6.0f*dt;

        scroll += scrollSpeed*dt;
        float staticOff = -fmodf(scroll, CHUNK);
        float stopZ = fmodf(40.0f + staticOff + 16.0f, CHUNK) - 16.0f;

        updateTraffic(scrollSpeed, dt, stopZ);

        StormInfo storm = stormAt(t);
        BusFlicker bus = busAt(t);
        float blink = lampBlink(t);
        CarMotion cm = carMotion(t);

        if (storm.active && storm.id != lastThunderSound)
        {
            lastThunderSound = storm.id;
            thunderPending = 1;
            TraceLog(LOG_INFO, "STORM3D thunder id=%d flash=%.2f", storm.id, storm.flash);
        }
        if (audioReady && IsAudioStreamProcessed(rainStream))
        {
            fillAudioBuffer();
            UpdateAudioStream(rainStream, audioBuf, AUDIO_BUF);
        }

        Color amb = mixc((Color){ 118, 130, 150, 255 }, (Color){ 235, 245, 250, 255 },
                         storm.flash*0.9f);
        Color fogC = mixc((Color){ 30, 44, 56, 255 }, (Color){ 170, 200, 210, 255 },
                          storm.flash*0.85f);

        /* Dynamic additive/light materials. */
        setPartAlpha(P_LAMP_CONE_BLINK, blink);
        setPartAlpha(P_LAMP_POOL_BLINK, blink);
        setPartAlpha(P_BUS_CONE, bus.level);
        setPartAlpha(P_BUS_POOL, bus.level);
        parts[P_BUS_TUBE].mat.maps[MATERIAL_MAP_DIFFUSE].color =
            scaleRgb(parts[P_BUS_TUBE].color, 0.35f + 0.65f*bus.level);

        camera.position = (Vector3){ carX*0.35f + 0.03f*cm.jx, 2.60f + 0.02f*cm.bob, -6.8f };
        camera.target = (Vector3){ carX*0.55f, 0.85f, 2.0f };

        BeginDrawing();
            rlDisableDepthTest();
            ClearBackground((Color){ 22, 26, 42, 255 });
            /* Sky background (2D pixel-art overlay, behind the 3D world). */
#if !defined(NO_2D_BG)
            drawSkyTextured(t);
            drawLightning(&storm);
#endif

#if !defined(NO_3D)
            BeginMode3D(camera);
                // All 3D meshes are untextured; the 2D sky pass leaves its atlas bound.
                rlDisableTexture();
                rlpspLightAmbient(GE_RGBA(amb.r, amb.g, amb.b, 255));
                rlpspFog(8.0f, 60.0f, GE_RGBA(fogC.r, fogC.g, fogC.b, 255));

                buildCellDraws(staticOff);

                /* Lit opaque static world. */
                rlpspEnableLighting(1);
                for (int d = 0; d < cellDrawCount; d++)
                {
                    int cell = cellDraws[d].cell;
                    for (int i = 0; i < P_COUNT; i++)
                    {
                        if (!cellParts[cell][i].hasMesh) continue;
                        if (parts[i].unlit || parts[i].additive) continue;
#if defined(LIT_ONLY)
                        if (i != LIT_ONLY) continue;
#endif
                        drawCellMesh(cell, i, cellDraws[d].mat, cellDraws[d].near);
                    }
                }

#if !defined(DEBUG_ROAD) && !defined(NO_DYN)
                /* Lit dynamic cars. */
                {
                    Matrix pm = MatrixMultiply(MatrixRotateY(carYaw),
                        MatrixTranslate(carX + 0.015f*cm.jx,
                                        0.015f*cm.bob + 0.01f*cm.jy, 0.0f));
                    drawCar(&carModels[6], pm);

                    for (int i = 0; i < TRAFFIC_SLOTS; i++)
                    {
                        const TrafficCar *c = &traffic[i];
                        if (!c->active) continue;
                        if ((c->z < -4.0f) || (c->z > 56.0f)) continue;
                        float bob = 0.02f*storm_sinf(t*(9.0f + (float)c->kind) + c->phase);
                        Matrix tm = MatrixTranslate(c->x, bob, c->z);
                        drawCar(&carModels[c->kind], tm);
                    }
                }

                /* Pedestrians. */
                for (int i = 0; i < PED_COUNT; i++) drawPed(&peds[i], t, staticOff, stopZ);

#endif
                /* Unlit: lit windows, lamp lenses, bus tube, sign, headlights, taillights. */
                rlpspEnableLighting(0);
                for (int d = 0; d < cellDrawCount; d++)
                {
                    int cell = cellDraws[d].cell;
                    for (int i = 0; i < P_COUNT; i++)
                    {
                        if (!cellParts[cell][i].hasMesh) continue;
                        if (!parts[i].unlit || parts[i].additive) continue;
#if defined(DEBUG_ROAD) || defined(NO_UNLIT)
                        continue;
#endif
                        if (i == P_LAMP_HEAD_BLINK && blink < 0.02f) continue;
                        if (i == P_BUS_TUBE && bus.level < 0.04f) continue;
                        drawCellMesh(cell, i, cellDraws[d].mat, cellDraws[d].near);
                    }
                }
#if !defined(DEBUG_ROAD) && !defined(NO_DYN)
                {
                    Matrix pm = MatrixMultiply(MatrixRotateY(carYaw),
                        MatrixTranslate(carX + 0.015f*cm.jx,
                                        0.015f*cm.bob + 0.01f*cm.jy, 0.0f));
                    drawCarLights(&carModels[6], pm);
                    for (int i = 0; i < TRAFFIC_SLOTS; i++)
                    {
                        const TrafficCar *c = &traffic[i];
                        if (!c->active) continue;
                        if ((c->z < -4.0f) || (c->z > 56.0f)) continue;
                        float bob = 0.02f*storm_sinf(t*(9.0f + (float)c->kind) + c->phase);
                        Matrix tm = MatrixTranslate(c->x, bob, c->z);
                        drawCarLights(&carModels[c->kind], tm);
                    }
                }

                /* Exhaust smoke (alpha blended, unlit). */
                drawExhaust(&cm, carX, t);
#endif

                /* Additive light cones, pools and headlight spill. */
#if !defined(NO_ADDITIVE)
                BeginBlendMode(BLEND_ADDITIVE);
                    for (int d = 0; d < cellDrawCount; d++)
                    {
                        int cell = cellDraws[d].cell;
                        for (int i = 0; i < P_COUNT; i++)
                        {
#if defined(DEBUG_ROAD)
                            break;
#endif
                            if (!cellParts[cell][i].hasMesh || !parts[i].additive) continue;
                            if (i == P_LAMP_HEAD_BLINK) continue;
                            if ((i == P_LAMP_CONE_BLINK || i == P_LAMP_POOL_BLINK) && blink < 0.02f) continue;
                            if ((i == P_BUS_CONE || i == P_BUS_POOL) && bus.level < 0.04f) continue;
                            drawCellMesh(cell, i, cellDraws[d].mat, cellDraws[d].near);
                        }
                    }
                    {
                        Matrix hm = MatrixMultiply(MatrixScale(1.5f, 1.0f, 2.4f),
                                                   MatrixTranslate(carX, 0.055f, 5.0f));
                        drawMeshFast(&headPoolMesh, &headPoolMat, hm, &headPoolBaked);
                    }
                EndBlendMode();
#endif
                rlpspEnableLighting(1);
            EndMode3D();
#endif

#if !defined(NO_2D_OVERLAY)
            /* Foreground 2D weather overlays. */
            drawRain(t);
            drawMist(t, storm.flash);
            drawThunderGlow(&storm);
#endif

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
    PspCountersDump("STORM3D", frame);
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
