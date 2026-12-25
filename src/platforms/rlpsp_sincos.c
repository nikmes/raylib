/*
 * rlpsp_sincos.c - public PSP_SinCos() entry with P11-S15 range reduction.
 *
 * Kept in its own object so default apps that never reference PSP_SinCos do not
 * pull this code and keep the established library layout/addresses. Every calling
 * thread must have the VFPU attribute (PSP_RaymathInit() or thread creation flag).
 */

#include "../rlpsp_math.h"

#if RLPSP_VFPU || RLPSP_VFPU_SINCOS

void PSP_SinCos(float angle, float *sinValue, float *cosValue)
{
    float sd, cd;

    if (sinValue == NULL) sinValue = &sd;
    if (cosValue == NULL) cosValue = &cd;
    if (!rlpsp_finitef(angle))
    {
        *sinValue = rlpsp_nanf();
        *cosValue = rlpsp_nanf();
        return;
    }
    if ((angle > RLPSP_TRIG_REDUCE_LIMIT) || (angle < -RLPSP_TRIG_REDUCE_LIMIT))
    {
        *sinValue = sinf(angle);
        *cosValue = cosf(angle);
        return;
    }
    if (!rlpsp_vfpu_is_init()) rlpsp_vfpu_init();
    angle = rlpsp_reduce_rad(angle);
    rlpsp_sincosf(angle, sinValue, cosValue);
}

#else

void PSP_SinCos(float angle, float *sinValue, float *cosValue)
{
    if (sinValue != NULL) *sinValue = sinf(angle);
    if (cosValue != NULL) *cosValue = cosf(angle);
}

#endif
