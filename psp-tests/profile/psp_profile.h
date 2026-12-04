/*
 * psp_profile - per-zone CPU time for a PSP frame, without double arithmetic.
 *
 * Zones are opened and closed around the parts of the loop we argue about: the one-shot
 * load block, the game update, and BeginDrawing()..EndDrawing(). The frame zone runs from
 * PSP_PROF_FRAME_START() to PSP_PROF_FRAME_END(), so the residual (frame - update - draw)
 * is what the swap, the present and the loop's own bookkeeping cost.
 *
 * PSP_PROFILE=0 compiles every call out: the macros expand to nothing, so the timing
 * build's overhead is zero by construction rather than "small". PSP_PROFILE=1 is the
 * measurement build; the instrumentation cost is the difference between the two, and the
 * sprint rejects a harness above 0.05 ms/frame.
 *
 * Time comes from sceKernelGetSystemTimeWide() (microseconds) and stays integer. GetTime()
 * returns double and is one of the things this phase removes; it must not appear here.
 */

#ifndef PSP_PROFILE_H
#define PSP_PROFILE_H

#ifndef PSP_PROFILE
#define PSP_PROFILE 0
#endif

enum { PSP_ZONE_UPDATE, PSP_ZONE_DRAW, PSP_ZONE_COUNT };

// Zone timing and the frame total. Call pairs must nest; PspProfileEnd() without a
// matching begin is a no-op rather than a wrong number.
void PspProfileBegin(int zone);
void PspProfileEnd(int zone);
void PspProfileFrameStart(void);
void PspProfileFrameEnd(void);

// Raw clock, for one-shot durations the caller brackets itself (the load block).
unsigned long long PspProfileNow(void);

// One-shot durations (the load block) are recorded by hand: no median over one sample.
void PspProfileLoad(const char *name, unsigned long long microseconds);

// Median, p95, min and max per zone, plus the residual against the frame total.
// Integer formatting only, so a PROFILE line does not disturb the double counters.
void PspProfileDump(const char *tag);

#if PSP_PROFILE
    #define PSP_PROF_BEGIN(z)        PspProfileBegin(z)
    #define PSP_PROF_END(z)          PspProfileEnd(z)
    #define PSP_PROF_FRAME_START()   PspProfileFrameStart()
    #define PSP_PROF_FRAME_END()     PspProfileFrameEnd()
    #define PSP_PROF_LOAD(name, us)  PspProfileLoad((name), (us))
    #define PSP_PROF_DUMP(tag)       PspProfileDump(tag)
    #define PSP_PROF_T0()            PspProfileNow()
    #define PSP_PROF_SINCE(t0)       ((long long)(PspProfileNow() - (t0)))
#else
    #define PSP_PROF_BEGIN(z)        ((void)0)
    #define PSP_PROF_END(z)          ((void)0)
    #define PSP_PROF_FRAME_START()   ((void)0)
    #define PSP_PROF_FRAME_END()     ((void)0)
    #define PSP_PROF_LOAD(name, us)  ((void)0)
    #define PSP_PROF_DUMP(tag)       ((void)0)
    #define PSP_PROF_T0()            0
    #define PSP_PROF_SINCE(t0)       0
#endif

#endif
