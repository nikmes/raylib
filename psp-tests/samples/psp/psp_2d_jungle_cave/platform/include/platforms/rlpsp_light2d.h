#ifndef RLPSP_LIGHT2D_H
#define RLPSP_LIGHT2D_H

#include "raylib.h"

#if defined(__cplusplus)
extern "C" {
#endif

typedef struct PspLight2DTarget {
    RenderTexture2D rt;
    Texture2D falloff;
    int downscale;
    int width, height;
    int ready;
    int format;
} PspLight2DTarget;

typedef struct PspLight2D {
    Vector2 position;
    float radius;
    Color color;
} PspLight2D;

PspLight2DTarget rlpspLoadLight2DTarget(int downscale);
void rlpspUnloadLight2DTarget(PspLight2DTarget *target);
void rlpspBeginLight2D(PspLight2DTarget *target, Color ambient);
void rlpspDrawLight2D(PspLight2DTarget *target, const PspLight2D *lights, int count);
void rlpspEndLight2D(PspLight2DTarget *target);

#if defined(__cplusplus)
}
#endif

#endif
