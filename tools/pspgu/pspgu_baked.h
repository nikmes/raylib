/*
 * pspgu_baked.h - P10-S52: the thin baked-mesh draw entry.
 *
 * Installed next to pspgu_native.h and included by raylib's PSP mesh path. The caller has
 * already made the modelview current (CPU stack for the GL archive, GUM for the native one)
 * and bound the texture through the raylib cache; the entry writes the colour when it is
 * part of this draw and submits one GE draw from the baked buffers. No client arrays, no
 * arena, no per-draw format/layout work, no clip scan.
 *
 * The symbol is deliberately not a gl* name: both archives export it, so the native ELF's
 * zero-GL audit stays true. It is weak on the raylib side; a driver without it falls back
 * to the client-array path.
 */
#ifndef PSPGU_BAKED_H
#define PSPGU_BAKED_H

typedef struct {
    const void           *verts;   // interleaved, layout described by fmt
    const unsigned short *idx;     // 0-based indices, written back; NULL = plain list
    int                   count;   // indices when idx != NULL, else vertices
    unsigned int          fmt;     // GU_* format word of the baked layout
    const float          *model;   // optional: full modelview (16 floats) to load for this draw
} PspGuBakedDraw;

// Returns 1 when the draw was submitted, 0 when the entry could not (no frame, empty draw).
int pspguDrawBakedMesh(const PspGuBakedDraw *d);

// Multi-instance form: one state/colour/depth-bias setup for count draws of the same baked
// geometry, each with its own 16-float row-major modelview in `models` (d->model is ignored).
// Returns count when submitted, 0 when nothing could be submitted.
int pspguDrawBakedBatch(const PspGuBakedDraw *d, const float *models, int count);

#endif
