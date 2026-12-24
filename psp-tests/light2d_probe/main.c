/*
 * light2d_probe - P7-S7 (sprint 133) gate for rlpsp_light2d.
 *
 * Deterministic pixel checks against a CPU model: ambient-only, single light, overlapping
 * lights, corner/edge, vertical orientation, state restoration, and the additive fallback.
 * Build with FALLBACK=1 (LIGHT2D_FORCE_FALLBACK) to exercise the no-FBO path.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "platforms/rlpsp_light2d.h"

PSP_MODULE_INFO("light2d_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define W 480
#define H 272
#define FRAMES 4
#ifndef LIGHT2D_DOWNSCALE
#define LIGHT2D_DOWNSCALE 2
#endif

static int near(int got, int want, int tol)
{
    int d = got - want;
    if (d < 0) d = -d;
    return d <= tol;
}

static int checkPixel(const char *tag, Color got, int er, int eg, int eb, int tol)
{
    int ok = near(got.r, er, tol) && near(got.g, eg, tol) && near(got.b, eb, tol);
    TraceLog(LOG_INFO, "LIGHT2D %-14s at=%d,%d,%d want=%d,%d,%d tol=%d %s",
             tag, got.r, got.g, got.b, er, eg, eb, tol, ok? "PASS" : "FAIL");
    return ok;
}

static void frameScene(Color bg)
{
    BeginDrawing();
        ClearBackground(bg);
}

static int caseAmbient(PspLight2DTarget *t)
{
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 200, 150, 100, 255 });
        rlpspBeginLight2D(t, (Color){ 128, 128, 128, 255 });
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color c = GetImageColor(img, W/2, H/2);
    UnloadImage(img);
    return checkPixel("ambient", c, (200*128)/255, (150*128)/255, (100*128)/255, 14);
}

static int caseSingle(PspLight2DTarget *t)
{
    PspLight2D l = { { (float)(W/2), (float)(H/2) }, 64.0f, (Color){ 255, 0, 0, 255 } };
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 255, 255, 255, 255 });
        rlpspBeginLight2D(t, (Color){ 64, 64, 64, 255 });
        rlpspDrawLight2D(t, &l, 1);
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color centre = GetImageColor(img, W/2, H/2);
    Color corner = GetImageColor(img, 20, 20);
    UnloadImage(img);
    int ok = 1;
    int cPass = near(centre.r, 255, 24) && near(centre.g, 65, 28) && near(centre.b, 65, 28);
    int oPass = near(corner.r, 65, 16) && near(corner.g, 65, 16) && near(corner.b, 65, 16);
    TraceLog(LOG_INFO, "LIGHT2D single         centre=%d,%d,%d corner=%d,%d,%d %s",
             centre.r, centre.g, centre.b, corner.r, corner.g, corner.b,
             (cPass && oPass)? "PASS" : "FAIL");
    ok &= cPass && oPass;
    return ok;
}

static int caseOverlap(PspLight2DTarget *t)
{
    PspLight2D l[2] = {
        { { 200.0f, (float)(H/2) }, 120.0f, (Color){ 255, 0, 0, 255 } },
        { { 280.0f, (float)(H/2) }, 120.0f, (Color){ 0, 255, 0, 255 } }
    };
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 255, 255, 255, 255 });
        rlpspBeginLight2D(t, (Color){ 64, 64, 64, 255 });
        rlpspDrawLight2D(t, l, 2);
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color mid = GetImageColor(img, 240, H/2);
    UnloadImage(img);
    // midpoint is offset 40 screen px from each light: radius 120 -> d=1/3 -> falloff ~0.44
    int ok = (mid.r > 130) && (mid.g > 130) && (mid.b >= 45) && (mid.b <= 100);
    TraceLog(LOG_INFO, "LIGHT2D overlap        mid=%d,%d,%d %s",
             mid.r, mid.g, mid.b, ok? "PASS" : "FAIL");
    return ok;
}

static int caseCorner(PspLight2DTarget *t)
{
    PspLight2D l = { { 0.0f, 0.0f }, 80.0f, (Color){ 255, 255, 255, 255 } };
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 255, 255, 255, 255 });
        rlpspBeginLight2D(t, (Color){ 0, 0, 0, 255 });
        rlpspDrawLight2D(t, &l, 1);
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color near0 = GetImageColor(img, 8, 8);
    Color far = GetImageColor(img, 120, 120);
    UnloadImage(img);
    int ok = (near0.r > 100) && (far.r < 30);
    TraceLog(LOG_INFO, "LIGHT2D corner         near=%d,%d,%d far=%d,%d,%d %s",
             near0.r, near0.g, near0.b, far.r, far.g, far.b, ok? "PASS" : "FAIL");
    return ok;
}

static int caseOrientation(PspLight2DTarget *t)
{
    PspLight2D l = { { 120.0f, 40.0f }, 50.0f, (Color){ 255, 255, 255, 255 } };
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 255, 255, 255, 255 });
        rlpspBeginLight2D(t, (Color){ 0, 0, 0, 255 });
        rlpspDrawLight2D(t, &l, 1);
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color top = GetImageColor(img, 120, 40);
    Color bottom = GetImageColor(img, 120, H - 40);
    UnloadImage(img);
    int ok = (top.r > 160) && (bottom.r < 30);
    TraceLog(LOG_INFO, "LIGHT2D orient         top=%d,%d,%d bottom=%d,%d,%d %s",
             top.r, top.g, top.b, bottom.r, bottom.g, bottom.b, ok? "PASS" : "FAIL");
    return ok;
}

static int caseRestore(PspLight2DTarget *t)
{
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 255, 255, 255, 255 });
        rlpspBeginLight2D(t, (Color){ 128, 128, 128, 255 });
        rlpspEndLight2D(t);
        // After the helper: an alpha sprite must blend with the restored alpha pair.
        DrawRectangle(300, 50, 60, 60, (Color){ 0, 0, 0, 128 });
        DrawRectangle(370, 50, 40, 40, (Color){ 0, 252, 0, 255 });
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color a = GetImageColor(img, 330, 80);
    Color b = GetImageColor(img, 390, 70);
    UnloadImage(img);
    // background after ambient = white*128/255 ~= 128; 50% black over it ~= 64
    int ok = near(a.r, 64, 22) && near(a.g, 64, 22) && near(a.b, 64, 22) &&
             near(b.r, 0, 12) && near(b.g, 252, 12) && near(b.b, 0, 12);
    TraceLog(LOG_INFO, "LIGHT2D restore        alpha=%d,%d,%d opaque=%d,%d,%d %s",
             a.r, a.g, a.b, b.r, b.g, b.b, ok? "PASS" : "FAIL");
    return ok;
}

static int caseFallback(PspLight2DTarget *t)
{
    PspLight2D l = { { (float)(W/2), (float)(H/2) }, 70.0f, (Color){ 255, 255, 255, 255 } };
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene(BLACK);
        rlpspBeginLight2D(t, (Color){ 128, 128, 128, 255 });   // ambient ignored in fallback
        rlpspDrawLight2D(t, &l, 1);
        rlpspEndLight2D(t);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    Color centre = GetImageColor(img, W/2, H/2);
    Color corner = GetImageColor(img, 20, 20);
    UnloadImage(img);
    int ok = (centre.r > 80) && (corner.r < 25);
    TraceLog(LOG_INFO, "LIGHT2D fallback       centre=%d,%d,%d corner=%d,%d,%d %s",
             centre.r, centre.g, centre.b, corner.r, corner.g, corner.b, ok? "PASS" : "FAIL");
    return ok;
}

#if defined(LIGHT2D_BAKE_PROBE)
static unsigned int drawFrameHash(PspLight2DTarget *t, Color ambient, const PspLight2D *lights, int n,
                                  const PspLight2DBake *bake, const PspLight2D *dyn, int dn)
{
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 200, 150, 100, 255 });
        for (int yy = 0; yy < H; yy += 32) for (int xx = 0; xx < W; xx += 32)
            DrawRectangle(xx, yy, 31, 31, (Color){ 200, 150, 100, 255 });
        if (bake != NULL)
        {
            rlpspBeginBakedLight2D(t, bake, ambient);
            rlpspDrawLight2D(t, dyn, dn);
        }
        else
        {
            rlpspBeginLight2D(t, ambient);
            rlpspDrawLight2D(t, lights, n);
        }
        rlpspEndLight2D(t);
        DrawText("x", 10, 10, 10, RAYWHITE);
        EndDrawing();
    }
    sceKernelDcacheWritebackInvalidateAll();
    return PSP_FramebufferHash();
}

static unsigned int bakeLoopHash(PspLight2DTarget *t, PspLight2DBake *bake, Color ambient,
                                 const PspLight2D *statics, int staticCount, int *bakedOut)
{
    int baked = 0;
    for (int f = 0; f < FRAMES; f++)
    {
        frameScene((Color){ 200, 150, 100, 255 });
        if (f == 0) baked = rlpspBakeLight2D(bake, t, ambient, statics, staticCount);
        rlpspBeginBakedLight2D(t, bake, ambient);
        rlpspDrawLight2D(t, NULL, 0);
        rlpspEndLight2D(t);
        DrawText("x", 10, 10, 10, RAYWHITE);
        EndDrawing();
    }
    if (bakedOut != NULL) *bakedOut = baked;
    sceKernelDcacheWritebackInvalidateAll();
    return PSP_FramebufferHash();
}

static int runBakeCases(PspLight2DTarget *t)
{
    int ok = 1;
    Color ambient = { 64, 64, 64, 255 };
    PspLight2D statics[2] = {
        { { 160.0f, 120.0f }, 90.0f, (Color){ 255, 64, 64, 255 } },
        { { 300.0f, 150.0f }, 100.0f, (Color){ 64, 128, 255, 200 } }
    };
    PspLight2D dyn[2] = {
        { { 240.0f, 150.0f }, 80.0f, (Color){ 64, 255, 96, 255 } },
        { { 360.0f, 90.0f }, 70.0f, (Color){ 255, 220, 64, 180 } }
    };
    PspLight2D all[4];
    all[0] = statics[0]; all[1] = statics[1]; all[2] = dyn[0]; all[3] = dyn[1];

    if (!t->ready)
    {
        TraceLog(LOG_INFO, "BAKE target not ready; bake cases SKIP");
        return 1;
    }

    PspLight2DBake bake;
    memset(&bake, 0, sizeof(bake));
    int baked = 0;
    unsigned int b1 = bakeLoopHash(t, &bake, ambient, statics, 2, &baked);
    unsigned int d1 = drawFrameHash(t, ambient, statics, 2, NULL, NULL, 0);
    int s1 = baked && bake.ready && (d1 == b1);
    TraceLog(LOG_INFO, "BAKE static      baked=%08x direct=%08x eq=%d %s", b1, d1, d1 == b1, s1? "PASS" : "FAIL");
    ok &= s1;

    unsigned int d2 = drawFrameHash(t, ambient, all, 4, NULL, NULL, 0);
    unsigned int b2 = drawFrameHash(t, ambient, NULL, 0, &bake, dyn, 2);
    int s2 = (d2 == b2);
    TraceLog(LOG_INFO, "BAKE static+dyn  baked=%08x direct=%08x eq=%d %s", b2, d2, d2 == b2, s2? "PASS" : "FAIL");
    ok &= s2;

    /* size mismatch falls back to ambient + supplied lights */
    PspLight2DBake mismatch = bake;
    mismatch.width = bake.width + 1;
    unsigned int d3 = drawFrameHash(t, ambient, all, 4, NULL, NULL, 0);
    unsigned int b3 = drawFrameHash(t, ambient, NULL, 0, &mismatch, all, 4);
    int s3 = (d3 == b3);
    TraceLog(LOG_INFO, "BAKE mismatch    baked=%08x direct=%08x eq=%d %s", b3, d3, d3 == b3, s3? "PASS" : "FAIL");
    ok &= s3;

    /* unready bake falls back to ambient + supplied lights */
    PspLight2DBake bad;
    memset(&bad, 0, sizeof(bad));
    unsigned int df = drawFrameHash(t, ambient, all, 4, NULL, NULL, 0);
    unsigned int fb = drawFrameHash(t, ambient, NULL, 0, &bad, all, 4);
    int sf = (df == fb);
    TraceLog(LOG_INFO, "BAKE fallback    baked=%08x direct=%08x eq=%d %s", fb, df, df == fb, sf? "PASS" : "FAIL");
    ok &= sf;

    int inv = 1;
    inv &= (rlpspBakeLight2D(NULL, t, ambient, statics, 2) == 0);
    PspLight2DBake invb;
    memset(&invb, 0, sizeof(invb));
    inv &= (rlpspBakeLight2D(&invb, NULL, ambient, statics, 2) == 0) && (invb.ready == 0);
    inv &= (rlpspBakeLight2D(&invb, t, ambient, statics, -1) == 0) && (invb.ready == 0);
    inv &= (rlpspBakeLight2D(&invb, t, ambient, NULL, 2) == 0) && (invb.ready == 0);
    rlpspUnloadLight2DBake(NULL);
    TraceLog(LOG_INFO, "BAKE invalid     %s", inv? "PASS" : "FAIL");
    ok &= inv;

    /* zero-static re-bake on the same bake struct replaces the static layer */
    unsigned int b0 = bakeLoopHash(t, &bake, ambient, NULL, 0, &baked);
    unsigned int d0 = drawFrameHash(t, ambient, NULL, 0, NULL, NULL, 0);
    int s0 = baked && bake.ready && (d0 == b0);
    TraceLog(LOG_INFO, "BAKE zero-static baked=%08x direct=%08x eq=%d %s", b0, d0, d0 == b0, s0? "PASS" : "FAIL");
    ok &= s0;

    /* re-bake static lights again after zero-static */
    unsigned int b4 = bakeLoopHash(t, &bake, ambient, statics, 2, &baked);
    unsigned int d4 = drawFrameHash(t, ambient, statics, 2, NULL, NULL, 0);
    int s4 = baked && bake.ready && (d4 == b4);
    TraceLog(LOG_INFO, "BAKE rebake      baked=%08x direct=%08x eq=%d %s", b4, d4, d4 == b4, s4? "PASS" : "FAIL");
    ok &= s4;

    rlpspUnloadLight2DBake(&bake);

    {
        extern unsigned int pspguVramFreeBytes(void) __attribute__((weak));
        PspLight2DBake cycles;
        memset(&cycles, 0, sizeof(cycles));
        unsigned int free0 = pspguVramFreeBytes? pspguVramFreeBytes() : 0;
        int created = 0;
        for (int i = 0; i < 12; i++)
        {
            if (!rlpspBakeLight2D(&cycles, t, ambient, statics, 2) || !cycles.ready) { created = -1; break; }
            rlpspUnloadLight2DBake(&cycles);
            created++;
        }
        unsigned int free1 = pspguVramFreeBytes? pspguVramFreeBytes() : 0;
        int sc = (created == 12) && (free0 == free1);
        TraceLog(LOG_INFO, "BAKE cycles      created=%d free_before=%u free_after=%u delta=%d %s",
                 created, free0, free1, (int)free1 - (int)free0, sc? "PASS" : "FAIL");
        ok &= sc;
    }

    TraceLog(LOG_INFO, "BAKE_GATE %s", ok? "PASS" : "FAIL");
    return ok;
}
#endif

int main(void)
{
    InitWindow(W, H, "light2d probe");
    SetTargetFPS(0);

    PspLight2DTarget target = rlpspLoadLight2DTarget(LIGHT2D_DOWNSCALE);
    TraceLog(LOG_INFO, "LIGHT2D target ready=%d %dx%d downscale=%d format=%s fbo=%u tex=%u falloff=%u",
             target.ready, target.width, target.height, target.downscale,
             (target.format == 1)? "5650" : "8888",
             target.rt.id, target.rt.texture.id, target.falloff.id);

#ifdef LIGHT2D_FORCE_FALLBACK
    if (target.rt.id != 0)
    {
        // Exercise the fallback path on pspgu while keeping the loaded resource alive.
        target.ready = 0;
    }
    TraceLog(LOG_INFO, "LIGHT2D arm=FALLBACK forced ready=0");
#endif

    {
        extern unsigned int pspguVramFreeBytes(void) __attribute__((weak));
        unsigned int free0 = pspguVramFreeBytes? pspguVramFreeBytes() : 0;
        int created = 0;
        for (int i = 0; i < 12; i++)
        {
            PspLight2DTarget tmp = rlpspLoadLight2DTarget(LIGHT2D_DOWNSCALE);
            if (!tmp.ready || (tmp.rt.id == 0)) { created = -1; break; }
            rlpspUnloadLight2DTarget(&tmp);
            created++;
        }
        unsigned int free1 = pspguVramFreeBytes? pspguVramFreeBytes() : 0;
        TraceLog(LOG_INFO, "LIGHT2D cycles created=%d free_before=%u free_after=%u delta=%d",
                 created, free0, free1, (int)free1 - (int)free0);

        PspLight2DTarget big = rlpspLoadLight2DTarget(1);
        TraceLog(LOG_INFO, "LIGHT2D downscale1 ready=%d size=%dx%d", big.ready, big.width, big.height);
        rlpspUnloadLight2DTarget(&big);
    }

    int ok = 1;
#if defined(LIGHT2D_BAKE_PROBE) && !defined(LIGHT2D_FORCE_FALLBACK)
    if (target.ready) ok &= runBakeCases(&target);
#endif
#ifdef LIGHT2D_FORCE_FALLBACK
    ok &= caseFallback(&target);
#else
    if (!target.ready)
    {
        TraceLog(LOG_WARNING, "LIGHT2D target not ready; running fallback arm only");
        ok &= caseFallback(&target);
    }
    else
    {
        ok &= caseAmbient(&target);
        ok &= caseSingle(&target);
        ok &= caseOverlap(&target);
        ok &= caseCorner(&target);
        ok &= caseOrientation(&target);
        ok &= caseRestore(&target);
    }
#endif

    TraceLog(LOG_INFO, "LIGHT2D_GATE %s", ok? "PASS" : "FAIL");
    rlpspUnloadLight2DTarget(&target);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();

    return 0;
}
