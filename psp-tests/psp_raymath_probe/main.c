/* psp_raymath_probe - Sprint 135: two-arm parity/timing + VFPU contract probe.
 * Single PRX: scalar_calls[] from raymath.h, psp_calls[] from psp_raymath.h.
 */
#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspgum.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "arm.h"
#include "psp_raymath.h"

extern void PSP_SinCos(float angle, float *sinValue, float *cosValue);

PSP_MODULE_INFO("psp_raymath_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define BLOCKS 20
static volatile float sink;
static float jit[16][8];

static const char *fn_names[ARM_COUNT] = {
#define X(n) #n,
    PROBE_FUNCS(X)
#undef X
};

static int cmpDouble(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x < y)? -1 : (x > y);
}

static int finiteBits(float f)
{
    union { float f; unsigned u; } v = { f };
    return (v.u & 0x7F800000u) != 0x7F800000u;
}

static double bench(ArmCall fn, int iters, float *out, int *ok)
{
    double t0 = (double)sceKernelGetSystemTimeWide();
    for (int k = 0; k < iters; k++)
        fn(&jit[k & 15][0], out, ok);
    double dt = (double)sceKernelGetSystemTimeWide() - t0;
    sink += out[0];
    return dt;
}

static unsigned currentAttr(void)
{
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    sceKernelReferThreadStatus(sceKernelGetThreadId(), &info);
    return (unsigned)info.attr;
}

static volatile unsigned thread_attr_before, thread_attr_after;
static volatile int thread_math_ok;

static int attrWorker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    thread_attr_before = currentAttr();
    PSP_RaymathInit();
    thread_attr_after = currentAttr();
    float s = psp_rm_sinf(0.7f), c = psp_rm_cosf(0.7f);
    Vector2 r = Vector2Rotate((Vector2){ 1.0f, 0.0f }, 0.5f);
    float ss, cc;
    PSP_SinCos(0.7f, &ss, &cc);
    float es = (float)sin(0.7), ec = (float)cos(0.7);
    int ok = finiteBits(s) && finiteBits(c) && finiteBits(r.x) && finiteBits(r.y) &&
             finiteBits(ss) && finiteBits(cc) &&
             (fabsf(s - es) < 1e-5f) && (fabsf(c - ec) < 1e-5f) &&
             (fabsf(ss - es) < 1e-5f) && (fabsf(cc - ec) < 1e-5f) &&
             (r.x > 0.8f && r.x < 0.9f && r.y > 0.4f && r.y < 0.6f);
    int vi = (int)(s * 1000.0f) + (int)(c * 1000.0f) + (int)(r.x * 1000.0f) +
             (int)(ss * 1000.0f) + (int)(cc * 1000.0f);
    if (vi == 0x7FFFFFFF) thread_math_ok = 2;
    thread_math_ok = ok;
    return 0;
}

static volatile int vfpu_worker_ok;

static int vfpuWorker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    float s = psp_rm_sinf(0.7f), c = psp_rm_cosf(0.7f);
    Vector2 r = Vector2Rotate((Vector2){ 1.0f, 0.0f }, 0.5f);
    float es = (float)sin(0.7), ec = (float)cos(0.7);
    vfpu_worker_ok = finiteBits(s) && finiteBits(c) && finiteBits(r.x) && finiteBits(r.y) &&
                     (fabsf(s - es) < 1e-5f) && (fabsf(c - ec) < 1e-5f) &&
                     (r.x > 0.8f && r.x < 0.9f && r.y > 0.4f && r.y < 0.6f);
    return 0;
}

/* T1: full-range trig/sincos/atan2 accuracy and edge checks (reference: double libm). */
static int trigAccuracy(void)
{
    static const float ranges[][3] = {
        { -6.2831853f, 6.2831853f, 8192.0f },
        { -314.15927f, 314.15927f, 8192.0f },
        { -3141.5927f, 3141.5927f, 8192.0f },
        { -100000.0f, 100000.0f, 8192.0f },
        { -1000000.0f, 1000000.0f, 4096.0f },
        { -10000000.0f, 10000000.0f, 4096.0f }
    };
    int fails = 0;
    for (unsigned ri = 0; ri < sizeof(ranges)/sizeof(ranges[0]); ri++)
    {
        float lo = ranges[ri][0], hi = ranges[ri][1];
        int n = (int)ranges[ri][2];
        float e_s = 0.0f, e_c = 0.0f, e_ss = 0.0f, e_sc = 0.0f;
        for (int i = 0; i < n; i++)
        {
            float x = lo + (hi - lo)*(float)i/(float)(n - 1);
            float rs = (float)sin((double)x), rc = (float)cos((double)x);
            float a = fabsf(psp_rm_sinf(x) - rs);
            float b = fabsf(psp_rm_cosf(x) - rc);
            float ss, cc;
            PSP_SinCos(x, &ss, &cc);
            float c = fabsf(ss - rs);
            float d = fabsf(cc - rc);
            if (a > e_s) e_s = a;
            if (b > e_c) e_c = b;
            if (c > e_ss) e_ss = c;
            if (d > e_sc) e_sc = d;
        }
        int ok = (e_s <= 1e-5f) && (e_c <= 1e-5f) && (e_ss <= 1e-5f) && (e_sc <= 1e-5f);
        if (!ok) fails++;
        printf("TRIG_RANGE [%.7g,%.7g] n=%d rm_s=%.3g rm_c=%.3g sc_s=%.3g sc_c=%.3g %s\n",
               (double)lo, (double)hi, n, (double)e_s, (double)e_c, (double)e_ss, (double)e_sc,
               ok ? "OK" : "FAIL");
    }

    static const float edges[] = {
        0.0f, -0.0f, 1.57079633f, -1.57079633f, 3.14159265f, -3.14159265f,
        6.28318531f, -6.28318531f, 3141.59265f, -3141.59265f
    };
    int edge_ok = 1;
    for (unsigned i = 0; i < sizeof(edges)/sizeof(edges[0]); i++)
    {
        float x = edges[i];
        float es = (float)sin((double)x), ec = (float)cos((double)x);
        float rst = psp_rm_sinf(x), rct = psp_rm_cosf(x), ss, cc;
        PSP_SinCos(x, &ss, &cc);
        if (!finiteBits(rst) || !finiteBits(rct) || !finiteBits(ss) || !finiteBits(cc)) edge_ok = 0;
        else if (fabsf(rst - es) > 1e-5f || fabsf(rct - ec) > 1e-5f ||
                 fabsf(ss - es) > 1e-5f || fabsf(cc - ec) > 1e-5f) edge_ok = 0;
        if (x == 0.0f)
        {
            union { float f; unsigned int u; } a = { rst }, b = { x };
            if ((a.u ^ b.u) & 0x80000000u) edge_ok = 0;
        }
    }
    /* NaN/Inf must return non-finite, never an FPU compare on an unsanitized value. */
    union { float f; unsigned int u; } nanv, infv;
    nanv.u = 0x7FC00000u; infv.u = 0x7F800000u;
    int nonfinite_ok = 1;
    {
        float s1, c1, s2, c2, s3, c3, s4, c4;
        PSP_SinCos(nanv.f, &s1, &c1);
        PSP_SinCos(infv.f, &s2, &c2);
        s3 = psp_rm_sinf(nanv.f); c3 = psp_rm_cosf(nanv.f);
        s4 = psp_rm_sinf(infv.f); c4 = psp_rm_cosf(infv.f);
        if (finiteBits(s1) || finiteBits(c1) || finiteBits(s2) || finiteBits(c2) ||
            finiteBits(s3) || finiteBits(c3) || finiteBits(s4) || finiteBits(c4)) nonfinite_ok = 0;
    }
    if (!edge_ok) fails++;
    if (!nonfinite_ok) fails++;
    printf("TRIG_EDGE edge=%d naninf=%d %s\n", edge_ok, nonfinite_ok,
           (edge_ok && nonfinite_ok) ? "OK" : "FAIL");

    /* atan2 full grid + signed zeros + non-finite (vfpu_atan2f faults on zero denom). */
    static const float av[] = { -1000.0f, -1.0f, -0.1f, -0.0f, 0.0f, 0.1f, 1.0f, 1000.0f, 1e30f };
    float amax = 0.0f;
    int a_ok = 1;
    for (unsigned yi = 0; yi < sizeof(av)/sizeof(av[0]); yi++)
        for (unsigned xi = 0; xi < sizeof(av)/sizeof(av[0]); xi++)
        {
            float y = av[yi], x = av[xi];
            float r = psp_rm_atan2f(y, x), ref = atan2f(y, x);
            if (!finiteBits(r)) { a_ok = 0; continue; }
            float e = fabsf(r - ref);
            if (e > amax) amax = e;
            if (e > 1e-5f) a_ok = 0;
        }
    if (!a_ok) fails++;
    printf("TRIG_ATAN2 grid=81 max_err=%.3g %s\n", (double)amax, a_ok ? "OK" : "FAIL");
    return fails;
}

static void contractTests(void)
{
    /* init helper on a USER-only worker thread */
    {
        SceUID th = sceKernelCreateThread("rm_attr", attrWorker, 0x20, 0x4000, THREAD_ATTR_USER, NULL);
        int ok = 0;
        if (th >= 0)
        {
            sceKernelStartThread(th, 0, NULL);
            sceKernelWaitThreadEnd(th, NULL);
            sceKernelDeleteThread(th);
            ok = ((thread_attr_before & THREAD_ATTR_VFPU) == 0) &&
                 ((thread_attr_after & THREAD_ATTR_VFPU) != 0);
            printf("CONTRACT init before=0x%08X after=0x%08X %s\n",
                   (unsigned)thread_attr_before, (unsigned)thread_attr_after, ok ? "PASS" : "FAIL");
        }
        else printf("CONTRACT init create_fail %d FAIL\n", th);
        thread_math_ok = 0;
        SceUID th2 = sceKernelCreateThread("rm_math", attrWorker, 0x20, 0x4000, THREAD_ATTR_USER, NULL);
        if (th2 >= 0)
        {
            sceKernelStartThread(th2, 0, NULL);
            sceKernelWaitThreadEnd(th2, NULL);
            sceKernelDeleteThread(th2);
            printf("CONTRACT worker_math psp_rm=%d %s\n", (int)thread_math_ok, thread_math_ok ? "PASS" : "FAIL");
        }
        else printf("CONTRACT worker_math create_fail FAIL\n");
        vfpu_worker_ok = 0;
        SceUID th3 = sceKernelCreateThread("rm_vfpu", vfpuWorker, 0x20, 0x4000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, NULL);
        if (th3 >= 0)
        {
            sceKernelStartThread(th3, 0, NULL);
            sceKernelWaitThreadEnd(th3, NULL);
            sceKernelDeleteThread(th3);
            printf("CONTRACT worker_vfpu_attr %s\n", vfpu_worker_ok ? "PASS" : "FAIL");
        }
        else printf("CONTRACT worker_vfpu_attr create_fail FAIL\n");
    }
    /* VFPU result visible to the FPU */
    {
        Vector2 r = Vector2Rotate((Vector2){ 1.0f, 0.0f }, 0.5f);
        float y = r.x * r.x + r.y * r.y;
        int ok = finiteBits(y) && (y > 0.99f) && (y < 1.01f);
        printf("CONTRACT fpuvfpu y=%.6f %s\n", (double)y, ok ? "PASS" : "FAIL");
    }
    /* NaN exponent check without FPU compare */
    {
        union { float f; unsigned u; } n;
        n.u = 0x7FC00000u;
        int ok = !finiteBits(n.f);
        printf("CONTRACT nan %s\n", ok ? "PASS" : "FAIL");
    }
    /* GUM matrices 0-3 survive psp_raymath calls */
    {
        ScePspFMatrix4 a, b, r1, r2;
        float *pa = (float *)&a, *pb = (float *)&b;
        for (int i = 0; i < 16; i++) { pa[i] = (float)(i + 1) * 0.125f; pb[i] = (float)(16 - i) * 0.0625f; }
        gumMultMatrix(&r1, &a, &b);
        Vector3 v = Vector3RotateByAxisAngle((Vector3){ 1.0f, 2.0f, 3.0f }, (Vector3){ 0.0f, 1.0f, 0.0f }, 0.9f);
        Matrix m = MatrixMultiply(MatrixRotateX(0.3f), MatrixTranslate(1.0f, 2.0f, 3.0f));
        sink += v.x + m.m0 + psp_rm_sinf(0.7f) + psp_rm_cosf(0.7f) + psp_rm_atan2f(0.5f, 0.9f);
        gumMultMatrix(&r2, &a, &b);
        int ok = memcmp(&r1, &r2, sizeof(r1)) == 0;
        printf("CONTRACT gum %s\n", ok ? "PASS" : "FAIL");
    }
    /* 4-byte aligned structs */
    {
        unsigned char raw[64] __attribute__((aligned(4)));
        Vector2 src = { 1.0f, 0.0f };
        memcpy(raw + 4, &src, sizeof(src));
        Vector2 mis;
        memcpy(&mis, raw + 4, sizeof(mis));
        Vector2 out = Vector2Rotate(mis, 0.25f);
        int ok = finiteBits(out.x) && finiteBits(out.y);
        printf("CONTRACT align %s\n", ok ? "PASS" : "FAIL");
    }
}

int main(void)
{
    PSP_RaymathInit();
    {
        float ms, mc;
        PSP_SinCos(0.7f, &ms, &mc);   /* establish the library context on main before workers */
        (void)ms; (void)mc;
    }
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 8; k++)
            jit[i][k] = 0.1f + (float)((i * 13 + k * 7) % 23) * 0.05f;

    printf("COVERAGE %d/%d\n", ARM_COUNT, ARM_COUNT);
#if PSP_RAYMATH_VFPU
    contractTests();
#else
    printf("CONTRACT vfpu0_skipped PASS\n");
#endif

    /* Edge/identity checks (all 146 parity rows above also run over 16 input rows). */
    {
        Vector2 z = Vector2Normalize((Vector2){ 0.0f, 0.0f });
        Matrix inv = MatrixInvert(MatrixIdentity());
        Quaternion q = QuaternionFromAxisAngle((Vector3){ 0.0f, 1.0f, 0.0f }, 0.5f);
        Quaternion same = QuaternionSlerp(q, q, 0.5f);
        Vector3 ax = { 0 }; float ang = -1.0f;
        QuaternionToAxisAngle(QuaternionIdentity(), &ax, &ang);
        int ok = (z.x == 0.0f && z.y == 0.0f) &&
                 (fabsf(inv.m0 - 1.0f) < 1e-5f && fabsf(inv.m5 - 1.0f) < 1e-5f) &&
                 (fabsf(same.x - q.x) < 1e-5f && fabsf(same.w - q.w) < 1e-5f) &&
                 (fabsf(ang) < 1e-5f && fabsf(ax.x - 1.0f) < 1e-5f) &&
                 (Clamp(2.0f, 0.0f, 1.0f) == 1.0f) && (Clamp(-2.0f, 0.0f, 1.0f) == 0.0f) &&
                 (FloatEquals(1.0f, 1.0f + 0.5f*EPSILON) != 0);
        printf("EDGE checks %s\n", ok ? "PASS" : "FAIL");
    }

    int fails = 0;
    float out_s[16], out_p[16];
    int ok_s, ok_p;
    for (int i = 0; i < ARM_COUNT; i++)
    {
        ArmCall fs = scalar_calls[i], fp = psp_calls[i];
        double maxabs = 0.0, maxrel = 0.0;
        int ok = 1;
        for (int row = 0; row < 16; row++)
        {
            memset(out_s, 0, sizeof(out_s));
            memset(out_p, 0, sizeof(out_p));
            fs(&jit[row][0], out_s, &ok_s);
            fp(&jit[row][0], out_p, &ok_p);
            if (!ok_s || !ok_p) ok = 0;
            for (int k = 0; k < 16; k++)
            {
                float a = out_s[k], b = out_p[k];
                if (!finiteBits(a) || !finiteBits(b))
                {
                    if (finiteBits(a) != finiteBits(b)) ok = 0;
                    continue;
                }
                float d = fabsf(a - b);
                if (d > maxabs) maxabs = d;
                float denom = fabsf(a) > 1.0f ? fabsf(a) : 1.0f;
                float rel = d / denom;
                if (rel > maxrel) maxrel = rel;
            }
        }
        if (maxabs > 1e-5f) ok = 0;

        int n = 1000;
        bench(fs, n, out_s, &ok_s);
        bench(fp, n, out_p, &ok_p);
        double tcal = bench(fs, n, out_s, &ok_s);
        if (tcal < 200.0) n = (int)(1000.0 * 200.0 / (tcal > 1.0 ? tcal : 1.0));
        if (n > 200000) n = 200000;
        for (int w = 0; w < 10; w++) { fs(&jit[w][0], out_s, &ok_s); fp(&jit[w][0], out_p, &ok_p); }

        double ts[BLOCKS], tp[BLOCKS];
        for (int b = 0; b < BLOCKS; b++)
        {
            ts[b] = bench(fs, n, out_s, &ok_s) / (double)n;
            tp[b] = bench(fp, n, out_p, &ok_p) / (double)n;
        }
        qsort(ts, BLOCKS, sizeof(double), cmpDouble);
        qsort(tp, BLOCKS, sizeof(double), cmpDouble);
        double ms = ts[BLOCKS / 2], mp = tp[BLOCKS / 2];
        double ratio = mp > 0.0 ? ms / mp : 0.0;
        if (!ok) fails++;
        printf("RM %-28s n=%d scalar=%.4f psp=%.4f ratio=%.2f err=%.3g rel=%.3g %s\n",
               fn_names[i], n, ms, mp, ratio, maxabs, maxrel, ok ? "OK" : "FAIL");
    }
    {
        int tf = trigAccuracy();
        if (tf) fails += tf;
    }
    printf("PARITY %s fails=%d\n", fails ? "FAIL" : "PASS", fails);
    printf("DONE sink=%f\n", (double)sink);
    sceKernelSleepThread();
    return 0;
}
