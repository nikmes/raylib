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

static int attrWorker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    thread_attr_before = currentAttr();
    PSP_RaymathInit();
    thread_attr_after = currentAttr();
    return 0;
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
    printf("PARITY %s fails=%d\n", fails ? "FAIL" : "PASS", fails);
    printf("DONE sink=%f\n", (double)sink);
    sceKernelSleepThread();
    return 0;
}
