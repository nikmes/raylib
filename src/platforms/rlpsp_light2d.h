/**********************************************************************************************
*
*   rlpsp_light2d.h - opt-in 2D light-map effects for the PSP backend (P7-S7, sprint 133).
*
*   Additive platform API, not a raylib change. A half-resolution colour-only render target
*   accumulates ambient + radial additive lights, then multiplies over the screen. Without
*   FBO support the helper falls back to direct additive glow sprites (ambient ignored).
*
**********************************************************************************************/

#ifndef RLPSP_LIGHT2D_H
#define RLPSP_LIGHT2D_H

#include "raylib.h"

#if defined(__cplusplus)
extern "C" {
#endif

typedef struct PspLight2DTarget {
    RenderTexture2D rt;      // colour-only FBO: rt.id + rt.texture; rt.depth zeroed
    Texture2D falloff;       // generated radial ramp, RGB white, A = falloff
    int downscale;           // 2 default; logical target = screen/downscale
    int width, height;       // logical target extent
    int ready;               // 1 = FBO lightmap path; 0 = additive fallback only
    int format;              // 0 = 8888 (default), 1 = 5650 (RLPSP_LIGHT2D_TARGET_5650)
} PspLight2DTarget;

typedef struct PspLight2D {
    Vector2 position;        // screen pixels, top-left origin
    float radius;            // screen pixels, > 0
    Color color;             // RGB tint, A = intensity (0..255)
} PspLight2D;

PspLight2DTarget rlpspLoadLight2DTarget(int downscale);
void rlpspUnloadLight2DTarget(PspLight2DTarget *target);
void rlpspBeginLight2D(PspLight2DTarget *target, Color ambient);
void rlpspDrawLight2D(PspLight2DTarget *target, const PspLight2D *lights, int count);
void rlpspEndLight2D(PspLight2DTarget *target);

#if defined(__cplusplus)
}
#endif

#endif // RLPSP_LIGHT2D_H
