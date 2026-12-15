/*******************************************************************************************
*
*   psp_showcase - a 3D demo written for this port, not a ported upstream sample.
*
*   400 lit, textured cubes in two merged runs, a fogged floor grid, a slow orbit camera
*   and a 2D HUD. It exists to show the renderer doing the thing sprint 078 built: one
*   clean instance classification per cube, one draw per colour, no per-object overhead.
*
*   Built with FRAMES=0 it runs until the PSP is powered off. For a capture build pass
*   FRAMES=<n>: the app prints its frame statistics, logs DONE and sleeps, which is what
*   the screenshot workflow requires.
*
*   Controls: none. The camera orbits on its own.
*
********************************************************************************************/

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "raylib.h"
#include "psp_regress.h"   // P11-S4: per-frame call counters
#include "rlgl.h"
#include "raymath.h"
#include "psp_counters.h"
#if PSP_TRIG_VFPU
#include "rlpsp_math.h"     // opt-in TRIG_VFPU=1: VFPU vrot.p sincos (changes frame hashes)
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
        if (strcmp(clean, "psp_showcase") != 0) continue;
        char line[128];
        snprintf(line, sizeof(line), "name=%s\nbase=%u\nsize=%u\n", clean,
                 (unsigned int)info.text_addr, (unsigned int)info.text_size);
        SceUID fd = sceIoOpen("host0:/sampler/app.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
        if (fd >= 0) { sceIoWrite(fd, line, (SceSize)strlen(line)); sceIoClose(fd); }
        return;
    }
}
#endif

PSP_MODULE_INFO("psp_showcase", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef SHOWCASE_FRAMES
    #define SHOWCASE_FRAMES 0
#endif

#if defined(GRID)
    #define COLS GRID
    #define ROWS GRID
#endif
#ifndef COLS
    #define COLS 20
#endif
#ifndef ROWS
    #define ROWS 20
#endif
#define SPACING 1.15f

// GE colours are 0xAABBGGRR, not raylib's RGBA.
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))

#ifndef PSP_HUD_CACHE
#define PSP_HUD_CACHE 1
#endif

#if defined(CULL_BENCH)
#include <pspkernel.h>
extern int pspGeClassifyMesh(Mesh *mesh, Matrix transform);
extern unsigned int rlpspClassClean, rlpspClassDirty, rlpspClassCull;
#endif

#if defined(PSP_INSTANCED)
typedef struct { Vector3 n; float d; } FrustumPlane;
typedef struct { FrustumPlane p[6]; } Frustum;
static void buildFrustum(const Camera *cam, Frustum *fr)
{
    Vector3 pos = cam->position;
    Vector3 f = Vector3Normalize(Vector3Subtract(cam->target, pos));
    Vector3 r = Vector3Normalize(Vector3CrossProduct(f, cam->up));
    Vector3 u = Vector3CrossProduct(r, f);
    float aspect = 480.0f/272.0f;
    float tanV = tanf(cam->fovy*0.5f*DEG2RAD);
    float tanH = tanV*aspect;
    float nearP = rlGetCullDistanceNear();
    float farP = rlGetCullDistanceFar();
    Vector3 raw[6];
    float off[6];
    raw[0] = Vector3Subtract(Vector3Scale(f, tanH), r); off[0] = 0.0f;
    raw[1] = Vector3Add(Vector3Scale(f, tanH), r);      off[1] = 0.0f;
    raw[2] = Vector3Subtract(Vector3Scale(f, tanV), u); off[2] = 0.0f;
    raw[3] = Vector3Add(Vector3Scale(f, tanV), u);      off[3] = 0.0f;
    raw[4] = f;                                         off[4] = -nearP;
    raw[5] = Vector3Negate(f);                          off[5] = farP;
    for (int i = 0; i < 6; i++)
    {
        float len = sqrtf(Vector3DotProduct(raw[i], raw[i]));
        Vector3 n = Vector3Scale(raw[i], 1.0f/len);
        fr->p[i].n = n;
        fr->p[i].d = -Vector3DotProduct(n, pos) + off[i];
    }
}
static int sphereInFrustum(const Frustum *fr, float x, float y, float z, float radius)
{
    Vector3 c = { x, y, z };
    for (int i = 0; i < 6; i++)
        if (Vector3DotProduct(fr->p[i].n, c) + fr->p[i].d < -radius) return 0;
    return 1;
}
#endif

int main(void)
{
    InitWindow(480, 272, "psp showcase");
#if defined(PSP_PROFILE_SELF)
    reportSelf();
#endif
#if PSP_TRIG_VFPU
    rlpsp_vfpu_init();
#endif

    static char hudCubes[32];
    static char hudFps[24];

    // Measurement arm (P10-S26): vsync on for adoption decisions, off for attribution. The
    // harness passes -DSHOWCASE_VSYNC=0|1; default is on, the shipped configuration.
#if defined(SHOWCASE_VSYNC)
    PSP_SetVsync(SHOWCASE_VSYNC);
#endif
    PspRegressReset();   // counters start after boot, so the steady frame is the only row
    SetTargetFPS(0);

#if SHOWCASE_CLUT_TEX
    // P10-S54 T6: the same 64x64 two-colour checker cooked to exact RGBA CLUT8
    // (showcase_checker.psptck, generated by gen_checker.py). Opt-in arm only; the
    // runtime texture default stays 8888.
    Texture2D tex = PSP_LoadTextureCooked("host0:/showcase_checker.psptck");
    if (tex.id == 0) TraceLog(LOG_WARNING, "SHOWCASE CLUT texture load failed");
#else
    Image img = GenImageChecked(64, 64, 8, 8, (Color){ 236, 242, 255, 255 }, (Color){ 176, 192, 226, 255 });
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
#endif

    Mesh cube = GenMeshCube(1.0f, 1.0f, 1.0f);

    Material cool = LoadMaterialDefault();
    cool.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    cool.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 120, 200, 255, 255 };

    // Material.maps is a pointer: a struct copy would share the array and both materials
    // would end up the same colour (this demo did exactly that on its first run).
    Material warm = LoadMaterialDefault();
    warm.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    warm.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 150, 90, 255 };

    Mesh ground = GenMeshPlane(44.0f, 44.0f, 1, 1);
    Material gmat = LoadMaterialDefault();
    gmat.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    gmat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 60, 74, 110, 255 };

    Camera cam = { 0 };
    cam.target = (Vector3){ 0.0f, 1.2f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 50.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    // Fixed-function lighting: one directional light from above-left, dark ambient so the
    // unlit faces fall into the fog colour instead of black.
    float lx = -0.45f, ly = 0.85f, lz = 0.30f;
    float ll = sqrtf(lx*lx + ly*ly + lz*lz);
#if !defined(NO_LIGHT)
    rlpspEnableLighting(1);
    rlpspLight(0, 1, lx/ll, ly/ll, lz/ll, GE_RGBA(255, 245, 225, 255), GE_RGBA(110, 110, 110, 255), 0.0f, 0.0f, 0.0f);
    rlpspLightAmbient(GE_RGBA(22, 26, 44, 255));
    rlpspMaterial(GE_RGBA(70, 70, 70, 255), GE_RGBA(255, 255, 255, 255),
                  GE_RGBA(90, 90, 90, 255), 0, 8.0f);
#endif

    // P10-S13: lighting/fog are 3D-only requests. BeginMode3D applies them and
    // EndMode3D clears them before the 2D HUD; no per-frame toggles.
#if !defined(NO_FOG)
    rlpspEnableFog(1);
    rlpspFog(12.0f, 48.0f, GE_RGBA(10, 14, 28, 255));
#endif

    TraceLog(LOG_INFO, "COLOURS cool=%06x warm=%06x",
             (unsigned int)(cool.maps[MATERIAL_MAP_DIFFUSE].color.r << 16 | cool.maps[MATERIAL_MAP_DIFFUSE].color.g << 8 | cool.maps[MATERIAL_MAP_DIFFUSE].color.b),
             (unsigned int)(warm.maps[MATERIAL_MAP_DIFFUSE].color.r << 16 | warm.maps[MATERIAL_MAP_DIFFUSE].color.g << 8 | warm.maps[MATERIAL_MAP_DIFFUSE].color.b));

#if defined(PSP_INSTANCED)
    // P10-S52: the per-cube transform construction was ~52 % of the 700-cube frame.
    // Static grid terms are computed once here; each frame keeps the original arithmetic
    // order for the phase arguments and builds the TRS matrix directly (bit-compatible
    // with MatrixMultiply(MatrixMultiply(MatrixScale(s,s,s), MatrixRotateY(a)),
    // MatrixTranslate(px,py,pz))).
    typedef struct {
        float px, pz;
        float x042, z031;
        float x02, z25, z015;
    } CubeGeom;
    enum { CUBE_PASS_MAX = (COLS*ROWS + 1)/2 };
    static CubeGeom cubeGeom[2][CUBE_PASS_MAX];
    int cubeCount[2] = { 0, 0 };

    for (int pass = 0; pass < 2; pass++)
    {
        for (int z = 0; z < ROWS; z++)
        {
            for (int x = 0; x < COLS; x++)
            {
                if (((x + z) & 1) != pass) continue;
                CubeGeom *g = &cubeGeom[pass][cubeCount[pass]++];
                g->px = ((float)x - (COLS - 1)*0.5f)*SPACING;
                g->pz = ((float)z - (ROWS - 1)*0.5f)*SPACING;
                g->x042 = (float)x*0.42f;
                g->z031 = (float)z*0.31f;
                g->x02 = (float)x*0.2f;
                g->z25 = (float)z*0.25f;
                g->z015 = (float)z*0.15f;
            }
        }
    }
#endif

    // Frame statistics for the capture log.
    int frames = 0;
    double sum = 0.0;
#if defined(PSP_INSTANCED)
    Frustum liveFrustum;
#endif
#if defined(PHASE_PROBE)
    // 0 HUD/clear, 1 BeginMode3D, 2 3D body, 3 EndMode3D, 4 EndDrawing
    double phase[7] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
#endif

    for (;;)
    {
#if defined(PHASE_PROBE)
        double p0 = GetTime();
#endif
#if defined(SHOWCASE_FRAME_INDEXED)
        // Determinism gate (P10-S26): frame N must be the same scene on every run, or a
        // framebuffer hash cannot compare two builds.
        float t = (float)frames/60.0f;
#else
        float t = (float)GetTime();
#endif
        float a = t*0.18f;

        cam.position = (Vector3){ sinf(a)*17.0f, 7.5f + 2.5f*sinf(t*0.25f), cosf(a)*17.0f };
#if defined(PSP_INSTANCED)
        buildFrustum(&cam, &liveFrustum);
#endif

        BeginDrawing();
            ClearBackground((Color){ 10, 14, 28, 255 });

#if !defined(NO_HUD)
            DrawRectangle(8, 8, 212, 62, (Color){ 6, 10, 22, 210 });
            DrawRectangleLines(8, 8, 212, 62, (Color){ 90, 140, 210, 255 });
            DrawText("PSP-1000  GE  pspgu", 14, 14, 10, (Color){ 150, 190, 240, 255 });
            // P11-S4 T4: the HUD formatted two strings per frame (REGRESS reported fmt=2.1/frame).
            // Refresh them once a second instead. PSP_HUD_CACHE=0 keeps the per-frame arm so the
            // change can be measured against its own control.
#if PSP_HUD_CACHE
            if ((frames % 60) == 0)
            {
                snprintf(hudCubes, sizeof(hudCubes), "%d cubes merged", COLS*ROWS);
                snprintf(hudFps, sizeof(hudFps), "%d fps", GetFPS());
            }
            DrawText(hudCubes, 14, 28, 10, RAYWHITE);
#else
            DrawText(TextFormat("%d cubes merged", COLS*ROWS), 14, 28, 10, RAYWHITE);
#endif
#if defined(SHOWCASE_CHECKSUM)
            // The hash gate must not hash a measured number: GetFPS() is a timing result, and a
            // build that merely changes code size moves the digit, which rewrites the whole FNV
            // hash. Measured in P10-S26: a no-op library change moved exactly the 12 glyph pixels
            // of this line and nothing else, and the three hashes all changed.
            DrawText("checksum build", 14, 42, 10, (Color){ 120, 220, 160, 255 });
#else
#if PSP_HUD_CACHE
            DrawText(hudFps, 14, 42, 10, (Color){ 120, 220, 160, 255 });
#else
            DrawText(TextFormat("%d fps", GetFPS()), 14, 42, 10, (Color){ 120, 220, 160, 255 });
#endif
#endif
#endif // !NO_HUD

#if defined(PHASE_PROBE)
            double p1 = GetTime();
#endif
#if defined(PHASE_PROBE)
            double pB = GetTime();
#endif
            BeginMode3D(cam);
#if defined(CULL_BENCH)
            {
                static int done = 0;
                if (!done)
                {
                    done = 1;
                    SceInt64 t0 = sceKernelGetSystemTimeWide();
                    int acc = 0;
                    for (int i = 0; i < 20000; i++)
                    {
                        float fx = (float)(i & 63) - 32.0f;
                        float fz = (float)((i >> 6) & 31) - 16.0f;
                        Matrix m = MatrixMultiply(MatrixScale(0.7f, 0.7f, 0.7f), MatrixTranslate(fx*0.3f, 1.1f, fz*0.5f));
                        acc += pspGeClassifyMesh(&cube, m);
                    }
                    SceInt64 t1 = sceKernelGetSystemTimeWide();
                    TraceLog(LOG_INFO, "CULLBENCH us=%.3f acc=%d", (double)(t1 - t0)/20000.0, acc);
                }
            }
#endif
#if defined(PHASE_PROBE)
            double pC = GetTime();
#endif

#if defined(PHASE_PROBE)
                double pG0 = GetTime();
#endif
#if !defined(NO_GROUND)
                DrawMesh(ground, gmat, MatrixTranslate(0.0f, -0.55f, 0.0f));
#endif
#if defined(PHASE_PROBE)
                double pG1 = GetTime();
#endif

                // Two passes so the colour never changes inside a run: 400 cubes become
                // two merged draws instead of 400. PSP_INSTANCED is the P10-S52 arm: the
                // same two passes go through DrawMeshInstanced (one thin entry per batch).
                for (int pass = 0; pass < 2; pass++)
                {
                    Material mat = pass? warm : cool;

#if defined(PSP_INSTANCED)
                    static Matrix instMats[COLS*ROWS];
                    int instCount = 0;
                    const CubeGeom *g = cubeGeom[pass];
                    const int gn = cubeCount[pass];
                    const float t15 = t*1.5f;
                    const float t11 = t*1.1f;
                    const float t09 = t*0.9f;

                    for (int i = 0; i < gn; i++, g++)
                    {
#if PSP_TRIG_VFPU
                        float wave, wave_c;
                        rlpsp_sincosf((t15 + g->x042) + g->z031, &wave, &wave_c);
                        (void)wave_c;
                        float py = 1.1f + 0.75f*wave;
                        float swave, swave_c;
                        rlpsp_sincosf((t11 + g->x02) - g->z25, &swave, &swave_c);
                        (void)swave_c;
                        float s = 0.62f + 0.16f*swave;
                        float angle = (t09 + g->x02) + g->z015;
                        if (!sphereInFrustum(&liveFrustum, g->px, py, g->pz, 0.8660254f*s))   // P10-S54 T5: exact cube circumsphere sqrt(3)/2
                            continue;
                        float sinres, cosres;
                        rlpsp_sincosf(angle, &sinres, &cosres);
#else
                        float wave = sinf((t15 + g->x042) + g->z031);
                        float py = 1.1f + 0.75f*wave;
                        float s = 0.62f + 0.16f*sinf((t11 + g->x02) - g->z25);
                        float angle = (t09 + g->x02) + g->z015;
                        if (!sphereInFrustum(&liveFrustum, g->px, py, g->pz, 0.8660254f*s))   // P10-S54 T5: exact cube circumsphere sqrt(3)/2
                            continue;
                        float cosres = cosf(angle);
                        float sinres = sinf(angle);
#endif

                        Matrix m;
                        m.m0 = s*cosres;    m.m4 = 0.0f; m.m8 = 0.0f + s*sinres; m.m12 = g->px;
                        m.m1 = 0.0f;        m.m5 = s;    m.m9 = 0.0f;             m.m13 = py;
                        m.m2 = s*(-sinres); m.m6 = 0.0f; m.m10 = s*cosres;        m.m14 = g->pz;
                        m.m3 = 0.0f;        m.m7 = 0.0f; m.m11 = 0.0f;            m.m15 = 1.0f;
                        instMats[instCount++] = m;
                    }

                    DrawMeshInstanced(cube, mat, instMats, instCount);
#else
                    for (int z = 0; z < ROWS; z++)
                    {
                        for (int x = 0; x < COLS; x++)
                        {
                            if (((x + z) & 1) != pass) continue;

                            float px = ((float)x - (COLS - 1)*0.5f)*SPACING;
                            float pz = ((float)z - (ROWS - 1)*0.5f)*SPACING;
                            float wave = sinf(t*1.5f + x*0.42f + z*0.31f);
                            float py = 1.1f + 0.75f*wave;
                            float s = 0.62f + 0.16f*sinf(t*1.1f + x*0.2f - z*0.25f);

                            Matrix m = MatrixMultiply(
                                MatrixMultiply(MatrixScale(s, s, s),
                                               MatrixRotateY(t*0.9f + x*0.2f + z*0.15f)),
                                MatrixTranslate(px, py, pz));

                            DrawMesh(cube, mat, m);
                        }
                    }
#endif
                }

#if defined(PHASE_PROBE)
            double pD = GetTime();
#endif
#if defined(PHASE_PROBE)
                double pL1 = GetTime();
#endif
            EndMode3D();
#if defined(PHASE_PROBE)
            double pE = GetTime();
#endif
#if defined(PHASE_PROBE)
            double p2 = GetTime();
#endif

        EndDrawing();

#if defined(PHASE_PROBE)
        {
            double p3 = GetTime();
            phase[0] += p1 - p0;
            phase[1] += pC - pB;
            phase[2] += pD - pC;
            phase[3] += pE - pD;
            phase[4] += p3 - p2;
            phase[5] += pG1 - pG0;
            phase[6] += pL1 - pG1;
        }
#endif

#if defined(PSP_REGRESS_SELFTEST)
        // Mutation test for the guard: a frame that allocates and does soft double maths
        // must show up in REGRESS. If it does not, the instrument is dead.
        {
            void *p = malloc(16);
            free(p);
            volatile double d = 1.0 + (double)frames;
            (void)d;
            const char *s = TextFormat("selftest %d", frames);   // vsnprintf: the fmt row
            (void)s;
        }
#endif

#if defined(SHOWCASE_CHECKSUM)
        if ((frames == 60) || (frames == 120) || (frames == 240))
        {
            unsigned int h = (PSP_FramebufferHash != NULL)? PSP_FramebufferHash() : 0;
            TraceLog(LOG_INFO, "FBHASH frame=%d hash=%08x", frames, h);
        }
#endif

        frames++;
#if defined(PHASE_PROBE)
        if ((frames % 50) == 0)
        {
            TraceLog(LOG_INFO, "PHASE n=50 hud=%.3f begin3d=%.3f body=%.3f end3d=%.3f end=%.3f ground=%.3f cubes=%.3f ms",
                     (float)(phase[0]*1000.0/50.0), (float)(phase[1]*1000.0/50.0),
                     (float)(phase[2]*1000.0/50.0), (float)(phase[3]*1000.0/50.0),
                     (float)(phase[4]*1000.0/50.0), (float)(phase[5]*1000.0/50.0),
                     (float)(phase[6]*1000.0/50.0));
            for (int q = 0; q < 7; q++) phase[q] = 0.0;
        }
#endif
        sum += GetFrameTime();

#if SHOWCASE_FRAMES > 0
        if (frames >= SHOWCASE_FRAMES) break;
#endif
    }

    double avg = (frames > 0)? (sum/frames)*1000.0 : 0.0;
    double swapAvg = (PspCountersSwapCalls() > 0)? (PspCountersSwapSeconds()/PspCountersSwapCalls())*1000.0 : 0.0;

    {
        extern unsigned int rlpspMergeRuns, rlpspMergeInstances, rlpspMergeReplays;
        extern unsigned int rlpspClassClean, rlpspClassDirty, rlpspClassCull;

        TraceLog(LOG_INFO, "MERGEPROBE runs=%u instances=%u replays=%u clean=%u dirty=%u cull=%u",
                 rlpspMergeRuns, rlpspMergeInstances, rlpspMergeReplays,
                 rlpspClassClean, rlpspClassDirty, rlpspClassCull);
    }
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frames, avg, (avg > 0.0)? 1000.0/avg : 0.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", frames, avg - swapAvg, swapAvg);
    PspCountersDump("SCENE", frames);
    PspRegressDump("SCENE", frames);
#if defined(CULL_BENCH)
    TraceLog(LOG_INFO, "CLASS clean=%u dirty=%u cull=%u", rlpspClassClean, rlpspClassDirty, rlpspClassCull);
#endif
    TraceLog(LOG_INFO, "DONE frames %d cubes %d", frames, COLS*ROWS);
    sceKernelSleepThread();

    return 0;
}
