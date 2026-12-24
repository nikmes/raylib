/*
 * raudio_meaudio_conv.h - exact integer float32 -> S16 conversion for the PSP audio adapter.
 *
 * P9-S10 (Sprint 143). Matches the raylib/PSP float rule without soft-float or lrintf:
 *   NaN -> 0; clamp |v| <= 1; round-to-nearest-even of the binary32 product (v * 32767.0f).
 * Zero and subnormals map to 0; +/-Inf and |v| > 1 clamp to +/-32767.
 *
 * Pure integer bit arithmetic: the float argument is only read as IEEE-754 bits (no float
 * arithmetic/VFPU opcodes), no 64-bit divide helpers. Also compiled by host tests.
 */

#ifndef RAUDIO_MEAUDIO_CONV_H
#define RAUDIO_MEAUDIO_CONV_H

#include <stdint.h>

static inline int16_t raudioMeF32BitsToS16(uint32_t bits)
{
    uint32_t sign = bits >> 31;
    uint32_t mag  = bits & 0x7FFFFFFFu;
    uint32_t exp, m, lo, hi, lowPart, highPart, borrow;
    uint32_t sig, rem, half, q, shift;
    int32_t e, p, prodExp;

    if (mag < 0x00800000u) return 0;                       /* +/-0, subnormal */
    if (mag > 0x7F800000u) return 0;                       /* NaN -> 0 */
    if (mag >= 0x3F800000u) return sign ? (int16_t)-32767 : (int16_t)32767; /* >=1, Inf */

    exp = mag >> 23;                                       /* 1..126 */
    m = 0x800000u | (mag & 0x7FFFFFu);
    e = (int32_t)exp - 127;                                /* -126..-1 */

    /* M = m * 32767 = (m << 15) - m as a 39-bit hi:lo pair. */
    lowPart  = m << 15;
    highPart = m >> 17;
    lo = lowPart - m;
    borrow = (lowPart < m) ? 1u : 0u;
    hi = highPart - borrow;

    /* Normalise M to 24 significant bits (p = 37 or 38), ties-to-even. */
    if (hi >= 64u) {
        p = 38;
        sig = (hi << 17) | (lo >> 15);
        rem = lo & 0x7FFFu;
        half = 0x4000u;
    } else {
        p = 37;
        sig = (hi << 18) | (lo >> 14);
        rem = lo & 0x3FFFu;
        half = 0x2000u;
    }
    sig += ((rem + (sig & 1u)) > half) ? 1u : 0u;
    if (sig >= 0x1000000u) {
        sig >>= 1;
        p++;
    }

    prodExp = e + p - 23;
    if (prodExp < -1) return 0;                            /* |product| < 0.5 */
    if (prodExp > 14) return sign ? (int16_t)-32767 : (int16_t)32767; /* defensive */

    if (prodExp == -1) {
        q = (sig > 0x800000u) ? 1u : 0u;                   /* [0.5, 1.0); 0.5 ties even to 0 */
    } else {
        shift = (uint32_t)(23 - prodExp);
        q = sig >> shift;
        rem = sig & ((1u << shift) - 1u);
        half = 1u << (shift - 1u);
        q += ((rem + (q & 1u)) > half) ? 1u : 0u;
    }

    if (q > 32767u) q = 32767u;
    return (int16_t)(sign ? -(int32_t)q : (int32_t)q);
}

static inline int16_t raudioMeF32ToS16(float v)
{
    union {
        float f;
        uint32_t u;
    } bits;
    bits.f = v;
    return raudioMeF32BitsToS16(bits.u);
}

#endif /* RAUDIO_MEAUDIO_CONV_H */
