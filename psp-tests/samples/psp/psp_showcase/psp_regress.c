#include "psp_regress.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "raylib.h"

PspRegress pspRegress;

/* libgcc soft-double helpers: every `double` operation the Allegrex FPU cannot do. */
extern double __real___adddf3(double, double);
extern double __real___subdf3(double, double);
extern double __real___muldf3(double, double);
extern double __real___divdf3(double, double);

double __wrap___adddf3(double a, double b) { pspRegress.adddf++; return __real___adddf3(a, b); }
double __wrap___subdf3(double a, double b) { pspRegress.subdf++; return __real___subdf3(a, b); }
double __wrap___muldf3(double a, double b) { pspRegress.muldf++; return __real___muldf3(a, b); }
double __wrap___divdf3(double a, double b) { pspRegress.divdf++; return __real___divdf3(a, b); }

extern void *__real_malloc(size_t);
extern void *__real_calloc(size_t, size_t);
extern void *__real_realloc(void *, size_t);
extern void __real_free(void *);

void *__wrap_malloc(size_t n) { pspRegress.mallocCalls++; return __real_malloc(n); }
void *__wrap_calloc(size_t n, size_t m) { pspRegress.callocCalls++; return __real_calloc(n, m); }
void *__wrap_realloc(void *p, size_t n) { pspRegress.reallocCalls++; return __real_realloc(p, n); }
void __wrap_free(void *p) { pspRegress.freeCalls++; __real_free(p); }

extern FILE *__real_fopen(const char *, const char *);
extern int __real_fclose(FILE *);
extern size_t __real_fread(void *, size_t, size_t, FILE *);
extern size_t __real_fwrite(const void *, size_t, size_t, FILE *);

FILE *__wrap_fopen(const char *p, const char *m) { pspRegress.fopenCalls++; return __real_fopen(p, m); }
int __wrap_fclose(FILE *f) { pspRegress.fcloseCalls++; return __real_fclose(f); }
size_t __wrap_fread(void *d, size_t s, size_t n, FILE *f) { pspRegress.freadCalls++; return __real_fread(d, s, n, f); }
size_t __wrap_fwrite(const void *d, size_t s, size_t n, FILE *f) { pspRegress.fwriteCalls++; return __real_fwrite(d, s, n, f); }

/* One wrap covers both: raylib's TextFormat and its TraceLog/printf path are vsnprintf. */
extern int __real_vsnprintf(char *, size_t, const char *, va_list);
int __wrap_vsnprintf(char *b, size_t n, const char *f, va_list a)
{ pspRegress.vsnprintfCalls++; return __real_vsnprintf(b, n, f, a); }

void PspRegressReset(void) { pspRegress = (PspRegress){ 0 }; }

void PspRegressDump(const char *tag, int frames)
{
    int n = (frames > 0)? frames : 1;

    TraceLog(LOG_INFO, "REGRESS %s frames=%d df=%.1f/frame (add=%.1f sub=%.1f mul=%.1f div=%.1f) "
             "alloc=%.1f/frame (m=%.1f c=%.1f r=%.1f f=%.1f) io=%.1f/frame (open=%.1f close=%.1f read=%.1f write=%.1f) "
             "fmt=%.1f/frame allow=%d static-sites",
             tag, frames,
             (double)(pspRegress.adddf + pspRegress.subdf + pspRegress.muldf + pspRegress.divdf)/n,
             (double)pspRegress.adddf/n, (double)pspRegress.subdf/n,
             (double)pspRegress.muldf/n, (double)pspRegress.divdf/n,
             (double)(pspRegress.mallocCalls + pspRegress.callocCalls + pspRegress.reallocCalls + pspRegress.freeCalls)/n,
             (double)pspRegress.mallocCalls/n, (double)pspRegress.callocCalls/n,
             (double)pspRegress.reallocCalls/n, (double)pspRegress.freeCalls/n,
             (double)(pspRegress.fopenCalls + pspRegress.fcloseCalls + pspRegress.freadCalls + pspRegress.fwriteCalls)/n,
             (double)pspRegress.fopenCalls/n, (double)pspRegress.fcloseCalls/n,
             (double)pspRegress.freadCalls/n, (double)pspRegress.fwriteCalls/n,
             (double)pspRegress.vsnprintfCalls/n, PSP_DF_ALLOW_SITES);
}
