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
// Public PSP platform API (installed as platforms/rlpsp_2d.h). Status P10-S53: the pinned
// path is the default bulk sprite entry; the native matrix fix in driver b57 resolved the
// black-frame defect, and 7,000 sprites run at ~7.1 ms CPU with PIN2D mismatches=0. The
// entry flushes any pending RLPspBatch run before its first sprite so draw order is kept.
//
// One GE sprite per entry: `dst` is an array of `count` screen rectangles. `src` is either an
// array of `count` pixel rectangles in `tex`, or NULL meaning "the whole texture" - the common
// case of one sprite repeated N times. `count` may exceed the batch capacity (it is chunked).
// `tints` may be NULL (every sprite uses `tint`), or an array of `count` colours - the case a
// particle system needs, where one texture is drawn with per-sprite tint.
void rlpspDrawTextureQuadsEx(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                             const Color *tints, int count, Color tint);

// P18-S1: fixed-UV bulk solid rectangles (same pinned/chunked emitter as above).
void rlpspDrawSolidQuadsEx(Texture2D tex, float u0, float v0, float u1, float v1,
                           const Rectangle *dst, const Color *colors, int count, Color tint);

// Called once per frame by the batcher's frame end: the pinned slots are per list, so their
// write offsets restart with the frame's list.
void rlpsp2dFrameEnd(void);

// P7-S10: additive key-sorted submission API. A PspBatch collects sprite/custom runs until
// PspBatchEnd, stably orders them by texture key and emits them through the same pinned 2D
// path. Caller arrays referenced by a run must stay alive until PspBatchEnd.
typedef struct PspBatchQuad {
    float u0, v0, u1, v1;       // Normalized UV rectangle
    float x0, y0, x1, y1;       // Screen-space quad corners
    Color tint;
} PspBatchQuad;

typedef struct PspBatchMaterial {
    Texture2D texture;
    int blend;                  // Reserved for the full key (currently texture id is the key)
} PspBatchMaterial;

typedef struct PspBatchSpriteRun {
    Texture2D texture;
    const Rectangle *src;       // optional; NULL = whole texture
    const Rectangle *dst;
    const Color *tints;         // optional; NULL = use tint
    int count;
    Color tint;
} PspBatchSpriteRun;

typedef struct PspBatchConfig {
    int flags;
    int maxRuns;                // 0 = default capacity
} PspBatchConfig;

typedef struct PspBatch PspBatch;

PspBatch *PspBatchBegin(const PspBatchConfig *cfg);
void PspBatchAddSprites(PspBatch *batch, const PspBatchSpriteRun *run);
void PspBatchAddCustom(PspBatch *batch, const PspBatchQuad *quads, int count, const PspBatchMaterial *mat);
void PspBatchEnd(PspBatch *batch);
#endif

#endif // RLPSP_2D_H
