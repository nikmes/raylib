/*
 * audio_convert_probe - P9-S10 (Sprint 143) parity gate for the PSP audio adapter's
 * exact integer float32 -> S16 converter (src/platforms/raudio_meaudio_conv.h).
 *
 * Checks:
 *   - converter vs the documented float rule (NaN->0, clamp |v|<=1, lrintf(v*32767)
 *     round-to-nearest-even) over edges, random bit patterns and sweeps;
 *   - call-site formulas old (clamp+lrintf) vs new integer converter:
 *     direct f32 stereo, mono average 0.5*(L+R), mixed-tap S16->f32->*0.9->S16,
 *     stream processor S16->f32->*0.5->S16;
 *   - throughput of old vs new conversions (1,000,000 samples).
 *
 * Build: make            (PSP PRX)
 *        make host       (host binary via cc, -DRAUDIO_CONV_HOST_TEST)
 */

#ifdef RAUDIO_CONV_HOST_TEST
    #include <stdint.h>
    #include <stdio.h>
    #include <stdlib.h>
    #include <string.h>
    #include <math.h>
    #include <time.h>
#else
    #include <pspkernel.h>
    #include <stdint.h>
    #include <stdio.h>
    #include <string.h>
    #include <math.h>
    PSP_MODULE_INFO("audio_convert_probe", 0, 1, 1);
    PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
#endif

#include "platforms/raudio_meaudio_conv.h"

static int failures = 0;

#ifdef RAUDIO_CONV_HOST_TEST
    #define RANDOM_COUNT 5000000u
    #define SWEEP_STEP   1021u
    #define BENCH_COUNT  1000000u
#else
    #define RANDOM_COUNT 300000u
    #define SWEEP_STEP   8191u
    #define BENCH_COUNT  1000000u
#endif

static int16_t ref_rule(float v)
{
    if (v != v) return 0;
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)lrintf(v * 32767.0f);
}

static int16_t old_conv(float v)
{
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)lrintf(v * 32767.0f);
}

static float bits_to_float(uint32_t u)
{
    union { float f; uint32_t u; } x;
    x.u = u;
    return x.f;
}

static uint32_t float_to_bits(float f)
{
    union { float f; uint32_t u; } x;
    x.f = f;
    return x.u;
}

static uint32_t fnv1a_u16(uint32_t h, int16_t v)
{
    h ^= (uint16_t)v;
    h *= 16777619u;
    return h;
}

static unsigned int now_us(void)
{
#ifdef RAUDIO_CONV_HOST_TEST
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned int)(ts.tv_sec*1000000u + ts.tv_nsec/1000u);
#else
    return (unsigned int)sceKernelGetSystemTimeLow();
#endif
}

static void check_one(uint32_t bits, const char *tag)
{
    float v = bits_to_float(bits);
    int16_t want = ref_rule(v);
    int16_t got = raudioMeF32BitsToS16(bits);
    if (got != want) {
        if (failures < 12)
            printf("MISMATCH %s bits=%08x got=%d want=%d\n", tag, (unsigned)bits, (int)got, (int)want);
        failures++;
    }
}

static void test_converter(void)
{
    static const uint32_t edges[] = {
        0x00000000u, 0x80000000u, 0x3F800000u, 0xBF800000u,
        0x3F000000u, 0xBF000000u, 0x3F7FFFFFu, 0x3F800001u,
        0x40000000u, 0xC0000000u, 0x7F800000u, 0xFF800000u,
        0x7FC00000u, 0xFFC00000u, 0x7F800001u, 0x7FFFFFFFu,
        0x00000001u, 0x80000001u, 0x007FFFFFu, 0x807FFFFFu,
        0x00800000u, 0x80800000u, 0x3EFFFFFFu, 0xBEFFFFFFu,
        0x3F000001u, 0xBF000001u, 0x4B000000u, 0xCB000000u,
        0x3F7FF000u, 0x3F7FF800u, 0x3F7FFC00u, 0x3F7FFE00u,
        0x3F7FFF00u, 0x3F7FFF80u, 0xBF7FF000u, 0xBF7FFF80u,
        0x33000000u, 0xB3000000u, 0x38000000u, 0xB8000000u
    };
    size_t n = sizeof(edges) / sizeof(edges[0]);
    for (size_t i = 0; i < n; i++) check_one(edges[i], "edge");

    /* Threshold neighbourhoods: n/32767 and half-way points. */
    for (int k = -32767; k <= 32767; k += 37) {
        float base = (float)k / 32767.0f;
        check_one(float_to_bits(base), "thr");
        check_one(float_to_bits(base * 0.5f), "half");
        check_one(float_to_bits(base + 0.5f/32767.0f), "thr+");
        check_one(float_to_bits(base - 0.5f/32767.0f), "thr-");
    }

    /* Structured sweep over exponents/fractions, both signs. */
    uint32_t sweepCount = 0;
    for (uint32_t exp = 1; exp <= 127; exp++) {
        for (uint32_t frac = 0; frac < (1u << 23); frac += SWEEP_STEP) {
            uint32_t b = (exp << 23) | frac;
            uint32_t nb = b | 0x80000000u;
            check_one(b, "sweep");
            check_one(nb, "sweep-");
            sweepCount += 2;
        }
    }

    /* Pseudo-random patterns. */
    uint32_t state = 0x12345678u;
    for (uint32_t i = 0; i < RANDOM_COUNT; i++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        check_one(state, "rand");
    }

    printf("CONV edges=%u sweep=%u random=%u mismatches=%d %s\n",
           (unsigned)n, (unsigned)sweepCount, (unsigned)RANDOM_COUNT, failures,
           failures ? "FAIL" : "PASS");
}

static void test_formulas(void)
{
    enum { N = 4096 };
    static float left[N], right[N];
    uint32_t state = 0x9E3779B9u;

    for (int i = 0; i < N; i++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        /* finite values across [-1.5, 1.5] from random bits with exponent range */
        uint32_t e = 110u + (state % 17u);          /* 2^-17 .. 2^0 */
        uint32_t f = state & 0x7FFFFFu;
        uint32_t b = (e << 23) | f;
        float v = bits_to_float(b);
        if (state & 0x80000000u) v = -v;
        left[i] = v;
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        right[i] = bits_to_float((((110u + (state % 17u)) << 23) | (state & 0x7FFFFFu)))
                   * ((state & 0x80000000u) ? -1.0f : 1.0f);
    }

    int bad_direct = 0, bad_mono = 0, bad_mixed = 0, bad_proc = 0;
    uint32_t h_old = 2166136261u, h_new = 2166136261u;

    for (int i = 0; i < N; i++) {
        int16_t o = old_conv(left[i]), nw = raudioMeF32ToS16(left[i]);
        if (o != nw) bad_direct++;
        h_old = fnv1a_u16(h_old, o); h_new = fnv1a_u16(h_new, nw);

        float avg = 0.5f * (left[i] + right[i]);
        if (old_conv(avg) != raudioMeF32ToS16(avg)) bad_mono++;

        int16_t sL = (int16_t)((int)(state & 0xFFFFu) - 32768);
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        int16_t sR = (int16_t)((int)(state & 0xFFFFu) - 32768);
        float fl = (float)sL / 32768.0f;
        float fr = (float)sR / 32768.0f;
        float mx = fl * 0.9f, my = fr * 0.9f;
        if (old_conv(mx) != raudioMeF32ToS16(mx) || old_conv(my) != raudioMeF32ToS16(my)) bad_mixed++;
        float px = fl * 0.5f, py = fr * 0.5f;
        if (old_conv(px) != raudioMeF32ToS16(px) || old_conv(py) != raudioMeF32ToS16(py)) bad_proc++;
    }

    printf("FORMULA direct=%d mono=%d mixed=%d proc=%d old=%08x new=%08x %s\n",
           bad_direct, bad_mono, bad_mixed, bad_proc,
           (unsigned)h_old, (unsigned)h_new,
           (bad_direct || bad_mono || bad_mixed || bad_proc || (h_old != h_new)) ? "FAIL" : "PASS");
    failures += bad_direct + bad_mono + bad_mixed + bad_proc + (h_old != h_new);
}

static void test_nan_inf_device(void)
{
    float nanv = bits_to_float(0x7FC00000u);
    float infv = bits_to_float(0x7F800000u);
    float ninfv = bits_to_float(0xFF800000u);
    /* old_conv(NaN) is not called: lrintf(NaN) takes an FPU exception (IUV) on PSP
     * (observed at trunc.w.s in the first device run); the integer path returns 0. */
    printf("EDGE nan new=%d rule=%d old=trap | inf old=%d new=%d | -inf old=%d new=%d\n",
           (int)raudioMeF32ToS16(nanv), (int)ref_rule(nanv),
           (int)old_conv(infv), (int)raudioMeF32ToS16(infv),
           (int)old_conv(ninfv), (int)raudioMeF32ToS16(ninfv));
}

static void bench_converters(void)
{
    float vals[256];
    uint32_t state = 0xDEADBEEFu;
    for (int i = 0; i < 256; i++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        vals[i] = bits_to_float((0x3F000000u | (state & 0x007FFFFFu)) |
                                ((state & 0x80000000u) ? 0x80000000u : 0u));
    }
    volatile int32_t accOld = 0, accNew = 0;
    unsigned int t0 = now_us();
    for (uint32_t i = 0; i < BENCH_COUNT; i++) accOld += old_conv(vals[i & 255u]);
    unsigned int t1 = now_us();
    for (uint32_t i = 0; i < BENCH_COUNT; i++) accNew += raudioMeF32ToS16(vals[i & 255u]);
    unsigned int t2 = now_us();
    printf("BENCH n=%u old_us=%u new_us=%u accOld=%d accNew=%d\n",
           (unsigned)BENCH_COUNT, t1 - t0, t2 - t1, (int)accOld, (int)accNew);
}

int main(void)
{
    printf("AUDIO_CONVERT_PROBE start\n");
    test_converter();
    test_nan_inf_device();
    test_formulas();
    bench_converters();
    printf("AUDIO_CONVERT_GATE %s failures=%d\n", failures ? "FAIL" : "PASS", failures);
#ifndef RAUDIO_CONV_HOST_TEST
    sceKernelSleepThread();
#endif
    return failures ? 1 : 0;
}
