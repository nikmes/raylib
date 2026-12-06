/*
 * heap_probe - sprint 057 (P11-S6): the real heap, the stack reserve and alignment.
 *
 * Prints one HEAP line at boot, one after InitWindow (which creates update_thread), and
 * one every 60 s in soak mode. Built with PSP_HEAP_KB unset (weak), 1024 or -256:
 *
 *   make PSP_HEAP_KB=            # weak default, the shipped behaviour
 *   make PSP_HEAP_KB=1024
 *   make PSP_HEAP_KB=-256        # all remaining minus 256 KB (verify on device)
 *
 * WRAP=1 links the sprint 052 counters (psp_regress): REGRESS reports alloc/frame and
 * friends; SELFTEST=1 injects one malloc+free per frame to prove the counter fires.
 * THREAD_TEST=1 creates a VFPU worker, reads its stack high-water, then attempts a
 * deliberately late create with most of the partition held and records the failure.
 */

#include <pspkernel.h>
#include <pspthreadman.h>
#include <psppower.h>
#include <pspsuspend.h>
#include <string.h>
#include <stdlib.h>
#include <malloc.h>

#include "raylib.h"

PSP_MODULE_INFO("heap_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#if defined(PSP_HEAP_KB)
    PSP_HEAP_SIZE_KB(PSP_HEAP_KB);
#endif

#ifndef SOAK_SECONDS
    #define SOAK_SECONDS 0
#endif
#ifndef THREAD_TEST
    #define THREAD_TEST 0
#endif
#ifndef SELFTEST
    #define SELFTEST 0
#endif
#ifndef VOLATILE_TEST
    #define VOLATILE_TEST 0
#endif
#ifndef ALIGN_TEST
    #define ALIGN_TEST 0
#endif
#ifndef DCACHE_TEST
    #define DCACHE_TEST 0
#endif

#ifdef AP_COUNTERS
    #include "psp_regress.h"
#endif

// libcglue's weak symbol; NULL when the executable declares no heap. The weak attribute
// keeps this reference weak too - a plain extern turns it into a strong undefined symbol
// and then _sbrk's own weak reference fails to resolve.
extern int sce_newlib_heap_kb_size __attribute__((weak));

static int ThreadCount(void)
{
    SceUID ids[64];
    int count = 0;
    if (sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread, ids, 64, &count) < 0) return -1;
    return count;
}

static void HeapMap(const char *tag)
{
    SceUID self = sceKernelGetThreadId();

    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    sceKernelReferThreadStatus(self, &info);

    int declared = (&sce_newlib_heap_kb_size != NULL)? sce_newlib_heap_kb_size : 0;

    if (&sce_newlib_heap_kb_size != NULL)
    {
        TraceLog(LOG_INFO, "HEAP %s declared=%d total=%d largest=%d mainStack=%d mainFree=%d threads=%d",
                 tag, declared, sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize(),
                 info.stackSize, sceKernelGetThreadStackFreeSize(self), ThreadCount());
    }
    else
    {
        TraceLog(LOG_INFO, "HEAP %s declared=weak total=%d largest=%d mainStack=%d mainFree=%d threads=%d",
                 tag, sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize(),
                 info.stackSize, sceKernelGetThreadStackFreeSize(self), ThreadCount());
    }
}

#if THREAD_TEST
static int VfpuWorker(SceSize args, void *argp)
{
    (void)args; (void)argp;

    // The attribute is the subject, not the math: one VFPU instruction proves the block is on.
    __asm__ volatile("vzero.q C000\n\tvone.q C010\n\tvadd.q C020, C000, C010\n" ::: "memory");

    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    sceKernelReferThreadStatus(sceKernelGetThreadId(), &info);

    TraceLog(LOG_INFO, "HEAP worker stackSize=%d stackFree=%d attr=0x%08X",
             info.stackSize, sceKernelGetThreadStackFreeSize(sceKernelGetThreadId()), (unsigned)info.attr);
    return 0;
}

static void ThreadTest(void)
{
    SceUID worker = sceKernelCreateThread("vfpu_worker", VfpuWorker, 0x20, 0x4000,
                                          PSP_THREAD_ATTR_VFPU | PSP_THREAD_ATTR_USER, NULL);
    TraceLog(LOG_INFO, "HEAP worker create=%d", worker);
    if (worker >= 0)
    {
        sceKernelStartThread(worker, 0, NULL);
        sceKernelWaitThreadEnd(worker, NULL);
        sceKernelDeleteThread(worker);
    }

    // Late creates: stacks come from the user partition, not the heap, so keep creating
    // 64 KB stacks until one fails and record free/largest at that moment. The heap is not
    // touched: the log showing megabytes of heap free while this fails is the point.
    SceUID held[32];
    int n = 0;
    for (; n < 32; n++)
    {
        SceUID t = sceKernelCreateThread("late_worker", VfpuWorker, 0x40, 0x10000,
                                         PSP_THREAD_ATTR_VFPU | PSP_THREAD_ATTR_USER, NULL);
        if (t < 0)
        {
            TraceLog(LOG_INFO, "HEAP latecreate result=0x%08X after=%d total=%d largest=%d",
                     (unsigned)t, n, sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize());
            break;
        }
        held[n] = t;
    }

    if (n == 32)
    {
        TraceLog(LOG_INFO, "HEAP latecreate result=ok after=32 total=%d largest=%d",
                 sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize());
    }

    for (int i = 0; i < n && i < 32; i++) sceKernelDeleteThread(held[i]);
}
#endif

#if VOLATILE_TEST
static void VolatileTest(void)
{
    void *ptr = NULL;
    int size = 0;
    int result = sceKernelVolatileMemLock(0, &ptr, &size);
    TraceLog(LOG_INFO, "HEAP volatile result=0x%08X size=%d addr=%p total=%d",
             (unsigned)result, size, ptr, sceKernelTotalFreeMemSize());
    if (result == 0)
    {
        volatile unsigned int *word = (volatile unsigned int *)ptr;
        word[0] = 0xA5A5A5A5u;
        TraceLog(LOG_INFO, "HEAP volatile writable=%d readback=0x%08X",
                 (word[0] == 0xA5A5A5A5u) ? 1 : 0, (unsigned)word[0]);
        int un = sceKernelVolatileMemUnlock(0);
        TraceLog(LOG_INFO, "HEAP volatile unlock=0x%08X", (unsigned)un);
    }
}
#endif

#if DCACHE_TEST
static unsigned char dcacheBuf[65536] __attribute__((aligned(64)));

static void DcacheTest(void)
{
    const int iterations = 1000;
    unsigned long long t0 = (unsigned long long)sceKernelGetSystemTimeWide();
    for (int i = 0; i < iterations; i++) sceKernelDcacheWritebackRange(dcacheBuf, sizeof(dcacheBuf));
    unsigned long long dt = (unsigned long long)sceKernelGetSystemTimeWide() - t0;
    TraceLog(LOG_INFO, "HEAP dcache range=65536 iterations=%d total_us=%llu per_call_us=%.2f",
             iterations, dt, (double)dt/iterations);
}
#endif

#if ALIGN_TEST
static void AlignTest(void)
{
    void *heap = malloc(64);
    void *aligned = memalign(64, 64);
    Image img = GenImageColor(64, 64, RED);

    TraceLog(LOG_INFO, "HEAP align malloc=%u memalign=%u image=%u (offset mod 64)",
             (unsigned)((unsigned int)(size_t)heap & 63u),
             (unsigned)((unsigned int)(size_t)aligned & 63u),
             (unsigned)((unsigned int)(size_t)img.data & 63u));

    free(heap);
    free(aligned);
    UnloadImage(img);
}
#endif

int main(void)
{
    HeapMap("boot");

    InitWindow(480, 272, "heap_probe");
    SetTargetFPS(60);

    HeapMap("window");

#if THREAD_TEST
    ThreadTest();
#endif
#if VOLATILE_TEST
    VolatileTest();
#endif
#if ALIGN_TEST
    AlignTest();
#endif
#if DCACHE_TEST
    DcacheTest();
#endif

#ifdef AP_COUNTERS
    PspRegressReset();
#endif

    int frames = 0;
    unsigned long long start = (unsigned long long)sceKernelGetSystemTimeWide();
    unsigned long long nextLog = 60000000ULL;    // 60 s

    for (;;)
    {
        if ((SOAK_SECONDS > 0) && ((sceKernelGetSystemTimeWide() - start) >= (unsigned long long)SOAK_SECONDS*1000000ULL))
        {
            break;
        }

        BeginDrawing();
            ClearBackground(BLACK);
            DrawRectangle(10, 10, 200, 80, RED);
            DrawCircle(300, 100, 40, BLUE);
            DrawText("heap probe", 20, 140, 20, WHITE);
#if SELFTEST
            // Mutation: GCC deletes a bare malloc/free pair, so touch the block through a
            // volatile pointer or the counter sees nothing (the sprint 055 lesson).
            void * volatile probe = malloc(64);
            if (probe != NULL) { memset((void *)probe, 0x5A, 64); free((void *)probe); }
#endif
        EndDrawing();
        frames++;

        // Keep the idle timers from turning the display off mid-soak.
        if ((frames % 60) == 0) scePowerTick(PSP_POWER_TICK_ALL);

        if (SOAK_SECONDS > 0)
        {
            unsigned long long elapsed = (unsigned long long)sceKernelGetSystemTimeWide() - start;
            if (elapsed >= nextLog)
            {
                HeapMap("soak");
                TraceLog(LOG_INFO, "POWER online=%d charging=%d battery=%d%%",
                         scePowerIsPowerOnline(), scePowerIsBatteryCharging(), scePowerGetBatteryLifePercent());
                nextLog += 60000000ULL;
            }
            if (frames == 300) HeapMap("frame300");
        }
        else if (frames == 300) break;
    }

#ifdef AP_COUNTERS
    PspRegressDump("HEAP", frames);
#endif

    TraceLog(LOG_INFO, "DONE frames=%d", frames);
    CloseWindow();
    sceKernelSleepThread();
    return 0;
}
