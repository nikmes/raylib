/*
 * psp_regress - link-time counters for the calls a steady frame must NOT make.
 *
 * Same mechanism as psp_counters: -Wl,--wrap=<sym> interposes at the boundary between
 * the library and libc/libgcc, forwarding to __real_<sym>. Nothing in src/ changes.
 *
 * The point is a guard, not a profile: a frame that allocates, opens a file, or calls a
 * soft-double helper is doing something the phase said it should not. Count first; decide
 * with the numbers.
 */

#ifndef PSP_REGRESS_H
#define PSP_REGRESS_H

/*
 * The static handoff (sprint 055 T3). Every soft-double call site in libraylib has an owner,
 * and the full list is tools/psp-dfcensus.allow; check it with
 *     python3 tools/psp-dfcensus.py --check
 * A site in a function that is not listed fails that check, so a new `double` on the frame
 * path cannot hide in the total. The runtime line prints the static count next to the
 * measured one: they are different quantities and the subtraction is not done, because the
 * counters have no caller map and a per-owner split would be invented.
 *
 *   owner    functions  sites  what it is
 *   071            40    838   image, texture and font conversion
 *   009            74    791   miniaudio filters and sample conversion (phase 9 audio)
 *   072            41    423   mesh generation and PSP upload packing
 *   055-t2          7     57   frame clock, parked by 055 T2 (EndDrawing, WaitTime, GetFPS)
 *   005             7     48   native GU backend: matrix stack, draw state
 *   008             1     36   gesture processing (ProcessGestureEvent)
 *   010             3     24   renderer matrices and camera (BeginMode3D, rlOrtho, rlFrustum)
 *   055             8     23   rcore outside the frame clock and the matrices
 *   total         181   2240
 *
 * PSP_DF_ALLOW_SITES is checked against `tools/psp-dfcensus.py --total`; re-run it after a
 * compiler change and update both deliberately.
 */
#define PSP_DF_ALLOW_SITES 2240

typedef struct {
    unsigned int adddf, subdf, muldf, divdf;      // libgcc soft-double helpers
    unsigned int mallocCalls, freeCalls, callocCalls, reallocCalls;
    unsigned int fopenCalls, fcloseCalls, freadCalls, fwriteCalls;
    unsigned int vsnprintfCalls;                  // TextFormat and TraceLog both land here
} PspRegress;

extern PspRegress pspRegress;

void PspRegressReset(void);
void PspRegressDump(const char *tag, int frames);

#endif
