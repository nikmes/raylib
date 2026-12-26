/**********************************************************************************************
*
*   rlpsp_mesh.h - entry points of the quarantined PSP 3D mesh path (P10-S25 T1).
*
*   Include this from raylib core files instead of carrying the implementation there. The
*   whole surface is compiled only for PSP with GL 1.1, so a desktop build sees nothing.
*
**********************************************************************************************/

#ifndef RLPSP_MESH_H
#define RLPSP_MESH_H

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)

#include "raylib.h"

// One-time GE-native copy of a static mesh: texcoord f32, normal f32, position s16 about
// the mesh centre, 28-byte stride. The model matrix restores centre and scale.
typedef struct {
    unsigned int *key;                  // mesh->vboId, unique per mesh and copied by value
    unsigned char *verts;
    unsigned int stride;
    float cx, cy, cz;
    float K;
    float model[16];                    // P10-S21 T4b: the constant scale+centre product
    float bmin[3], bmax[3];
    // P10-S52: facts the thin entry needs, computed once with the vertices.
    unsigned short *idx;                // 0-based copy of mesh->indices; NULL = plain list
    int idxCount;
    int vertCount;
    unsigned int fmt;                   // GU_* word for this bake
    int offTex, offNrm, offVtx;
    float bsphere[4];                   // mesh-space centre xyz + radius
} PspGeMesh;

// P10-S52: 1 = the thin baked-mesh entry, 0 = the DrawMesh client-array path (control).
#ifndef PSP_THIN_DRAW
    #define PSP_THIN_DRAW 1
#endif
#ifndef PSP_CULL_FAST
    #define PSP_CULL_FAST 0
#endif
// P10-S52 T3: the baked-sphere clean test is an A/B arm, not the default. On the cube scene
// its projection bound is too loose (the dirty fallback costs more than the AABB it replaces).
#ifndef PSP_THIN_CULL
    #define PSP_THIN_CULL 0
#endif
// P10-S52 experiment: 1 = no per-instance classification (M3D's model, the GE clips).
// Pixel-bearing for objects crossing the guard band; measurement arm only.
#ifndef PSP_THIN_NOCULL
    #define PSP_THIN_NOCULL 0
#endif
// P10-S52: exact clean/cull test by linear forms over the AABB (no 8-corner loop).
#ifndef PSP_CULL_LINEAR
    #define PSP_CULL_LINEAR 0
#endif
// P10-S52: 16-float word compare for the PV cache check (memcmp is a byte loop on MIPS).
#ifndef PSP_CULL_WORDCMP
    #define PSP_CULL_WORDCMP 1
#endif

void rlpspEnableCulling(int enable);
extern int rlpspForceCleanHint;
int rlpspDrawThinBaked(PspGeMesh *pg, unsigned int color);
int rlpspDrawThinBakedM(PspGeMesh *pg, const float *model, unsigned int color);
int rlpspDrawBakedBatch(Mesh *mesh, Material *material, const Matrix *transforms, int instances);
void pspSetCleanHint(int on);

unsigned int *pspGeKey(Mesh *mesh);
PspGeMesh *pspGeFind(unsigned int *key);
void pspGeRemove(unsigned int *key);
void pspGeRemoveBounds(unsigned int *key);
void pspGeStoreBounds(Mesh *mesh, bool dynamic);
void pspGePack(Mesh *mesh, bool dynamic);

int pspGeClassifyMesh(Mesh *mesh, Matrix transform);
int pspGeClassifyMeshRef(Mesh *mesh, const Matrix *transform);
int pspGeSphereClassify(PspGeMesh *pg, Matrix transform);   // P10-S52 thin clean test
int pspGeClassifyMeshPV(Mesh *mesh, Matrix transform, const float *P, const float *V);

int pspMergeEligible(Mesh *mesh, Material *material, Matrix transform);
int pspMergeRoom(Mesh *mesh);
void pspMergeAppend(Mesh *mesh, Material *material, Matrix transform);
void rlpspMergeFlush(void);

// P10-S58: standard DrawMesh/DrawModel merge flush through the baked GE-transform batch
// instead of CPU world-space vertex expansion. 0 = existing merged path (control);
// 1 = experimental GE batch arm (native backend; GL control falls back to merge).
#ifndef PSP_MERGE_GE
    #define PSP_MERGE_GE 0
#endif

// Counters and probe helpers, defined in rlpsp_mesh.c and used by DrawMesh's call sites.
extern unsigned int rlpspMergeRuns;
extern unsigned int rlpspMergeInstances;
extern unsigned int rlpspMergeReplays;
extern unsigned int rlpspMergeGeBatches;
extern unsigned int rlpspMergeGeInstances;
extern unsigned int rlpspMergeGeFallbacks;
extern unsigned int rlpspClassClean;
extern unsigned int rlpspClassDirty;
extern unsigned int rlpspClassCull;

#if defined(PSP_MATRIX_PROBE) || defined(PSP_CALL_PROBE)
    #include <pspkernel.h>
    long long rlpspProbeNow(void);
#endif
#if defined(PSP_MATRIX_PROBE) || defined(PSP_CALL_PROBE)
extern unsigned long long rlpspProbeComposeUs;
extern unsigned long long rlpspProbeMultUs;
extern unsigned long long rlpspProbeCullUs;
extern unsigned int rlpspProbeDraws;
#endif
#if defined(PSP_CALL_PROBE)
extern unsigned long long rlpspProbeDrawMeshUs;
extern unsigned long long rlpspProbeDriverUs;
extern unsigned long long rlpspProbeStateUs;
extern unsigned long long rlpspMergeBuildUs;
extern unsigned long long rlpspMergeFlushUs;
extern unsigned int rlpspMergeProbeCount;
extern unsigned int rlpspProbeCalls;
void rlpspProbeReport(void);
unsigned long long rlpspProbeTail(int n);
#endif


// Call-site scaffolding: the probes are implementation, so the macros live here and DrawMesh
// keeps one line per seam. Empty in every shipped build.
#if defined(PSP_CALL_PROBE)
    #define PSP_CALL_BEGIN()    SceInt64 _dm0 = rlpspProbeNow()
    #define PSP_CALL_END()      do { rlpspProbeDrawMeshUs += (unsigned long long)(rlpspProbeNow() - _dm0); \
                                     if (++rlpspProbeCalls >= 2000) rlpspProbeReport(); } while (0)
    #define PSP_STATE_BEGIN()   SceInt64 _st0 = rlpspProbeNow()
    #define PSP_STATE_END()     rlpspProbeStateUs += (unsigned long long)(rlpspProbeNow() - _st0)
    #define PSP_DRIVER_BEGIN()  SceInt64 _d0 = rlpspProbeNow()
    #define PSP_DRIVER_END()    rlpspProbeDriverUs += (unsigned long long)(rlpspProbeNow() - _d0)
#else
    #define PSP_CALL_BEGIN()
    #define PSP_CALL_END()
    #define PSP_STATE_BEGIN()
    #define PSP_STATE_END()
    #define PSP_DRIVER_BEGIN()
    #define PSP_DRIVER_END()
#endif
#if defined(PSP_MATRIX_PROBE)
    #define PSP_CULL_BEGIN()    SceInt64 _c0 = rlpspProbeNow()
    #define PSP_CULL_END()      rlpspProbeCullUs += (unsigned long long)(rlpspProbeNow() - _c0)
    #define PSP_MTX_BEGIN()     SceInt64 _m0 = rlpspProbeNow()
    #define PSP_MTX_LAP(us)     do { us += (unsigned long long)(rlpspProbeNow() - _m0); _m0 = rlpspProbeNow(); } while (0)
    #define PSP_MTX_END(us)     us += (unsigned long long)(rlpspProbeNow() - _m0)
    #define PSP_DRAWS_INC()     (rlpspProbeDraws++)
#else
    #define PSP_CULL_BEGIN()
    #define PSP_CULL_END()
    #define PSP_MTX_BEGIN()
    #define PSP_MTX_LAP(us)
    #define PSP_MTX_END(us)
    #define PSP_DRAWS_INC()
#endif

#endif // PLATFORM_PSP && GRAPHICS_API_OPENGL_11
#endif // RLPSP_MESH_H
