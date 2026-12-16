/*
 * pspgu - a GE driver that supplies the GL 1.1 subset raylib's GL11 path needs.
 *
 * Phase 5 of the PSP raylib roadmap. The library needs exactly 52 symbols (44 gl* + 8
 * egl*); this replaces pspGL rather than adding a fifth rlgl backend, so rlgl.h, the
 * sprint 007-009 batcher and every existing test stay untouched. See
 * docs/psp/phases/05-native-gu-backend.md.
 *
 * Written over sceGu rather than the GE registers directly: GU is the platform's own command
 * layer and already does the state shadowing pspGL hand-rolled.
 *
 * SPRINT 009/010 INVARIANTS THIS FILE MUST HONOUR
 *  - Framebuffer is 5650 (16-bit), which is what pspGL gets today: a capture of RAYWHITE
 *    comes back as 240,240,240 rather than 245,245,245. Changing the format moves every
 *    pixel of every archived capture.
 *  - Backface culling is ON from rlglInit, and the batcher emits (TL,BL,BR),(TL,BR,TR);
 *    a wrong winding makes sprites invisible, not distorted.
 *  - glClear is asked for COLOR|DEPTH every frame; with no depth buffer the DEPTH bit is
 *    a documented no-op (PSP_GU_DEPTH=0).
 */

#ifndef PSPGU_INTERNAL_H
#define PSPGU_INTERNAL_H

#include <psptypes.h>
#include <pspgu.h>
#include <pspge.h>
#include <pspdisplay.h>
#include <pspkernel.h>

// GL/gl.h first: pspGL's egl.h pulls in the GLES headers, which define the GL type
// guards and would leave GLclampd/GLdouble missing if they came first.
#include <GL/gl.h>
#include <GLES/egl.h>

#include <stdio.h>

// The driver sits below raylib, so it cannot call TraceLog: that would invert the layering
// and could recurse through the very GL calls being logged. printf reaches PSPLink's
// console the same way the application's own TRACELOG does.
#ifndef PSPGU_VERBOSE
#define PSPGU_VERBOSE 1
#endif

#if PSPGU_VERBOSE
#define pspguLog(...) do { printf("[PSPGU] "); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
#else
#define pspguLog(...) ((void)0)
#endif

// Bump when the driver's observable behaviour changes. Printed in the boot line so a
// stale archive on the device is visible before a measurement is believed; sprint 014
// lost runs to archives that had not rebuilt.
#ifndef PSPGU_UPLOAD_STATS
    #define PSPGU_UPLOAD_STATS 0
#endif

#ifndef PSPGU_FUSED_UPLOAD
    #define PSPGU_FUSED_UPLOAD 1     // P10-S42: one read of the source per upload
#endif

#ifndef PSPGU_NO_ROWCOPY
    #define PSPGU_NO_ROWCOPY 0       // P10-S42 A/B: 1 = the pre-T2 per-texel path
#endif

#ifndef PSPGU_NO_RGBFAST
    #define PSPGU_NO_RGBFAST 0       // P10-S43 A/B: 1 = the per-texel path for 24-bit sources
#endif

#ifndef PSPGU_TEXTURE_LOG
    #define PSPGU_TEXTURE_LOG 0
#endif

// P10-S32: the shipped default upload format (GU_PSM_8888). A gate arm builds the driver
// with PSP_GU_TEXFMT_DEFAULT=2 (4444) or 1 (5551) so the samples need no source change.
// 115: PSP_GU_TEXFMT=auto makes per-texture AUTO (-1) the default instead.
#ifndef PSPGU_TEXFMT_AUTO
    #define PSPGU_TEXFMT_AUTO 0
#endif
#ifndef PSPGU_TEXFMT_DEFAULT
    #if PSPGU_TEXFMT_AUTO
        #define PSPGU_TEXFMT_DEFAULT (-1)
    #else
        #define PSPGU_TEXFMT_DEFAULT 3
    #endif
#endif

// P10-S32 T3: diagnostic cap on usable VRAM. 0 = off; a value reserves that many KiB at
// the top of EDRAM so residency must evict, which is how a reload is provoked on demand.
#ifndef PSPGU_VRAM_FLOOR_KB
    #define PSPGU_VRAM_FLOOR_KB 0
#endif

#define PSPGU_BUILD "b63"   // P7-S7: multiply blend pair + RTT filter/sub-64/alpha/colour-only depth detach

// P11-S4: the per-frame clip statistics line. Off in every shipped and every benchmark
// build; =1 for the diagnostic build that watches the classifier.
#ifndef PSPGU_CLIP_STATS
    #define PSPGU_CLIP_STATS 0
#endif

// Sprint 015 T2, revisited by 115: per-texture PSM. 8888 stays the default
// (pixel parity; 103's correctness rule). The heuristic is always compiled, so
// PSP_SetTextureFormat(PSP_TEXTURE_AUTO) from an app (-1) picks 16-bit formats per
// texture; PSP_GU_TEXFMT=auto only changes the default.
#define PSPGU_TEXFMT_NAME (PSPGU_TEXFMT_AUTO? "auto" : "8888")

// Guide: keep GU_CLIP_PLANES on in transform mode. pspsdk's sceGuInit sends
// DEPTH_CLIP_ENABLE=0; with the reversed depth range a primitive crossing the far plane
// is then discarded instead of clamped. The CPU pass clips triangles only, so lines,
// points, fans and strips depend on this state. =0 is the A/B arm.
#ifndef PSPGU_CLIP_PLANES
    #define PSPGU_CLIP_PLANES 1
#endif

// Guide: disable dither around additive passes on a 5650 target (low-alpha gradients
// speckle). Additive blend turns GU_DITHER off and restores it when the blend changes;
// the GL_DITHER request is preserved. =0 is the A/B arm.
#ifndef PSPGU_DITHER_ADDITIVE
    #define PSPGU_DITHER_ADDITIVE 1
#endif

// P10-S9 T1: TexSync (block frame-buffer read-out) before TexFlush (drop the
// texture cache), the order used by the reference billboard/monochrome samples.
// Measured: it did not clear the band (656 vs 528 px), so the default stays 0;
// =1 remains the measured arm for a later retest.
#ifndef PSPGU_TEXSYNC_FIRST
    #define PSPGU_TEXSYNC_FIRST 0
#endif

// P10-S9 T1: corrected screen-target save. 0 = old saved.draw; 1 = candidate (a),
// start the frame before saving; 2 = candidate (b), save fbOffset[frames % count].
// Candidate (b) is adopted: RTT direct-vs-sampled is 0 diff at 8 frames. 0/1 remain
// for the A/B.
#ifndef PSPGU_FB_RESTORE
    #define PSPGU_FB_RESTORE 2
#endif

#ifndef PSP_GU_DEPTH
    #define PSP_GU_DEPTH 1              // 16-bit depth buffer, 272 KiB at 512 stride
#endif
#ifndef PSP_GU_WIDTH
    #define PSP_GU_WIDTH 480
#endif
#ifndef PSP_GU_HEIGHT
    #define PSP_GU_HEIGHT 272
#endif
#ifndef PSP_GU_STRIDE
    #define PSP_GU_STRIDE 512               // pixels per line; 512 is the GE's fast width
#endif
#ifndef PSP_GU_LIST_BYTES
    // 0x3FFFF is GU's maximum list size, and 256 KiB is one byte over it. 240 KiB leaves
    // room and still holds a 2,000-sprite frame with plenty to spare.
    #define PSP_GU_LIST_BYTES (240*1024)
#endif
#ifndef PSP_GU_FB_COUNT
    // Three framebuffers, not two. Two buffers can only be correct if the frame being
    // displayed is the one just submitted, which forces a full GE wait before the swap.
    // A third buffer lets the display show frame N-1 (finished) while frame N is still
    // being drawn, which is what makes the queued submission tear-free. 272 KiB more
    // VRAM, recorded in the sprint's budget.
    #define PSP_GU_FB_COUNT 3
#endif
#ifndef PSP_GU_ARENA_BYTES
    // Per-list vertex arena. One batcher flush at RLPSP_BATCH_CAP (4,096) vertices is
    // 96 KiB; 128 KiB also holds the converted path's 32-byte vertices and the text runs
    // that share the same frame. Measured worst case at the 60 fps ceiling: 1,895 sprites =
    // 3,790 vertices = 91.0 KiB.
    //
    // Sprint 078 raises it to 512 KiB for merged 3D runs: the N=500 cube scene expands to
    // 12,000 vertices x 32 B = 384,000 B plus 20,304 B of indices, 410 KiB in one list,
    // against 128 KiB before. Two lists therefore cost 1 MiB of main RAM (was 256 KiB);
    // VRAM is untouched. A run that would not fit returns 0 and is replayed per object, so
    // this is headroom, not a correctness requirement.
    #define PSP_GU_ARENA_BYTES (512*1024)
#endif

// P10-S15 T6a: list-local vertex memory via sceGuGetMemory. The block lives in the list's
// uncached alias, so it needs no writeback, and the two-list rotation gives it the same
// lifetime the arenas have. Reserve is capped by the list: 160 KiB leaves ~80 KiB of the
// 240 KiB list for commands. Off by default; the arena is the fallback when the block
// would not fit.
#ifndef PSPGU_LIST_VERTICES
    #define PSPGU_LIST_VERTICES 0
#endif
// P10-S20: DrawMesh's classifier already proves an object is inside the GE guard band. A
// draw carrying that hint skips the clip scan. P10-S51 makes it the default (the classifier
// is the authority); =0 remains the A/B control.
#ifndef PSPGU_CLEAN_HINT
    #define PSPGU_CLEAN_HINT 1
#endif
#ifndef PSPGU_LIST_VERTEX_BYTES
    #define PSPGU_LIST_VERTEX_BYTES (160*1024)
#endif

// P10-S18: submission model. single = one list, vertices inside it, a full wait at the end
// of every frame; dual (default) = two rotating lists with a per-list arena.
#ifndef PSPGU_SUBMIT_SINGLE
    #define PSPGU_SUBMIT_SINGLE 0
#endif

// P10-S52 follow-up: asynchronous queued submission. 1 = build each frame as a GU_SEND
// list and enqueue it once at endFrame (two lists in flight, no per-draw
// sceGeListUpdateStallAddr syscall); 0 = the GU_DIRECT control.
#ifndef PSPGU_QUEUE
    #define PSPGU_QUEUE 0
#endif

// Room left for commands when the vertex block is reserved from the list. The demos
// measured 1.5-4.7 KiB of commands per fill; 16 KiB is headroom, not a limit.
#ifndef PSPGU_LIST_COMMAND_HEADROOM
    #define PSPGU_LIST_COMMAND_HEADROOM (16*1024)
#endif

// P10-S18: the single-list arm has no arena by default (the reference model puts vertices
// in the list). The VS arm needs a small one because our unsplit mesh layouts are packed
// per draw, and without it every draw would take the full-sync fallback.
#ifndef PSPGU_SINGLE_ARENA_BYTES
    #define PSPGU_SINGLE_ARENA_BYTES 0
#endif

// libpspgu exposes the queue id of the last direct list it enqueued. sceGuStart()
// enqueues immediately (with the stall address at the list start), so saving this after
// sceGuStart identifies the list we are about to fill. That lets list reuse wait on the
// exact list that used the memory before, instead of a full GE wait on the current frame.
// Declared here rather than included: no pspsdk header exports it, but libpspgu.a does.
extern int ge_list_executed[2];

// One context and one window surface is all raylib ever makes
typedef struct {
    int inited;                             // eglInitialize succeeded
    int current;                            // eglMakeCurrent happened, GU is up
    int vsync;                              // eglSwapInterval value
    int width, height, stride;

    void *listMem[2];                       // rotating command lists
    int listIndex;                          // list being filled, -1 before the first
    int listOpen;                           // between sceGuStart and sceGuFinish
    int listQid[2];                         // GE queue id of each list, -1 when unused
    unsigned int listBytes;                 // capacity of one list
    unsigned int listUsedMax;               // largest list sceGuFinish reported
    unsigned long long listSubmits;
    unsigned long long listWaitUs;          // time spent waiting for a reused list
    unsigned long long listWaitMaxUs;
    unsigned long long listWaits;

    void *arenaMem[2];                      // per-list vertex memory
    unsigned int arenaUsed[2];
    unsigned int arenaBytes;                // capacity of one arena
    unsigned long long arenaOverflows;      // frames that needed the full-sync fallback

    void *listVertexBase[2];                // T6a: sceGuGetMemory block per list
    unsigned int listVertexUsed[2];         // bytes sub-allocated from that block
    unsigned int listVertexBytes;           // budget of one block
    unsigned int listVertexUsedMax;         // largest reservation actually consumed
    unsigned long long listVertexFellBack;  // allocations that used the arena instead
    unsigned long long listVertexCallsTotal; // P10-S19: sceGuGetMemory calls (one stall each)
    unsigned long long listVertexAllocTotal; // P10-S19: bytes taken from the list
    int cleanHint;                          // P10-S20: caller proved this draw clean
    unsigned int cleanSkips;                // draws whose clip scan was skipped

    unsigned int fbBytes;                   // one framebuffer, bytes
    void *fbOffset[PSP_GU_FB_COUNT];         // the rotating framebuffers, EDRAM offsets
    int bufQid[PSP_GU_FB_COUNT];             // GE queue id of the list that last drew each
    int frames;                             // completed frames (incremented at swap)
    int frameActive;                        // a frame has drawn since the last swap
    int drawIndex;                          // buffer the open frame draws into
    int swapDisplay;                        // buffer the next swap shows, -1 = keep
    int swapRender;                         // buffer the next frame draws into
    unsigned long long displayWaits;        // waits for the frame about to be shown
    unsigned long long displayWaitUs;
    unsigned long long displayWaitMaxUs;

    void *drawOffset;                       // current draw buffer, as GU wants it
    int drawPsm;                            // GU_PSM_* of the current draw buffer
    int textureFormat;                      // P10-S32: requested upload format, -1 = auto (build heuristic)
    int ditherEnabled;                      // GL_DITHER request, default on
    int ditherScoped;                       // additive blend suppresses GU_DITHER
    void *dispOffset;
    void *depthOffset;                      // NULL when PSP_GU_DEPTH is 0 or a colour-only FBO is bound
    int depthTestEnabled;                   // GL_DEPTH_TEST request mirrored for FBO depth detach
    void *readOffset;                       // buffer holding the last completed frame

    unsigned int vramEnd;                   // 2 MiB
    unsigned int vramReserved;              // block bytes held by framebuffers + depth
    unsigned int vramReservedRequested;     // logical bytes of those reservations
    unsigned int vramRequested;             // logical bytes requested, all callers
    unsigned int vramAllocs;
    unsigned int vramFrees;
    unsigned int vramFailures;

    // Residency/eviction (sprint 016). The texture table is in gl_texture.c; these are
    // the counters that file updates and the report reads.
    unsigned int residencyEvictions;
    unsigned int residencyReloads;
    unsigned int residencyFailed;
    unsigned int residencyCoalesced;
    unsigned int shadowBytes;               // main-RAM texture shadows, not VRAM

    // GL state that GU needs on every draw because GU has no query for it
    unsigned int clearColor;                // 0xAABBGGRR
    float clearDepth;
    int depthBiasUnits;                     // 111: requested per-draw depth offset (GE units)
    int depthBiasSent;                      // last value emitted into the list
    int scissorEnabled;                     // GL_SCISSOR_TEST state (libgu caches it per context)
    unsigned int enableBits;                // GL_* enable bits, mirrored for the draw path
    unsigned int clientBits;                // GL_*_ARRAY bits from glEnableClientState
    unsigned char cr, cg, cb, ca;           // Current colour: what GL11 uses when GL_COLOR_ARRAY is off
    int texEnabled;                         // GL_TEXTURE_2D enable state (GU has no query)
    unsigned int boundTexture;              // texture id currently bound
    unsigned int texBinds;                  // P10-S47: glBindTexture(id != 0) calls
    unsigned int texUnbinds;                // P10-S47: glBindTexture(0) calls

    // Lighting/fog/texture environment (sprint 062). GU has no queries, so the driver
    // mirrors what GL last set; the draw path needs the lighting flag and model colours.
    int vpX, vpY, vpW, vpH;                 // current GU viewport, for FBO save/restore
    int scX, scY, scW, scH;                 // current scissor

    int lighting;                           // GL_LIGHTING
    unsigned int lightEnable;               // 1 << n for GL_LIGHT0..3
    int lightType[4];                       // GU_DIRECTIONAL / GU_POINTLIGHT / GU_SPOTLIGHT
    ScePspFVector3 lightPos[4];             // world position or direction
    unsigned int lightAmbient[4], lightDiffuse[4], lightSpecular[4];
    float lightAtt[4][3];                   // constant, linear, quadratic
    ScePspFVector3 lightSpotDir[4];
    float lightSpotExp[4], lightSpotCut[4];
    int lightHasSpot[4];
    unsigned int matEmissive, matAmbient, matDiffuse, matSpecular;
    float matShininess;
    unsigned int sceneAmbient;
    int texEnvMode;                         // GU_TFX_*
    unsigned int texEnvColor;
    int fogEnabled;
    float fogStart, fogEnd;
    unsigned int fogColor;
} PspGuContext;

extern PspGuContext pspgu;

// Framebuffer / list plumbing, used by egl.c and by every gl_*.c that needs to emit
void pspguBeginFrame(void);                 // start a list if one is not open
void pspguApplyDither(void);                // GL_DITHER request minus the additive override
void pspguEndFrame(void);                   // finish the open list, no GE wait
void pspguFinishAndWait(void);              // finish, then wait for it (readback/boot only)

// VRAM: a 512-byte block allocator over the whole 2 MiB, with coalescing. Framebuffers
// and depth are fixed reservations; textures allocate and free. Offset 0 is a legal
// framebuffer, so failures use PSPGU_VRAM_INVALID and the texture wrapper maps it to 0.
#define PSPGU_VRAM_BLOCK      512u
#define PSPGU_VRAM_BLOCKS     (2u*1024u*1024u/PSPGU_VRAM_BLOCK)     // 4,096
#define PSPGU_VRAM_INVALID    0xFFFFFFFFu

typedef struct {
    unsigned int reserved;       // block bytes held by fixed reservations
    unsigned int requested;      // logical texture bytes requested
    unsigned int used;           // all used blocks * 512 (reserved + textures)
    unsigned int free;           // free blocks * 512
    unsigned int largest;        // longest free span, bytes
    unsigned int internal;       // used - reserved - requested (rounding/alignment)
    unsigned int allocs, frees, failures;
} PspGuVramStats;

GLuint pspguLoadCookedTexture(const void *blob, unsigned int bytes);   // 109: PSPTCK1 blob

unsigned int pspguVramAlloc(unsigned int bytes);                 // texture wrapper, 64-byte aligned
unsigned int pspguVramAllocAligned(unsigned int bytes, unsigned int align);  // INVALID on failure
void pspguVramFree(unsigned int offset);                          // ignores fixed reservations
// P10-S32: the texture format of subsequent uploads. -1 keeps the build's heuristic
// (PSPGU_TEXFMT_AUTO); GU_PSM_8888 is the shipped default; 4444/5551/5650 are explicit.
void pspguSetTextureFormat(int format);
int pspguGetTextureFormat(void);

void pspguVramStats(PspGuVramStats *out);
unsigned int pspguVramFreeBytes(void);      // probes use these two for the churn self-check
unsigned int pspguVramLargestBytes(void);
void pspguVramReport(const char *when);     // VRAM line + residency line
void pspguDebugFrameStats(const char *tag); // diagnostic: content of each rotating framebuffer

// Render-target attachment (sprint 065): promote to an 8192-aligned block, drop the
// shadow, pin. Returns the GU fields the FBO needs.
int pspguTextureRenderTarget(unsigned int id, unsigned int *offset, int *w, int *h,
                             int *stride, int *psm);
void pspguTextureMarkDirty(unsigned int id);
int pspguTextureIsRenderTarget(unsigned int id);

// Residency (sprint 016): the probes need the counters and per-texture residency.
typedef struct {
    unsigned int resident;
    unsigned int shadowBytes;
    unsigned int evictions;
    unsigned int reloads;
    unsigned int failed;
    unsigned int coalesced;
} PspGuResidencyStats;

void pspguResidencyStats(PspGuResidencyStats *out);
void pspguTextureBindStats(unsigned int *binds, unsigned int *unbinds); // P10-S47: driver-level bind count
void pspguTextureBindReset(void);
void pspguTextureReport(const char *when);  // one residency line
void pspguSetTextureLog(int on);             // probes time uploads without the per-texture log

// The bound texture's geometry, for the draw-time 512-pixel window split. Returns 0 when
// the default texture (or no texture) is bound.
int pspguBoundTextureInfo(int *width, int *height, int *padW, int *padH, int *tbw,
                          int *bpp, int *swizzled, unsigned int *offset);
void pspguWindowStats(unsigned int *draws, unsigned int *switches);

// Per-list vertex memory. Every draw copies its vertices here before handing the pointer
// to GU, so a list queued two frames ago never points at memory this frame writes.
void *pspguArenaAlloc(unsigned int bytes);  // 16-byte aligned, NULL when exhausted
int pspguArenaReset(void);                  // rare fallback: finish+wait, empty the arena
int pspguArenaRoom(void);                   // bytes left in the list being filled

// Sprint 078 (P10-S11): one merged run of clean instances. The caller has already proven
// every instance inside the guard band, so the clip scan is skipped when the flag is set;
// the driver still scans without it, which is the A/B arm. Both arrays are copied into
// this list's arena (the caller's buffer is reused next frame). Returns 0 when the run
// does not fit, and the caller replays it per object.
#define PSPGU_MERGED_CLEAN 1u
#define PSPGU_MERGED_LIST_OWNED 2u  // P10-S53: buffers live in this list's arena
int pspguDrawMergedArrays(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                          GLsizei vertexCount, const GLvoid *verts, unsigned int flags);

// P10-S53: allocate a merged run's storage from the current list's arena for an async queued
// list (NULL when not queued or the arena is full; the caller then uses the copying path).
void *pspguMergeAlloc(unsigned int bytes);

// P10-S28: the merged run drawn from the caller's buffer, for the list whose index is
// returned by pspguMergeSlot(). No arena allocation and no copy: the buffers are written
// back and handed to the GE. Refused (counted) when the slot is not the current list.
int pspguMergeSlot(void);
int pspguDrawMergedArraysPinned(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                GLsizei vertexCount, const GLvoid *verts, int slot,
                                unsigned int flags);
void pspguMergeSlotStats(unsigned int *calls, unsigned int *mismatches);

// P10-S31: draw a caller-owned run of 2-vertex sprites (24-byte layout) from the list `slot`
// returns. Refused (counted) when the slot is not the current list.
int pspguDrawSpritesPinned(const GLvoid *verts, GLsizei count, int slot);
void pspguPinStats(unsigned int *calls, unsigned int *mismatches, unsigned int *fallbacks);

// The GE reads vertices and indices straight out of main RAM, through its own path, so
// anything the CPU wrote has to be written back first. Without this the GE reads stale
// (usually zero) vertices and every primitive is a degenerate point: invisible, not
// distorted. This is phase 5 task 9, and it turned out to be blocking rather than an
// optimisation.
// P10-S20: consumes the caller's clean hint. Returns 1 when the clip scan may be skipped and
// counts it, so a run can prove the arm was active rather than silently dead.
static inline int pspguCleanSkip(void)
{
#if PSPGU_CLEAN_HINT
    if (pspgu.cleanHint) { pspgu.cleanSkips++; return 1; }
#endif
    return 0;
}

// Set by DrawMesh for one draw; cleared by the caller afterwards. Always exported so a raylib
// built once links against either driver (weak on the raylib side).
void pspguSetCleanHint(int on);

static inline void pspguWriteback(const void *addr, unsigned int bytes)
{
    if ((addr == NULL) || (bytes == 0)) return;

#if PSPGU_LIST_VERTICES
    // A block from sceGuGetMemory lives in the list's uncached alias (sceGuStart maps the
    // list with | 0x40000000), so its stores are already visible to the GE. Writing back
    // would flush the cached alias over data the GE is reading through the other one.
    // Both modes test the alias rather than a block range: mode 2 has no single block.
    if ((unsigned int)(unsigned long)addr >= 0x40000000u) return;
#endif

    sceKernelDcacheWritebackRange(addr, bytes);
}

// Textures (gl_texture.c)
void pspguInitTextures(void);

// Matrices (gl_matrix.c): the draw path pushes both before it emits vertices
void pspguResetMatrices(void);
void pspguUploadMatrices(void);
void pspguLoadModelview(const float *m);

// 111: per-draw depth bias. The offset is emitted once per change, before the next draw.
void pspguSetDepthBias(float metres, float distance);
int pspguProjectionNearFar(float *near_plane, float *far_plane);
void glGetFloatvMatrices(GLenum pname, GLfloat *params);
void pspguGetMVP(float out[16]);      // projection * modelview, column-major
void pspguSetClipMVP(const float *mvp);   // P10-S49: native backend's GUM product for clipping
int  pspguMat4MulVfpu(float *out, const float *a, const float *b);  // 0 = no VFPU, use scalar
int  pspguTransformPointsVfpu(const float *m, const float *in, float *out, int count);
float pspguProjectionW(void);       // m[11]: 0 for ortho, -1 for a frustum

// glEnableClientState bits: one source of truth, set in gl_state.c, read in gl_draw.c
#define PSPGU_CS_VERTEX 1u
#define PSPGU_CS_TEXCOORD 2u
#define PSPGU_CS_COLOR 4u
#define PSPGU_CS_NORMAL 8u

// Set when a command was issued outside eglMakeCurrent; the first one logs
extern int pspguWarnedNoContext;

#endif
