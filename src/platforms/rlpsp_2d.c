/*
 * rlpsp_2d.c - the batched 2D entry (P10-S30, sprint 100 §8.1)
 *
 * Written as a library function rather than a header inline: the first version lived in the
 * demo's TU and crashed on device, and a compiled symbol is both easier to disassemble and
 * free of per-TU state questions. It rides the same seam and the same batcher.
 */

#include "rlpsp_2d.h"

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_BATCH) && (PSP_BATCH == 1)

#include <string.h>
#include "../rlgl.h"
#if defined(RLPSP_NATIVE)
    #include "rlpsp_native_gl.h"
#endif

#if defined(GRAPHICS_API_OPENGL_11)
    #include <GL/gl.h>
#endif

// P10-S31: the pinned path. Two slots, one per list, written by the CPU and read by the GE
// after a single writeback - no arena, no copy, one draw for the whole batch.
extern int pspguMergeSlot(void) __attribute__((weak));
extern int pspguDrawSpritesPinned(const GLvoid *verts, GLsizei count, int slot) __attribute__((weak));
extern void pspguPinStats(unsigned int *calls, unsigned int *mismatches, unsigned int *fallbacks) __attribute__((weak));

// P10-S54 T1: 8192 was the P10-S53 cap; 12,288 fits both 32 MB and 64 MB profiles
// (slots BSS 768 -> 1152 KiB) and lifts the bulk 2D ceiling past 9,500 sprites.
// P18-S3 T3: default lowered to 8,192 sprites (slots BSS 768 KiB, saving 384 KiB);
// it still keeps a 7,000-sprite frame pinned (16,384 vertex slot) so the 2D/bulk
// timings do not regress. 12,288 stays available with make RLPSP2D_MAX_SPRITES=12288;
// larger per-call counts also work through the chunked fallback path.
#ifndef RLPSP2D_MAX_SPRITES
    #define RLPSP2D_MAX_SPRITES 8192
#endif

static RLPspVertex rlpsp2dSlots[2][RLPSP2D_MAX_SPRITES*2] __attribute__((aligned(64)));
static int rlpsp2dUsed[2];
static int rlpsp2dLastSlot = -1;

// The pinned slots belong to the driver's two list buffers. Offsets restart only when the
// list index changes; a mid-frame rlDrawRenderBatchActive (BeginMode2D/EndMode2D) must not
// reset them or earlier commands in the same list would point at overwritten vertices.
static void rlpsp2dSlotResetIfNew(int slot)
{
    if (slot != rlpsp2dLastSlot)
    {
        rlpsp2dUsed[0] = 0;
        rlpsp2dUsed[1] = 0;
        rlpsp2dLastSlot = slot;
    }
}

void rlpsp2dFrameEnd(void)
{
    /* Reset happens when the list index changes in rlpsp2dSlotResetIfNew(). */
}

// P7-S10: first PspBatch slice. Runs are stably ordered by texture key at End and emitted
// through the existing pinned bulk path; no per-frame allocation (fixed run table).
#define PSP_BATCH_MAX_RUNS 64
typedef struct PspBatchRun {
    unsigned int key;
    int kind;                   // 0 = sprite run, 1 = custom quads
    PspBatchSpriteRun sprites;
    const PspBatchQuad *quads;
    int qcount;
    Texture2D texture;
} PspBatchRun;

struct PspBatch {
    int active;
    int count;
    int cap;
    PspBatchRun runs[PSP_BATCH_MAX_RUNS];
};

static struct PspBatch pspBatchState;

PspBatch *PspBatchBegin(const PspBatchConfig *cfg)
{
    if (pspBatchState.active) return NULL;
    pspBatchState.active = 1;
    pspBatchState.count = 0;
    pspBatchState.cap = PSP_BATCH_MAX_RUNS;
    if ((cfg != NULL) && (cfg->maxRuns > 0) && (cfg->maxRuns < pspBatchState.cap))
        pspBatchState.cap = cfg->maxRuns;
    return &pspBatchState;
}

void PspBatchAddSprites(PspBatch *batch, const PspBatchSpriteRun *run)
{
    if ((batch != &pspBatchState) || !batch->active || (run == NULL)) return;
    if ((run->texture.id == 0) || (run->dst == NULL) || (run->count <= 0)) return;
    if (batch->count >= batch->cap) return;

    PspBatchRun *r = &batch->runs[batch->count++];
    r->key = run->texture.id;
    r->kind = 0;
    r->sprites = *run;
    r->quads = NULL;
    r->qcount = 0;
    r->texture = run->texture;
}

void PspBatchAddCustom(PspBatch *batch, const PspBatchQuad *quads, int count, const PspBatchMaterial *mat)
{
    if ((batch != &pspBatchState) || !batch->active || (quads == NULL) || (count <= 0)) return;
    if (batch->count >= batch->cap) return;

    PspBatchRun *r = &batch->runs[batch->count++];
    r->texture = (mat != NULL)? mat->texture : (Texture2D){ 0 };
    r->key = r->texture.id;
    r->kind = 1;
    r->quads = quads;
    r->qcount = count;
    r->sprites = (PspBatchSpriteRun){ 0 };
}

void PspBatchEnd(PspBatch *batch)
{
    if ((batch != &pspBatchState) || !batch->active) return;

    // Single sprite run: emit straight through the existing bulk entry (same call the
    // multi-run loop makes, but without the sort/indexing work for the common case).
    if ((batch->count == 1) && (batch->runs[0].kind == 0))
    {
        PspBatchSpriteRun *r = &batch->runs[0].sprites;
        rlpspDrawTextureQuadsEx(r->texture, r->src, r->dst, r->tints, r->count, r->tint);
        batch->active = 0;
        batch->count = 0;
        return;
    }

    // Stable insertion sort by render key; equal keys keep submission order.
    for (int i = 1; i < batch->count; i++)
    {
        PspBatchRun tmp = batch->runs[i];
        int j = i - 1;
        while ((j >= 0) && (batch->runs[j].key > tmp.key)) { batch->runs[j + 1] = batch->runs[j]; j--; }
        batch->runs[j + 1] = tmp;
    }

    for (int i = 0; i < batch->count; i++)
    {
        PspBatchRun *r = &batch->runs[i];
        if (r->kind == 0)
        {
            rlpspDrawTextureQuadsEx(r->sprites.texture, r->sprites.src, r->sprites.dst,
                                    r->sprites.tints, r->sprites.count, r->sprites.tint);
        }
        else
        {
            for (int q = 0; q < r->qcount; q++)
            {
                const PspBatchQuad *quad = &r->quads[q];
                rlpspDrawQuadDirect(r->texture.id, quad->u0, quad->v0, quad->u1, quad->v1,
                                    quad->x0, quad->y0, quad->x1, quad->y1,
                                    quad->tint.r, quad->tint.g, quad->tint.b, quad->tint.a);
            }
        }
    }

    batch->active = 0;
    batch->count = 0;
}

// P7-S8 T2: the generic batcher can build its sprite run directly in a list slot too.
// The slot belongs to the current list and pspguBeginFrame waited for its previous run,
// so pspguDrawSpritesPinned can draw from it after one range writeback (no arena copy).
RLPspVertex *rlpspBatchSlotBegin(int maxVerts, int *slotOut, int *baseOut)
{
    int slot = -1;
    if ((pspguMergeSlot == NULL) || (pspguDrawSpritesPinned == NULL)) return NULL;
    slot = pspguMergeSlot();
    if ((slot < 0) || (slot >= 2)) return NULL;
    rlpsp2dSlotResetIfNew(slot);
    /* 64-byte aligned start: each block gets its own cache line range for writeback. */
    int base = (rlpsp2dUsed[slot] + 7) & ~7;
    if (base + maxVerts > RLPSP2D_MAX_SPRITES*2) return NULL;
    if (slotOut != NULL) *slotOut = slot;
    if (baseOut != NULL) *baseOut = base;
    return &rlpsp2dSlots[slot][base];
}

void rlpspBatchSlotCommit(int slot, int base, int count)
{
    if ((slot >= 0) && (slot < 2)) rlpsp2dUsed[slot] = base + count;
}

// Bind the batch's texture if it is not already the bound one. rlPspBatchFlush does this and
// a pinned draw skips the flush, so it has to be done here or the run samples the last texture.
static int rlpsp2dBind(unsigned int id)
{
    if (rlpsp.boundTex != id)
    {
        if (id > 0) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, id); }
        else { glDisable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 0); }
        rlpsp.boundTex = id;
    }

    rlpsp.tex = id;
    rlpsp.pendTex = id;

    return 1;
}

void rlpspDrawTextureQuadsEx(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                             const Color *tints, int count, Color tint)
{
    float invW, invH;
    int done = 0;

    if ((tex.id == 0) || (dst == NULL) || (count <= 0)) return;

    // src == NULL means "the whole texture": the common case of one sprite repeated N times.
    // The first version made src an array only, and a caller passing a single rect read past it
    // (s[i] for i > 0) until a NaN landed in an operand and the FP unit took an invalid-operation
    // trap - found with gdb at line 57, a0 = src + 7*16.

    invW = 1.0f/(float)tex.width;
    invH = 1.0f/(float)tex.height;

    // P18-S1: settle any ordinary pending batch before writing the pinned slots, so its
    // committed rlpsp2dUsed offset is included in the room check below (mixing a regular
    // DrawRectangle/DrawTexturePro with a bulk call previously overwrote the pending run).
    if (rlpsp.count > 0) rlPspBatchFlush();

    rlpsp.pendTex = tex.id;

    if (rlpsp.alternations >= RLPSP_ALTERNATION_BUDGET)
    {
        for (int i = 0; i < count; i++)
            rlpspDrawQuad(tex.id, (src != NULL)? src[i].x : 0.0f,
                          (src != NULL)? src[i].y : 0.0f,
                          (src != NULL)? src[i].width : (float)tex.width,
                          (src != NULL)? src[i].height : (float)tex.height,
                          (float)tex.width, (float)tex.height,
                          dst[i].x, dst[i].y, dst[i].x + dst[i].width, dst[i].y + dst[i].height,
                          (tints != NULL)? tints[i].r : tint.r,
                          (tints != NULL)? tints[i].g : tint.g,
                          (tints != NULL)? tints[i].b : tint.b,
                          (tints != NULL)? tints[i].a : tint.a);
        return;
    }

#if defined(PSP_BATCH) && (PSP_BATCH == 1)
    if ((pspguDrawSpritesPinned != NULL) && (pspguMergeSlot != NULL) &&
        (count <= RLPSP2D_MAX_SPRITES) && (tex.width <= 512) && (tex.height <= 512) &&
        (rlpsp.alternations < RLPSP_ALTERNATION_BUDGET))
    {
        int slot = pspguMergeSlot();

        if ((slot >= 0) && (slot < 2))
        {
            rlpsp2dSlotResetIfNew(slot);
            if ((rlpsp2dUsed[slot] + 2*count) > RLPSP2D_MAX_SPRITES*2) {
                /* slot full; fall through to the chunked path */
            } else {
            RLPspVertex *v = &rlpsp2dSlots[slot][rlpsp2dUsed[slot]];

            rlpsp2dBind(tex.id);

            glEnableClientState(GL_VERTEX_ARRAY);
            glVertexPointer(3, GL_FLOAT, sizeof(RLPspVertex), &v[0].x);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2, GL_FLOAT, sizeof(RLPspVertex), &v[0].u);
            glEnableClientState(GL_COLOR_ARRAY);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(RLPspVertex), &v[0].r);

            for (int i = 0; i < count; i++)
            {
                float sx = (src != NULL)? src[i].x : 0.0f;
                float sy = (src != NULL)? src[i].y : 0.0f;
                float sw = (src != NULL)? src[i].width  : (float)tex.width;
                float sh = (src != NULL)? src[i].height : (float)tex.height;
                Rectangle d = dst[i];
                Color c = (tints != NULL)? tints[i] : tint;
                RLPspVertex *a = &v[2*i];
                RLPspVertex *b = a + 1;

                a->u = sx*invW;             a->v = sy*invH;
                b->u = (sx + sw)*invW;      b->v = (sy + sh)*invH;
                a->r = b->r = c.r;
                a->g = b->g = c.g;
                a->b = b->b = c.b;
                a->a = b->a = c.a;
                a->x = d.x;                 a->y = d.y;                 a->z = 0.0f;
                b->x = d.x + d.width;       b->y = d.y + d.height;       b->z = 0.0f;
            }

            if (pspguDrawSpritesPinned(v, 2*count, slot))
            {
                rlpsp2dUsed[slot] += 2*count;
                rlpsp.mode = RLPSP_GL_SPRITES;

                if (pspguPinStats != NULL)
                {
                    static unsigned int batches = 0;
                    if (++batches == 200)
                    {
                        unsigned int c = 0, m = 0, f = 0;
                        pspguPinStats(&c, &m, &f);
                        TraceLog(LOG_INFO, "PIN2D draws=%u mismatches=%u fallbacks=%u", c, m, f);
                        batches = 0;
                    }
                }

                return;
            }
            }
            // Refused (slot moved): fall through to the chunked path, which re-reads `src`.
        }
    }
#endif

    while (done < count)
    {
        int n = count - done;
        int room = (RLPSP_BATCH_CAP - rlpsp.count)/2;
        RLPspVertex *v;
        const Rectangle *s, *d;

        if (room <= 0) { rlPspBatchFlush(); continue; }
        if (n > room) n = room;

        rlPspSetMode(RLPSP_GL_SPRITES);
        v = rlPspReserve(2*n);
        s = (src != NULL)? (src + done) : NULL;
        d = dst + done;

        for (int i = 0; i < n; i++)
        {
            float sx = (s != NULL)? s[i].x : 0.0f;
            float sy = (s != NULL)? s[i].y : 0.0f;
            float sw = (s != NULL)? s[i].width  : (float)tex.width;
            float sh = (s != NULL)? s[i].height : (float)tex.height;

            v[0].u = sx*invW;              v[0].v = sy*invH;
            v[1].u = (sx + sw)*invW;       v[1].v = (sy + sh)*invH;
            v[0].r = v[1].r = (tints != NULL)? tints[done + i].r : tint.r;
            v[0].g = v[1].g = (tints != NULL)? tints[done + i].g : tint.g;
            v[0].b = v[1].b = (tints != NULL)? tints[done + i].b : tint.b;
            v[0].a = v[1].a = (tints != NULL)? tints[done + i].a : tint.a;
            v[0].x = d[i].x;                v[0].y = d[i].y;                v[0].z = 0.0f;
            v[1].x = d[i].x + d[i].width;   v[1].y = d[i].y + d[i].height; v[1].z = 0.0f;
            v += 2;
        }

        done += n;
    }
}

// P18-S1: one-call fixed-UV solid rectangles (shapes texture, per-rect colour optional).
// Same pinned/chunked emitter and state side effects as rlpspDrawTextureQuadsEx.
void rlpspDrawSolidQuadsEx(Texture2D tex, float u0, float v0, float u1, float v1,
                           const Rectangle *dst, const Color *colors, int count, Color tint)
{
    int done = 0;

    if ((tex.id == 0) || (dst == NULL) || (count <= 0)) return;

    if (rlpsp.count > 0) rlPspBatchFlush();

    rlpsp.pendTex = tex.id;

    if (rlpsp.alternations >= RLPSP_ALTERNATION_BUDGET)
    {
        for (int i = 0; i < count; i++)
        {
            Color c = (colors != NULL)? colors[i] : tint;
            Rectangle d = dst[i];
            rlpspDrawQuadDirect(tex.id, u0, v0, u1, v1,
                                d.x, d.y, d.x + d.width, d.y + d.height,
                                c.r, c.g, c.b, c.a);
        }
        return;
    }

#if defined(PSP_BATCH) && (PSP_BATCH == 1)
    if ((pspguDrawSpritesPinned != NULL) && (pspguMergeSlot != NULL) &&
        (count <= RLPSP2D_MAX_SPRITES) && (tex.width <= 512) && (tex.height <= 512) &&
        (rlpsp.alternations < RLPSP_ALTERNATION_BUDGET))
    {
        int slot = pspguMergeSlot();

        if ((slot >= 0) && (slot < 2))
        {
            rlpsp2dSlotResetIfNew(slot);
            if ((rlpsp2dUsed[slot] + 2*count) <= RLPSP2D_MAX_SPRITES*2)
            {
                RLPspVertex *v = &rlpsp2dSlots[slot][rlpsp2dUsed[slot]];

                rlpsp2dBind(tex.id);

                glEnableClientState(GL_VERTEX_ARRAY);
                glVertexPointer(3, GL_FLOAT, sizeof(RLPspVertex), &v[0].x);
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                glTexCoordPointer(2, GL_FLOAT, sizeof(RLPspVertex), &v[0].u);
                glEnableClientState(GL_COLOR_ARRAY);
                glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(RLPspVertex), &v[0].r);

                for (int i = 0; i < count; i++)
                {
                    Rectangle d = dst[i];
                    Color c = (colors != NULL)? colors[i] : tint;
                    RLPspVertex *a = &v[2*i];
                    RLPspVertex *b = a + 1;
                    a->u = u0; a->v = v0;
                    b->u = u1; b->v = v1;
                    a->r = b->r = c.r;
                    a->g = b->g = c.g;
                    a->b = b->b = c.b;
                    a->a = b->a = c.a;
                    a->x = d.x;                 a->y = d.y;                 a->z = 0.0f;
                    b->x = d.x + d.width;       b->y = d.y + d.height;       b->z = 0.0f;
                }

                if (pspguDrawSpritesPinned(v, 2*count, slot))
                {
                    rlpsp2dUsed[slot] += 2*count;
                    rlpsp.mode = RLPSP_GL_SPRITES;
                    return;
                }
            }
        }
    }
#endif

    while (done < count)
    {
        int n = count - done;
        int room = (RLPSP_BATCH_CAP - rlpsp.count)/2;
        RLPspVertex *v;
        const Rectangle *d;

        if (room <= 0) { rlPspBatchFlush(); continue; }
        if (n > room) n = room;

        rlPspSetMode(RLPSP_GL_SPRITES);
        v = rlPspReserve(2*n);
        d = dst + done;

        for (int i = 0; i < n; i++)
        {
            Color c = (colors != NULL)? colors[done + i] : tint;
            v[0].u = u0;  v[0].v = v0;
            v[1].u = u1;  v[1].v = v1;
            v[0].r = v[1].r = c.r;
            v[0].g = v[1].g = c.g;
            v[0].b = v[1].b = c.b;
            v[0].a = v[1].a = c.a;
            v[0].x = d[i].x;              v[0].y = d[i].y;              v[0].z = 0.0f;
            v[1].x = d[i].x + d[i].width; v[1].y = d[i].y + d[i].height; v[1].z = 0.0f;
            v += 2;
        }

        done += n;
    }
}

#endif

#if defined(PLATFORM_PSP)
// Public additive wrappers (P18-S1). Non-batch builds fall back to the ordinary calls.
void PSP_DrawTextureBatch(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                          const Color *tints, int count, Color tint)
{
#if defined(GRAPHICS_API_OPENGL_11) && defined(PSP_BATCH) && (PSP_BATCH == 1)
    rlpspDrawTextureQuadsEx(tex, src, dst, tints, count, tint);
#else
    if ((tex.id == 0) || (dst == NULL) || (count <= 0)) return;
    for (int i = 0; i < count; i++)
    {
        Rectangle s = (src != NULL)? src[i] : (Rectangle){ 0.0f, 0.0f, (float)tex.width, (float)tex.height };
        Color c = (tints != NULL)? tints[i] : tint;
        DrawTexturePro(tex, s, dst[i], (Vector2){ 0.0f, 0.0f }, 0.0f, c);
    }
#endif
}

void PSP_DrawSolidRects(const Rectangle *dst, const Color *colors, int count, Color tint)
{
    if ((dst == NULL) || (count <= 0)) return;
#if defined(GRAPHICS_API_OPENGL_11) && defined(PSP_BATCH) && (PSP_BATCH == 1)
    Texture2D tex = GetShapesTexture();
    Rectangle rec = GetShapesTextureRectangle();
    if (tex.id == 0) return;
    float invW = (tex.width > 0)? 1.0f/(float)tex.width : 1.0f;
    float invH = (tex.height > 0)? 1.0f/(float)tex.height : 1.0f;
    rlpspDrawSolidQuadsEx(tex, rec.x*invW, rec.y*invH,
                          (rec.x + rec.width)*invW, (rec.y + rec.height)*invH,
                          dst, colors, count, tint);
#else
    for (int i = 0; i < count; i++)
        DrawRectanglePro(dst[i], (Vector2){ 0.0f, 0.0f }, 0.0f, (colors != NULL)? colors[i] : tint);
#endif
}
#endif
