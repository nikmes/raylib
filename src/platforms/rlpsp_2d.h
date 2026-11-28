/**********************************************************************************************
*
*   rlpsp_2d.h - batch 2D sprites in one call (P10-S30, sprint 100 §8.1)
*
*   Why: 7,000 DrawTexturePro calls cost ~1.8 us each beyond the arithmetic, and no change
*   inside the seam removes a call the app makes. The fix is at the app level: one call for N
*   sprites, which is what the prebuilt arm measured (16.0 ms against 28.7 one call at a time).
*
*   Additive platform API, not a raylib change. Limits: axis-aligned, unmirrored, one texture,
*   one tint, z = 0. Anything else must use DrawTexturePro, which keeps the single-quad fast
*   path.
*
**********************************************************************************************/

#ifndef RLPSP_2D_H
#define RLPSP_2D_H

#include "raylib.h"

#if defined(PLATFORM_PSP) && defined(PSP_BATCH) && (PSP_BATCH == 1)
// NOT LINKED YET (see the Makefile): the first build of this entry crashed on device with a
// coprocessor-unusable trap inside it, deterministic at any sprite count. Do not call it until
// that is fixed; DrawTexturePro's single-quad fast path is what ships.
//
// One GE sprite per entry: `src` is a pixel rectangle in `tex`, `dst` the screen rectangle.
// Both arrays are read in order; `count` may exceed the batch capacity (it is chunked).
void rlpspDrawTextureQuads(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                           int count, Color tint);
#endif

#endif // RLPSP_2D_H
