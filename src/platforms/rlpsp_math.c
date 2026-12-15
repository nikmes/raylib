/*
 * rlpsp_math.c - VFPU context lifecycle for the internal helper layer (P11-S12)
 *
 * The math helpers are header-only; this TU owns the single per-process context so
 * multiple including TUs do not each create one. Call rlpsp_vfpu_init() once per
 * thread before the first helper; it also sets the calling thread's VFPU attribute
 * (pspvfpu.h) and reserves matrices 6-7, leaving GUM's 0-3 alone.
 */

#include "../rlpsp_math.h"

#if RLPSP_VFPU || RLPSP_VFPU_SINCOS
static struct pspvfpu_context *rlpspVfpuContext = NULL;

void rlpsp_vfpu_init(void)
{
    if (rlpspVfpuContext == NULL)
    {
        rlpspVfpuContext = pspvfpu_initcontext();
        if (rlpspVfpuContext != NULL) pspvfpu_use_matrices(rlpspVfpuContext, VMAT6 | VMAT7, 0);
    }
}

void rlpsp_vfpu_shutdown(void)
{
    if (rlpspVfpuContext != NULL)
    {
        pspvfpu_deletecontext(rlpspVfpuContext);
        rlpspVfpuContext = NULL;
    }
}
#endif

// P10-S54 follow-up: public library-level trig entry. The implementation follows the
// library build switch PSP_VFPU_SINCOS (default 1: VFPU vrot.p; 0: scalar libm).
// VFPU is initialized lazily on the calling thread, matching DrawTexturePro.
void PSP_SinCos(float angle, float *sinValue, float *cosValue)
{
    float sd, cd;

    if (sinValue == NULL) sinValue = &sd;
    if (cosValue == NULL) cosValue = &cd;
#if RLPSP_VFPU || RLPSP_VFPU_SINCOS
    if (rlpspVfpuContext == NULL) rlpsp_vfpu_init();
#endif
    rlpsp_sincosf(angle, sinValue, cosValue);
}
