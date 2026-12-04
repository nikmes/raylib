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
