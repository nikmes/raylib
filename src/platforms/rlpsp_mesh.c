/**********************************************************************************************
*
*   rlpsp_mesh - the PSP 3D mesh path, quarantined out of raylib's rmodels.c (P10-S25 T1).
*
*   Why this file exists: rmodels.c is upstream raylib, so every PSP line in it is a merge
*   conflict against the next upstream release, and the mesh path - the cull classifier, the
*   merged runs, the baked meshes - was by far the largest block. With it here, rmodels.c keeps
*   the call sites and nothing else.
*
*   The counters and their clock helper stay in rmodels.c, beside the code that reports them;
*   rlpsp_mesh.h declares them for this file. Nothing here is reachable from a desktop build.
*
**********************************************************************************************/

#include "rlpsp_mesh.h"

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <pspkernel.h>
#include <GL/gl.h>
#include <pspgu.h>
#include <pspgu_baked.h>

// rlgl.h defines TRACELOG as a no-op, and this file may include it before config.h: use the
// TraceLog function directly or every instrument here silently disappears (found in 098).
#include "rlgl.h"
#if defined(RLPSP_NATIVE)
    #include "rlpsp_native_gl.h"     // P10-S48: the GL names this file still calls
    #include "rl_native_math.h"      // P10-S48: flush the GUM stack before a GU draw
#endif
#if defined(PLATFORM_PSP) && defined(PSP_RAYMATH_CORE) && (PSP_RAYMATH_CORE == 1)
    #include "psp_raymath.h"     // P11-S14: PSP VFPU core math (opt-in build switch)
#else
    #include "raymath.h"
#endif

static void mat4Mul(float out[16], const float a[16], const float b[16]);

// P10-S52: weak so a raylib built once still links against a b54 driver; the DrawMesh
// baked branch falls back to the client-array path when this is NULL. The batch entry is
// weaker still: an older b55 archive without it falls back to the per-instance entry.
extern int pspguDrawBakedMesh(const PspGuBakedDraw *d) __attribute__((weak));
extern int pspguDrawBakedBatch(const PspGuBakedDraw *d, const float *models, int count) __attribute__((weak));

#if defined(RLPSP_NATIVE)
// pspgu b63 initialises its GE colour cache to opaque white although GU boots with
// transparent black. A first global-colour draw whose material is white therefore skips
// the colour command and rasterises black (texture replace hides it). Set the register
// directly for that value so the driver cache stays consistent without a driver rebuild.
static inline void pspGeWhiteColorGuard(unsigned int packed)
{
    if (packed == 0xFFFFFFFFu) sceGuColor(0xFFFFFFFFu);
}
#else
#define pspGeWhiteColorGuard(c) ((void)0)
#endif

int rlpspDrawThinBakedM(PspGeMesh *pg, const float *model, unsigned int color)
{
#if PSP_THIN_DRAW
    PspGuBakedDraw d;

    if ((pg == NULL) || (pspguDrawBakedMesh == NULL)) return 0;
    if ((pg->verts == NULL) || (pg->fmt == 0)) return 0;

    pspGeWhiteColorGuard(color);

    d.verts = pg->verts;
    d.idx = pg->idx;
    d.count = (pg->idx != NULL)? pg->idxCount : pg->vertCount;
    d.fmt = pg->fmt;
    d.model = model;

    return pspguDrawBakedMesh(&d);
#else
    (void)pg; (void)model; (void)color;
    return 0;
#endif
}

int rlpspDrawThinBaked(PspGeMesh *pg, unsigned int color)
{
    return rlpspDrawThinBakedM(pg, NULL, color);
}

// P10-S52: the combined GUM modelview for one instance is pgModel^T * (transform^T * view).
// GUM row-vector convention: the packed mesh's centre/scale is the affine whose translation
// sits in the last row, so it adds t*x16's rotation rows into out's last row (the earlier
// form folded t into rows 0..2 against x16 row 3, which only cancels when the packed centre
// is zero - true for every original part, not for a world-space merged mesh).
static inline void rlpspComposeModel(float out[16], const float *tm, const float *vw,
                                     float sc, float tx, float ty, float tz)
{
    float x16[16];

    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
        {
            float acc = 0.0f;
            for (int k = 0; k < 4; k++) acc += tm[k*4 + r] * vw[k*4 + c];
            x16[r*4 + c] = acc;
        }

    for (int c = 0; c < 4; c++)
    {
        out[0*4 + c] = sc*x16[0*4 + c];
        out[1*4 + c] = sc*x16[1*4 + c];
        out[2*4 + c] = sc*x16[2*4 + c];
        out[3*4 + c] = tx*x16[0*4 + c] + ty*x16[1*4 + c] + tz*x16[2*4 + c] + x16[3*4 + c];
    }
}

#define RLPSP_BATCH_CHUNK 64
// Shared scratch for both baked-batch loops (DrawMeshInstanced and the merge GE flush).
// The draw path is single-threaded; one 4 KiB aligned buffer keeps the BSS delta at 4 KiB.
static float rlpspBakedModels[RLPSP_BATCH_CHUNK*16] __attribute__((aligned(16)));

// P10-S52: DrawMeshInstanced's PSP loop. One texture/colour setup per batch, one camera
// read per batch, and per instance one composed modelview loaded by the driver (no
// per-instance push/multiply/pop through rlgl, no per-instance classification: the batch
// trusts the GE clip like M3D, so screen-edge instances rely on the guard-band limit).
// Instances the driver cannot submit fall back to DrawMesh with the modelview reset to view.
int rlpspDrawBakedBatch(Mesh *mesh, Material *material, const Matrix *transforms, int instances)
{
#if PSP_THIN_DRAW && defined(RLPSP_NATIVE)
    if ((mesh == NULL) || (material == NULL) || (transforms == NULL) || (instances <= 0)) return 0;
    if ((pspguDrawBakedBatch == NULL) && (pspguDrawBakedMesh == NULL)) return 0;

    PspGeMesh *pg = pspGeFind(pspGeKey(mesh));
    if ((pg == NULL) || (pg->verts == NULL)) return 0;

    Matrix viewMat = rlGetMatrixModelview();
    const float *vw = (const float *)&viewMat;      // GUM row-major rows of the view
    const float *pm = pg->model;                    // raymath Matrix memory: m12/m13/m14 at 3/7/11
    float sc = pm[0], tx = pm[3], ty = pm[7], tz = pm[11];

    rlPspBatchFlush();

    {
        unsigned int pspTex = ((mesh->texcoords != NULL) && (material->maps[MATERIAL_MAP_DIFFUSE].texture.id > 0))?
                              material->maps[MATERIAL_MAP_DIFFUSE].texture.id : 0;
#if defined(RLPSP_BATCH_ENABLED)
        if (rlpsp.boundTex != pspTex)
        {
            if (pspTex > 0) rlEnableTexture(pspTex);
            else rlDisableTexture();
        }
#else
        if (pspTex > 0) rlEnableTexture(pspTex);
        else rlDisableTexture();
#endif
    }

    Color col = material->maps[MATERIAL_MAP_DIFFUSE].color;
    unsigned int packedCol = ((unsigned int)col.a << 24) | ((unsigned int)col.b << 16) |
                             ((unsigned int)col.g << 8) | (unsigned int)col.r;
    glColor4ub(col.r, col.g, col.b, col.a);
    pspGeWhiteColorGuard(packedCol);

    rlPushMatrix();

#if defined(PSP_INSTANCED_EXACT) && (PSP_INSTANCED_EXACT == 1)
    // Exact guard-band arm: classify each instance with the AABB test, skip culled ones,
    // and let dirty instances take DrawMesh's software clip. Pixels match the per-object
    // DrawMesh arm; the default fast batch skips this classifier and trusts the GE clip.
    for (int i = 0; i < instances; i++)
    {
        int cls = pspGeClassifyMesh(mesh, transforms[i]);
        if (cls == 0) continue;

        if (cls != 1)
        {
            rlLoadIdentity();
            rlMultMatrixf(MatrixToFloat(viewMat));
            DrawMesh(*mesh, *material, transforms[i]);
            continue;
        }

        Matrix pspModel;
        memcpy(&pspModel, pg->model, sizeof(pspModel));
        Matrix drawMat = MatrixMultiply(pspModel, transforms[i]);

        rlPushMatrix();
        rlMultMatrixf(MatrixToFloat(drawMat));
        rlpspDrawThinBaked(pg, packedCol);
        rlPopMatrix();
    }
#else
    if (pspguDrawBakedBatch != NULL)
    {
        // The chunked batch keeps one driver call per 64 instances; the scratch is the
        // shared file-scope buffer (4 KiB) because a frame temp is not worth the stack here.
        float *models = rlpspBakedModels;
        PspGuBakedDraw d;
        d.verts = pg->verts;
        d.idx = pg->idx;
        d.count = (pg->idx != NULL)? pg->idxCount : pg->vertCount;
        d.fmt = pg->fmt;
        d.model = NULL;

        int n = 0;
        for (int i = 0; i < instances; i++)
        {
            rlpspComposeModel(models + n*16, (const float *)&transforms[i], vw, sc, tx, ty, tz);
            n++;
            if ((n == RLPSP_BATCH_CHUNK) || (i == instances - 1))
            {
                if (pspguDrawBakedBatch(&d, models, n) != n)
                {
                    for (int j = i - n + 1; j <= i; j++)
                    {
                        rlLoadIdentity();
                        rlMultMatrixf(MatrixToFloat(viewMat));
                        DrawMesh(*mesh, *material, transforms[j]);
                    }
                }
                n = 0;
            }
        }
    }
    else
    {
        for (int i = 0; i < instances; i++)
        {
            float out[16];
            rlpspComposeModel(out, (const float *)&transforms[i], vw, sc, tx, ty, tz);

            if (!rlpspDrawThinBakedM(pg, out, packedCol))
            {
                rlLoadIdentity();
                rlMultMatrixf(MatrixToFloat(viewMat));
                DrawMesh(*mesh, *material, transforms[i]);
            }
        }
    }
#endif

    rlPopMatrix();
    return 1;
#else
    (void)mesh; (void)material; (void)transforms; (void)instances;
    return 0;
#endif
}

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)

typedef struct {
    unsigned int *key;
    float bmin[3], bmax[3];
} PspGeBounds;

int rlpspCulling = 1;
int rlpspForceCleanHint = 0;

void rlpspSetForceCleanHint(int on) { rlpspForceCleanHint = (on != 0); }

// P10-S20: the driver exports this as a weak symbol, so a raylib built once links against
// pspgu (which honours it) and pspGL (which does not have it).
void pspSetCleanHint(int on)
{
    if (pspguSetCleanHint != NULL) pspguSetCleanHint(on);
}

void rlpspEnableCulling(int enable) { rlpspCulling = enable; }


#define PSP_GE_MAX 256
static PspGeMesh pspGe[PSP_GE_MAX];
static int pspGeCount = 0;

// P10-S22: the bake was keyed by vboId, so a procedural mesh - never uploaded, which is
// what the showcase and most DrawMesh callers use - never got one. The key is the uploaded
// array when there is one, else the vertex array itself.
// In-place vertex mutation is unsupported on this path: the bake, like the merge bounds
// cache, is computed once and never re-validated. UpdateMeshBuffer() is the one sanctioned
// route and now drops both entries, so a caller that goes through it is safe; a caller that
// writes mesh.vertices directly is not, and must call UnloadMesh() instead.
unsigned int *pspGeKey(Mesh *mesh)
{
    if (mesh == NULL) return NULL;
    if (mesh->vboId != NULL) return mesh->vboId;
    return (unsigned int *)mesh->vertices;
}

PspGeMesh *pspGeFind(unsigned int *key)
{
    if (key == NULL) return NULL;
    for (int i = 0; i < pspGeCount; i++) if (pspGe[i].key == key) return &pspGe[i];
    return NULL;
}

void pspGeRemove(unsigned int *key)
{
    for (int i = 0; i < pspGeCount; i++)
    {
        if (pspGe[i].key != key) continue;
        free(pspGe[i].verts);
        free(pspGe[i].idx);
        pspGe[i] = pspGe[pspGeCount - 1];
        pspGeCount--;
        return;
    }
}

// Packing is for the shipping driver only. pspGL does not render the same interleaved
// GL_SHORT layout (it produced no pixels in the 061 A/B), and the reference build must keep
// working from the same libraylib.a: ask the driver once and fall back to float arrays.
static int pspGeAvailable(void)
{
    static int cached = -1;
    if (cached < 0)
    {
        const char *vendor = (const char *)glGetString(GL_VENDOR);
        if (vendor == NULL) return 0;   // before GL init: ask again later
        cached = (strstr(vendor, "pspgu") != NULL);
    }
    return cached;
}

#define PSP_GE_BOUNDS_MAX 256
static PspGeBounds pspBounds[PSP_GE_BOUNDS_MAX];
static int pspBoundsCount = 0;

static PspGeBounds *pspGeFindBounds(unsigned int *key)
{
    if (key == NULL) return NULL;
    for (int i = 0; i < pspBoundsCount; i++) if (pspBounds[i].key == key) return &pspBounds[i];
    return NULL;
}

void pspGeStoreBounds(Mesh *mesh, bool dynamic)
{
    if (dynamic || (mesh->vertices == NULL) || (mesh->vertexCount <= 0) || (mesh->vboId == NULL)) return;
    if (pspGeFindBounds(mesh->vboId) != NULL) return;
    if (pspBoundsCount >= PSP_GE_BOUNDS_MAX) return;

    PspGeBounds *b = &pspBounds[pspBoundsCount];
    b->key = mesh->vboId;
    for (int c = 0; c < 3; c++) { b->bmin[c] = mesh->vertices[c]; b->bmax[c] = mesh->vertices[c]; }
    for (int i = 1; i < mesh->vertexCount; i++)
        for (int c = 0; c < 3; c++)
        {
            float v = mesh->vertices[i*3 + c];
            if (v < b->bmin[c]) b->bmin[c] = v;
            if (v > b->bmax[c]) b->bmax[c] = v;
        }
    pspBoundsCount++;
}

void pspGeRemoveBounds(unsigned int *key)
{
    for (int i = 0; i < pspBoundsCount; i++)
    {
        if (pspBounds[i].key != key) continue;
        pspBounds[i] = pspBounds[pspBoundsCount - 1];
        pspBoundsCount--;
        return;
    }
}

static void mat4Mul(float out[16], const float a[16], const float b[16])
{
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            out[c*4 + r] = a[0*4+r]*b[c*4+0] + a[1*4+r]*b[c*4+1] +
                           a[2*4+r]*b[c*4+2] + a[3*4+r]*b[c*4+3];
}

#if defined(PLATFORM_PSP)
// pspgu-only accelerators. Weak on purpose: a pspGL build resolves both to NULL and the
// cull stays scalar, so the A/B links against either driver.
extern int pspguMat4MulVfpu(float *out, const float *a, const float *b) __attribute__((weak));
extern int pspguTransformPointsVfpu(const float *m, const float *in, float *out, int count) __attribute__((weak));
static float pspCullP[16], pspCullV[16], pspCullPV[16];
static int pspCullPVValid = 0;

// P10-S52: memcmp() on MIPS is a byte loop; the 16-float compare is a word loop.
static inline int pspMat16Eq(const float *a, const float *b)
{
    const unsigned int *x = (const unsigned int *)a;
    const unsigned int *y = (const unsigned int *)b;
    unsigned int d = 0;
    for (int i = 0; i < 16; i++) d |= x[i] ^ y[i];
    return d == 0;
}
#endif

// Margins for the guard-band classification (see pspGeClassifyMesh). The clip-space Z
// range is compressed by the perspective divide, so the near/far margins are absolute
// fractions of w, not NDC percentages: at distance 24 with near 0.01, w-z is already
// 8e-4 w, and a 5 % margin excluded the whole scene (measured: 278 of 278 submitted
// instances classified dirty before this correction). The constants are needed by every
// build because the classification runs whether or not merging is compiled in.
#define PSP_MERGE_CLEAN_XY 7.9f     // inside pspgu's 8.0 guard band, with float slack
#define PSP_MERGE_CLEAN_NEAR 0.001f // w + z >= 0.1 % of w: only geometry at the eye is out
#define PSP_MERGE_CLEAN_FAR  0.00001f // w - z >= 1e-5 w: the float-order slack at the far plane

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_MERGE_DRAWS) && (PSP_MERGE_DRAWS == 1)
// The cube scene (and any DrawMesh on a mesh that was never uploaded) has no AABB in the
// cull table. Merging needs one, and the per-instance test must stay exact, so compute it
// lazily here, keyed by the vertex array. The cull does not use these entries: pulling
// un-uploaded meshes into the cull would change the pre-merge baseline this sprint is
// measured against.
#define PSP_MERGE_BOUNDS_MAX 128
static PspGeBounds pspMergeBounds[PSP_MERGE_BOUNDS_MAX];
static int pspMergeBoundsCount = 0;

static PspGeBounds *pspMergeBoundsFor(Mesh *mesh)
{
    unsigned int *key;

    if ((mesh->vertices == NULL) || (mesh->vertexCount <= 0)) return NULL;

    key = (unsigned int *)mesh->vertices;
    for (int i = 0; i < pspMergeBoundsCount; i++)
        if (pspMergeBounds[i].key == key) return &pspMergeBounds[i];

    if (pspMergeBoundsCount >= PSP_MERGE_BOUNDS_MAX) return NULL;

    PspGeBounds *b = &pspMergeBounds[pspMergeBoundsCount];

    b->key = key;
    for (int c = 0; c < 3; c++) { b->bmin[c] = mesh->vertices[c]; b->bmax[c] = mesh->vertices[c]; }
    for (int i = 1; i < mesh->vertexCount; i++)
        for (int c = 0; c < 3; c++)
        {
            float v = mesh->vertices[i*3 + c];
            if (v < b->bmin[c]) b->bmin[c] = v;
            if (v > b->bmax[c]) b->bmax[c] = v;
        }

    pspMergeBoundsCount++;
    return b;
}
#endif


// P10-S52: exact clean/cull test without an 8-corner loop. Each plane test is a linear
// form f(c) = a.x + b.y + c.z + d over the mesh AABB; its extremes are attained at the
// corner selected by the coefficient signs, so eight corners collapse into one min or max
// evaluation per plane. The rows of MVP and the three scaled w-rows are formed once, so a
// form is four adds and one box evaluation.
static __attribute__((noinline)) float pspBoxMin4(float a0, float a1, float a2, float a3,
                               const float *lo, const float *hi)
{
    float m = a3;
    m += (a0 >= 0.0f)? a0*lo[0] : a0*hi[0];
    m += (a1 >= 0.0f)? a1*lo[1] : a1*hi[1];
    m += (a2 >= 0.0f)? a2*lo[2] : a2*hi[2];
    return m;
}

static __attribute__((noinline)) float pspBoxMax4(float a0, float a1, float a2, float a3,
                               const float *lo, const float *hi)
{
    float m = a3;
    m += (a0 >= 0.0f)? a0*hi[0] : a0*lo[0];
    m += (a1 >= 0.0f)? a1*hi[1] : a1*lo[1];
    m += (a2 >= 0.0f)? a2*hi[2] : a2*lo[2];
    return m;
}

// Object classification, not just a cull: 0 = all 8 corners outside one NDC plane (skip),
// 1 = the whole AABB is inside the guard band (its vertices cannot need the clipper),
// 2 = drawn but crossing a guard-band plane (or no AABB: stay on the per-object path).
// The six clip planes are linear in clip coordinates, so testing the 8 corners proves the
// property for every vertex of the mesh -- that is what makes a merged run safe.
#if !(defined(PSP_CULL_FAST) && ((PSP_CULL_FAST == 1) || (PSP_CULL_FAST == 3)) && defined(RLPSP_NATIVE))
int pspGeClassifyMeshPV(Mesh *mesh, Matrix transform, const float *P, const float *V)
{
    if (!rlpspCulling) return 2;

    PspGeBounds *b = pspGeFindBounds(mesh->vboId);
#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_MERGE_DRAWS) && (PSP_MERGE_DRAWS == 1)
    int fromUpload = (b != NULL);
    if (b == NULL) b = pspMergeBoundsFor(mesh);
#else
    int fromUpload = 1;
#endif
    if (b == NULL) return 2;

#if defined(PSP_MERGE_DIAG)
    {
        static int diag = 0;
        if (!diag)
        {
            diag = 1;
            TraceLog(LOG_INFO, "MERGE diag vbo=%p uploadBounds=%d mergeBounds=%d culling=%d",
                     (void *)mesh->vboId, fromUpload, pspMergeBoundsCount, rlpspCulling);
        }
    }
#endif

    if (P[11] == 0.0f) return 2;                 // ortho/2D: not a 3D frustum

    float M[16];
    memcpy(M, &transform, sizeof(M));

    // P*V changes at most once per frame and M per mesh, so cache the composed pair by
    // value (two 64-byte compares) and pay one multiply per draw instead of two.
#if PSP_CULL_WORDCMP
    if (!pspCullPVValid || !pspMat16Eq(P, pspCullP) || !pspMat16Eq(V, pspCullV))
#else
    if (!pspCullPVValid || (memcmp(P, pspCullP, sizeof(P)) != 0) || (memcmp(V, pspCullV, sizeof(V)) != 0))
#endif
    {
        mat4Mul(pspCullPV, P, V);
        memcpy(pspCullP, P, 16*sizeof(float));
        memcpy(pspCullV, V, 16*sizeof(float));
        pspCullPVValid = 1;
    }

    float MVP[16];

    if ((pspguMat4MulVfpu == NULL) || !pspguMat4MulVfpu(MVP, pspCullPV, M)) mat4Mul(MVP, pspCullPV, M);


#if PSP_CULL_LINEAR
    {
        const float *lo = b->bmin, *hi = b->bmax;
        // Column-major MVP: row i, column k is MVP[k*4 + i].
        const float r00 = MVP[0],  r01 = MVP[4],  r02 = MVP[8],  r03 = MVP[12];
        const float r10 = MVP[1],  r11 = MVP[5],  r12 = MVP[9],  r13 = MVP[13];
        const float r20 = MVP[2],  r21 = MVP[6],  r22 = MVP[10], r23 = MVP[14];
        const float r30 = MVP[3],  r31 = MVP[7],  r32 = MVP[11], r33 = MVP[15];
        const float kxy = PSP_MERGE_CLEAN_XY;
        const float kn = PSP_MERGE_CLEAN_NEAR;
        const float kf = 1.0f - PSP_MERGE_CLEAN_FAR;

        // Cull first: the guard band is wider than the frustum, so a box entirely outside a
        // clip plane can still be inside the guard band (clean). The cull answer has priority.
        if (fromUpload &&
            (pspBoxMax4(r00 + r30, r01 + r31, r02 + r32, r03 + r33, lo, hi) < 0.0f ||  // x + w < 0
             pspBoxMax4(r30 - r00, r31 - r01, r32 - r02, r33 - r03, lo, hi) < 0.0f ||  // w - x < 0
             pspBoxMax4(r10 + r30, r11 + r31, r12 + r32, r13 + r33, lo, hi) < 0.0f ||  // y + w < 0
             pspBoxMax4(r30 - r10, r31 - r11, r32 - r12, r33 - r13, lo, hi) < 0.0f ||  // w - y < 0
             pspBoxMax4(r20 + r30, r21 + r31, r22 + r32, r23 + r33, lo, hi) < 0.0f ||  // z + w < 0
             pspBoxMax4(r30 - r20, r31 - r21, r32 - r22, r33 - r23, lo, hi) < 0.0f))   // w - z < 0
        {
            static unsigned int culled = 0;
            culled++;
            if ((culled % 1000) == 1) TraceLog(LOG_INFO, "CULL total=%u", culled);
            rlpspClassCull++;
            return 0;
        }

        const float w0 = kxy*r30, w1 = kxy*r31, w2 = kxy*r32, w3 = kxy*r33;
        const float n0 = kn*r30,  n1 = kn*r31,  n2 = kn*r32,  n3 = kn*r33;
        const float f0 = kf*r30,  f1 = kf*r31,  f2 = kf*r32,  f3 = kf*r33;

        int clean = (pspBoxMin4(r30, r31, r32, r33, lo, hi) > 0.0f &&                  // w > 0
                     pspBoxMin4(w0 + r00, w1 + r01, w2 + r02, w3 + r03, lo, hi) >= 0.0f &&
                     pspBoxMin4(w0 - r00, w1 - r01, w2 - r02, w3 - r03, lo, hi) >= 0.0f &&
                     pspBoxMin4(w0 + r10, w1 + r11, w2 + r12, w3 + r13, lo, hi) >= 0.0f &&
                     pspBoxMin4(w0 - r10, w1 - r11, w2 - r12, w3 - r13, lo, hi) >= 0.0f &&
                     pspBoxMin4(r20 + n0, r21 + n1, r22 + n2, r23 + n3, lo, hi) >= 0.0f &&
                     pspBoxMin4(f0 - r20, f1 - r21, f2 - r22, f3 - r23, lo, hi) >= 0.0f);

        if (clean) rlpspClassClean++; else rlpspClassDirty++;
        return clean? 1 : 2;
    }
#endif


    float c[8][4] = {
        { b->bmin[0], b->bmin[1], b->bmin[2], 1.0f }, { b->bmax[0], b->bmin[1], b->bmin[2], 1.0f },
        { b->bmin[0], b->bmax[1], b->bmin[2], 1.0f }, { b->bmax[0], b->bmax[1], b->bmin[2], 1.0f },
        { b->bmin[0], b->bmin[1], b->bmax[2], 1.0f }, { b->bmax[0], b->bmin[1], b->bmax[2], 1.0f },
        { b->bmin[0], b->bmax[1], b->bmax[2], 1.0f }, { b->bmax[0], b->bmax[1], b->bmax[2], 1.0f }
    };

    float transformed[32] __attribute__((aligned(16)));
    int haveClip = (pspguTransformPointsVfpu != NULL) &&
                   pspguTransformPointsVfpu(MVP, (const float *)c, transformed, 8);

    int allLeft = 1, allRight = 1, allDown = 1, allUp = 1, allNear = 1, allFar = 1;
    int clean = 1;
    for (int i = 0; i < 8; i++)
    {
        float x, y, z, w;

        if (haveClip)
        {
            x = transformed[i*4 + 0]; y = transformed[i*4 + 1];
            z = transformed[i*4 + 2]; w = transformed[i*4 + 3];
        }
        else
        {
            x = MVP[0]*c[i][0] + MVP[4]*c[i][1] + MVP[8]*c[i][2] + MVP[12];
            y = MVP[1]*c[i][0] + MVP[5]*c[i][1] + MVP[9]*c[i][2] + MVP[13];
            z = MVP[2]*c[i][0] + MVP[6]*c[i][1] + MVP[10]*c[i][2] + MVP[14];
            w = MVP[3]*c[i][0] + MVP[7]*c[i][1] + MVP[11]*c[i][2] + MVP[15];
        }

        if (!(x < -w)) allLeft = 0;
        if (!(x >  w)) allRight = 0;
        if (!(y < -w)) allDown = 0;
        if (!(y >  w)) allUp = 0;
        if (!(z < -w)) allNear = 0;
        if (!(z >  w)) allFar = 0;

        // Guard-band test, with a margin: the cull composes (P*V)*M and the clipper goes
        // through modelview and projection separately, so the two float orders disagree by
        // a hair near the plane. Inside 7.9w / +-0.95w the clipper cannot disagree with us,
        // and the GE's own band (8.53 NDC) covers the rest.
        if ((w <= 0.0f) ||
            !(PSP_MERGE_CLEAN_XY*w + x >= 0.0f) || !(PSP_MERGE_CLEAN_XY*w - x >= 0.0f) ||
            !(PSP_MERGE_CLEAN_XY*w + y >= 0.0f) || !(PSP_MERGE_CLEAN_XY*w - y >= 0.0f) ||
            !(z + PSP_MERGE_CLEAN_NEAR*w >= 0.0f) || !((1.0f - PSP_MERGE_CLEAN_FAR)*w - z >= 0.0f))
        {
            clean = 0;
#if defined(PSP_MERGE_DIAG)
            {
                static int diagFails = 0;
                if (diagFails < 3)
                {
                    diagFails++;
                    TraceLog(LOG_INFO, "MERGE fail corner=%d nx=%.6f ny=%.6f nz=%.6f w=%.4f",
                             i, (w != 0.0f)? x/w : 0.0f, (w != 0.0f)? y/w : 0.0f,
                             (w != 0.0f)? z/w : 0.0f, w);
                }
            }
#endif
        }
    }

    if (fromUpload && (allLeft || allRight || allDown || allUp || allNear || allFar))
    {
        static unsigned int culled = 0;
        culled++;
        if ((culled % 1000) == 1) TraceLog(LOG_INFO, "CULL total=%u", culled);
        rlpspClassCull++;
        return 0;
    }

    if (clean) rlpspClassClean++; else rlpspClassDirty++;
    return clean? 1 : 2;
}
#endif

#if defined(PSP_CULL_FAST) && ((PSP_CULL_FAST == 1) || (PSP_CULL_FAST == 3)) && defined(RLPSP_NATIVE)
// P10-S59: fast exact classifier. Reuses the native backend's cached P*V product
// (rlpspNativeGetMVPRef, invalidated by every matrix operation) and evaluates the same
// guard-band/frustum linear forms directly over the mesh AABB. The transform is read in
// raymath Matrix memory layout, avoiding MatrixToFloat's transpose and the driver's
// per-call clipBuildVm transpose; the linear form itself avoids the 8-corner VFPU array.
static int pspGeClassifyFastCore(Mesh *mesh, const Matrix *transform, const float *pv)
{
    if (!rlpspCulling) return 2;

    PspGeBounds *b = pspGeFindBounds(mesh->vboId);
#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_MERGE_DRAWS) && (PSP_MERGE_DRAWS == 1)
    int fromUpload = (b != NULL);
    if (b == NULL) b = pspMergeBoundsFor(mesh);
#else
    int fromUpload = 1;
#endif
    if (b == NULL) return 2;

    const float *t = (const float *)transform;
    float mvp[16];

    // out = pv * MatrixToFloat(transform), written straight from the raymath memory order:
    // MatrixToFloat(transform)[c*4+k] == transform_mem[k*4+c], matching mat4Mul's order.
    for (int c = 0; c < 4; c++)
    {
        for (int r = 0; r < 4; r++)
        {
            mvp[c*4 + r] = pv[0*4 + r]*t[0*4 + c] + pv[1*4 + r]*t[1*4 + c] +
                           pv[2*4 + r]*t[2*4 + c] + pv[3*4 + r]*t[3*4 + c];
        }
    }

    const float *lo = b->bmin, *hi = b->bmax;
    const float r00 = mvp[0],  r01 = mvp[4],  r02 = mvp[8],  r03 = mvp[12];
    const float r10 = mvp[1],  r11 = mvp[5],  r12 = mvp[9],  r13 = mvp[13];
    const float r20 = mvp[2],  r21 = mvp[6],  r22 = mvp[10], r23 = mvp[14];
    const float r30 = mvp[3],  r31 = mvp[7],  r32 = mvp[11], r33 = mvp[15];
    const float kxy = PSP_MERGE_CLEAN_XY;
    const float kn = PSP_MERGE_CLEAN_NEAR;
    const float kf = 1.0f - PSP_MERGE_CLEAN_FAR;

#if defined(PSP_CULL_FAST) && (PSP_CULL_FAST == 3)
    // P10-S60 hybrid arm: accept as clean only an instance proven wholly inside the visible
    // clip window (1.0*w, stricter than the 7.9 guard band) with the same near/far margins.
    // Such an instance is also not culled and is inside the guard band, so the exact core
    // would return class 1: the accepted set is a strict subset of exact clean, class
    // counters stay identical to =1, and no off-screen instance is pulled into the merge
    // batch. Anything not proven interior falls through to the exact cull/clean/dirty code.
    {
        const float n0 = kn*r30, n1 = kn*r31, n2 = kn*r32, n3 = kn*r33;
        const float f0 = kf*r30, f1 = kf*r31, f2 = kf*r32, f3 = kf*r33;

        int interior = (pspBoxMin4(r30, r31, r32, r33, lo, hi) > 0.0f &&
                        pspBoxMin4(r30 + r00, r31 + r01, r32 + r02, r33 + r03, lo, hi) >= 0.0f &&
                        pspBoxMin4(r30 - r00, r31 - r01, r32 - r02, r33 - r03, lo, hi) >= 0.0f &&
                        pspBoxMin4(r30 + r10, r31 + r11, r32 + r12, r33 + r13, lo, hi) >= 0.0f &&
                        pspBoxMin4(r30 - r10, r31 - r11, r32 - r12, r33 - r13, lo, hi) >= 0.0f &&
                        pspBoxMin4(r20 + n0, r21 + n1, r22 + n2, r23 + n3, lo, hi) >= 0.0f &&
                        pspBoxMin4(f0 - r20, f1 - r21, f2 - r22, f3 - r23, lo, hi) >= 0.0f);

        if (interior)
        {
            rlpspClassClean++;
            return 1;
        }
    }
#endif

    if (fromUpload &&
        (pspBoxMax4(r00 + r30, r01 + r31, r02 + r32, r03 + r33, lo, hi) < 0.0f ||
         pspBoxMax4(r30 - r00, r31 - r01, r32 - r02, r33 - r03, lo, hi) < 0.0f ||
         pspBoxMax4(r10 + r30, r11 + r31, r12 + r32, r13 + r33, lo, hi) < 0.0f ||
         pspBoxMax4(r30 - r10, r31 - r11, r32 - r12, r33 - r13, lo, hi) < 0.0f ||
         pspBoxMax4(r20 + r30, r21 + r31, r22 + r32, r23 + r33, lo, hi) < 0.0f ||
         pspBoxMax4(r30 - r20, r31 - r21, r32 - r22, r33 - r23, lo, hi) < 0.0f))
    {
        static unsigned int culled = 0;
        culled++;
        if ((culled % 1000) == 1) TraceLog(LOG_INFO, "CULL total=%u", culled);
        rlpspClassCull++;
        return 0;
    }

    const float w0 = kxy*r30, w1 = kxy*r31, w2 = kxy*r32, w3 = kxy*r33;
    const float n0 = kn*r30,  n1 = kn*r31,  n2 = kn*r32,  n3 = kn*r33;
    const float f0 = kf*r30,  f1 = kf*r31,  f2 = kf*r32,  f3 = kf*r33;

    int clean = (pspBoxMin4(r30, r31, r32, r33, lo, hi) > 0.0f &&
                 pspBoxMin4(w0 + r00, w1 + r01, w2 + r02, w3 + r03, lo, hi) >= 0.0f &&
                 pspBoxMin4(w0 - r00, w1 - r01, w2 - r02, w3 - r03, lo, hi) >= 0.0f &&
                 pspBoxMin4(w0 + r10, w1 + r11, w2 + r12, w3 + r13, lo, hi) >= 0.0f &&
                 pspBoxMin4(w0 - r10, w1 - r11, w2 - r12, w3 - r13, lo, hi) >= 0.0f &&
                 pspBoxMin4(r20 + n0, r21 + n1, r22 + n2, r23 + n3, lo, hi) >= 0.0f &&
                 pspBoxMin4(f0 - r20, f1 - r21, f2 - r22, f3 - r23, lo, hi) >= 0.0f);

    if (clean) rlpspClassClean++; else rlpspClassDirty++;
    return clean? 1 : 2;
}

int pspGeClassifyMeshPV(Mesh *mesh, Matrix transform, const float *P, const float *V)
{
    if (!rlpspCulling) return 2;
    if (P[11] == 0.0f) return 2;

    float pv[16];
    mat4Mul(pv, P, V);
    return pspGeClassifyFastCore(mesh, &transform, pv);
}
// Keep the fast path's code footprint equal to the legacy classifier region it replaces
// (PSP_CULL_FAST=0) so hot draw/trig function addresses are unchanged for a matched A/B.
static const unsigned char pspCullLayoutPad[440] __attribute__((used, section(".text"))) = { 1 };

#endif

int pspGeClassifyMeshRef(Mesh *mesh, const Matrix *transform)
{
#if defined(PSP_CULL_FAST) && ((PSP_CULL_FAST == 1) || (PSP_CULL_FAST == 3)) && defined(RLPSP_NATIVE)
    int perspective = 0;
    const float *pv = rlpspNativeGetMVPRef(&perspective);

    if (!perspective) return 2;
    return pspGeClassifyFastCore(mesh, transform, pv);
#else
    GLfloat P[16], V[16];
#if defined(RLPSP_NATIVE)
    {
        Matrix nativeP = rlGetMatrixProjection();
        Matrix nativeV = rlGetMatrixModelview();
        memcpy(P, &nativeP, sizeof(P));
        memcpy(V, &nativeV, sizeof(V));
    }
#else
    glGetFloatv(GL_PROJECTION_MATRIX, P);
    glGetFloatv(GL_MODELVIEW_MATRIX, V);
#endif
    return pspGeClassifyMeshPV(mesh, *transform, P, V);
#endif
}

int pspGeClassifyMesh(Mesh *mesh, Matrix transform)
{
    return pspGeClassifyMeshRef(mesh, &transform);
}

// P10-S52: the thin per-object clean test. A model-space sphere is conservative in both
// directions: if the sphere is fully outside one clip plane the mesh is too, and if its
// projected bound is inside 7.9 of the guard band every vertex is. One mat-vec plus four row
// norms replaces the eight corner transforms of the exact classifier; anything it cannot
// prove goes back to the dirty path, which keeps the software clip.
int pspGeSphereClassify(PspGeMesh *pg, Matrix transform)
{
    if (!rlpspCulling || (pg == NULL)) return 2;

    GLfloat P[16], V[16];
#if defined(RLPSP_NATIVE)
    {
        Matrix nativeP = rlGetMatrixProjection();
        Matrix nativeV = rlGetMatrixModelview();
        memcpy(P, &nativeP, sizeof(P));
        memcpy(V, &nativeV, sizeof(V));
    }
#else
    glGetFloatv(GL_PROJECTION_MATRIX, P);
    glGetFloatv(GL_MODELVIEW_MATRIX, V);
#endif
    if (P[11] == 0.0f) return 2;

    float M[16];
    memcpy(M, &transform, sizeof(M));

    if (!pspCullPVValid || (memcmp(P, pspCullP, sizeof(P)) != 0) || (memcmp(V, pspCullV, sizeof(V)) != 0))
    {
        mat4Mul(pspCullPV, P, V);
        memcpy(pspCullP, P, 16*sizeof(float));
        memcpy(pspCullV, V, 16*sizeof(float));
        pspCullPVValid = 1;
    }

    float MVP[16];
    if ((pspguMat4MulVfpu == NULL) || !pspguMat4MulVfpu(MVP, pspCullPV, M)) mat4Mul(MVP, pspCullPV, M);

    const float cx = pg->bsphere[0], cy = pg->bsphere[1], cz = pg->bsphere[2], r = pg->bsphere[3];

    // Column-major: row i is MVP[i], MVP[4+i], MVP[8+i], MVP[12+i].
    float wx = MVP[0]*cx + MVP[4]*cy + MVP[8]*cz + MVP[12];
    float wy = MVP[1]*cx + MVP[5]*cy + MVP[9]*cz + MVP[13];
    float wz = MVP[2]*cx + MVP[6]*cy + MVP[10]*cz + MVP[14];
    float ww = MVP[3]*cx + MVP[7]*cy + MVP[11]*cz + MVP[15];

    // Per-axis bounds. The sphere maps into [c - r*|row|, c + r*|row|] in each clip
    // coordinate, so each plane gets its own radius instead of the max over all four rows
    // (the first version used the max and marked a quarter of the scene dirty).
    float rx = r*sqrtf(MVP[0]*MVP[0] + MVP[4]*MVP[4] + MVP[8]*MVP[8]);
    float ry = r*sqrtf(MVP[1]*MVP[1] + MVP[5]*MVP[5] + MVP[9]*MVP[9]);
    float rz = r*sqrtf(MVP[2]*MVP[2] + MVP[6]*MVP[6] + MVP[10]*MVP[10]);
    float rw = r*sqrtf(MVP[3]*MVP[3] + MVP[7]*MVP[7] + MVP[11]*MVP[11]);

    // Cull: every point outside one plane. The w bound moves with the sign of the plane.
    if ((wx + rx + ww + rw < 0.0f) || (wx - rx - ww - rw > 0.0f) ||
        (wy + ry + ww + rw < 0.0f) || (wy - ry - ww - rw > 0.0f) ||
        (wz + rz + ww + rw < 0.0f) || (wz - rz - ww - rw > 0.0f)) return 0;

    // Clean: the whole sphere inside 7.9 of the guard band and the near/far margins.
    float wmin = ww - rw;

    if ((wmin > 0.0f) &&
        ((PSP_MERGE_CLEAN_XY*wmin - (fabsf(wx) + rx)) >= 0.0f) &&
        ((PSP_MERGE_CLEAN_XY*wmin - (fabsf(wy) + ry)) >= 0.0f) &&
        ((wz - rz) + PSP_MERGE_CLEAN_NEAR*wmin >= 0.0f) &&
        (((1.0f - PSP_MERGE_CLEAN_FAR)*wmin) - (wz + rz) >= 0.0f)) return 1;

    return 2;
}

//------------------------------------------------------------------------------------
// Sprint 078 (P10-S11): merged clean runs
//------------------------------------------------------------------------------------
// DrawMesh appends a clean instance -- its AABB is inside the guard band, so none of its
// vertices can need the clipper -- to a run with the same mesh, texture and material
// colour. At flush the run is expanded into world space and drawn with one call. The
// camera's modelview is not touched (the per-object path multiplies the model on top of
// it; here the model is already in the vertices), so the GE applies the same view and
// projection it applies per object. Expansion is float32 where the per-object path lets
// the GE transform in float24, so pixel parity is measured, not assumed (T4).
#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11) && defined(PSP_MERGE_DRAWS) && (PSP_MERGE_DRAWS == 1)

#ifndef GL_VERTEX_ARRAY
    #define GL_VERTEX_ARRAY         0x8074
    #define GL_NORMAL_ARRAY         0x8075
    #define GL_TEXTURE_COORD_ARRAY  0x8078
#endif

#define PSP_MERGE_MAX_VERTS 8192
#define PSP_MERGE_MAX_IDX   24576
#define PSP_MERGE_MAX_INST  1024
#define PSP_MERGE_STRIDE    32          // uv 0, normal 8, position 20 (GU's order, no colour)
#define PSP_MERGE_CLEAN     1u
#define PSP_MERGE_LIST_OWNED 2u         // P10-S53: run built in this list's arena

extern int pspguDrawMergedArrays(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                 GLsizei vertexCount, const GLvoid *verts,
                                 unsigned int flags) __attribute__((weak));
extern int pspguArenaRoom(void) __attribute__((weak));
// P10-S28: draw the run from raylib's own buffer. Absent on pspGL, and on a pspgu too old
// to have it, so every use is guarded by the pointer being non-NULL.
extern int pspguMergeSlot(void) __attribute__((weak));
extern void *pspguMergeAlloc(unsigned int bytes) __attribute__((weak));
extern int pspguDrawMergedArraysPinned(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                       GLsizei vertexCount, const GLvoid *verts, int slot,
                                       unsigned int flags) __attribute__((weak));
extern void pspguMergeSlotStats(unsigned int *calls, unsigned int *mismatches) __attribute__((weak));

// P10-S48 (N2): the native build uses the GU variants, which skip the driver's CPU matrix
// upload and leave the GUM matrices current.
#if defined(RLPSP_NATIVE)
extern int pspguDrawMergedArraysGU(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                   GLsizei vertexCount, const GLvoid *verts,
                                   unsigned int flags, const float *mvp) __attribute__((weak));
extern int pspguDrawMergedArraysPinnedGU(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                         GLsizei vertexCount, const GLvoid *verts, int slot,
                                         unsigned int flags, const float *mvp) __attribute__((weak));
#define PSP_DRAW_MERGED_ARRAYS        pspguDrawMergedArraysGU
#define PSP_DRAW_MERGED_ARRAYS_PINNED pspguDrawMergedArraysPinnedGU
#else
#define PSP_DRAW_MERGED_ARRAYS        pspguDrawMergedArrays
#define PSP_DRAW_MERGED_ARRAYS_PINNED pspguDrawMergedArraysPinned
#endif

typedef struct {
    Mesh mesh;
    unsigned int tex;
    unsigned int color;
    int valid;
    int instances;
    Matrix xf[PSP_MERGE_MAX_INST];
    float view[16];                     // modelview at the first instance
} PspMergeRun;

static PspMergeRun pspMergeRun;
// P10-S28: one buffer per list the driver may be filling. The slot is the driver's list
// index, so the buffer being written is one whose previous list has already completed
// (pspguBeginFrame waits for it). 64-byte aligned: a cache writeback starts on a line.
#ifndef PSP_MERGE_SLOTS
    #define PSP_MERGE_SLOTS 2
#endif
static unsigned char pspMergeVerts[PSP_MERGE_SLOTS][PSP_MERGE_MAX_VERTS*PSP_MERGE_STRIDE] __attribute__((aligned(64)));
static unsigned short pspMergeIdx[PSP_MERGE_SLOTS][PSP_MERGE_MAX_IDX] __attribute__((aligned(64)));

static int pspMergeDirectAvailable(void)
{
#if defined(PSP_MERGE_DIRECT) && (PSP_MERGE_DIRECT == 1)
    return (pspguDrawMergedArraysPinned != NULL) && (pspguMergeSlot != NULL);
#else
    return 0;
#endif
}

static int pspMergeActive(void)
{
    static int cached = -1;

    if (cached < 0) cached = (pspguDrawMergedArrays != NULL)? 1 : 0;

    return cached;
}

static unsigned int pspMergeTex(Material *material)
{
    return (unsigned int)material->maps[MATERIAL_MAP_DIFFUSE].texture.id;
}

static unsigned int pspMergeColor(Material *material)
{
    Color c = material->maps[MATERIAL_MAP_DIFFUSE].color;

    return (unsigned int)c.r | ((unsigned int)c.g << 8) | ((unsigned int)c.b << 16) | ((unsigned int)c.a << 24);
}

// Eligibility for the run, minus the key: the classification already proved the instance
// clean, which also proves an AABB existed. Everything here is a precondition for
// reproducing the per-object transform exactly.
int pspMergeEligible(Mesh *mesh, Material *material, Matrix transform)
{
    const float *f;
    float sx, sy, sz;

    if (!pspMergeActive() || !rlpspCulling) return 0;
    if ((mesh->vertices == NULL) || (mesh->indices == NULL)) return 0;
    if ((mesh->texcoords == NULL) || (mesh->normals == NULL)) return 0;
    if ((mesh->colors != NULL) || (mesh->animVertices != NULL) || (mesh->animNormals != NULL)) return 0;
    if ((mesh->vertexCount <= 0) || (mesh->triangleCount <= 0)) return 0;
    if ((mesh->vertexCount > PSP_MERGE_MAX_VERTS/2) || (mesh->triangleCount*3 > PSP_MERGE_MAX_IDX/2)) return 0;

    // Translation + rotation + uniform scale only: the normal is rotated by the basis
    // vectors, which is exact only when the three lengths agree.
    f = (const float *)&transform;      // same layout as MatrixToFloatV, no 64 B copy
    sx = f[0]*f[0] + f[1]*f[1] + f[2]*f[2];
    sy = f[4]*f[4] + f[5]*f[5] + f[6]*f[6];
    sz = f[8]*f[8] + f[9]*f[9] + f[10]*f[10];
    if ((sx <= 1e-8f) || (sy <= 1e-8f) || (sz <= 1e-8f)) return 0;
    if ((fabsf(sx - sy) > 0.01f*sx) || (fabsf(sx - sz) > 0.01f*sx)) return 0;
    if (fabsf(f[0]*f[4] + f[1]*f[5] + f[2]*f[6]) > 0.01f*sx) return 0;
    if (fabsf(f[0]*f[8] + f[1]*f[9] + f[2]*f[10]) > 0.01f*sx) return 0;
    if (fabsf(f[4]*f[8] + f[5]*f[9] + f[6]*f[10]) > 0.01f*sx) return 0;

    (void)material;
    return 1;
}

static int pspMergeKeyMatches(Mesh *mesh, unsigned int tex, unsigned int color)
{
    PspMergeRun *r = &pspMergeRun;

    return r->valid && (r->mesh.vertices == mesh->vertices) && (r->mesh.indices == mesh->indices) &&
           (r->tex == tex) && (r->color == color);
}

// One more instance must fit both our buffers and the driver's arena: the extension copies
// the run into the per-list arena, and a run that does not fit is replayed per object.
int pspMergeRoom(Mesh *mesh)
{
    PspMergeRun *r = &pspMergeRun;
    int vc = mesh->vertexCount, ic = mesh->triangleCount*3;
    unsigned int need = (unsigned int)vc*PSP_MERGE_STRIDE + (unsigned int)ic*2 + 128;

    if (r->instances >= PSP_MERGE_MAX_INST) return 0;
    if (((r->instances + 1)*vc) > PSP_MERGE_MAX_VERTS) return 0;
    if (((r->instances + 1)*ic) > PSP_MERGE_MAX_IDX) return 0;
    // The pinned path copies nothing, so the arena wall does not apply to it.
    if (!pspMergeDirectAvailable() && (pspguArenaRoom != NULL) && (pspguArenaRoom() < (int)need)) return 0;

    return 1;
}

void rlpspMergeFlush(void);     // defined below; declared in rlgl.h for the flush hooks

void pspMergeAppend(Mesh *mesh, Material *material, Matrix transform)
{
    PspMergeRun *r = &pspMergeRun;
    unsigned int tex = pspMergeTex(material), color = pspMergeColor(material);

    if (!pspMergeKeyMatches(mesh, tex, color))
    {
        rlpspMergeFlush();
#if defined(PSP_MERGE_GE) && (PSP_MERGE_GE == 1)
        // P10-S58: procedural meshes drawn through the standard merge path never reached
        // DrawMesh's lazy bake (the merge branch returns first), so the GE-batch flush would
        // always miss its PspGeMesh. Bake once per new run; pspGePack ignores repeats.
        if (pspGeFind(pspGeKey(mesh)) == NULL) pspGePack(mesh, false);
#endif
        r->valid = 1;
        r->instances = 0;
        r->mesh = *mesh;
        r->tex = tex;
        r->color = color;
#if defined(RLPSP_NATIVE)
        {
            Matrix view = rlGetMatrixModelview();
            memcpy(r->view, &view, sizeof(r->view));
        }
#else
        glGetFloatv(GL_MODELVIEW_MATRIX, r->view);
#endif
    }

    r->xf[r->instances++] = transform;
}

static void pspMergeBuild(Mesh *mesh, int vc, int ic, unsigned char *verts,
                          unsigned short *idx, int slot, int reuseIdx)
{
    PspMergeRun *r = &pspMergeRun;
    unsigned char *v = verts;

    // P10-S26 T2: the merged index run depends only on (ic, vc, mesh->indices) - never on
    // the instance transforms - so a frame whose run key and instance count are unchanged
    // can keep the buffer built last time. The prefix for k < instances is identical; a
    // larger run is rebuilt because its tail was never written.
    // P10-S53: only the persistent per-slot buffer can reuse indices; an arena buffer is a
    // fresh range every frame, so keep the cached index block in a static template and copy
    // it into the arena. The two templates let two alternating run keys (cool/warm) hit.
#ifndef PSP_MERGE_IDX_REUSE
    #define PSP_MERGE_IDX_REUSE 1
#endif
    int rebuildIdx = 1;
    int tpl = slot;
#if PSP_MERGE_IDX_REUSE
    // P10-S28: per slot. Two slots alternate, so a run key that matched in the other slot
    // says nothing about this buffer - keying globally would draw stale indices.
    static int lastIc[PSP_MERGE_SLOTS], lastVc[PSP_MERGE_SLOTS], lastInstances[PSP_MERGE_SLOTS];
    static const unsigned short *lastSrc[PSP_MERGE_SLOTS];
    static unsigned int idxSkips[PSP_MERGE_SLOTS];
    static int inited = 0;
    static int nextTpl = 0;

    if (!inited) { for (int i = 0; i < PSP_MERGE_SLOTS; i++) { lastIc[i] = -1; lastVc[i] = -1; lastInstances[i] = -1; } inited = 1; }

    if (reuseIdx)
    {
        tpl = slot;
        rebuildIdx = !((ic == lastIc[tpl]) && (vc == lastVc[tpl]) && (mesh->indices == lastSrc[tpl]) &&
                       (r->instances <= lastInstances[tpl]));

        if (rebuildIdx)
        {
            lastIc[tpl] = ic; lastVc[tpl] = vc; lastSrc[tpl] = mesh->indices; lastInstances[tpl] = r->instances;
            idxSkips[tpl] = 0;
        }
        else if (++idxSkips[tpl] == 400)
        {
            TraceLog(LOG_INFO, "PSP: merged index run reused %u frames in a row (ic=%d slot=%d)", idxSkips[tpl], ic, tpl);
        }
    }
    else
    {
        // Arena run: find a matching template, else refill the next template.
        tpl = -1;
        for (int i = 0; i < PSP_MERGE_SLOTS; i++)
        {
            if ((ic == lastIc[i]) && (vc == lastVc[i]) && (mesh->indices == lastSrc[i]) &&
                (r->instances <= lastInstances[i]))
            {
                tpl = i;
                break;
            }
        }
        if (tpl >= 0)
        {
            rebuildIdx = 0;
        }
        else
        {
            tpl = nextTpl;
            nextTpl = (nextTpl + 1) % PSP_MERGE_SLOTS;
            lastIc[tpl] = ic; lastVc[tpl] = vc; lastSrc[tpl] = mesh->indices; lastInstances[tpl] = r->instances;
            idxSkips[tpl] = 0;
            rebuildIdx = 1;
        }
    }
#else
    (void)reuseIdx;
    (void)slot;
    tpl = slot;
    rebuildIdx = 1;
#endif
    unsigned short *idxOut = (reuseIdx || !PSP_MERGE_IDX_REUSE)? idx : pspMergeIdx[tpl];

#ifndef PSP_MERGE_FAST_NORMAL
    #define PSP_MERGE_FAST_NORMAL 0
#endif

    for (int k = 0; k < r->instances; k++)
    {
        const float *f = (const float *)&r->xf[k];
        const float *p = mesh->vertices, *n = mesh->normals, *uv = mesh->texcoords;
#if PSP_MERGE_FAST_NORMAL
        // pspMergeEligible proved uniform scale and an orthogonal basis, so for a unit normal
        // |M*n| = sqrt(sx). One reciprocal per instance replaces a sqrtf per vertex - but only
        // when the basis is uniform to 0.1 %; the key tolerates 1 %, and inside that band the
        // per-vertex normalize stays the exact branch.
        float sx = f[0]*f[0] + f[1]*f[1] + f[2]*f[2];
        float sy = f[4]*f[4] + f[5]*f[5] + f[6]*f[6];
        float sz = f[8]*f[8] + f[9]*f[9] + f[10]*f[10];
        int fastNormal = (sx > 1e-8f) &&
                         (fabsf(sx - sy) <= 0.001f*sx) && (fabsf(sx - sz) <= 0.001f*sx);
        float ninv = fastNormal? (1.0f/sqrtf(sx)) : 1.0f;
#endif

#if PSP_MERGE_FAST_NORMAL
        // Two loop variants rather than a per-vertex branch: the branch cost 2.3 ms/frame at
        // 400 cubes when it sat inside the loop.
        if (fastNormal)
        {
            for (int j = 0; j < vc; j++, v += PSP_MERGE_STRIDE)
            {
                float nx = n[j*3 + 0], ny = n[j*3 + 1], nz = n[j*3 + 2];
                float *o = (float *)v;

                o[0] = uv[j*2 + 0];
                o[1] = uv[j*2 + 1];
                o[2] = (nx*f[0] + ny*f[4] + nz*f[8])*ninv;
                o[3] = (nx*f[1] + ny*f[5] + nz*f[9])*ninv;
                o[4] = (nx*f[2] + ny*f[6] + nz*f[10])*ninv;
                o[5] = p[j*3 + 0]*f[0] + p[j*3 + 1]*f[4] + p[j*3 + 2]*f[8] + f[12];
                o[6] = p[j*3 + 0]*f[1] + p[j*3 + 1]*f[5] + p[j*3 + 2]*f[9] + f[13];
                o[7] = p[j*3 + 0]*f[2] + p[j*3 + 1]*f[6] + p[j*3 + 2]*f[10] + f[14];
            }
        }
        else
#endif
        {
            for (int j = 0; j < vc; j++, v += PSP_MERGE_STRIDE)
            {
                float nx = n[j*3 + 0], ny = n[j*3 + 1], nz = n[j*3 + 2];
                float wx = nx*f[0] + ny*f[4] + nz*f[8];
                float wy = nx*f[1] + ny*f[5] + nz*f[9];
                float wz = nx*f[2] + ny*f[6] + nz*f[10];
                float len = sqrtf(wx*wx + wy*wy + wz*wz);
                float *o = (float *)v;

                if (len > 1e-8f) { len = 1.0f/len; wx *= len; wy *= len; wz *= len; }

                o[0] = uv[j*2 + 0];
                o[1] = uv[j*2 + 1];
                o[2] = wx; o[3] = wy; o[4] = wz;
                o[5] = p[j*3 + 0]*f[0] + p[j*3 + 1]*f[4] + p[j*3 + 2]*f[8] + f[12];
                o[6] = p[j*3 + 0]*f[1] + p[j*3 + 1]*f[5] + p[j*3 + 2]*f[9] + f[13];
                o[7] = p[j*3 + 0]*f[2] + p[j*3 + 1]*f[6] + p[j*3 + 2]*f[10] + f[14];
            }
        }

        if (rebuildIdx)
            for (int j = 0; j < ic; j++) idxOut[k*ic + j] = (unsigned short)(mesh->indices[j] + k*vc);
    }

#if PSP_MERGE_IDX_REUSE
    if (!reuseIdx && (idx != idxOut))
        memcpy(idx, idxOut, (size_t)r->instances*ic*sizeof(unsigned short));
#endif
}

#if defined(PSP_MERGE_GE) && (PSP_MERGE_GE == 1) && defined(RLPSP_NATIVE)
// P10-S58: flush the merge run through the baked GE-transform batch instead of expanding
// every instance into world-space vertices. Reuses the same PspGeMesh and modelview
// composition convention as DrawMeshInstanced; the run's view was captured at append and
// is checked by the caller. Returns 1 when all instances were submitted, 0 when the caller
// must take the existing CPU-expanded merged path (missing bake/driver or first chunk
// refused). The driver contract returns count for a submitted batch or 0 before drawing.
static int pspMergeGeBatch(PspGeMesh *pg)
{
    PspMergeRun *r = &pspMergeRun;
    int vc = (int)r->mesh.vertexCount;
    int ic = (int)r->mesh.triangleCount*3;
    const float *vw = r->view;
    const float *pm;
    float sc, tx, ty, tz;
    PspGuBakedDraw d;
    float *models = rlpspBakedModels;
    int done = 0;

    if ((pspguDrawBakedBatch == NULL) || (pg == NULL) || (pg->verts == NULL) ||
        (pg->fmt == 0) || (pg->idx == NULL) || (pg->vertCount != vc) || (pg->idxCount != ic))
        return 0;

    pm = pg->model;                 // raymath Matrix memory: m12/m13/m14 at 3/7/11
    sc = pm[0];
    tx = pm[3];
    ty = pm[7];
    tz = pm[11];

    d.verts = pg->verts;
    d.idx = pg->idx;
    d.count = pg->idxCount;
    d.fmt = pg->fmt;
    d.model = NULL;

    rlPspBatchFlush();
    if (r->tex > 0) rlEnableTexture(r->tex); else rlDisableTexture();
    glColor4ub((unsigned char)(r->color & 0xFF), (unsigned char)((r->color >> 8) & 0xFF),
               (unsigned char)((r->color >> 16) & 0xFF), (unsigned char)((r->color >> 24) & 0xFF));
    pspGeWhiteColorGuard(r->color);

    // Projection/GUM state must be current before the driver writes GU_MODEL per instance.
    rlpspNativeMathFlush();
    rlPushMatrix();

    for (int i = 0; i < r->instances; )
    {
        int n = r->instances - i;
        int got;

        if (n > RLPSP_BATCH_CHUNK) n = RLPSP_BATCH_CHUNK;
        for (int j = 0; j < n; j++)
            rlpspComposeModel(models + j*16, (const float *)&r->xf[i + j], vw, sc, tx, ty, tz);

        got = pspguDrawBakedBatch(&d, models, n);
        if (got != n)
        {
            if (done == 0)
            {
                // No draw was submitted: restore the model stack and let the caller take
                // the existing merged path.
                rlPopMatrix();
                rlpspNativeMathFlush();
                return 0;
            }
            // The driver validates every argument before its draw loop, so a later chunk
            // cannot fail after an accepted one; keep the guard explicit for future drivers.
            {
                static int partialLogged = 0;
                if (!partialLogged)
                {
                    partialLogged = 1;
                    TraceLog(LOG_WARNING, "MERGEBATCH partial failure done=%d n=%d", done, n);
                }
            }
            break;
        }
        done += n;
        i += n;
    }

    // The driver leaves GU_MODEL at the last instance's matrix; pop restores the GUM
    // modelview and the flush pushes it back to the GE for the next DrawMesh/DrawModel.
    rlPopMatrix();
    rlpspNativeMathFlush();
    rlDisableTexture();
    return 1;
}
#else
static int pspMergeGeBatch(PspGeMesh *pg)
{
    (void)pg;
    return 0;
}
#endif

// Replay for the case the extension declines (arena full, older driver): the same generic
// path DrawMesh would have taken, one instance at a time.
static void pspMergeReplay(Mesh *mesh, int vc, int ic)
{
    PspMergeRun *r = &pspMergeRun;

    if (r->tex > 0) rlEnableTexture(r->tex); else rlDisableTexture();
    glColor4ub((unsigned char)(r->color & 0xFF), (unsigned char)((r->color >> 8) & 0xFF),
               (unsigned char)((r->color >> 16) & 0xFF), (unsigned char)((r->color >> 24) & 0xFF));

    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, mesh->vertices);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, 0, mesh->texcoords);
    glEnableClientState(GL_NORMAL_ARRAY);
    glNormalPointer(GL_FLOAT, 0, mesh->normals);

    for (int k = 0; k < r->instances; k++)
    {
        rlPushMatrix();
        rlMultMatrixf((const float *)&r->xf[k]);
        if (mesh->indices != NULL) rlDrawVertexArrayElements(0, ic, mesh->indices);
        else rlDrawVertexArray(0, vc);
        rlPopMatrix();
    }

    rlDisableStatePointer(GL_VERTEX_ARRAY);
    rlDisableStatePointer(GL_TEXTURE_COORD_ARRAY);
    rlDisableStatePointer(GL_NORMAL_ARRAY);
    rlDisableTexture();
}

void rlpspMergeFlush(void)
{
    PspMergeRun *r = &pspMergeRun;
    int vc, ic, merged = 0;
    float mv[16];

    if (!r->valid || (r->instances <= 0)) { r->valid = 0; r->instances = 0; return; }

    vc = (int)r->mesh.vertexCount;
    ic = r->mesh.triangleCount*3;

#if defined(PSP_MERGE_DIAG)
    {
        static int lg = 0;
        if (lg < 6) { lg++; TraceLog(LOG_INFO, "MERGE run colour=%08x instances=%d", r->color, r->instances); }
    }
#endif

    // The run's vertices are world space; drawing them under a different modelview than the
    // one the instances were submitted under would move every instance in the run.
#if defined(RLPSP_NATIVE)
    {
        Matrix view = rlGetMatrixModelview();
        memcpy(mv, &view, sizeof(mv));
    }
#else
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
#endif

    if (memcmp(mv, r->view, sizeof(mv)) == 0)
    {
#if defined(PSP_MERGE_GE) && (PSP_MERGE_GE == 1) && defined(RLPSP_NATIVE)
        PspGeMesh *pg = pspGeFind(pspGeKey(&r->mesh));
        if (pspMergeGeBatch(pg))
        {
            rlpspMergeRuns++;
            rlpspMergeInstances += (unsigned int)r->instances;
            rlpspMergeGeBatches++;
            rlpspMergeGeInstances += (unsigned int)r->instances;
            if ((rlpspMergeGeBatches % 200) == 0)
                TraceLog(LOG_INFO, "MERGEBATCH batches=%u instances=%u fallbacks=%u",
                         rlpspMergeGeBatches, rlpspMergeGeInstances, rlpspMergeGeFallbacks);
            r->valid = 0;
            r->instances = 0;
            return;
        }
        rlpspMergeGeFallbacks++;
#endif
    }

    if ((memcmp(mv, r->view, sizeof(mv)) == 0) && (PSP_DRAW_MERGED_ARRAYS != NULL))
    {
#if defined(PSP_MERGE_DIAG)
        TraceLog(LOG_INFO, "MERGEFLUSH inst=%d tex=%u viewmatch=1", r->instances, r->tex);
#endif
#if defined(PSP_CALL_PROBE)
        SceInt64 _b0 = rlpspProbeNow();
#endif
        // P10-S28/P10-S53: build into the current list's arena when the driver can supply
        // it (async queue), otherwise the persistent per-list slot as before.
        int slot = 0;
        int direct = pspMergeDirectAvailable();
        int owned = 0;
        unsigned char *vertsBuf = NULL;
        unsigned short *idxBuf = NULL;

        if (direct)
        {
            int s = pspguMergeSlot();
            if ((s >= 0) && (s < PSP_MERGE_SLOTS)) slot = s; else direct = 0;
        }
        if (direct && (pspguMergeAlloc != NULL))
        {
            unsigned int vb = (unsigned int)r->instances*vc*PSP_MERGE_STRIDE;
            unsigned int ib = (unsigned int)r->instances*ic*2;
            unsigned char *av = (unsigned char *)pspguMergeAlloc(vb);
            unsigned short *ai = (av != NULL)? (unsigned short *)pspguMergeAlloc(ib) : NULL;

            if ((av != NULL) && (ai != NULL))
            {
                int s = pspguMergeSlot();
                if ((s >= 0) && (s < PSP_MERGE_SLOTS))
                {
                    slot = s;
                    vertsBuf = av;
                    idxBuf = ai;
                    owned = 1;
                }
            }
            if (!owned)
            {
                int s = pspguMergeSlot();
                if ((s >= 0) && (s < PSP_MERGE_SLOTS)) slot = s; else direct = 0;
            }
        }
        if (!owned)
        {
            if ((slot < 0) || (slot >= PSP_MERGE_SLOTS)) slot = 0;
            vertsBuf = pspMergeVerts[slot];
            idxBuf = pspMergeIdx[slot];
        }
        pspMergeBuild(&r->mesh, vc, ic, vertsBuf, idxBuf, slot, owned? 0 : 1);
#if defined(PSP_CALL_PROBE)
        rlpspMergeBuildUs += (unsigned long long)(rlpspProbeNow() - _b0);
        SceInt64 _f0 = rlpspProbeNow();
#endif

        if (r->tex > 0) rlEnableTexture(r->tex); else rlDisableTexture();
        // glColor4ub, not rlColor4ub: under PSP_BATCH the latter only stores the 2D batch's
        // colour and never reaches the GE, so the run would draw in whatever global colour
        // the last 2D flush left behind (measured: every material rendered white).
        glColor4ub((unsigned char)(r->color & 0xFF), (unsigned char)((r->color >> 8) & 0xFF),
                   (unsigned char)((r->color >> 16) & 0xFF), (unsigned char)((r->color >> 24) & 0xFF));

#if defined(RLPSP_NATIVE)
        // The GU entry skips the driver's CPU matrix upload, so the GUM matrices set in
        // BeginMode3D must be sent now or the run draws under the last 2D ortho. The
        // driver's clip path also needs the product, which the GU entry carries down.
        float clipMVP[16];
        rlpspNativeMathFlush();
        rlpspNativeGetMVP(clipMVP);
#endif

        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, PSP_MERGE_STRIDE, vertsBuf + 20);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, PSP_MERGE_STRIDE, vertsBuf + 0);
        glEnableClientState(GL_NORMAL_ARRAY);
        glNormalPointer(GL_FLOAT, PSP_MERGE_STRIDE, vertsBuf + 8);

#if defined(PSP_MERGE_NO_HINT)
        #define PSP_MERGE_FLAGS 0u
#else
        #define PSP_MERGE_FLAGS PSP_MERGE_CLEAN
#endif
        unsigned int sendFlags = PSP_MERGE_FLAGS;
        if (owned) sendFlags |= PSP_MERGE_LIST_OWNED;
        if (direct)
        {
#if defined(RLPSP_NATIVE)
            merged = pspguDrawMergedArraysPinnedGU(GL_TRIANGLES, r->instances*ic, idxBuf,
                                                   r->instances*vc, vertsBuf, slot,
                                                   sendFlags, clipMVP);
#else
            merged = PSP_DRAW_MERGED_ARRAYS_PINNED(GL_TRIANGLES, r->instances*ic, idxBuf,
                                                   r->instances*vc, vertsBuf, slot,
                                                   sendFlags);
#endif
        }
        else
        {
#if defined(RLPSP_NATIVE)
            merged = pspguDrawMergedArraysGU(GL_TRIANGLES, r->instances*ic, idxBuf,
                                             r->instances*vc, vertsBuf, PSP_MERGE_FLAGS,
                                             clipMVP);
#else
            merged = PSP_DRAW_MERGED_ARRAYS(GL_TRIANGLES, r->instances*ic, idxBuf,
                                            r->instances*vc, vertsBuf, PSP_MERGE_FLAGS);
#endif
        }
#if defined(PSP_MERGE_DIAG)
        TraceLog(LOG_INFO, "MERGEFLUSH drawn=%d direct=%d slot=%d owned=%d", merged, direct, slot, owned);
#endif
        #undef PSP_MERGE_FLAGS

        // P10-S28: the ordering guard. A non-zero count means the build ran into a list the
        // driver had not started yet, which is the one way this design can be wrong.
        {
            static unsigned int flushes = 0;
            if ((++flushes == 200) && (pspguMergeSlotStats != NULL))
            {
                unsigned int calls = 0, mismatches = 0;
                pspguMergeSlotStats(&calls, &mismatches);
                TraceLog(LOG_INFO, "MERGEHZ slots=%u mismatches=%u", calls, mismatches);
            }
        }

#if defined(PSP_CALL_PROBE)
        rlpspMergeFlushUs += (unsigned long long)(rlpspProbeNow() - _f0);
        if (++rlpspMergeProbeCount == 200)
        {
            TraceLog(LOG_INFO, "MERGEX build=%.1f us flush=%.1f us per run (n=%u)",
                     (double)rlpspMergeBuildUs/200.0, (double)rlpspMergeFlushUs/200.0, rlpspMergeProbeCount);
            rlpspMergeBuildUs = 0; rlpspMergeFlushUs = 0; rlpspMergeProbeCount = 0;
        }
#endif

        rlDisableStatePointer(GL_VERTEX_ARRAY);
        rlDisableStatePointer(GL_TEXTURE_COORD_ARRAY);
        rlDisableStatePointer(GL_NORMAL_ARRAY);
        rlDisableTexture();
    }

    if (!merged)
    {
        pspMergeReplay(&r->mesh, vc, ic);
        rlpspMergeReplays++;
    }
    else { rlpspMergeRuns++; rlpspMergeInstances += (unsigned int)r->instances; }

    r->valid = 0;
    r->instances = 0;
}
#endif

void pspGePack(Mesh *mesh, bool dynamic)
{
    if (!pspGeAvailable()) return;
    if (dynamic || (mesh->animVertices != NULL) || (mesh->animNormals != NULL)) return;
    if (mesh->colors != NULL) return;      // baked colour lives in the float path's colour array
    if ((mesh->vertices == NULL) || (mesh->texcoords == NULL) || (mesh->normals == NULL)) return;
    if ((mesh->vertexCount <= 0) || (pspGeKey(mesh) == NULL)) return;
    if ((pspGeCount >= PSP_GE_MAX) || (pspGeFind(pspGeKey(mesh)) != NULL)) return;

    float minx = mesh->vertices[0], maxx = minx;
    float miny = mesh->vertices[1], maxy = miny;
    float minz = mesh->vertices[2], maxz = minz;
    for (int i = 1; i < mesh->vertexCount; i++)
    {
        float x = mesh->vertices[i*3 + 0], y = mesh->vertices[i*3 + 1], z = mesh->vertices[i*3 + 2];
        if (x < minx) minx = x; if (x > maxx) maxx = x;
        if (y < miny) miny = y; if (y > maxy) maxy = y;
        if (z < minz) minz = z; if (z > maxz) maxz = z;
    }

    float cx = (minx + maxx)*0.5f, cy = (miny + maxy)*0.5f, cz = (minz + maxz)*0.5f;
    float hx = (maxx - minx)*0.5f, hy = (maxy - miny)*0.5f, hz = (maxz - minz)*0.5f;
    float half = hx; if (hy > half) half = hy; if (hz > half) half = hz;
    if (half <= 0.0f) return;

    float K = 32767.0f/half;
    // P10-S34: a 20-byte vertex with an 8-bit normal. UV 8 B at 0, normal 4 B at 8,
    // position s16x3 at 12, 2 B pad; the GE's format says GU_NORMAL_8BIT. The f32
    // layout stays one define away for the A/B arm.
// P10-S34: 20-byte vertices with an 8-bit normal. Raw-GU measurement (3,200
// triangles, 9,600 vertices, three runs): GE 1,495 -> 1,184 us/frame (-21 %),
// CPU list build unchanged, pixels identical. The raylib-level work time is not
// an instrument on that scene (bistable across sessions). PSP_BAKE_NORMAL8=0
// keeps the f32 layout as the control.
#ifndef PSP_BAKE_ALIGN
    #define PSP_BAKE_ALIGN 64
#endif
#ifndef PSP_BAKE_NORMAL8
    #define PSP_BAKE_NORMAL8 1
#endif
#if PSP_BAKE_NORMAL8
    const unsigned int stride = 20;
    const unsigned int positionOffset = 12;
#else
    const unsigned int stride = 28;
    const unsigned int positionOffset = 20;
#endif
    // P11-S6: this buffer is read by the GE by pointer and written back with
    // sceKernelDcacheWritebackRange. calloc() gives 8-byte alignment, so the first writeback
    // shares a 64-byte line with unrelated data; align the start to the cache line instead.
    size_t vertsBytes = (size_t)mesh->vertexCount*stride;
    unsigned char *verts = (unsigned char *)memalign(PSP_BAKE_ALIGN, vertsBytes);
    if (verts == NULL) return;
    memset(verts, 0, vertsBytes);

    for (int i = 0; i < mesh->vertexCount; i++)
    {
        unsigned char *o = verts + (size_t)i*stride;
        float *uv = (float *)(o + 0);
        short *p  = (short *)(o + positionOffset);

        uv[0] = mesh->texcoords[i*2 + 0];
        uv[1] = mesh->texcoords[i*2 + 1];
#if PSP_BAKE_NORMAL8
        // A plain unit normal, quantised. The GE transforms it by the WORLD matrix and
        // divides the dots by |N|, so the model matrix's uniform scale cancels: the
        // jitter this remains is the 1/127 step, not a scale error.
        signed char *n8 = (signed char *)(o + 8);
        for (int c = 0; c < 3; c++)
        {
            float q = lrintf(mesh->normals[i*3 + c]*127.0f);
            if (q > 127.0f) q = 127.0f;
            if (q < -127.0f) q = -127.0f;
            n8[c] = (signed char)q;
        }
#else
        // The model matrix carries the uniform quantisation scale S. The GE's normal
        // transform is the WORLD matrix (no inverse transpose) and the dots are divided by
        // |N|, so pre-multiplying by S is redundant and harmless; it stays so the f32 arm
        // keeps the layout P10-S22 measured.
        float *n = (float *)(o + 8);
        float S = 32768.0f/K;
        n[0] = mesh->normals[i*3 + 0]*S;
        n[1] = mesh->normals[i*3 + 1]*S;
        n[2] = mesh->normals[i*3 + 2]*S;
#endif
        p[0] = (short)lrintf((mesh->vertices[i*3 + 0] - cx)*K);
        p[1] = (short)lrintf((mesh->vertices[i*3 + 1] - cy)*K);
        p[2] = (short)lrintf((mesh->vertices[i*3 + 2] - cz)*K);
    }

    sceKernelDcacheWritebackRange(verts, (unsigned int)mesh->vertexCount*stride);

    // P10-S52: bake the index list once, 0-based into this vertex buffer (the base pointer is
    // vertex 0, so the application's indices are already absolute), and write it back with the
    // vertices. A mesh without an index array stays a plain list.
    unsigned short *idx = NULL;
    int idxCount = 0;
    if ((mesh->indices != NULL) && (mesh->triangleCount > 0))
    {
        unsigned int count = (unsigned int)mesh->triangleCount*3;
        idx = (unsigned short *)memalign(PSP_BAKE_ALIGN, count*sizeof(unsigned short));
        if (idx == NULL) { free(verts); return; }
        memcpy(idx, mesh->indices, count*sizeof(unsigned short));
        sceKernelDcacheWritebackRange(idx, count*sizeof(unsigned short));
        idxCount = (int)count;
    }

    pspGe[pspGeCount].key = pspGeKey(mesh);
    pspGe[pspGeCount].verts = verts;
    pspGe[pspGeCount].stride = stride;
    pspGe[pspGeCount].idx = idx;
    pspGe[pspGeCount].idxCount = idxCount;
    pspGe[pspGeCount].vertCount = mesh->vertexCount;
    pspGe[pspGeCount].fmt = (GU_TEXTURE_32BITF | GU_VERTEX_16BIT |
                             (PSP_BAKE_NORMAL8? GU_NORMAL_8BIT : GU_NORMAL_32BITF));
    pspGe[pspGeCount].offTex = 0;
    pspGe[pspGeCount].offNrm = 8;
    pspGe[pspGeCount].offVtx = (int)positionOffset;
    pspGe[pspGeCount].bsphere[0] = cx; pspGe[pspGeCount].bsphere[1] = cy; pspGe[pspGeCount].bsphere[2] = cz;
    pspGe[pspGeCount].bsphere[3] = sqrtf(hx*hx + hy*hy + hz*hz);
    pspGe[pspGeCount].cx = cx; pspGe[pspGeCount].cy = cy; pspGe[pspGeCount].cz = cz;
    pspGe[pspGeCount].K = K;
    {
        // Scale(32768/K) * Translate(centre), stored once so a draw composes one matrix.
        float sc = 32768.0f/K;
        float *mm = pspGe[pspGeCount].model;
        for (int i = 0; i < 16; i++) mm[i] = 0.0f;
        mm[0] = sc; mm[5] = sc; mm[10] = sc; mm[15] = 1.0f;
        // raymath Matrix memory layout: fields m12,m13,m14 (translation) are at linear
        // indices 3,7,11; indices 12,13,14 are the m3/m7/m11 w-row and distorted any
        // off-origin mesh (GenMeshCubicmap is centred around 15.5,0.5,7.5).
        mm[3] = cx; mm[7] = cy; mm[11] = cz;
    }
    pspGe[pspGeCount].bmin[0] = minx; pspGe[pspGeCount].bmin[1] = miny; pspGe[pspGeCount].bmin[2] = minz;
    pspGe[pspGeCount].bmax[0] = maxx; pspGe[pspGeCount].bmax[1] = maxy; pspGe[pspGeCount].bmax[2] = maxz;
    pspGeCount++;
    TraceLog(LOG_INFO, "PSP: baked mesh verts=%d key=%p stride=%u K=%.1f",
             mesh->vertexCount, (void *)pspGe[pspGeCount-1].key, stride, K);
}
#endif


// P18: repack a dynamic mesh into its existing baked GE entry (or create it on first
// call). The entry's quantisation frame is fixed at creation around the origin with a
// motion margin (centred meshes + explicit Transform, like the static model parts), so
// per-frame updates only rotate vertices into the GE buffer: no bounds scan, no model
// matrix rebuild, and pg->model keeps a zero translation (the batched composition the
// static parts rely on). Indices are kept from the first pack (topology is static).
int rlpspBakedUpdate(Mesh *mesh)
{
    if (!pspGeAvailable()) return 0;
    if ((mesh == NULL) || (mesh->animVertices != NULL) || (mesh->animNormals != NULL)) return 0;
    if (mesh->colors != NULL) return 0;
    if ((mesh->vertices == NULL) || (mesh->texcoords == NULL) || (mesh->normals == NULL)) return 0;
    if ((mesh->vertexCount <= 0) || (pspGeKey(mesh) == NULL)) return 0;

    PspGeMesh *pg = pspGeFind(pspGeKey(mesh));
    if (pg == NULL)
    {
        if (pspGeCount >= PSP_GE_MAX) return 0;
        pspGePack(mesh, false);
        pg = pspGeFind(pspGeKey(mesh));
        if (pg == NULL) return 0;

        // Freshly baked: re-derive a fixed origin-centred quantisation with a motion margin.
        float amax = 0.0f;
        for (int i = 0; i < mesh->vertexCount*3; i++)
        {
            float v = mesh->vertices[i];
            if (v < 0.0f) v = -v;
            if (v > amax) amax = v;
        }
        float half = amax + 1.8f;
        if (half <= 0.0f) return 0;
        float K = 32767.0f/half;
        pg->cx = 0.0f; pg->cy = 0.0f; pg->cz = 0.0f;
        pg->K = K;
        pg->bsphere[0] = 0.0f; pg->bsphere[1] = 0.0f; pg->bsphere[2] = 0.0f;
        pg->bsphere[3] = half;
        float sc = 32768.0f/K;
        float *mm = pg->model;
        for (int i = 0; i < 16; i++) mm[i] = 0.0f;
        mm[0] = sc; mm[5] = sc; mm[10] = sc; mm[15] = 1.0f;
        pg->bmin[0] = pg->bmin[1] = pg->bmin[2] = -half;
        pg->bmax[0] = pg->bmax[1] = pg->bmax[2] = half;
    }
    if (pg->vertCount != mesh->vertexCount) return 0;
    if ((mesh->indices != NULL) && (mesh->triangleCount > 0) &&
        (pg->idx == NULL || pg->idxCount != mesh->triangleCount*3)) return 0;

    float K = pg->K;
    unsigned int stride = pg->stride;
#if PSP_BAKE_NORMAL8
    const unsigned int positionOffset = 12;
    const float invHalf = 32767.0f;   // p = v*K; K already carries the half extent
#else
    const unsigned int positionOffset = 20;
    const float invHalf = 32767.0f;
#endif
    (void)invHalf;
    for (int i = 0; i < mesh->vertexCount; i++)
    {
        unsigned char *o = pg->verts + (size_t)i*stride;
        float *uv = (float *)(o + 0);
        short *p = (short *)(o + positionOffset);
        uv[0] = mesh->texcoords[i*2 + 0];
        uv[1] = mesh->texcoords[i*2 + 1];
#if PSP_BAKE_NORMAL8
        signed char *n8 = (signed char *)(o + 8);
        for (int c = 0; c < 3; c++)
        {
            float nv = mesh->normals[i*3 + c]*127.0f;
            float q = (nv >= 0.0f)? (nv + 0.5f) : (nv - 0.5f);
            if (q > 127.0f) q = 127.0f;
            if (q < -127.0f) q = -127.0f;
            n8[c] = (signed char)q;
        }
#else
        float *n = (float *)(o + 8);
        float S = 32768.0f/K;
        n[0] = mesh->normals[i*3 + 0]*S;
        n[1] = mesh->normals[i*3 + 1]*S;
        n[2] = mesh->normals[i*3 + 2]*S;
#endif
        float px = mesh->vertices[i*3 + 0]*K;
        float py = mesh->vertices[i*3 + 1]*K;
        float pz = mesh->vertices[i*3 + 2]*K;
        p[0] = (short)((px >= 0.0f)? (px + 0.5f) : (px - 0.5f));
        p[1] = (short)((py >= 0.0f)? (py + 0.5f) : (py - 0.5f));
        p[2] = (short)((pz >= 0.0f)? (pz + 0.5f) : (pz - 0.5f));
    }
    sceKernelDcacheWritebackRange(pg->verts, (unsigned int)mesh->vertexCount*stride);
    return 1;
}

// Sprint 070 (P10-S8): measurement-only attribution for matrix_probe MODE=scene.
// The switch is off in every shipped build; when on it adds two syscalls per segment.
// Sprint 078 (P10-S11) adds the call-level pair under PSP_CALL_PROBE: whole DrawMesh and
// the driver entry, so the rlgl state block is the difference and needs no timer of its own.
#if defined(PLATFORM_PSP) && (defined(PSP_MATRIX_PROBE) || defined(PSP_CALL_PROBE))
    #include <pspkernel.h>
    SceInt64 rlpspProbeNow(void) { return sceKernelGetSystemTimeWide(); }
#endif
#if defined(PLATFORM_PSP) && (defined(PSP_MATRIX_PROBE) || defined(PSP_CALL_PROBE))
    unsigned long long rlpspProbeComposeUs;
    unsigned long long rlpspProbeMultUs;
    unsigned long long rlpspProbeCullUs;
    unsigned int rlpspProbeDraws;
#endif
#if defined(PLATFORM_PSP) && defined(PSP_CALL_PROBE)
    unsigned long long rlpspProbeDrawMeshUs;
    unsigned long long rlpspProbeDriverUs;
    // P10-S26 T4: the merge path bypasses DrawMesh's per-object part, so it needs its own
    // pair: the expansion (pspMergeBuild) and the flush (state + driver copy + draw).
    unsigned long long rlpspMergeBuildUs, rlpspMergeFlushUs;
    unsigned int rlpspMergeProbeCount;
    unsigned long long rlpspProbeStateUs;     // texture enable + pointer setup (T4a's target)

    // Sprint 091 T1: the counters existed from 078 but nothing printed them, so the split
    // could not be read. One line per 2,000 calls, then reset: per-call averages of the
    // whole DrawMesh, the cull, the driver call, and the residual (rlgl/raylib surface).
    unsigned int rlpspProbeCalls;

    void rlpspProbeReport(void)
    {
        unsigned int n = (rlpspProbeCalls > 0)? rlpspProbeCalls : 1;
        double total = (double)rlpspProbeDrawMeshUs/n;
        double cull = (double)rlpspProbeCullUs/n;
        double driver = (double)rlpspProbeDriverUs/n;

        TraceLog(LOG_INFO, "CALLPROBE calls=%u drawmesh=%.1f us cull=%.1f driver=%.1f self=%.1f compose=%.1f mult=%.1f state=%.1f",
                 rlpspProbeCalls, total, cull, driver, total - cull - driver,
                 (double)rlpspProbeComposeUs/n, (double)rlpspProbeMultUs/n,
                 (double)rlpspProbeStateUs/n);

        rlpspProbeDrawMeshUs = 0; rlpspProbeDriverUs = 0; rlpspProbeCullUs = 0;
        rlpspProbeComposeUs = 0; rlpspProbeMultUs = 0; rlpspProbeStateUs = 0;
        rlpspProbeDraws = 0; rlpspProbeCalls = 0;
    }

    // Cost of one clock pair, so the attribution can subtract it: every measured line is
    // inflated by the same syscall, and at 500 calls/frame that is milliseconds, not noise.
    unsigned long long rlpspProbeTail(int n)
    {
        SceInt64 t0 = rlpspProbeNow();
        unsigned long long acc = 0;

        for (int i = 0; i < n; i++)
        {
            SceInt64 a = rlpspProbeNow();
            acc += (unsigned long long)(a & 0);
        }

        return (unsigned long long)(rlpspProbeNow() - t0) + acc;
    }
#endif
#if defined(PLATFORM_PSP)
    // Sprint 078 counters: always present so a test build can print them whether or not the
    // merge engine was compiled in (they stay zero in a merge-off or pspGL build).
    unsigned int rlpspMergeRuns;        // merged draws emitted
    unsigned int rlpspMergeInstances;   // instances that went into them
    unsigned int rlpspMergeReplays;     // runs replayed per object (driver declined)
    unsigned int rlpspMergeGeBatches;   // P10-S58: runs emitted through pspguDrawBakedBatch
    unsigned int rlpspMergeGeInstances; // P10-S58: instances in those runs
    unsigned int rlpspMergeGeFallbacks; // P10-S58: GE-batch attempts that fell back to merge
    unsigned int rlpspClassClean;
    unsigned int rlpspClassDirty;
    unsigned int rlpspClassCull;
#endif
#endif
