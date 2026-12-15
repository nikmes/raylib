/**********************************************************************************************
*
*   psp_2d_bunnymark - the third benchmark: N textured sprites at a fixed, frame-indexed scene.
*
*   Why it exists: /home/psp/ref/PSPRuntime/optimal-rendering-path.md reports 7,000 bunnies at
*   59 fps on a PSP Street using one two-vertex GU_SPRITES pair per bunny, and 30 fps at the
*   same count with triangles. Our own 2D demo is an additive nebula (~2,300 large glow
*   sprites) and reads 33.8 ms, so it cannot say whether the difference is the primitive, the
*   fill, or our batcher. This demo is the matched scene: small, alpha-blended, 32x32 quads,
*   one texture, nothing else, so the count itself is the variable.
*
*   Arms (build-time):
*       make MODE=1            axis-aligned quads  -> the batcher's GU_SPRITES path (2 verts)
*       make MODE=3            quads rotated by 0.001 deg -> the 6-vertex triangle path
*       make SCALE=64          twice the linear size -> 4x the fill, same sprite count
*
*   Movement is frame-indexed (t = frames/60), so frame N is the same scene on every build and
*   a fixed count can be compared with the ceiling protocol (median/p95 against the period).
*
**********************************************************************************************/

#include "raylib.h"
#include "raymath.h"
#if (MODE == 5) || (MODE == 6)
#include "rlgl.h"     // the seam itself: same rlpsp state (defined once in rcore_psp.c)
#endif
#if (MODE == 6)
#include "platforms/rlpsp_2d.h" // one call for N sprites (P10-S53 public header)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <pspkernel.h>
#include <pspfpu.h>
#include <GL/gl.h>

#if defined(WRAP_COUNTERS)
    #include "../../../bunnymark/psp_counters.h"
#endif


#if defined(PSP_PROFILE_SELF)
#include <pspiofilemgr.h>
#include <pspmodulemgr.h>
#include <string.h>

static void reportSelf(void)
{
    sceIoMkdir("host0:/sampler", 0777);
    SceUID ids[64];
    int count = 0;
    if (sceKernelGetModuleIdList(ids, 64, &count) < 0) return;
    for (int i = 0; i < count; ++i)
    {
        SceKernelModuleInfo info;
        info.size = sizeof(info);
        if (sceKernelQueryModuleInfo(ids[i], &info) < 0) continue;
        char clean[28];
        const char *src = info.name;
        int n = 0;
        if (*src == '"') ++src;
        while (*src != '\0' && *src != '"' && n < 27) clean[n++] = *src++;
        clean[n] = '\0';
        if (strcmp(clean, "psp_2d_bunnymark") != 0) continue;
        char line[128];
        snprintf(line, sizeof(line), "name=%s\nbase=%u\nsize=%u\n", clean,
                 (unsigned int)info.text_addr, (unsigned int)info.text_size);
        SceUID fd = sceIoOpen("host0:/sampler/app.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
        if (fd >= 0) { sceIoWrite(fd, line, (SceSize)strlen(line)); sceIoClose(fd); }
        return;
    }
}
#endif

PSP_MODULE_INFO("psp_2d_bunnymark", 0, 1, 1);
// VFPU on purpose: rotation != 0 (MODE 3) makes DrawTexturePro call rlpsp_sincosf, and a
// thread that touches the VFPU without this attribute corrupts its state across switch.
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef COUNT
    #define COUNT 7000
#endif
#ifndef FRAMES
    #define FRAMES 200
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif
#ifndef MODE
    #define MODE 1              // 1 = sprite quads, 3 = rotated quads (triangle path)
#endif
#ifndef SCALE
    #define SCALE 32.0f
#endif
#ifndef TEXSIZE
    #define TEXSIZE 32.0f       // the bunny asset is 32x32
#endif
#ifndef QB_ARM
    #define QB_ARM 0          // park switch for the app-level batch arm (§8.3)
#endif
#ifndef ALIGN
    #define ALIGN 64            // MODE 2 only: alignment of the vertex array
#endif
#define GL_SPRITES_PSP 0x000A   // pspgu's GL mode for GU_SPRITES

// MODE 2: the same two vertices per bunny, built once per frame in one array and submitted
// with a single glDrawArrays. No raylib call per sprite, no matrix, no per-quad assembly:
// this is the arm that says whether the cost is the API surface or the GE.
typedef struct {
    float u, v;
    unsigned char r, g, b, a;
    float x, y, z;
} DirectVertex;

static DirectVertex dverts[2*COUNT] __attribute__((aligned(ALIGN)));
#ifndef BUNNY_PAD
    #define BUNNY_PAD 16  // P10-S53: break 32 KiB stride aliasing across the hot arrays
#endif
static Rectangle qdst[COUNT + BUNNY_PAD];
#if (MODE == 6)
static Color btint[COUNT + BUNNY_PAD];
#endif


static float bx[COUNT + BUNNY_PAD], by[COUNT + BUNNY_PAD], bvx[COUNT + BUNNY_PAD], bvy[COUNT + BUNNY_PAD];

// Exact integer wrap: fmodf is a software routine on this CPU, and the scene called it twice
// per sprite - 14,000 calls a frame at 7,000 sprites, several milliseconds of arithmetic the
// reference path never pays. bx/by/bvx/bvy are whole numbers and t = frame/60, so the same
// position comes out of integer maths, bit for bit.
static inline void bunnyPos(int i, int frame, float *x, float *y)
{
    const int SX = 512*60, SY = 304*60;
    int nx = (int)bx[i]*60 + (int)bvx[i]*frame;
    int ny = (int)by[i]*60 + (int)bvy[i]*frame;

    nx %= SX; if (nx < 0) nx += SX;
    ny %= SY; if (ny < 0) ny += SY;

    *x = (float)nx*(1.0f/60.0f) - 16.0f;
    *y = (float)ny*(1.0f/60.0f) - 16.0f;
}

static int cmpFloat(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;

    return (x < y)? -1 : (x > y);
}

int main(void)
{
#if defined(PSP_PROFILE_SELF)
    reportSelf();
#endif
#if defined(FPU_OFF) && (FPU_OFF == 1)
    pspFpuSetEnable(0);     // P11-S5 T6: disable FP exception traps for the A/B
#endif
    static unsigned char bc[COUNT + BUNNY_PAD][3];
    float times[FRAMES];
    double sum = 0.0;

    InitWindow(480, 272, "bunnymark");
    PSP_SetVsync(VSYNC);
    SetTargetFPS(VSYNC? 60 : 0);

    Texture2D tex = LoadTexture("host0:/textures/bunnymark/wabbit_alpha.png");

    // Deterministic initial state: no RNG, so every build and every run draws the same frame.
    for (int i = 0; i < COUNT; i++)
    {
        bx[i] = (float)((i*97) % 480);
        by[i] = (float)((i*53) % 272);
        bvx[i] = 20.0f + (float)((i*7) % 60);
        bvy[i] = 15.0f + (float)((i*11) % 55);
        bc[i][0] = (unsigned char)(120 + (i*13) % 120);
        bc[i][1] = (unsigned char)(120 + (i*29) % 120);
        bc[i][2] = (unsigned char)(120 + (i*17) % 120);
    }

    TraceLog(LOG_INFO, "BUNNY count=%d mode=%d scale=%.0f frames=%d tex=%d",
             COUNT, MODE, (double)SCALE, FRAMES, tex.id);

#if defined(WRAP_COUNTERS)
    PspCountersReset();
#endif

    for (int frame = 0; frame < FRAMES; frame++)
    {
        float t = (float)frame/60.0f;

        BeginDrawing();
            ClearBackground((Color){ 8, 10, 18, 255 });

#if (MODE == 2)
            for (int i = 0; i < COUNT; i++)
            {
                float x, y;
                bunnyPos(i, frame, &x, &y);
                DirectVertex *v = &dverts[2*i];

                v[0].u = 0.0f; v[0].v = 0.0f;
                v[0].r = bc[i][0]; v[0].g = bc[i][1]; v[0].b = bc[i][2]; v[0].a = 255;
                v[0].x = x; v[0].y = y; v[0].z = 0.0f;
                v[1].u = 1.0f; v[1].v = 1.0f;
                v[1].r = bc[i][0]; v[1].g = bc[i][1]; v[1].b = bc[i][2]; v[1].a = 255;
                v[1].x = x + SCALE; v[1].y = y + SCALE; v[1].z = 0.0f;
            }

            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, tex.id);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2, GL_FLOAT, sizeof(DirectVertex), &dverts[0].u);
            glEnableClientState(GL_COLOR_ARRAY);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(DirectVertex), &dverts[0].r);
            glEnableClientState(GL_VERTEX_ARRAY);
            glVertexPointer(3, GL_FLOAT, sizeof(DirectVertex), &dverts[0].x);
            glDrawArrays(GL_SPRITES_PSP, 0, 2*COUNT);
            glDisableClientState(GL_VERTEX_ARRAY);
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glDisable(GL_TEXTURE_2D);
#else
            for (int i = 0; i < COUNT; i++)
            {
                // Wrap in a 512x304 field so the motion stays on screen without collisions.
                float x, y;
                bunnyPos(i, frame, &x, &y);
                Color tint = { bc[i][0], bc[i][1], bc[i][2], 255 };

#if (MODE == 6)
                // Destination and per-bunny tint: the single call after the loop matches
                // MODE=1's geometry and colour exactly (P10-S53 parity arm).
                qdst[i] = (Rectangle){ x, y, SCALE, SCALE };
                btint[i] = tint;
#elif (MODE == 5)
                // P10-S54 T3: the seam DrawTexturePro actually uses now (P10-S30 fast
                // path), issued inline without raylib's per-sprite body (cull test,
                // corner maths, wrapper). The old rlBegin/rlVertex2f sequence ran the
                // pre-fast-path 12-call seam and was 6 ms slower; this isolates the
                // remaining per-call overhead of the current path.
                rlpspDrawQuad(tex.id, 0.0f, 0.0f, (float)TEXSIZE, (float)TEXSIZE,
                              (float)tex.width, (float)tex.height,
                              x, y, x + SCALE, y + SCALE,
                              bc[i][0], bc[i][1], bc[i][2], 255);
#elif (MODE == 0)
                // Untextured: the PSPRuntime doc's mode 0. If this is much faster than mode 1,
                // the cost is the texture fetch, not the primitive or the batcher.
                DrawRectanglePro((Rectangle){ x, y, SCALE, SCALE }, (Vector2){ 0, 0 }, 0.0f, tint);
#elif (MODE == 3)
                // A rotation no viewer can see: the corners stop being axis-aligned, so the
                // batcher emits six vertices instead of one sprite, at the same fill.
                DrawTexturePro(tex, (Rectangle){ 0, 0, TEXSIZE, TEXSIZE },
                               (Rectangle){ x, y, SCALE, SCALE }, (Vector2){ 0, 0 }, 0.001f, tint);
#else
                // DrawTexturePro, not DrawTextureEx: Ex pushes/translates/rotates/pops a matrix
                // per sprite, and in this driver each of those is GE list traffic. The reference
                // path appends two vertices and nothing else, so the arm has to as well.
                DrawTexturePro(tex, (Rectangle){ 0, 0, TEXSIZE, TEXSIZE },
                               (Rectangle){ x, y, SCALE, SCALE }, (Vector2){ 0, 0 }, 0.0f, tint);
#endif
            }
#endif

#if (MODE == 6)
            if (QB_ARM)
            {
                // One call for all of them - the public bulk entry (P10-S53).
                // NULL src: the whole texture for every sprite (the first version passed one
                // rect and the entry read past it - sprint 100 §8.4).
                rlpspDrawTextureQuadsEx(tex, NULL, qdst, btint, COUNT, WHITE);
            }
#endif

            // A panel behind the HUD: at 7,000 sprites the scene fills the strip and text
            // drawn straight onto it reads as noise, not as numbers.
            DrawRectangle(4, 4, 236, 16, (Color){ 0, 0, 0, 230 });
            DrawText(TextFormat("%d bunnies  mode %d  %d fps", COUNT, MODE, GetFPS()),
                     8, 8, 10, RAYWHITE);
        EndDrawing();

        times[frame] = (float)GetFrameTime();
        sum += times[frame];
    }

    qsort(times, FRAMES, sizeof(float), cmpFloat);

    float median = times[FRAMES/2];
    float p95 = times[(int)(FRAMES*0.95f) < FRAMES ? (int)(FRAMES*0.95f) : FRAMES - 1];
#if defined(WRAP_COUNTERS)
    double swapAvg = (PspCountersSwapCalls() > 0)? (PspCountersSwapSeconds()/PspCountersSwapCalls())*1000.0 : 0.0;
#else
    double swapAvg = 0.0;
#endif

    TraceLog(LOG_INFO, "STAT n=%d min=%.3f median=%.3f p95=%.3f worst=%.3f avg=%.3f",
             FRAMES, times[0]*1000.0f, median*1000.0f, p95*1000.0f, times[FRAMES - 1]*1000.0f,
             (float)(sum/FRAMES)*1000.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", FRAMES,
             (double)(sum/FRAMES)*1000.0 - swapAvg, swapAvg);
#if defined(WRAP_COUNTERS)
    PspCountersDump("BUNNY", FRAMES);
#endif
    TraceLog(LOG_INFO, "DONE count=%d mode=%d", COUNT, MODE);

    CloseWindow();
    sceKernelSleepThread();

    return 0;
}
