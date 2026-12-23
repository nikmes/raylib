/*
 * psp_2d_storm_street - pixel-art rainy night street with 2D lighting (P7-S7 helper).
 *
 * Virtual canvas 240x136 rendered at 2x (480x272). Three Camera2D layers scroll at
 * different speeds (far clouds/skyline, mid hedge/houses/trees, foreground street).
 * The rlpsp_light2d target is 240x136 (downscale 2), so one virtual pixel = one
 * lightmap pixel = 2x2 screen pixels.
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
#include "platforms/rlpsp_light2d.h"
#include "psp_counters.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_2d_storm_street", 0, 1, 1);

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
#ifndef DOWNSCALE
#define DOWNSCALE 2
#endif
#ifndef TRIG_VFPU
#define TRIG_VFPU 0
#endif

#define VW 240
#define VH 136
#define S 2

#define FG_PERIOD 320
#define FAR_PERIOD 240
#define MID_PERIOD 240
#define SCROLL_SPEED 42.0f

#define AUDIO_RATE 44100
#define AUDIO_BUF  4096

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

static int tileOx = 0;
static float stormCamFrontX = 0.0f;

static inline int stormVisX(float x0, float x1, float camX)
{
    return (x1 > camX) && (x0 < camX + 240.0f);
}

#if TRIG_VFPU
static inline float storm_sinf(float x) { float sv, cv; PSP_SinCos(x, &sv, &cv); return sv; }
static inline float storm_cosf(float x) { float sv, cv; PSP_SinCos(x, &sv, &cv); return cv; }
#else
#define storm_sinf sinf
#define storm_cosf cosf
#endif

static void initAudioTables(void)
{
    for (int i = 0; i < 256; i++)
        sinTab[i] = storm_sinf(6.28318530718f*(float)i/256.0f);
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

        // rain: high hiss + low rumble, slowly swelling with wind (table sine, no libm)
        rainLp1 += (white - rainLp1)*0.32f;
        rainLp2 += (rainLp1 - rainLp2)*0.05f;
        rainPhase1 += incRain1;
        rainPhase2 += incRain2;
        float swell = 0.78f + 0.18f*sinTab[(rainPhase1 >> 24) & 255]
                             + 0.06f*sinTab[(rainPhase2 >> 24) & 255];
        float raindrop = (white - rainLp1*0.85f)*0.12f + rainLp1*0.16f + rainLp2*0.55f;
        float s = raindrop*swell*0.7f;   // rain quieter; thunder below keeps its own level

        // thunder: no expf/sinf; envelope decays by multiply, oscillators use sinTab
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

/* screen-space virtual pixels (no camera, 2x scaled) */
static inline void vr(int x, int y, int w, int h, Color c)
{
    DrawRectangle(x*S, y*S, w*S, h*S, c);
}

/* camera-space virtual pixels (Camera2D zoom = S) */
static inline void wr(int x, int y, int w, int h, Color c)
{
    DrawRectangle(x, y, w, h, c);
}

/* camera-space float virtual pixels (smooth sub-virtual motion) */
static inline void wrf(float x, float y, float w, float h, Color c)
{
    DrawRectangleRec((Rectangle){ x, y, w, h }, c);
}

/* camera-space, tile-local virtual pixels */
static inline void tr(int x, int y, int w, int h, Color c)
{
    DrawRectangle(tileOx + x, y, w, h, c);
}

static unsigned int hash32(unsigned int x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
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

static Camera2D makeCam(float targetX, float targetY)
{
    Camera2D cam = { 0 };
    cam.target = (Vector2){ targetX, targetY };
    cam.offset = (Vector2){ 0.0f, 0.0f };
    cam.rotation = 0.0f;
    cam.zoom = (float)S;
    return cam;
}

/* ---------------- thunder schedule ---------------- */

typedef struct StormInfo {
    float flash;        // 0..1
    int active;
    int id;
    int y1;
    int x0;
} StormInfo;

static StormInfo stormAt(float t)
{
    StormInfo st = { 0.0f, 0, 0, 0, 0 };
    if (t < 0.0f) return st;

    // Strike 0 at 0.8 s, then a fresh pseudo-random gap (6.5..15.5 s) per strike.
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

/* ---------------- bus stop lamp ---------------- */

typedef struct BusFlicker {
    float level;
    float jx, jy;
} BusFlicker;

static BusFlicker busAt(float t)
{
    BusFlicker b;

    // Mostly a steady tube with a tiny slow tremor.
    b.level = 0.91f + 0.025f*storm_sinf(t*2.3f) + 0.015f*storm_sinf(t*7.7f);
    b.level += (hf((unsigned)((int)(t*4.0f)), 601) - 0.5f)*0.025f;
    b.jx = 0.12f*storm_sinf(t*1.9f);
    b.jy = 0.07f*storm_sinf(t*2.8f);

    // Occasional short tremble/sputter burst (roughly every 4.4 s, not every frame).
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
    // Middle street lamp: brief off blip for a split second every 3 s.
    float ph = fmodf(t, 3.0f);
    if (ph < 0.0f) ph += 3.0f;
    if (ph < 0.10f) return 0.0f;
    if (ph < 0.125f) return 0.35f;
    return 1.0f;
}

/* ---------------- far layer: sky bands, clouds, skyline ---------------- */

static void drawSkyBands(void)
{
    ClearBackground((Color){ 22, 26, 42, 255 });
    vr(0, 0, VW, 32, (Color){ 28, 32, 50, 255 });
    vr(0, 32, VW, 28, (Color){ 38, 40, 62, 255 });
    vr(0, 60, VW, 34, (Color){ 54, 52, 76, 255 });
}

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

    // crescent: moon disc minus an offset shadow disc (lit along right/bottom)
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
            int v = r - (dy < 0? -dy : dy);
            int inside = r*r - dy*dy;
            moonHaloHalf[b][dy + 32] = (inside > 0)? (signed char)sqrtf((float)inside) : 0;
            (void)v;
        }
    }
}

static void drawMoon(void)
{
    // Fixed in the sky (screen-space, virtual pixels): never scrolls with the
    // parallax layers. Drawn before the far layer so drifting clouds pass over it.
    const int mx = MOON_X, my = MOON_Y;

    // soft stacked halo: concentric filled discs at low alpha accumulate into a
    // smooth falloff in the sky pass (before clouds and before the light map)
    for (int b = 0; b < MOON_HALO_BANDS; b++)
    {
        int r = moonHaloR[b];
        unsigned char a = (unsigned char)(5 + b*2);
        for (int dy = -r; dy <= r; dy++)
        {
            int half = moonHaloHalf[b][dy + 32];
            if (half <= 0) continue;
            vr(mx - half, my + dy, half*2 + 1, 1, (Color){ 186, 170, 136, a });
        }
    }

    // crescent moon: bright limb with a darker blended inner edge
    for (int dy = -MOON_R; dy <= MOON_R; dy++)
    {
        int i = dy + MOON_R;
        if (cresL1[i] >= cresL0[i])
        {
            int x0 = cresL0[i], x1 = cresL1[i];
            vr(mx + x0, my + dy, x1 - x0 + 1, 1, (Color){ 224, 212, 180, 255 });
            vr(mx + x1, my + dy, 1, 1, (Color){ 170, 158, 130, 160 });
        }
        if (cresR1[i] > cresR0[i])
        {
            int x0 = cresR0[i], x1 = cresR1[i];
            int w = x1 - x0;
            vr(mx + x0, my + dy, 1, 1, (Color){ 188, 176, 146, 210 });
            if (w > 1)
                vr(mx + x0 + 1, my + dy, w - 1, 1, (Color){ 232, 222, 194, 255 });
            vr(mx + x1, my + dy, 1, 1, (Color){ 174, 162, 134, 160 });
        }
    }

    // subtle craters on the lit crescent
    vr(mx + 4, my - 2, 2, 1, (Color){ 204, 194, 168, 255 });
    vr(mx + 5, my + 2, 2, 2, (Color){ 200, 190, 164, 255 });
    vr(mx + 3, my + 5, 2, 1, (Color){ 206, 196, 170, 255 });
}

static float cloudBodyW[7][20];
static int cloudBodyRows[7];
static float cloudCrownW[7][2][4];
static float cloudCwT[7];

static void initCloudTables(void)
{
    for (int i = 0; i < 7; i++)
    {
        float cw = 30.0f + hf((unsigned)i, 704)*40.0f;
        float ch = 5.0f + hf((unsigned)i, 705)*5.0f;
        cloudCwT[i] = cw;
        int rows = (int)(ch*2.0f);
        cloudBodyRows[i] = rows;
        for (int r = 0; r < rows; r++)
        {
            float p = ((float)r + 0.5f)/(float)rows;
            cloudBodyW[i][r] = cw*(0.45f + 0.55f*storm_sinf(p*3.14159f));
        }
        for (int b = 0; b < 2; b++)
        {
            float bw = cw*(0.34f + 0.10f*(float)b);
            for (int r = 0; r < 4; r++)
            {
                float p = ((float)r + 0.5f)/4.0f;
                cloudCrownW[i][b][r] = bw*(0.5f + 0.5f*storm_sinf(p*3.14159f*0.85f + 0.25f));
            }
        }
    }
}

static void drawCloudsTile(void)
{
    const Color body = { 44, 48, 68, 255 };
    const Color top  = { 62, 66, 88, 255 };
    const Color base = { 34, 38, 56, 255 };

    for (int i = 0; i < 7; i++)
    {
        float cx = 10.0f + hf((unsigned)i, 701)*200.0f;
        float cy = 4.0f + hf((unsigned)i, 703)*30.0f;
        float cw = cloudCwT[i];
        float ch = 5.0f + hf((unsigned)i, 705)*5.0f;

        // rounded body: rows follow a smooth lens curve instead of one flat block
        int rows = cloudBodyRows[i];
        for (int r = 0; r < rows; r++)
        {
            float p = ((float)r + 0.5f)/(float)rows;
            float w = cloudBodyW[i][r];
            float y = cy + ch - ((float)r + 0.5f)*0.5f - 0.5f;
            Color c = (p > 0.75f)? top : ((p < 0.25f)? base : body);
            wrf(tileOx + cx + (cw - w)*0.5f, y, w, 0.75f, c);
        }

        // soft crown puffs that blend into the body
        for (int b = 0; b < 2; b++)
        {
            float bw = cw*(0.34f + 0.10f*(float)b);
            float bx = cx + (b == 0? 0.20f : 0.46f)*cw;
            float by = cy - 0.6f - 0.7f*(float)b;
            for (int r = 0; r < 4; r++)
            {
                float w = cloudCrownW[i][b][r];
                wrf(tileOx + bx + (bw - w)*0.5f, by + (float)r*0.75f, w, 0.8f,
                    (r >= 2)? top : body);
            }
        }
    }
}

static void drawSkylineTile(void)
{
    static const int widths[9] = { 24, 20, 32, 26, 22, 30, 28, 32, 26 };
    static const Color bcol[3] = {
        { 58, 96, 104, 255 }, { 52, 86, 94, 255 }, { 64, 102, 110, 255 }
    };
    int x = 0;
    for (int b = 0; b < 9; b++)
    {
        int w = widths[b];
        int h = 22 + (int)(hf((unsigned)b, 712)*34.0f);
        int top = 96 - h;
        tr(x, top, w, h, bcol[b % 3]);
        tr(x, top - 1, w, 1, (Color){ 44, 74, 82, 255 });

        for (int wy = top + 4; wy < 92; wy += 6)
        {
            for (int wx = x + 3; wx < x + w - 2; wx += 4)
            {
                int lit = hf((unsigned)(b*37 + (wy << 4) + wx), 713) > 0.66f;
                tr(wx, wy, 2, 2, lit? (Color){ 255, 242, 196, 255 } : (Color){ 22, 44, 50, 255 });
            }
        }
        x += w;
    }
}

/* ---------------- mid layer: distant hedge, trees, small houses ---------------- */

static void drawMidTile(void)
{
    tr(0, 93, 248, 3, (Color){ 40, 70, 78, 255 });
    tr(0, 95, 248, 2, (Color){ 54, 88, 96, 255 });

    for (int i = 0; i < 6; i++)
    {
        int lx = 10 + (int)(hf((unsigned)i, 801)*222.0f);
        int cy = 77 + (int)(hf((unsigned)i, 802)*9.0f);
        int rw = 12 + (int)(hf((unsigned)i, 803)*10.0f);
        int rh = 9 + (int)(hf((unsigned)i, 804)*8.0f);
        tr(lx, cy, rw, rh, (Color){ 34, 72, 72, 255 });
        tr(lx + 2, cy + 2, rw - 4, rh - 5, (Color){ 44, 88, 86, 255 });
        tr(lx + rw/2, cy + rh, 2, 96 - (cy + rh), (Color){ 44, 62, 68, 255 });
    }

    for (int i = 0; i < 3; i++)
    {
        int lx = 24 + i*86 + (int)(hf((unsigned)i, 805)*14.0f);
        int hw = 20 + (int)(hf((unsigned)i, 806)*12.0f);
        int hh = 11 + (int)(hf((unsigned)i, 807)*9.0f);
        int top = 95 - hh;
        tr(lx, top, hw, hh, (Color){ 56, 90, 98, 255 });
        tr(lx - 2, top, hw + 4, 2, (Color){ 42, 72, 80, 255 });
        tr(lx + 4, top + 4, 2, 2, hf((unsigned)i, 808) > 0.45f?
           (Color){ 255, 235, 180, 255 } : (Color){ 22, 40, 46, 255 });
        tr(lx + hw - 7, top + 5, 2, 6, (Color){ 22, 38, 44, 255 });
    }
}

/* ---------------- foreground layer: street and objects ---------------- */

static void drawGroundTile(void)
{
    // sidewalk
    tr(0, 96, FG_PERIOD, 1, (Color){ 64, 98, 104, 255 });
    tr(0, 97, FG_PERIOD, 15, (Color){ 100, 142, 148, 255 });
    for (int x = 8; x < FG_PERIOD; x += 16)
        tr(x, 97, 1, 15, (Color){ 86, 126, 132, 255 });
    tr(0, 104, FG_PERIOD, 1, (Color){ 92, 130, 136, 255 });

    // curb
    tr(0, 112, FG_PERIOD, 2, (Color){ 142, 184, 186, 255 });
    tr(0, 114, FG_PERIOD, 1, (Color){ 48, 68, 76, 255 });

    // road
    tr(0, 115, FG_PERIOD, 21, (Color){ 62, 98, 104, 255 });
    tr(0, 124, FG_PERIOD, 12, (Color){ 52, 84, 90, 255 });
    for (int x = 14; x < FG_PERIOD - 20; x += 54)
        tr(x, 126, 26, 2, (Color){ 188, 196, 164, 255 });
    tr(0, 115, FG_PERIOD, 1, (Color){ 74, 110, 114, 255 });

    // drain and manhole
    tr(92, 113, 10, 3, (Color){ 38, 50, 58, 255 });
    for (int i = 0; i < 4; i++) tr(93 + i*2, 113, 1, 3, (Color){ 22, 32, 38, 255 });
    tr(182, 121, 14, 7, (Color){ 42, 62, 68, 255 });
    tr(184, 122, 10, 5, (Color){ 30, 46, 52, 255 });
    tr(186, 123, 6, 1, (Color){ 56, 80, 86, 255 });

    // cracks / grime
    for (int i = 0; i < 30; i++)
    {
        int x = (int)(hf((unsigned)i, 721)*316.0f);
        int y = 98 + (int)(hf((unsigned)i, 722)*13.0f);
        tr(x, y, 1 + (i & 1), 1, (Color){ 86, 126, 130, 255 });
    }

    // puddles
    tr(103, 107, 18, 2, (Color){ 68, 112, 122, 255 });
    tr(106, 106, 10, 1, (Color){ 98, 142, 150, 255 });
    tr(134, 120, 28, 3, (Color){ 64, 108, 118, 255 });
    tr(140, 119, 14, 1, (Color){ 94, 138, 148, 255 });
    tr(30, 131, 26, 2, (Color){ 62, 104, 114, 255 });
    tr(210, 117, 20, 2, (Color){ 64, 106, 116, 255 });
}

static void drawTree(int baseX, int groundY, unsigned int seed, float t)
{
    Color trc = { 56, 72, 64, 255 };
    Color trh = { 76, 96, 86, 255 };

    float phase = (float)seed*0.9f;
    float gust = 0.72f + 0.28f*storm_sinf(t*0.33f + phase*0.6f) + 0.10f*storm_sinf(t*0.87f + phase);
    float wind = storm_sinf(t*1.08f + phase) * gust;

    wr(baseX - 2, groundY - 34, 4, 34, trc);
    wr(baseX - 2, groundY - 34, 1, 34, trh);
    wr(baseX - 9, groundY - 38, 7, 2, trc);
    wr(baseX + 2, groundY - 40, 8, 2, trc);
    wr(baseX - 4, groundY - 2, 8, 2, (Color){ 44, 58, 54, 255 });

    int cx = baseX;
    int cy = groundY - 46;

    for (int k = 0; k < 11; k++)
    {
        int ox = -16 + (int)(hf(seed*31 + k, 741)*32.0f);
        int oy = -13 + (int)(hf(seed*31 + k, 742)*25.0f);
        int w = 6 + (int)(hf(seed*31 + k, 743)*8.0f);
        int h = 5 + (int)(hf(seed*31 + k, 744)*6.0f);
        float amp = 0.75f + 0.35f*hf(seed*31 + k, 755) + 0.015f*(float)(-oy);
        float flutter = storm_sinf(t*2.35f + phase + (float)k*0.63f)*0.18f*gust;
        wrf((float)(cx + ox) + (wind + flutter)*amp, (float)(cy + oy),
            (float)w, (float)h, (Color){ 22, 62, 60, 255 });
    }
    for (int k = 0; k < 10; k++)
    {
        int ox = -14 + (int)(hf(seed*47 + k, 745)*28.0f);
        int oy = -13 + (int)(hf(seed*47 + k, 746)*22.0f);
        int w = 4 + (int)(hf(seed*47 + k, 747)*6.0f);
        int h = 3 + (int)(hf(seed*47 + k, 748)*5.0f);
        float amp = 0.80f + 0.35f*hf(seed*47 + k, 756) + 0.015f*(float)(-oy);
        float flutter = storm_sinf(t*2.65f + phase + (float)k*0.71f)*0.20f*gust;
        wrf((float)(cx + ox) + (wind + flutter)*amp, (float)(cy + oy),
            (float)w, (float)h, (Color){ 32, 84, 78, 255 });
    }
    for (int k = 0; k < 6; k++)
    {
        int ox = -12 + (int)(hf(seed*59 + k, 749)*14.0f);
        int oy = -12 + (int)(hf(seed*59 + k, 750)*10.0f);
        int w = 3 + (int)(hf(seed*59 + k, 751)*4.0f);
        int h = 2 + (int)(hf(seed*59 + k, 752)*3.0f);
        float amp = 0.85f + 0.35f*hf(seed*59 + k, 757);
        float flutter = storm_sinf(t*2.9f + phase + (float)k*0.8f)*0.22f*gust;
        wrf((float)(cx + ox) + (wind + flutter)*amp, (float)(cy + oy),
            (float)w, (float)h, (Color){ 44, 110, 98, 255 });
    }
    for (int k = 0; k < 12; k++)
    {
        int ox = -18 + (int)(hf(seed*71 + k, 753)*36.0f);
        int oy = -16 + (int)(hf(seed*71 + k, 754)*30.0f);
        float amp = 0.9f + 0.4f*hf(seed*71 + k, 758);
        float flutter = storm_sinf(t*3.1f + phase + (float)k*0.9f)*0.25f*gust;
        wrf((float)(cx + ox) + (wind + flutter)*amp, (float)(cy + oy),
            (float)(1 + (k & 1)), 2.0f, (Color){ 27, 72, 66, 255 });
    }
}


/* ---------------- traffic cars ---------------- */

#define TRAFFIC_COUNT 6
#define TRAFFIC_ONSCREEN_MAX 3
#define TRAFFIC_SCREEN_W 240.0f

typedef struct TrafficCar {
    float x;        // screen-space virtual x of the car's left edge (camera follows player)
    float speed;    // world px/s to the right
    float yOff;     // vertical lane offset on the road
    float phase;
    int kind;       // 0 sedan, 1 taxi, 2 van, 3 compact, 4 bus, 5 box truck
    int parked;     // held off-screen so at most 3 cars are visible at once
    int entryLeft;  // 1 = re-enter from the left edge, 0 = from the right edge
    float dwell;    // bus: >0 while stopped at the bus stop
    float stopCooldown;
    float wheel;    // accumulated wheel rotation
    float bob;      // per-frame vertical bob (computed once per frame)
    Color body, bodyDark, bodyHi, bodyLo;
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
        Color body, dark, hi, lo;
    } defs[TRAFFIC_COUNT] = {
        // visible ahead of the player
        { 174.0f, 50.0f, -4.0f, 1, 0, 1, { 198, 170, 54, 255 }, { 142, 112, 34, 255 }, { 244, 224, 130, 255 }, { 84, 64, 20, 255 } },
        // visible behind the player
        { 24.0f, 47.0f, -8.0f, 0, 0, 1, { 88, 110, 176, 255 }, { 48, 62, 108, 255 }, { 142, 166, 216, 255 }, { 30, 38, 66, 255 } },
        // visible overtaker entering from the left
        { -38.0f, 68.0f, -3.0f, 3, 0, 1, { 62, 128, 86, 255 }, { 34, 78, 52, 255 }, { 112, 180, 128, 255 }, { 22, 48, 34, 255 } },
        // parked pool: slower traffic and big vehicles
        { 0.0f, 28.0f, -7.0f, 4, 1, 0, { 186, 156, 96, 255 }, { 118, 92, 52, 255 }, { 232, 208, 142, 255 }, { 58, 44, 26, 255 } },
        { 0.0f, 34.0f, -6.0f, 5, 1, 0, { 132, 136, 144, 255 }, { 74, 78, 88, 255 }, { 178, 182, 190, 255 }, { 40, 44, 52, 255 } },
        { 0.0f, 31.0f, -7.0f, 2, 1, 0, { 76, 108, 118, 255 }, { 44, 64, 74, 255 }, { 132, 166, 174, 255 }, { 26, 40, 48, 255 } },
    };

    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        traffic[i].x = defs[i].x;
        traffic[i].speed = defs[i].speed;
        traffic[i].yOff = defs[i].yOff;
        traffic[i].kind = defs[i].kind;
        traffic[i].parked = defs[i].parked;
        traffic[i].entryLeft = defs[i].entryLeft;
        traffic[i].body = defs[i].body;
        traffic[i].bodyDark = defs[i].dark;
        traffic[i].bodyHi = defs[i].hi;
        traffic[i].bodyLo = defs[i].lo;
        traffic[i].phase = (float)i*1.37f;
        traffic[i].dwell = 0.0f;
        traffic[i].stopCooldown = 0.0f;
        traffic[i].wheel = traffic[i].phase;
    }
    trafficSpawnTimer = 0.0f;
    trafficNextToSpawn = 3;
}

static void updateTraffic(float camFrontX, float scrollSpeed, float dt)
{
    if (trafficSpawnTimer > 0.0f) trafficSpawnTimer -= dt;

    // Screen-x of the nearest bus stop centre (world-local x 130, tile period 320).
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
                rel = -scrollSpeed;     // parked in the world: moves with the bus stop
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
            // moving right relative to the player: leaves at the right edge
            if (c->x >= TRAFFIC_SCREEN_W)
            {
                c->parked = 1;
                c->entryLeft = 1;       // re-enter from behind/left
                c->dwell = 0.0f;
            }
        }
        else
        {
            // moving left relative to the player: leaves at the left edge
            if (c->x + w <= 0.0f)
            {
                c->parked = 1;
                c->entryLeft = 0;       // re-enter from ahead/right
                c->dwell = 0.0f;
            }
        }

        // safety net if the player's speed changed while the car was off-screen
        if (!c->parked && ((c->x < -90.0f) || (c->x > 300.0f)))
        {
            c->parked = 1;
            c->entryLeft = (c->x > 0.0f)? 1 : 0;
            c->dwell = 0.0f;
        }
    }

    // At most 3 cars active on the road at any time (so at most 3 visible).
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

static void drawTrafficWheel(float sx, float wy, float wa, Color tire, Color rim, Color hub)
{
    for (int dy = -4; dy <= 4; dy++)
    {
        int half = (dy == -4 || dy == 4)? 2 : ((dy == -3 || dy == 3)? 3 : 4);
        wrf(sx - (float)half - 0.5f, wy + (float)dy - 0.5f, (float)(half*2 + 2), 1.2f, tire);
    }
    for (int sp = 0; sp < 3; sp++)
    {
        float a = wa + (float)sp*(6.2831853f/3.0f);
        for (int rr = 1; rr <= 2; rr++)
        {
            float px = sx + storm_cosf(a)*(float)rr*1.45f;
            float py = wy + storm_sinf(a)*(float)rr*1.45f;
            wrf(px - 0.6f, py - 0.6f, 1.3f, 1.3f, rim);
        }
    }
    wrf(sx - 1.0f, wy - 1.0f, 2.2f, 2.2f, hub);
}

static int trafficOnScreen(const TrafficCar *c)
{
    return (!c->parked) && (c->x < TRAFFIC_SCREEN_W) &&
           (c->x + trafficWidth(c->kind) > 0.0f);
}

static void drawTrafficCar(float camX, const TrafficCar *c, float t)
{
    if (!trafficOnScreen(c)) return;

    float sx = camX + c->x;
    float yo = c->yOff;
    float bob = c->bob;
    float wa = c->wheel;
    float w = trafficWidth(c->kind);

    const Color win = { 22, 38, 46, 255 };
    const Color glint = { 118, 168, 178, 255 };
    const Color tire = { 16, 24, 28, 255 };
    const Color rim = { 142, 170, 174, 255 };
    const Color hub = { 208, 218, 214, 255 };

    wrf(sx + w*0.12f, 131.5f + yo, w*0.76f, 2.5f, (Color){ 20, 34, 40, 110 });

    if (c->kind == 4)
    {
        // city bus: long body, big window band, doors
        wrf(sx + 2.0f, 121.0f + yo + bob, 58.0f, 7.0f, c->bodyDark);
        wrf(sx + 1.0f, 127.0f + yo, 60.0f, 2.0f, c->bodyLo);
        wrf(sx + 3.0f, 109.0f + yo + bob, 56.0f, 13.0f, c->body);
        wrf(sx + 3.0f, 109.0f + yo + bob, 56.0f, 1.4f, c->bodyHi);
        wrf(sx + 3.0f, 121.5f + yo + bob, 56.0f, 1.2f, c->bodyHi);
        wrf(sx + 4.0f, 119.5f + yo + bob, 54.0f, 2.0f, c->bodyDark);   // stripe
        // window band with pillars
        wrf(sx + 13.0f, 111.0f + yo + bob, 28.0f, 6.5f, win);
        for (int px = 20; px < 41; px += 7)
            wrf(sx + (float)px, 111.0f + yo + bob, 1.2f, 6.5f, c->bodyDark);
        wrf(sx + 15.0f, 111.5f + yo + bob, 5.0f, 1.0f, glint);
        wrf(sx + 30.0f, 111.5f + yo + bob, 5.0f, 1.0f, glint);
        // windshield + door near the front
        wrf(sx + 46.0f, 111.0f + yo + bob, 9.0f, 7.0f, win);
        wrf(sx + 47.5f, 111.5f + yo + bob, 4.0f, 1.0f, glint);
        wrf(sx + 41.5f, 111.0f + yo + bob, 4.0f, 12.0f, c->bodyDark);
        wrf(sx + 42.2f, 112.0f + yo + bob, 2.8f, 6.0f, win);
        // destination board
        wrf(sx + 47.0f, 108.3f + yo + bob, 7.0f, 2.0f, (Color){ 60, 56, 44, 255 });
        wrf(sx + 48.0f, 108.8f + yo + bob, 5.0f, 1.0f, (Color){ 236, 208, 120, 255 });
        // nose
        wrf(sx + 59.0f, 118.0f + yo + bob, 3.0f, 9.0f, c->body);
        drawTrafficWheel(sx + 12.0f, 129.5f + yo, wa, tire, rim, hub);
        drawTrafficWheel(sx + 49.0f, 129.5f + yo, wa + 0.4f, tire, rim, hub);
    }
    else if (c->kind == 5)
    {
        // box truck: cargo box behind, cab in front
        wrf(sx + 2.0f, 121.0f + yo + bob, 44.0f, 7.0f, c->bodyDark);
        wrf(sx + 1.0f, 127.0f + yo, 46.0f, 2.0f, c->bodyLo);
        // cargo box
        wrf(sx + 3.0f, 108.5f + yo + bob, 29.0f, 15.0f, c->body);
        wrf(sx + 3.0f, 108.5f + yo + bob, 29.0f, 1.4f, c->bodyHi);
        wrf(sx + 3.0f, 115.5f + yo + bob, 29.0f, 1.0f, c->bodyDark);
        for (int px = 9; px < 31; px += 7)
            wrf(sx + (float)px, 110.0f + yo + bob, 1.0f, 5.0f, c->bodyDark);
        // cab
        wrf(sx + 34.0f, 113.5f + yo + bob, 11.0f, 10.0f, c->body);
        wrf(sx + 35.0f, 114.5f + yo + bob, 7.0f, 4.5f, win);
        wrf(sx + 36.0f, 115.0f + yo + bob, 3.0f, 1.0f, glint);
        wrf(sx + 44.0f, 117.0f + yo + bob, 3.0f, 7.0f, c->body);
        wrf(sx + 43.5f, 122.0f + yo + bob, 3.5f, 2.0f, c->bodyDark);
        drawTrafficWheel(sx + 11.0f, 129.5f + yo, wa, tire, rim, hub);
        drawTrafficWheel(sx + 39.5f, 129.5f + yo, wa + 0.4f, tire, rim, hub);
    }
    else if (c->kind == 2)
    {
        // van
        wrf(sx + 2.0f, 122.0f + yo + bob, 38.0f, 6.0f, c->bodyDark);
        wrf(sx + 1.0f, 127.0f + yo, 40.0f, 2.0f, c->bodyLo);
        wrf(sx + 4.0f, 110.0f + yo + bob, 35.0f, 13.0f, c->body);
        wrf(sx + 4.0f, 110.0f + yo + bob, 35.0f, 1.2f, c->bodyHi);
        wrf(sx + 4.0f, 121.0f + yo + bob, 35.0f, 1.0f, c->bodyDark);
        wrf(sx + 38.0f, 118.0f + yo + bob, 3.0f, 8.0f, c->body);
        wrf(sx + 7.0f, 112.5f + yo + bob, 7.0f, 6.0f, win);
        wrf(sx + 16.0f, 112.5f + yo + bob, 7.0f, 6.0f, win);
        wrf(sx + 26.0f, 112.5f + yo + bob, 9.0f, 6.0f, win);
        wrf(sx + 8.0f, 112.5f + yo + bob, 3.0f, 1.0f, glint);
        wrf(sx + 27.5f, 112.5f + yo + bob, 4.0f, 1.0f, glint);
        wrf(sx + 4.0f, 120.0f + yo + bob, 35.0f, 1.0f, c->bodyHi);
        drawTrafficWheel(sx + 11.0f, 129.5f + yo, wa, tire, rim, hub);
        drawTrafficWheel(sx + 32.0f, 129.5f + yo, wa + 0.4f, tire, rim, hub);
    }
    else if (c->kind == 3)
    {
        // compact / sport
        wrf(sx + 2.0f, 122.0f + yo + bob, 30.0f, 6.0f, c->bodyDark);
        wrf(sx + 1.0f, 127.0f + yo, 32.0f, 2.0f, c->bodyLo);
        wrf(sx + 4.0f, 118.5f + yo + bob, 24.0f, 5.0f, c->body);
        wrf(sx + 4.0f, 120.5f + yo + bob, 24.0f, 1.0f, c->bodyHi);
        wrf(sx + 3.0f, 117.5f + yo + bob, 6.0f, 2.0f, c->body);
        wrf(sx + 24.0f, 117.5f + yo + bob, 5.0f, 2.0f, c->body);
        wrf(sx + 1.0f, 116.0f + yo + bob, 6.0f, 1.5f, c->bodyDark);
        wrf(sx + 10.0f, 114.5f + yo + bob, 14.0f, 4.5f, c->body);
        wrf(sx + 12.0f, 113.0f + yo + bob, 10.0f, 1.8f, c->body);
        wrf(sx + 13.0f, 113.0f + yo + bob, 8.0f, 0.8f, c->bodyHi);
        wrf(sx + 11.0f, 115.5f + yo + bob, 4.0f, 2.6f, win);
        wrf(sx + 17.0f, 115.5f + yo + bob, 5.5f, 2.6f, win);
        wrf(sx + 11.5f, 115.5f + yo + bob, 2.0f, 1.0f, glint);
        wrf(sx + 17.5f, 115.5f + yo + bob, 2.0f, 1.0f, glint);
        drawTrafficWheel(sx + 8.5f, 129.5f + yo, wa, tire, rim, hub);
        drawTrafficWheel(sx + 24.5f, 129.5f + yo, wa + 0.3f, tire, rim, hub);
    }
    else
    {
        // sedan / taxi
        wrf(sx + 2.0f, 123.0f + yo + bob, 38.0f, 5.0f, c->bodyDark);
        wrf(sx + 1.0f, 127.0f + yo, 40.0f, 2.0f, c->bodyLo);
        wrf(sx + 4.0f, 119.0f + yo + bob, 34.0f, 5.0f, c->body);
        wrf(sx + 4.0f, 121.5f + yo + bob, 33.0f, 1.0f, c->bodyHi);
        wrf(sx + 3.0f, 118.0f + yo + bob, 8.0f, 2.0f, c->body);
        wrf(sx + 31.0f, 118.0f + yo + bob, 8.0f, 2.0f, c->body);
        wrf(sx + 38.0f, 120.0f + yo + bob, 4.0f, 5.0f, c->body);
        wrf(sx + 39.0f, 125.0f + yo + bob, 4.0f, 2.0f, c->bodyDark);
        wrf(sx + 13.0f, 116.0f + yo + bob, 17.0f, 4.0f, c->body);
        wrf(sx + 15.0f, 113.5f + yo + bob, 13.0f, 2.5f, c->body);
        wrf(sx + 16.0f, 113.5f + yo + bob, 11.0f, 1.0f, c->bodyHi);
        wrf(sx + 15.0f, 117.0f + yo + bob, 4.5f, 3.0f, win);
        wrf(sx + 20.5f, 117.0f + yo + bob, 6.0f, 3.0f, win);
        wrf(sx + 22.5f, 116.0f + yo + bob, 3.5f, 1.0f, win);
        wrf(sx + 15.5f, 117.0f + yo + bob, 2.0f, 1.0f, glint);
        wrf(sx + 21.0f, 117.0f + yo + bob, 3.0f, 1.0f, glint);
        wrf(sx + 20.0f, 116.5f + yo + bob, 1.0f, 4.0f, c->bodyDark);
        wrf(sx + 12.0f, 119.5f + yo + bob, 1.0f, 4.0f, c->bodyDark);
        wrf(sx + 36.0f, 119.5f + yo + bob, 1.0f, 5.0f, c->bodyDark);
        if (c->kind == 1)
        {
            wrf(sx + 18.0f, 111.2f + yo + bob, 6.0f, 2.2f, (Color){ 236, 220, 124, 255 });
            wrf(sx + 19.0f, 111.6f + yo + bob, 4.0f, 1.0f, (Color){ 48, 44, 28, 255 });
        }
        drawTrafficWheel(sx + 10.5f, 129.5f + yo, wa, tire, rim, hub);
        drawTrafficWheel(sx + 31.5f, 129.5f + yo, wa + 0.4f, tire, rim, hub);
    }
}

static void drawTraffic(float camX, float t)
{
    for (int i = 0; i < TRAFFIC_COUNT; i++)
        drawTrafficCar(camX, &traffic[i], t);
}

static void drawTrafficEmissive(float camX, float t)
{
    for (int i = 0; i < TRAFFIC_COUNT; i++)
    {
        const TrafficCar *c = &traffic[i];
        if (!trafficOnScreen(c)) continue;

        float sx = camX + c->x;
        float yo = c->yOff;
        float bob = c->bob;
        float fx = sx + trafficFront(c->kind);

        float hy = (c->kind == 4)? 123.5f : 121.5f;
        wrf(fx, hy + yo + bob, 2.5f, 1.8f, (Color){ 255, 232, 168, 230 });
        wrf(sx + 0.5f, 122.5f + yo + bob, 2.0f, 1.8f, (Color){ 255, 86, 70, 200 });
        for (int x = 0; x < 12; x++)
        {
            float p = (float)x/12.0f;
            int half = 1 + (int)(p*3.0f);
            int a = (int)(34.0f*(1.0f - p));
            if (a > 0)
                wrf(fx + 2.0f + (float)x, hy + 0.5f + yo + bob - (float)half, 1.0f, (float)(half*2),
                    (Color){ 255, 214, 140, (unsigned char)a });
        }
    }
}

/* ---------------- pavement pedestrians ---------------- */

typedef struct Pedestrian {
    float base;
    float speed;
    float phase;
    float feetY;
    int idle;
    int umbrella;
    Color coat;
    Color pants;
    Color skin;
    Color umbCol;
} Pedestrian;

static void drawPedestrian(float x, const Pedestrian *p, float t)
{
    float cycle = p->idle? 0.0f : (t*(4.6f + fabsf(p->speed)*0.18f) + p->phase);
    float swing = p->idle? 0.0f : storm_sinf(cycle);
    float bob = p->idle? 0.0f : fabsf(storm_sinf(cycle*2.0f))*0.65f;
    float yb = p->feetY - bob;
    float sx = tileOx + x;

    // contact shadow on the wet pavement
    wrf(sx - 4.2f, p->feetY - 1.2f, 8.4f, 1.4f, (Color){ 16, 30, 34, 105 });

    // legs and shoes
    float stride = swing*1.9f;
    wrf(sx - 1.7f + stride, yb - 6.0f, 2.1f, 5.4f, p->pants);
    wrf(sx - 0.8f - stride, yb - 6.0f, 2.1f, 5.4f, p->pants);
    wrf(sx - 2.1f + stride, yb - 1.0f, 2.6f, 1.2f, (Color){ 20, 26, 30, 255 });
    wrf(sx - 1.0f - stride, yb - 1.0f, 2.6f, 1.2f, (Color){ 20, 26, 30, 255 });

    // coat
    wrf(sx - 3.2f, yb - 14.0f, 6.4f, 8.4f, p->coat);
    wrf(sx - 3.2f, yb - 14.0f, 1.2f, 8.4f, mixc(p->coat, (Color){ 210, 228, 228, 255 }, 0.28f));
    // arm
    wrf(sx + 2.1f, yb - 13.2f - swing*0.8f, 1.5f, 4.8f, p->coat);

    // head, hair and collar
    wrf(sx - 1.9f, yb - 18.4f, 3.8f, 4.2f, p->skin);
    wrf(sx - 2.5f, yb - 19.5f, 5.0f, 2.0f, mixc(p->coat, (Color){ 12, 18, 22, 255 }, 0.55f));
    wrf(sx - 2.2f, yb - 14.4f, 4.4f, 1.0f, mixc(p->coat, (Color){ 12, 18, 22, 255 }, 0.35f));

    if (p->umbrella)
    {
        float uy = yb - 25.5f + bob*0.35f;
        float ux = x + 1.2f;
        wrf(tileOx + ux, uy + 5.2f, 0.9f, 13.0f - bob, (Color){ 40, 50, 54, 255 });
        // rounded canopy: narrow top widening in smooth steps
        wrf(tileOx + ux - 2.8f, uy - 0.4f, 5.6f, 1.3f, p->umbCol);
        wrf(tileOx + ux - 5.2f, uy + 0.9f, 10.4f, 1.4f, p->umbCol);
        wrf(tileOx + ux - 7.2f, uy + 2.3f, 14.4f, 1.4f, p->umbCol);
        wrf(tileOx + ux - 8.6f, uy + 3.7f, 17.2f, 1.4f, p->umbCol);
        wrf(tileOx + ux - 8.6f, uy + 5.1f, 17.2f, 0.8f, mixc(p->umbCol, (Color){ 12, 20, 24, 255 }, 0.45f));
        wrf(tileOx + ux - 4.4f, uy + 0.9f, 4.2f, 1.0f, mixc(p->umbCol, (Color){ 224, 236, 236, 255 }, 0.30f));
    }
}

static void drawPedestrians(float t)
{
    static const Pedestrian peds[] = {
        { 34.0f,  -9.5f, 0.3f, 110.5f, 0, 1, { 116, 58, 52, 255 }, { 54, 40, 44, 255 },
          { 184, 150, 128, 255 }, { 150, 96, 58, 255 } },
        { 122.0f,  8.5f, 1.7f, 106.5f, 0, 0, { 58, 86, 104, 255 }, { 40, 44, 54, 255 },
          { 176, 142, 120, 255 }, { 0, 0, 0, 255 } },
        { 216.0f, -8.0f, 2.9f, 110.5f, 0, 1, { 48, 78, 84, 255 }, { 44, 38, 42, 255 },
          { 190, 158, 134, 255 }, { 70, 112, 118, 255 } },
        { 272.0f, 10.0f, 4.1f, 106.5f, 0, 0, { 86, 90, 66, 255 }, { 52, 44, 46, 255 },
          { 172, 138, 116, 255 }, { 0, 0, 0, 255 } },
        { 136.0f,  0.0f, 5.4f, 110.5f, 1, 1, { 62, 90, 98, 255 }, { 42, 40, 48, 255 },
          { 186, 154, 130, 255 }, { 132, 86, 62, 255 } },
    };

    for (int i = 0; i < (int)(sizeof(peds)/sizeof(peds[0])); i++)
    {
        float x = peds[i].base;
        if (!peds[i].idle)
        {
            x = fmodf(peds[i].base + peds[i].speed*t, (float)FG_PERIOD);
            if (x < 0.0f) x += (float)FG_PERIOD;
        }
        float sx = (float)tileOx + x;
        if (!stormVisX(sx - 12.0f, sx + 12.0f, stormCamFrontX)) continue;
        drawPedestrian(x, &peds[i], t);
    }
}

static void drawBusStopBase(void)
{
    Color frame = { 32, 46, 54, 255 };
    Color glass = { 56, 108, 116, 255 };
    Color glasshi = { 78, 140, 146, 255 };

    tr(104, 78, 2, 20, frame);
    tr(148, 78, 2, 20, frame);
    tr(104, 78, 1, 20, (Color){ 52, 70, 80, 255 });

    tr(106, 79, 42, 19, glass);
    tr(107, 80, 12, 2, glasshi);
    for (int x = 115; x < 148; x += 11)
        tr(x, 79, 1, 19, frame);
    tr(106, 87, 42, 1, frame);

    tr(112, 91, 30, 2, (Color){ 104, 90, 70, 255 });
    tr(112, 93, 30, 1, (Color){ 74, 64, 50, 255 });
    tr(114, 94, 2, 4, frame);
    tr(138, 94, 2, 4, frame);
    tr(118, 86, 18, 1, (Color){ 80, 68, 54, 255 });

    tr(101, 75, 52, 2, (Color){ 48, 66, 74, 255 });
    tr(103, 74, 48, 1, (Color){ 76, 98, 106, 255 });
    tr(106, 78, 42, 1, (Color){ 26, 36, 44, 255 });

    tr(119, 77, 22, 1, (Color){ 166, 108, 56, 255 });

    // bus stop sign
    tr(156, 78, 2, 20, (Color){ 46, 54, 62, 255 });
    tr(151, 67, 13, 11, (Color){ 44, 88, 108, 255 });
    tr(152, 68, 11, 9, (Color){ 34, 72, 92, 255 });
    tr(154, 71, 7, 4, (Color){ 198, 224, 232, 255 });
    tr(155, 72, 2, 2, (Color){ 34, 72, 92, 255 });
    tr(158, 72, 2, 2, (Color){ 34, 72, 92, 255 });
    tr(154, 75, 1, 1, (Color){ 198, 224, 232, 255 });
    tr(160, 75, 1, 1, (Color){ 198, 224, 232, 255 });
}

static void drawLampBaseLocal(int poleX, int dir, float lit)
{
    Color pole = { 48, 66, 72, 255 };
    Color hi = { 76, 100, 106, 255 };
    Color dark = { 30, 42, 48, 255 };

    tr(poleX, 62, 3, 36, pole);
    tr(poleX, 62, 1, 36, hi);
    tr(poleX + 2, 62, 1, 36, (Color){ 32, 46, 52, 255 });
    tr(poleX - 2, 96, 7, 3, dark);
    tr(poleX - 1, 94, 5, 2, (Color){ 42, 60, 66, 255 });

    int ax = (dir > 0)? poleX + 2 : poleX - 8;
    tr(ax, 61, 8, 2, pole);
    tr(ax, 61, 8, 1, hi);

    int hx = (dir > 0)? poleX + 8 : poleX - 10;
    tr(hx, 59, 6, 4, dark);
    tr(hx, 58, 6, 1, (Color){ 52, 70, 76, 255 });
    tr(hx + 1, 63, 4, 1, mixc((Color){ 64, 74, 70, 255 },
                              (Color){ 255, 204, 120, 255 }, lit));
}

/* ---------------- screen-space weather ---------------- */

/* ---------------- tracked car ---------------- */

#define CAR_SCREEN_X 86.0f

typedef struct CarMotion {
    float jx, jy, bob, gshift, tear;
    int glitch;
} CarMotion;

static CarMotion carMotion(float t)
{
    CarMotion m;
    // smooth suspension/engine vibration instead of per-frame pixel teleports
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
            int gk = (int)((gl - gs)*60.0f);
            float env = 1.0f - (gl - gs)/gd;
            m.glitch = 1;
            m.gshift = (hf((unsigned)(gslot*131 + gk), 937) - 0.5f)*3.0f*env;
            m.tear = hf((unsigned)(gslot*131 + gk), 938);
        }
    }
    return m;
}

static void drawExhaust(float camX, float t, float carX, const CarMotion *cm)
{
    // Pixel-art exhaust puffs trailing from the rear bumper; drawn before the car.
    float backX = camX + carX + 1.5f + cm->jx;
    float backY = 128.5f + cm->bob + cm->jy;

    for (int i = 0; i < 12; i++)
    {
        unsigned int id = (unsigned)i;
        float life = 1.05f + 0.40f*hf(id, 951);
        float age = fmodf(t + hf(id, 952)*life*1.1f, life);
        float u = age/life;
        float px = backX - 1.5f - age*(26.0f + 14.0f*hf(id, 953)) + storm_sinf(age*7.0f + (float)i)*1.6f;
        float py = backY - 1.0f - age*(8.0f + 6.0f*hf(id, 954)) - u*3.0f + storm_cosf(age*5.0f + (float)i)*1.0f;
        float sz = 1.8f + u*(5.0f + 2.2f*hf(id, 955));
        float fade = 1.0f - u;
        fade = fade*fade*(0.6f + 0.4f*fade);
        int a = (int)(fade*230.0f*(0.62f + 0.38f*hf(id, 956)));
        if (a < 4) continue;
        wrf(px - sz*0.5f, py - sz*0.4f, sz, sz*0.8f,
            (Color){ 198, 210, 214, (unsigned char)a });
        if (sz > 3.0f)
            wrf(px - sz*0.25f, py - sz*0.55f, sz*0.6f, sz*0.5f,
                (Color){ 232, 240, 242, (unsigned char)(a*0.8f) });
    }
}

static void drawCar(float camX, float t, float wheelA, float carX, const CarMotion *cm)
{
    float jx = cm->jx;
    float jy = cm->jy;
    float bob = cm->bob;
    int glitch = cm->glitch;
    float gshift = cm->gshift;
    float tear = cm->tear;

    const float bx = camX + carX + jx + (glitch? gshift : 0.0f);
    const float by = bob + jy;

    const Color bodyDark = { 96, 30, 34, 255 };
    const Color bodyMain = { 178, 46, 42, 255 };
    const Color bodyHi   = { 240, 108, 88, 255 };
    const Color bodyLo   = { 52, 16, 20, 255 };
    const Color winCol   = { 22, 38, 46, 255 };
    const Color winGlint = { 118, 168, 178, 255 };
    const Color tireCol  = { 16, 24, 28, 255 };
    const Color rimCol   = { 142, 170, 174, 255 };
    const Color hubCol   = { 208, 218, 214, 255 };

    // road shadow
    wrf(camX + carX + 4.0f, 131.5f, 40.0f, 3.0f, (Color){ 20, 34, 40, 130 });
    wrf(camX + carX + 8.0f, 134.0f, 30.0f, 1.0f, (Color){ 16, 28, 34, 90 });

    // body
    wrf(bx + 2.0f, 123.0f + by, 42.0f, 5.0f, bodyDark);
    wrf(bx + 1.0f, 127.0f + by, 44.0f, 2.0f, bodyLo);
    wrf(bx + 4.0f, 119.0f + by, 36.0f, 5.0f, bodyMain);
    wrf(bx + 4.0f, 121.5f + by, 35.0f, 1.0f, bodyHi);
    wrf(bx + 3.0f, 118.0f + by, 8.0f, 2.0f, bodyMain);
    wrf(bx + 33.0f, 118.0f + by, 8.0f, 2.0f, bodyMain);
    wrf(bx + 40.0f, 120.0f + by, 4.0f, 5.0f, bodyMain);
    wrf(bx + 41.0f, 125.0f + by, 4.0f, 2.0f, bodyDark);
    // cabin
    wrf(bx + 13.0f, 116.0f + by, 19.0f, 4.0f, bodyMain);
    wrf(bx + 15.0f, 113.5f + by, 14.0f, 2.5f, bodyMain);
    wrf(bx + 16.0f, 113.5f + by, 12.0f, 1.0f, bodyHi);
    // windows
    wrf(bx + 15.0f, 117.0f + by, 4.5f, 3.0f, winCol);
    wrf(bx + 21.0f, 117.0f + by, 7.0f, 3.0f, winCol);
    wrf(bx + 23.5f, 116.0f + by, 4.5f, 1.0f, winCol);
    wrf(bx + 15.5f, 117.0f + by, 2.0f, 1.0f, winGlint);
    wrf(bx + 21.5f, 117.0f + by, 3.0f, 1.0f, winGlint);
    // trim
    wrf(bx + 20.0f, 116.5f + by, 1.0f, 4.0f, bodyDark);
    wrf(bx + 12.0f, 119.5f + by, 1.0f, 4.0f, bodyDark);
    wrf(bx + 38.0f, 119.5f + by, 1.0f, 5.0f, bodyDark);

    // glitch: chromatic edge + torn slice
    if (glitch)
    {
        wrf(camX + carX - 0.5f, 115.0f, 43.0f, 2.0f, (Color){ 90, 230, 255, 70 });
        wrf(camX + carX + 4.5f, 122.0f, 41.0f, 2.0f, (Color){ 255, 80, 120, 60 });
        float sliceY = 114.0f + tear*13.0f;
        wrf(bx + 1.0f + (gshift >= 0.0f? 2.0f : -2.0f), sliceY, 42.0f, 2.0f, (Color){ 130, 214, 220, 120 });
        wrf(bx + 4.0f - (gshift >= 0.0f? 2.0f : -2.0f), sliceY + 2.0f, 34.0f, 1.0f, (Color){ 40, 64, 72, 130 });
    }

    // wheels: tire disc + rotating spokes
    for (int wi = 0; wi < 2; wi++)
    {
        float wx = camX + carX + ((wi == 0)? 11.0f : 35.0f);
        float wy = 129.5f;
        for (int dy = -4; dy <= 4; dy++)
        {
            int half = (dy == -4 || dy == 4)? 2 : ((dy == -3 || dy == 3)? 3 : 4);
            wrf(wx - (float)half - 0.5f, wy + (float)dy - 0.5f, (float)(half*2 + 2), 1.2f, tireCol);
        }
        float wa = wheelA + ((wi == 0)? 0.4f : 0.0f);
        for (int sp = 0; sp < 3; sp++)
        {
            float a = wa + (float)sp*(6.2831853f/3.0f);
            for (int rr = 1; rr <= 2; rr++)
            {
                float px = wx + storm_cosf(a)*(float)rr*1.45f;
                float py = wy + storm_sinf(a)*(float)rr*1.45f;
                wrf(px - 0.6f, py - 0.6f, 1.3f, 1.3f, rimCol);
            }
        }
        wrf(wx - 1.0f, wy - 1.0f, 2.2f, 2.2f, hubCol);
    }

    // spray behind rear wheel
    for (int i = 0; i < 6; i++)
    {
        float ph = fmodf(t*3.6f + (float)i*0.413f, 1.0f);
        float sx = carX - 4.0f - ph*13.0f - (float)(i & 1);
        float sy = 131.0f - storm_sinf(ph*3.14159f)*4.5f + (float)(i % 3);
        int a = (int)(150.0f*(1.0f - ph));
        if (a > 10)
            wrf(camX + sx, sy, 1.2f, 1.2f, (Color){ 150, 198, 206, (unsigned char)a });
    }
}

static void drawCarEmissive(float camX, float t, float carX, const CarMotion *cm)
{
    float jx = cm->jx + (cm->glitch? cm->gshift*0.6f : 0.0f);
    float bob = cm->bob + cm->jy;

    // headlight lens
    wrf(camX + carX + 41.0f + jx, 122.5f + bob, 3.0f, 2.0f, (Color){ 255, 232, 168, 255 });
    wrf(camX + carX + 42.0f + jx, 121.5f + bob, 1.5f, 1.0f, (Color){ 255, 246, 210, 255 });
    // beam
    for (int x = 0; x < 34; x++)
    {
        float p = (float)x/34.0f;
        int half = 1 + (int)(p*7.0f);
        int a = (int)(64.0f*(1.0f - p*0.85f));
        if (a > 0)
            wrf(camX + carX + 44.0f + (float)x, 123.5f + bob - (float)half, 1.0f, (float)(half*2),
                (Color){ 255, 214, 140, (unsigned char)a });
    }
    // wet road reflection ahead
    wrf(camX + carX + 46.0f, 130.5f, 28.0f, 1.0f, (Color){ 255, 196, 118, 55 });
    wrf(camX + carX + 48.0f, 132.5f, 18.0f, 1.0f, (Color){ 255, 190, 112, 32 });
    // tail light
    wrf(camX + carX + 2.0f + jx, 122.0f + bob, 2.0f, 2.0f, (Color){ 255, 86, 70, 230 });
    wrf(camX + carX - 3.0f, 123.0f + bob, 4.0f, 1.0f, (Color){ 255, 70, 60, 70 });
}

static void drawRain(float t)
{
    for (int i = 0; i < 150; i++)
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
            if (p > 0.70f) fade = 1.0f - (p - 0.70f)/0.30f*0.82f;   // fade out as it nears the street
            int len = 2 + (i % 3);
            if (p > 0.88f) len = 1 + (i % 2);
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
            // splash where the drop meets the pavement/road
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

static void drawFog(float t, float flash)
{
    Color base = mixc((Color){ 108, 160, 170, 255 },
                      (Color){ 208, 236, 240, 255 }, flash*0.82f);

    // dense horizon mist: overlapping pixel rows drifting slowly
    for (int r = 0; r < 10; r++)
    {
        int y = 80 + r*2;
        int off = (int)(t*(3.5f + (float)r*0.8f)) % 300;
        int a = (int)(26.0f + 14.0f*hf((unsigned)r, 901) + 32.0f*flash);
        if (a > 190) a = 190;
        for (int k = -1; k <= 1; k++)
        {
            int x = k*300 + 12 - off + (int)(hf((unsigned)(r + 19), 903)*52.0f);
            int w = 150 + (int)(hf((unsigned)(r + 19), 904)*110.0f);
            vr(x, y, w, 3, (Color){ base.r, base.g, base.b, (unsigned char)a });
        }
    }

    // low mist bank hugging the pavement and road
    for (int r = 0; r < 5; r++)
    {
        int y = 113 + r*4;
        int off = (int)(t*(2.0f + (float)r*0.5f)) % 280;
        int a = (int)(18.0f + 10.0f*hf((unsigned)(r + 40), 905) + 26.0f*flash);
        if (a > 160) a = 160;
        for (int k = -1; k <= 1; k++)
        {
            int x = k*280 + 18 - off + (int)(hf((unsigned)(r + 50), 906)*40.0f);
            int w = 180 + (int)(hf((unsigned)(r + 50), 907)*80.0f);
            vr(x, y, w, 3, (Color){ base.r, base.g, base.b, (unsigned char)a });
        }
    }

    // drifting wisps across the street
    for (int i = 0; i < 36; i++)
    {
        unsigned int id = (unsigned)i;
        float sp = 5.0f + 28.0f*hf(id, 910);
        int x = (int)(hf(id, 911)*280.0f + t*sp);
        x %= 300; if (x < 0) x += 300; x -= 30;
        int y = 96 + (int)(hf(id, 912)*36.0f);
        int w = 10 + (int)(hf(id, 913)*22.0f);
        int h = 1 + (i & 1);
        int a = (int)(24.0f + 20.0f*hf(id, 914) + 28.0f*flash);
        if (a > 165) a = 165;
        vr(x, y, w, h, (Color){ base.r, base.g, base.b, (unsigned char)a });
        vr(x + 4, y + h, w > 12? w - 8 : 3, 1,
           (Color){ base.r, base.g, base.b, (unsigned char)(a*2/3) });
    }

    // haze patches in the air
    for (int i = 0; i < 14; i++)
    {
        unsigned int id = (unsigned)i;
        int x = (int)(hf(id, 920)*240.0f + 40.0f*hf(id, 921));
        int y = 52 + (int)(hf(id, 922)*46.0f);
        int a = (int)(14.0f + 12.0f*hf(id, 923) + 22.0f*flash);
        if (a > 120) a = 120;
        vr(x, y, 18 + (int)(hf(id, 924)*24.0f), 2,
           (Color){ base.r, base.g, base.b, (unsigned char)a });
    }
}

static void drawLightConeLocal(int lightX, int topY, int botY, int halfTop, int halfBot,
                               Color base, float strength)
{
    for (int y = topY; y < botY; y++)
    {
        float p = (float)(y - topY)/(float)(botY - topY);
        int half = halfTop + (int)(p*(float)(halfBot - halfTop));
        int x0 = lightX - half;
        int w = half*2 + 1;
        int a = (int)(strength*(1.0f - p*0.72f));
        if (a <= 0) continue;

        // pixel-art beam: alternating row density and dithered edge pixels
        int rowA = ((y >> 1) & 1)? a : (int)(a*0.82f);
        tr(x0, y, w, 1, (Color){ base.r, base.g, base.b, (unsigned char)rowA });
        if (half > 4)
        {
            if ((y & 1) == 0)
            {
                tr(x0 - 1, y, 1, 1, (Color){ base.r, base.g, base.b, (unsigned char)(rowA/3) });
                tr(x0 + w, y, 1, 1, (Color){ base.r, base.g, base.b, (unsigned char)(rowA/3) });
            }
        }
    }
}

static void drawThunderAtmosphere(const StormInfo *st)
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

    vr(x - 34, 84, 68, 7, (Color){ 142, 194, 204, (unsigned char)(f*0.16f) });
    vr(x - 58, 89, 116, 4, (Color){ 122, 172, 184, (unsigned char)(f*0.10f) });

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

/* ---------------- lighting helpers ---------------- */

static void addLight(PspLight2D *lights, int *n, int maxN, int *world, int count,
                     float camX, float worldX, float worldY, float radius, Color color)
{
    (void)world; (void)count;
    float sx = (worldX - camX)*(float)S;
    float sy = worldY*(float)S;
    float sr = radius*(float)S;
    if ((sx + sr) < -40.0f || (sx - sr) > 520.0f) return;
    if (*n >= maxN) return;

    lights[*n].position = (Vector2){ sx, sy };
    lights[*n].radius = sr;
    lights[*n].color = color;
    (*n)++;
}

int main(void)
{
    InitWindow(480, 272, "storm street");
    PSP_PROFILE_SELF_REPORT("psp_2d_storm_street");
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);

    initAudioTables();
    initCloudTables();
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
            TraceLog(LOG_INFO, "STORM audio ready rain+thunder stream=%dHz", AUDIO_RATE);
        }
        else
        {
            audioReady = false;
            TraceLog(LOG_WARNING, "STORM audio stream creation failed");
        }
    }
    else TraceLog(LOG_WARNING, "STORM audio device unavailable");

    // Background tracker module played by libmeaudio's Media Engine sequencer.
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
                "ms0:/PSP/GAME/psp_2d_storm_street/suspense.mod"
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
                    // The MOD sequencer mixes channels at full scale (no headroom);
                    // attenuate the 8-bit sample data by 12 dB so the 4-channel mix
                    // + rain stay inside S16 range without clipping.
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
                        TraceLog(LOG_INFO, "STORM mod seq ready suspense.mod bytes=%ld", modBytes);
                    }
                    else TraceLog(LOG_WARNING, "STORM mod seq failed load=%d start=%d", lrc, src);
                }
                free(modBuf);
            }
            fclose(mf);
        }
        else if (mf != NULL) fclose(mf);
        else TraceLog(LOG_WARNING, "STORM mod file missing suspense.mod");
    }

    initMoonTables();
    initTraffic();

    PspLight2DTarget lt = rlpspLoadLight2DTarget(DOWNSCALE);
    TraceLog(LOG_INFO, "STORM target ready=%d %dx%d downscale=%d format=%s",
             lt.ready, lt.width, lt.height, lt.downscale,
             (lt.format == 1)? "5650" : "8888");

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
    float scroll = 0.0f;
    float scrollSpeed = SCROLL_SPEED;
    float wheelAngle = 0.0f;
    float carScreenX = CAR_SCREEN_X;
    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        float t = (float)frame/60.0f;
        const float dt = 1.0f/60.0f;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
            IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1))
        {
            scrollSpeed += 5.0f;
            if (scrollSpeed > 180.0f) scrollSpeed = 180.0f;
            TraceLog(LOG_INFO, "STORM speed %.0f", scrollSpeed);
        }
        scroll += scrollSpeed*dt;
        wheelAngle += scrollSpeed*0.55f*dt;
        float camFrontX = fmodf(scroll, (float)FG_PERIOD);
        updateTraffic(camFrontX, scrollSpeed, dt);
        for (int i = 0; i < TRAFFIC_COUNT; i++)
            traffic[i].bob = 0.22f*storm_sinf(t*(10.0f + (float)traffic[i].kind) + traffic[i].phase);
        CarMotion carM = carMotion(t);
        stormCamFrontX = camFrontX;

        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) carScreenX -= 85.0f*dt;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) carScreenX += 85.0f*dt;
        if (carScreenX < 12.0f) carScreenX = 12.0f;
        if (carScreenX > 190.0f) carScreenX = 190.0f;

        StormInfo storm = stormAt(t);
        BusFlicker bus = busAt(t);
        float blink = lampBlink(t);

        static int lastThunderSound = -1;
        if (storm.active && storm.id != lastThunderSound)
        {
            lastThunderSound = storm.id;
            thunderPending = 1;
            TraceLog(LOG_INFO, "STORM thunder id=%d flash=%.2f", storm.id, storm.flash);
        }
        if (audioReady && IsAudioStreamProcessed(rainStream))
        {
            fillAudioBuffer();
            UpdateAudioStream(rainStream, audioBuf, AUDIO_BUF);
        }

        float camFarX = fmodf(scroll*0.25f, (float)FAR_PERIOD);
        float camMidX = fmodf(scroll*0.50f, (float)MID_PERIOD);

        Camera2D camFar = makeCam(camFarX, 0.0f);
        Camera2D camMid = makeCam(camMidX, 0.0f);
        Camera2D camFront = makeCam(camFrontX, 0.0f);

        BeginDrawing();
            drawSkyBands();
            drawMoon();

            BeginMode2D(camFar);
                for (int k = -1; k <= 1; k++)
                {
                    int ox = k*FAR_PERIOD;
                    if (!stormVisX((float)ox, (float)ox + 300.0f, camFarX)) continue;
                    tileOx = ox;
                    drawCloudsTile();
                    drawSkylineTile();
                }
            EndMode2D();

            BeginMode2D(camMid);
                for (int k = -1; k <= 1; k++)
                {
                    int ox = k*MID_PERIOD;
                    if (!stormVisX((float)ox, (float)ox + 260.0f, camMidX)) continue;
                    tileOx = ox;
                    drawMidTile();
                }
            EndMode2D();

            BeginMode2D(camFront);
                for (int k = -1; k <= 1; k++)
                {
                    int ox = k*FG_PERIOD;
                    if (!stormVisX((float)ox, (float)ox + 320.0f, camFrontX)) continue;
                    tileOx = ox;
                    drawGroundTile();
                }
                for (int k = -1; k <= 1; k++)
                {
                    int ox = k*FG_PERIOD;
                    if (!stormVisX((float)ox, (float)ox + 320.0f, camFrontX)) continue;
                    tileOx = ox;
                    if (stormVisX((float)ox + 26.0f - 30.0f, (float)ox + 26.0f + 30.0f, camFrontX))
                        drawTree(ox + 26, 97, 1u, t);
                    if (stormVisX((float)ox + 218.0f - 30.0f, (float)ox + 218.0f + 30.0f, camFrontX))
                        drawTree(ox + 218, 97, 2u, t);
                    if (stormVisX((float)ox + 45.0f, (float)ox + 95.0f, camFrontX))
                        drawLampBaseLocal(70, +1, 1.0f);
                    if (stormVisX((float)ox + 173.0f, (float)ox + 223.0f, camFrontX))
                        drawLampBaseLocal(198, -1, blink);
                    if (stormVisX((float)ox + 263.0f, (float)ox + 313.0f, camFrontX))
                        drawLampBaseLocal(288, -1, 1.0f);
                    if (stormVisX((float)ox + 96.0f, (float)ox + 166.0f, camFrontX))
                        drawBusStopBase();
                    drawPedestrians(t);
                }
                drawTraffic(camFrontX, t);
                drawExhaust(camFrontX, t, carScreenX, &carM);
                drawCar(camFrontX, t, wheelAngle, carScreenX, &carM);
            EndMode2D();

            drawRain(t);

            PspLight2D lights[24];
            int n = 0;
            int dummy = 0;

            for (int k = -1; k <= 1; k++)
            {
                int ox = k*FG_PERIOD;
                if (!stormVisX((float)ox - 64.0f, (float)ox + 384.0f, camFrontX)) continue;
                addLight(lights, &n, 24, &dummy, 0, camFrontX,
                         (float)ox + 81.0f, 67.0f, 48.0f,
                         (Color){ 255, 176, 84, 210 });
                addLight(lights, &n, 24, &dummy, 0, camFrontX,
                         (float)ox + 190.0f, 67.0f, 48.0f,
                         (Color){ 255, 176, 84, (unsigned char)(210.0f*blink) });
                addLight(lights, &n, 24, &dummy, 0, camFrontX,
                         (float)ox + 281.0f, 67.0f, 46.0f,
                         (Color){ 255, 176, 84, 210 });
                addLight(lights, &n, 24, &dummy, 0, camFrontX,
                         (float)ox + 128.0f + bus.jx, 80.0f + bus.jy, 40.0f,
                         (Color){ 255, 156, 62, (unsigned char)(235.0f*bus.level) });
            }

            if (n < 24)
                lights[n++] = (PspLight2D){ { MOON_X*(float)S, MOON_Y*(float)S },
                                            72.0f*(float)S,
                                            (Color){ 214, 200, 162, 150 } };

            for (int i = 0; i < TRAFFIC_COUNT; i++)
            {
                const TrafficCar *c = &traffic[i];
                if (!trafficOnScreen(c)) continue;
                if (n >= 24) break;
                float fx = c->x + trafficFront(c->kind);
                lights[n++] = (PspLight2D){ { fx*(float)S, (121.0f + c->yOff)*(float)S },
                                            24.0f*(float)S, (Color){ 255, 206, 138, 145 } };
            }

            lights[n++] = (PspLight2D){ { (carScreenX + 44.0f)*(float)S, 124.0f*(float)S },
                                        44.0f*(float)S, (Color){ 255, 212, 150, 190 } };
            lights[n++] = (PspLight2D){ { (carScreenX + 2.0f)*(float)S, 122.0f*(float)S },
                                        12.0f*(float)S, (Color){ 255, 84, 66, 90 } };

            if (storm.active)
            {
                unsigned char a = (unsigned char)(245.0f*storm.flash);
                lights[n++] = (PspLight2D){ { (float)storm.x0*S, 22.0f*S }, 108.0f*S,
                                            (Color){ 190, 226, 236, a } };
                lights[n++] = (PspLight2D){ { 120.0f*S, 84.0f*S }, 130.0f*S,
                                            (Color){ 190, 226, 236, a } };
            }

            Color night = { 82, 102, 106, 255 };
            Color amb = mixc(night, (Color){ 210, 238, 240, 255 }, storm.flash*0.92f);

            if (lt.ready || lt.falloff.id != 0)
            {
                rlpspBeginLight2D(&lt, amb);
                rlpspDrawLight2D(&lt, lights, n);
                rlpspEndLight2D(&lt);
            }

            // emissive bits and wet reflections, in the foreground parallax layer
            BeginMode2D(camFront);
                for (int k = -1; k <= 1; k++)
                {
                    int ox = k*FG_PERIOD;
                    if (!stormVisX((float)ox, (float)ox + 320.0f, camFrontX)) continue;
                    tileOx = ox;

                    // volumetric pixel-art cones under the lamp heads and bus tube
                    drawLightConeLocal(81, 64, 101, 2, 23, (Color){ 255, 176, 84, 255 }, 54.0f);
                    if (blink > 0.02f)
                        drawLightConeLocal(191, 64, 101, 2, 23, (Color){ 255, 176, 84, 255 }, 54.0f*blink);
                    drawLightConeLocal(281, 64, 101, 2, 23, (Color){ 255, 176, 84, 255 }, 54.0f);
                    drawLightConeLocal(130, 78, 103, 5, 21, (Color){ 255, 166, 80, 255 }, 28.0f*bus.level);

                    if (bus.level > 0.18f)
                    {
                        int bi = (int)(255.0f*bus.level);
                        if (bi > 255) bi = 255;
                        tr(120, 77, 20, 1, (Color){ (unsigned char)bi, (unsigned char)(bi*0.64f),
                                                    (unsigned char)(bi*0.26f), 255 });
                        if (bus.level > 0.65f)
                            tr(122, 78, 16, 1, (Color){ (unsigned char)(bi*0.42f), (unsigned char)(bi*0.26f),
                                                       (unsigned char)(bi*0.10f), 255 });
                    }
                    tr(79, 62, 4, 1, (Color){ 255, 228, 160, 255 });
                    tr(189, 62, 4, 1, mixc((Color){ 64, 74, 70, 255 },
                                           (Color){ 255, 228, 160, 255 }, blink));
                    tr(279, 62, 4, 1, (Color){ 255, 228, 160, 255 });

                    tr(73, 123, 16, 1, (Color){ 255, 176, 84, 70 });
                    tr(78, 127, 9, 1, (Color){ 255, 176, 84, 45 });
                    tr(182, 123, 16, 1, (Color){ 255, 176, 84, (unsigned char)(70.0f*blink) });
                    tr(186, 127, 9, 1, (Color){ 255, 176, 84, (unsigned char)(45.0f*blink) });
                    tr(273, 123, 16, 1, (Color){ 255, 176, 84, 70 });
                    tr(277, 127, 9, 1, (Color){ 255, 176, 84, 45 });
                    tr(121, 108, 14, 1, (Color){ 255, 162, 74, (unsigned char)(95.0f*bus.level) });
                    tr(125, 111, 7, 1, (Color){ 250, 142, 58, (unsigned char)(58.0f*bus.level) });
                }
                drawTrafficEmissive(camFrontX, t);
                drawCarEmissive(camFrontX, t, carScreenX, &carM);
            EndMode2D();

            drawFog(t, storm.flash);

            if (storm.active)
            {
                drawThunderAtmosphere(&storm);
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
    PspCountersDump("STORM", frame);
    TraceLog(LOG_INFO, "DONE frames %d", frame);
    rlpspUnloadLight2DTarget(&lt);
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
