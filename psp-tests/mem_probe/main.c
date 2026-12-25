/*
 * mem_probe - P11-S16 (sprint 153) allocator, arena and load-scope probe.
 *
 * Build: make                    PSP PRX (links libraylib built with PSP_ALLOC=0|1)
 *        make host ALLOC=1       host binary against the slab allocator
 *        make host ALLOC=0       host binary against the libc control wrappers
 *
 * Prints MEM_* lines and one MEM_PROBE_GATE PASS/FAIL line. Run with the library
 * built using the same GUARD setting when testing guard detection.
 */

#ifdef RLPSP_MEM_HOST_TEST
    #include <stdio.h>
    #include <string.h>
    #include <stdint.h>
    #include <time.h>
#else
    #include <pspkernel.h>
    #include <pspthreadman.h>
    #include <stdio.h>
    #include <string.h>
    #include <stdint.h>
    PSP_MODULE_INFO("mem_probe", 0, 1, 1);
    PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
#endif

#include "platforms/rlpsp_mem.h"

#ifndef PSP_ALLOC_GUARD
    #define PSP_ALLOC_GUARD 0
#endif

static int g_fail = 0;

static void check(int cond, const char *name)
{
    if (!cond)
    {
        g_fail++;
        printf("MEM FAIL %s\n", name);
    }
}

static unsigned long long now_us(void)
{
#ifdef RLPSP_MEM_HOST_TEST
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)(ts.tv_nsec / 1000);
#else
    return (unsigned long long)sceKernelGetSystemTimeWide();
#endif
}

static void test_sizes(void)
{
    static const size_t sizes[] = {
        1, 7, 8, 15, 16, 17, 31, 32, 33, 40, 41, 63, 64, 65, 100,
        127, 128, 129, 255, 256, 257, 511, 512, 513, 1000, 1023, 1024,
        1025, 2047, 2048, 4096, 4097, 8192, 16384
    };
    int mode = rlpspMemMode();
    int ok = 1, alignOk = 1;
    size_t minAlign = 64;
    for (unsigned int i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        unsigned char *p = (unsigned char *)rlpspMalloc(sizes[i]);
        if (p == NULL) { ok = 0; continue; }
        size_t a = 1;
        while ((((uintptr_t)p) % a) == 0 && a < 4096) a <<= 1;
        if (a < minAlign) minAlign = a;
        if (a < 8) alignOk = 0;
        if ((mode == 1) && (a < 16)) alignOk = 0;
        if ((mode == 0) && (a < 16)) alignOk = 0;   /* host/PSP newlib 8, host 16; report */
        memset(p, (int)(0x30u + (i & 0x3Fu)), sizes[i]);
        rlpspFree(p);
    }
    check(ok, "malloc all sizes non-null");
    printf("MEM sizes count=%u mode=%d min_align=%u align_ok=%d\n",
           (unsigned)(sizeof(sizes) / sizeof(sizes[0])), mode, (unsigned)minAlign, alignOk);
    if (mode == 1) check(alignOk, "slab malloc 16-byte alignment");
}

static void test_calloc(void)
{
    unsigned char *p = (unsigned char *)rlpspCalloc(37, 13);
    int zero = (p != NULL);
    if (p != NULL)
    {
        for (int i = 0; i < 37 * 13; i++) if (p[i] != 0) { zero = 0; break; }
        memset(p, 0xA5, 37 * 13);
        rlpspFree(p);
    }
    check(zero, "calloc zeroed");
    unsigned char *q = (unsigned char *)rlpspCalloc(0, 0);
    rlpspFree(q);
    check(rlpspCalloc((size_t)-1, 2) == NULL, "calloc overflow returns NULL");
    printf("MEM calloc zero=%d\n", zero);
}

static void test_realloc(void)
{
    int mode = rlpspMemMode();
    unsigned char *p = (unsigned char *)rlpspMalloc(100);
    check(p != NULL, "realloc initial");
    if (p == NULL) return;
    for (int i = 0; i < 100; i++) p[i] = (unsigned char)(i * 3 + 1);

    unsigned char *q = (unsigned char *)rlpspRealloc(p, 1000);
    int keep100 = (q != NULL);
    if (q != NULL)
    {
        for (int i = 0; i < 100; i++) if (q[i] != (unsigned char)(i * 3 + 1)) { keep100 = 0; break; }
        if (mode == 1) check((((uintptr_t)q) & 15u) == 0u, "realloc 16-aligned");
    }
    unsigned char *r = (q != NULL)? (unsigned char *)rlpspRealloc(q, 32) : NULL;
    int keep32 = (r != NULL);
    if (r != NULL)
    {
        for (int i = 0; i < 32; i++) if (r[i] != (unsigned char)(i * 3 + 1)) { keep32 = 0; break; }
        if (mode == 1) check((((uintptr_t)r) & 15u) == 0u, "realloc down 16-aligned");
    }
    unsigned char *z = (r != NULL)? (unsigned char *)rlpspRealloc(r, 0) : NULL;
    check(z == NULL, "realloc to zero frees and returns NULL");
    unsigned char *n = (unsigned char *)rlpspRealloc(NULL, 64);
    check(n != NULL, "realloc NULL allocates");
    if (n != NULL) { memset(n, 0x7E, 64); rlpspFree(n); }
    check(keep100 && keep32, "realloc preserves data");
    printf("MEM realloc keep100=%d keep32=%d mode=%d\n", keep100, keep32, mode);

    /* grow/shrink inside a size class repeatedly */
    unsigned char *s = (unsigned char *)rlpspMalloc(16);
    int spinOk = (s != NULL);
    if (s != NULL)
    {
        for (int i = 0; i < 16; i++) s[i] = (unsigned char)(i + 7);
        for (int nsz = 16; nsz <= 40; nsz++)
        {
            unsigned char *t = (unsigned char *)rlpspRealloc(s, (size_t)nsz);
            if (t == NULL) { spinOk = 0; break; }
            for (int i = 0; i < 16; i++) if (t[i] != (unsigned char)(i + 7)) spinOk = 0;
            s = t;
        }
        rlpspFree(s);
    }
    check(spinOk, "realloc grow within class");
    printf("MEM realloc_spin=%d\n", spinOk);
}

static void test_aligned(void)
{
    static const size_t aligns[] = { 16, 32, 64, 128, 256, 4096 };
    static const size_t sizes[] = { 1, 100, 2000 };
    int ok = 1;
    for (unsigned int a = 0; a < sizeof(aligns) / sizeof(aligns[0]); a++)
    {
        for (unsigned int s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++)
        {
            unsigned char *p = (unsigned char *)rlpspAllocAligned(sizes[s], aligns[a]);
            if ((p == NULL) || ((((uintptr_t)p) & (aligns[a] - 1u)) != 0u)) { ok = 0; continue; }
            memset(p, (int)(0x40u + s), sizes[s]);
            rlpspFree(p);
        }
    }
    check(ok, "aligned alloc alignment");
    unsigned char *bad = (unsigned char *)rlpspAllocAligned(32, 24);
    check(bad == NULL, "aligned non-power-of-two returns NULL");
    unsigned char *big = (unsigned char *)rlpspAllocAligned(32, 0x20000);
    check(big == NULL, "aligned >65535 alignment returns NULL");

    int mode = rlpspMemMode();
    int realign = 1;
    if (mode != 1) realign = -1;
    if (mode == 1)
    {
        unsigned char *p = (unsigned char *)rlpspAllocAligned(50, 64);
        check(p != NULL, "aligned realloc initial");
        if (p != NULL)
        {
            for (int i = 0; i < 50; i++) p[i] = (unsigned char)(i + 11);
            unsigned char *q = (unsigned char *)rlpspRealloc(p, 300);
            realign = (q != NULL) && ((((uintptr_t)q) & 63u) == 0u);
            if (realign) for (int i = 0; i < 50; i++) if (q[i] != (unsigned char)(i + 11)) realign = 0;
            if (q != NULL) rlpspFree(q);
            else rlpspFree(p);
        }
        check(realign, "aligned realloc preserves alignment");
    }
    printf("MEM aligned aligns=6 sizes=3 ok=%d realign=%d\n", ok, realign);
}

static void test_stats(void)
{
    RlpspMemStats before, after, mid;
    rlpspMemGetStats(&before);
    void *p[16];
    for (int i = 0; i < 16; i++) p[i] = rlpspMalloc((size_t)(i + 1) * 37u);
    rlpspMemGetStats(&mid);
    check(mid.allocs >= before.allocs + 16u, "stats allocs");
    check(mid.liveBlocks >= before.liveBlocks + 16u, "stats liveBlocks");
    check(mid.peakBlocks >= mid.liveBlocks, "stats peakBlocks");
    if (rlpspMemMode() == 1) check(mid.liveBytes >= before.liveBytes + 16u * 37u, "stats liveBytes");
    for (int i = 0; i < 16; i++) rlpspFree(p[i]);
    rlpspMemGetStats(&after);
    check(after.liveBlocks == before.liveBlocks, "stats liveBlocks after free");
    if (rlpspMemMode() == 1) check(after.liveBytes == before.liveBytes, "stats liveBytes after free");
    printf("MEM stats mode=%u allocs=%u frees=%u live=%u peak=%u liveBytes=%u peakBytes=%u slab=%u aligned=%u failures=%u\n",
           mid.mode, mid.allocs, mid.frees, mid.liveBlocks, mid.peakBlocks,
           (unsigned)mid.liveBytes, (unsigned)mid.peakBytes, (unsigned)mid.slabBytes,
           mid.alignedAllocs, mid.failures);
}

static void test_leak_cycles(void)
{
    RlpspMemStats before, after;
    rlpspMemGetStats(&before);
    for (int i = 0; i < 1000; i++)
    {
        size_t sz = (size_t)((i * 37) % 3000) + 1u;
        unsigned char *p = (unsigned char *)rlpspMalloc(sz);
        if (p == NULL) { g_fail++; printf("MEM FAIL cycle alloc %d\n", i); break; }
        p[0] = (unsigned char)i;
        p[sz - 1] = (unsigned char)(i >> 8);
        rlpspFree(p);
    }
    rlpspMemGetStats(&after);
    check(after.liveBlocks == before.liveBlocks, "1000 cycles liveBlocks unchanged");
    if (rlpspMemMode() == 1) check(after.liveBytes == before.liveBytes, "1000 cycles liveBytes unchanged");
    printf("MEM cycles n=1000 live=%u d_live=%d d_bytes=%d\n",
           after.liveBlocks, (int)(after.liveBlocks - before.liveBlocks),
           (int)(after.liveBytes - before.liveBytes));
}

static void test_guard(void)
{
#if PSP_ALLOC_GUARD
    if (rlpspMemMode() != 1)
    {
        printf("MEM guard enabled=1 mode=0 skipped\n");
        return;
    }
    RlpspMemStats before, after;
    rlpspMemGetStats(&before);
    unsigned char *p = (unsigned char *)rlpspMalloc(20);
    check(p != NULL, "guard alloc");
    if (p != NULL)
    {
        memset(p, 0x11, 20);
        p[20] ^= 0xFFu;     /* corrupt the canary right after the payload */
        rlpspFree(p);
    }
    rlpspMemGetStats(&after);
    check(after.guardFailures == before.guardFailures + 1u, "guard canary detected");
    printf("MEM guard enabled=1 failures=%u\n", after.guardFailures);
#else
    printf("MEM guard enabled=0 skipped\n");
#endif
}

static void test_arena(void)
{
    static unsigned char backing[4096] __attribute__((aligned(64)));
    RlpspArena a;
    memset(&a, 0, sizeof(a));
    check(rlpspArenaInit(&a, backing, sizeof(backing)) == 1, "arena init");
    check(rlpspArenaInit(NULL, backing, sizeof(backing)) == 0, "arena init null");
    check(rlpspArenaInit(&a, NULL, sizeof(backing)) == 0, "arena init no backing");

    unsigned char *p0 = (unsigned char *)rlpspArenaAlloc(&a, 100);
    unsigned char *p1 = (unsigned char *)rlpspArenaAllocAligned(&a, 200, 64);
    check(p0 == backing, "arena first alloc at base");
    check((p1 != NULL) && ((((uintptr_t)p1) & 63u) == 0u), "arena aligned 64");
    check(p0 < p1, "arena monotonic");
    size_t used = rlpspArenaUsed(&a);
    check(used >= 300u, "arena used");
    check(rlpspArenaPeak(&a) == used, "arena peak");
    unsigned char *ov = (unsigned char *)rlpspArenaAlloc(&a, 5000);
    check(ov == NULL && rlpspArenaOverflows(&a) == 1u, "arena overflow detected");
    unsigned char *bad = (unsigned char *)rlpspArenaAllocAligned(&a, 16, 3);
    check(bad == NULL && rlpspArenaOverflows(&a) == 2u, "arena bad align counted");
    rlpspArenaReset(&a);
    check(rlpspArenaUsed(&a) == 0u && rlpspArenaPeak(&a) == 0u, "arena reset clears used/peak");
    unsigned char *p2 = (unsigned char *)rlpspArenaAlloc(&a, 32);
    check(p2 == backing, "arena reset reuses base");
    printf("MEM arena used=%u peak=%u overflows=%u resets=%u\n",
           (unsigned)rlpspArenaUsed(&a), (unsigned)rlpspArenaPeak(&a),
           rlpspArenaOverflows(&a), a.resets);
}

static void test_load_arena(void)
{
    static unsigned char backing[512] __attribute__((aligned(64)));
    RlpspArena a;
    check(rlpspArenaInit(&a, backing, sizeof(backing)) == 1, "load arena init");
    RlpspMemStats before, after;
    rlpspMemGetStats(&before);
    rlpspMemSetLoadArena(&a);
    unsigned char *p = (unsigned char *)rlpspMemLoadAlloc(100, 64);
    check(p != NULL && rlpspMemIsArenaPtr(p) && ((((uintptr_t)p) & 63u) == 0u), "load alloc from arena");
    if (p != NULL) memset(p, 0x5C, 100);
    rlpspFree(p);   /* no-op inside the scope */
    rlpspMemGetStats(&after);
    check(after.arenaFrees == before.arenaFrees + 1u, "arena free counted");
    check(rlpspRealloc(p, 200) == NULL, "realloc of arena ptr rejected");
    rlpspMemSetLoadArena(NULL);
    rlpspArenaReset(&a);
    check(rlpspArenaUsed(&a) == 0u, "load arena reset");

    /* overflow falls back to the allocator and is frees normally */
    rlpspArenaInit(&a, backing, sizeof(backing));
    rlpspMemSetLoadArena(&a);
    unsigned char *big = (unsigned char *)rlpspMemLoadAlloc(600, 64);
    check(big != NULL && !rlpspMemIsArenaPtr(big) && rlpspArenaOverflows(&a) == 1u,
          "load arena overflow fallback");
    rlpspFree(big);
    rlpspMemSetLoadArena(NULL);
    rlpspArenaReset(&a);
    printf("MEM load_arena used=%u overflows=%u arenaFrees=%u\n",
           (unsigned)rlpspArenaUsed(&a), rlpspArenaOverflows(&a), after.arenaFrees);
}

#ifndef RLPSP_MEM_HOST_TEST
static volatile int g_threadDone = 0;
static int g_threadErr = 0;

static int mem_worker(SceSize args, void *argp)
{
    (void)args; (void)argp;
    for (int i = 0; i < 400; i++)
    {
        size_t sz = (size_t)(((i * 53) % 1800) + 1);
        unsigned char *p = (unsigned char *)rlpspMalloc(sz);
        if (p == NULL) { g_threadErr++; continue; }
        p[0] = (unsigned char)i;
        p[sz - 1] = (unsigned char)(i ^ 0x5A);
        if (((i & 3) == 0) && sz > 8)
        {
            unsigned char *q = (unsigned char *)rlpspRealloc(p, sz + 200u);
            if (q == NULL) { g_threadErr++; rlpspFree(p); continue; }
            p = q;
        }
        rlpspFree(p);
    }
    g_threadDone = 1;
    return 0;
}

static void test_threads(void)
{
    RlpspMemStats before, after;
    rlpspMemGetStats(&before);
    SceUID th = sceKernelCreateThread("mem_worker", mem_worker, 0x25, 0x4000, PSP_THREAD_ATTR_USER, NULL);
    check(th >= 0, "thread create");
    if (th >= 0)
    {
        g_threadDone = 0;
        check(sceKernelStartThread(th, 0, NULL) == 0, "thread start");
        for (int i = 0; i < 400; i++)
        {
            size_t sz = (size_t)(((i * 29) % 1500) + 1);
            unsigned char *p = (unsigned char *)rlpspMalloc(sz);
            if (p == NULL) { g_threadErr++; continue; }
            p[0] = (unsigned char)(i + 1);
            p[sz - 1] = (unsigned char)(i * 3);
            rlpspFree(p);
        }
        sceKernelWaitThreadEnd(th, NULL);
        sceKernelDeleteThread(th);
    }
    rlpspMemGetStats(&after);
    check(g_threadDone && g_threadErr == 0, "thread allocations");
    check(after.liveBlocks == before.liveBlocks, "thread liveBlocks stable");
    if (rlpspMemMode() == 1) check(after.liveBytes == before.liveBytes, "thread liveBytes stable");
    printf("MEM threads ok=%d err=%d live=%u\n", g_threadDone, g_threadErr, after.liveBlocks);
}
#endif

static void bench_alloc(void)
{
    unsigned long long t0 = now_us();
    for (int i = 0; i < 10000; i++)
    {
        void *p = rlpspMalloc((size_t)((i % 200) + 8));
        rlpspFree(p);
    }
    unsigned long long t1 = now_us();
    printf("MEM bench n=10000 alloc_free_us=%llu mode=%d\n", t1 - t0, rlpspMemMode());
}

int main(void)
{
    printf("MEM_PROBE start alloc=%d guard=%d\n", rlpspMemMode(), PSP_ALLOC_GUARD);
    test_sizes();
    test_calloc();
    test_realloc();
    test_aligned();
    test_leak_cycles();
    test_stats();
    test_guard();
    test_arena();
    test_load_arena();
#ifndef RLPSP_MEM_HOST_TEST
    test_threads();
#endif
    bench_alloc();
    printf("MEM_PROBE_GATE %s failures=%d mode=%d\n", g_fail ? "FAIL" : "PASS", g_fail, rlpspMemMode());
#ifndef RLPSP_MEM_HOST_TEST
    sceKernelSleepThread();
#endif
    return g_fail ? 1 : 0;
}
