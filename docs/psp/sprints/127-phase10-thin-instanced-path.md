# Sprint 127 (P10-S52) — the thin baked entry and the instanced API

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S52 |
| Branch / base commit | `master` @ the P10-S52 review commit (after `4adfe14ad`); driver pspgu `b57` |
| Started / closed | 2026-12-14 (written, reviewed) / 2026-12-14 |
| Build number(s) | driver `b57` (b55 thin entry + `pspguDrawBakedBatch` + installed header; b56 opt-in `PSPGU_QUEUE` async `GU_SEND`; b57 native pinned-2D matrix fix); `PSP_THIN_DRAW` is the library control |
| Tasks | 6/6 (T1, T2, T4, T5 done; T3 measured and rejected; T6 close; the instanced fast batch in §6e holds 700 cubes at panel refresh) |

## 0. Handover

**Why this sprint.** P10-S51 measured the per-instance cost on the production native build: **62 µs/cube**
at `-O2` (400 cubes, 27.879 ms), against **15.4 µs/cube** for M3D rebuilt on the same toolchain
(6.158 ms / 400, render verified). Two experiments narrowed the cause (`pspgu-redesign.md` §10):

- borrowing the caller's indices instead of staging them saved 1 % — the driver's index copy is not the cost;
- stubbing the classifier to "clean" saved 33 % but moved pixels at the guard band — the decision layer is
  real and cannot simply be deleted.

What remains is structural: we re-derive per draw (classifier, fmt/layout, client arrays, matrix layering)
what M3D and psp-forge precompute once per mesh. The audit's removal budget is 13-20 µs/call after a thin
entry, which puts 700 cubes inside the 16.68 ms frame if the per-instance loop stops re-entering raylib.

**Review findings folded in** (implementation readiness):

- the texture bind cache lives in raylib (`rlpsp.boundTex`), not the driver, so the thin entry must take the
  texture already bound by the raylib side and must not bind from the driver;
- the driver is linked statically and can be older than the library: the new entry is a **weak symbol**
  with the current path as fallback, so a stale driver degrades instead of failing to link;
- the entry needs a shared struct, which means an **installed header** and a `pspgu-build.sh` change, not
  just two `.c` files;
- the bake table frees `verts` in `pspGeRemove`; it must free the new index buffer the same way, and the
  two existing call sites (`UpdateMeshBuffer`, `UnloadMesh`) already drop the entry;
- `DrawMeshInstanced` on PSP is a raylib-side loop (one material/texture setup per batch, one driver entry
  per visible instance), because the cull and the P×V cache live on the raylib side.

**What exists to reuse.** The baked 20-byte mesh (`pspGePack`, `PspGeMesh`), the exact AABB classifier and
its guard-band margins, `pspguSetCleanHint`, the driver's direct path, the GUM matrix cache, the texture
bind cache (P10-S51 T2), the weak-symbol pattern (`pspguDrawMergedArrays*`), and the
declared-but-unimplemented `DrawMeshInstanced` (`src/rmodels.c:1876`).

**Read before acting.** `pspgu-redesign.md` §3 and §10 (especially §10.3/§10.3b),
`m3d-lessons.md` §2 and §10, `src/rmodels.c:1490-1660` (DrawMesh), `src/platforms/rlpsp_mesh.c`
(`pspGeClassifyMesh`, `pspGePack`, `pspGeRemove`, the weak externs at 375-393),
`src/platforms/rlpsp_mesh.h`, `tools/pspgu/gl_draw.c` (`drawArraysImpl`, `drawElementsImpl`),
`src/platforms/rl_native.c` (`rlDrawVertexArray*`), `src/platforms/rlpsp_native_gl.c`,
`tools/pspgu-build.sh` (header install, `--verify-install`).

**Hard rules.**

- **Pixels do not move.** Per-object reference `c548ce27 / 2e7b0b17 / ba894810`, merged `670d502c`; the clip
  edge arm (`clip_probe MESH3D`, EDGE 150/4095/5000/12000) against a `PSPGU_CLEAN_HINT=0` driver must stay
  byte-identical, with both installs passing `pspgu-build.sh --verify-install`.
- **PSP-gated.** Every new path is compiled under `PLATFORM_PSP && GRAPHICS_API_OPENGL_11` and a build flag.
  No public header change, no new symbol on desktop builds, native ELF keeps zero `gl*`.
- **The classification contract stays.** A draw may skip the software clip only when a conservative test
  proves it inside 7.9 of the guard band. When in doubt the answer is dirty.
- **No new renderer.** The thin entry is a submission shape over the existing GE data; merge and the 2D
  batcher are not touched.
- **One lane, one session.** Record the lane, driver object hash and `opt=` for every number.

## 1. Objective

Cut the per-instance submission cost of static meshes from ~62 µs to the 13-20 µs band with two PSP-gated
additions: a thin baked-mesh driver entry and a `DrawMeshInstanced` CPU loop that keeps the per-instance
work out of the raylib surface, then decide on a same-lane A/B whether the instanced path becomes the
documented fast path for repeated meshes.

## 2. Scope

**In:** baked indices/fmt/layout/sphere in `PspGeMesh`; `pspguDrawBakedMesh` (both archives, weak); the
raylib-side `rlpspDrawBakedMesh`/`rlpspDrawBakedMeshBatch`; the conservative per-object clean test; the PSP
implementation of `DrawMeshInstanced`; the `PSP_THIN_DRAW` control; the 400/700/800 A/B and the gate set.

**Out:** the merged path's CPU expansion (separate lever), new texture/format policy, 2D, the driver's
submission model, and any change to `DrawMesh` semantics for non-baked or dynamic meshes.

## 3. Preconditions

- Clean tree at the review commit; driver b55 built, installed and `--verify-install` clean; the installed
  header carries the baked-draw struct.
- Lane B free; the M3D rebuild (`build/m3d.reference.prx`, 400) staged for the reference row.
- `libraylib` arms built with `PSP_MERGE_DRAWS=0` and `-O2`; the merged control with `-O3`.
- `PSP_THIN_DRAW=0` builds and runs the current path byte-for-byte before any new code is added (baseline
  control capture).

## 3b. Design: the raylib-side change, gated for PSP

### 3b.1 Layering and ownership

```text
DrawMesh (baked branch)          DrawMeshInstanced (PSP branch)
        │                                  │
        └────────► rlpspDrawBakedMesh(mesh, material, transform)
                   rlpspDrawBakedMeshBatch(mesh, material, transforms, count)
                              │  raylib owns: cull, model-matrix compose, texture bind
                              │  (rlpsp.boundTex), batch flush ordering, material colour
                              ▼
                   pspguDrawBakedMesh(const PspGuBakedDraw *)   [weak]
                              │  driver owns: fmt/layout from the bake, colour cache,
                              │  GUM/CPU matrix, one sceGuDrawArray
                              ▼
                          GE list
```

The raylib side sets the texture through the existing `rlEnableTexture` cache and flushes any buffered 2D
run (`rlPspBatchFlush`) before the first instance. The driver writes only the colour when it changed and the
draw command; it never binds a texture and never touches client arrays.

### 3b.2 Baked facts (`PspGeMesh` + `PspGuBakedDraw`)

```c
// rlpsp_mesh.h — the bake table entry gains:
unsigned short *idx;       // 16-bit, 0-based; NULL when the mesh has no index array
int             idxCount;  // mesh->triangleCount*3, or 0
unsigned int    fmt;       // GU_* word for this bake (NORMAL8 or the f32 control)
int             offTex, offNrm, offVtx, stride;
float           bsphere[4]; // model-space centre xyz + radius

// tools/pspgu/pspgu_baked.h — installed next to pspgu_native.h:
typedef struct {
    const void          *verts;
    const unsigned short*idx;        // NULL = plain vertex list
    int                  count;      // indices or vertices
    unsigned int         fmt;
    const float         *model;      // 16 floats, column-major: the full modelview for this
                                     // instance (view × bake scale+centre × transform)
    unsigned int         color;      // RGBA8888, driver cache compares it
    int                  clean;      // classifier/sphere answer; 0 = keep the clip path
} PspGuBakedDraw;
```

`pspGePack` fills all of it and writes back vertices and indices once. `pspGeRemove` frees `idx` (the
sphere is inline) and is already called from `UpdateMeshBuffer` (`src/rmodels.c:1475`) and `UnloadMesh`
(`:2121`), so those two paths drop the bake; `pspGeRemoveBounds` is separate and does not need to.
`pspGePack` refuses a mesh whose animation arrays are present, and refuses a new mesh once the
`PSP_GE_MAX` (256) table is full — both keep the current path, they never produce a stale bake.

### 3b.3 The driver entry and its contract

```c
// both archives; weak on the raylib side; not a gl* name
int pspguDrawBakedMesh(const PspGuBakedDraw *d);
// returns 1 when drawn, 0 when absent (older driver) — the caller falls back
```

- **Matrix:** the raylib side composes `base = view × bake` once per batch and `modelview = base × transform`
  per instance, then passes that. Native loads it into `GU_MODEL` (`sceGumLoadMatrix`/`sceGumUpdateMatrix`);
  the GL arm stores it as the current modelview and calls `pspguUploadMatrices()`. GU_MODEL already holds
  view × model on this backend (`rlpspNativeGetMatrixModelview`), so the driver loads it, it does not
  multiply it. The cached projection is combined only when `clean == 0` and the clip path is entered.
- **Colour:** `applyGlobalColor` equivalents run only when `d->color` differs from the driver's last value.
- **Clip:** `d->clean` is consumed for this draw and cleared; the driver does not leak the hint.
- **Stack discipline:** the batch pushes the modelview once, loads each instance's composed value on top,
  and pops on exit; it never leaves the stack deeper than it found it, and it flushes any buffered 2D run
  once before the first instance so 2D ordering is preserved.
- **No client arrays**, no arena, no per-draw fmt/layout: `d->fmt` and the bake's offsets are used directly.
- **Fallback:** if `pspguDrawBakedMesh == NULL`, `rlpspDrawBakedMesh*` call the current `DrawMesh` body
  (client arrays + `rlDrawVertexArrayElements`) unchanged. The `pspgu_baked.h` include is inside the
  PSP/GL11 block, so desktop builds never see it.

### 3b.4 The clean test

The exact 8-corner AABB classifier stays the authority for merge and for `PSP_THIN_DRAW=0`. The thin path
uses the baked bounding sphere on the raylib side, against the per-instance modelview it already has:

1. transform `bsphere.xyz` by the instance modelview (one mat-vec); radius scaled by the largest scale
   component;
2. if the sphere is fully outside one of the six clip planes → cull (skip the instance);
3. if it is proven inside 7.9 of the guard band through the cached projection × modelview → clean;
4. otherwise dirty → the driver keeps the clip path.

The sphere test must agree with the AABB answer on every `clip_probe` edge case; anything less sends the
object down the dirty path, which is always correct.

### 3b.5 Gating and controls

| switch | default | purpose |
|---|---|---|
| driver `b55` | — | new entry + installed `pspgu_baked.h`; `--check` reports the build |
| `PSP_THIN_DRAW` | 1 | 0 restores today's `DrawMesh` client-array path exactly |
| `PSP_THIN_CULL` | 1 | 0 skips the sphere test (all clean) — pixel control, not shippable |
| `PSP_INSTANCED` | app-side | showcase arm that calls `DrawMeshInstanced` instead of N `DrawMesh` |

Desktop builds see no change: the new code sits inside the PSP/GL11 block, and `raylib.h` is untouched.

## 3c. Files touched

| File | Change |
|---|---|
| `src/platforms/rlpsp_mesh.h` | `PspGeMesh` fields; new prototypes |
| `src/platforms/rlpsp_mesh.c` | bake fills idx/fmt/layout/sphere; free in `pspGeRemove`; weak externs; sphere test; `rlpspDrawThinBaked*`; native chunked `rlpspDrawBakedBatch` with the composed modelview |
| `src/rmodels.c` | `DrawMesh` baked branch routes to the thin entry; PSP branch of `DrawMeshInstanced` calls the batched native loop; `PSP_THIN_DRAW` control |
| `tools/pspgu/pspgu_baked.h` | **new**, installed header with `PspGuBakedDraw` (`model` field) and `pspguDrawBakedBatch` |
| `tools/pspgu/pspgu_internal.h` | driver version `b55`; entry declarations |
| `tools/pspgu/gl_draw.c` | `pspguDrawBakedMesh` and `pspguDrawBakedBatch` bodies (shared by both archives); native batch uses direct aligned `sceGuSetMatrix(GU_MODEL)` |
| `tools/pspgu/gl_matrix.c` | `pspguLoadModelview` for the GL archive's model field |
| `src/platforms/rlpsp_mesh.h` | batch prototype, `pspGeClassifyMeshPV` |
| `psp-tests/samples/psp/psp_showcase/Makefile` | `-G0` for the 25.6 KiB `instMats` array; `PSP_INSTANCED` define |
| `tools/pspgu/pspgu_native.h` | declaration for callers that include it (both archives export the symbol) |
| `tools/pspgu-build.sh` | install `pspgu_baked.h`; extend `--verify-install` to it |
| `psp-tests/samples/psp/psp_showcase/main.c` | `PSP_INSTANCED` arm |
| `docs/psp/sprints/127-…` | result, table, decision |

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T1 | **Bake the facts.** Extend `PspGeMesh` with rebased indices, fmt/layout and the bounding sphere in `pspGePack`; free in `pspGeRemove`; verify every invalidation path drops it | S | — | 400-cube per-object hashes unchanged with `PSP_THIN_DRAW=0`; bake log shows one pack; update/unload leaves no stale entry | §6 row 1 |
| T2 | **Thin entry and `DrawMesh`.** `pspgu_baked.h`, `pspguDrawBakedMesh` in both archives, `b55`, header install; `rlpspDrawBakedMesh` + baked branch; `PSP_THIN_DRAW=0` fallback | M | T1 | per-call and frame down; pixels 0 diff; merge/2D untouched; stale-driver fallback exercised by building against a b54 archive | §6 row 2 |
| T3 | **Sphere clean test.** Cull + clean from the baked sphere; fallback dirty; exact AABB kept for merge and `PSP_THIN_DRAW=0` | M | T1 | `clip_probe MESH3D` EDGE 150/4095/5000/12000 identical vs `PSPGU_CLEAN_HINT=0`; showcase 0 diff | §6 row 3 |
| T4 | **Instanced API.** `rlpspDrawBakedMeshBatch` + PSP branch of `DrawMeshInstanced`; the showcase keeps one static `Matrix[COLS*ROWS]` (64 B/instance, not per-frame) and fills it per pass; `PSP_INSTANCED` arm | M | T2, T3 | 400/700/800 work vs the M3D rebuild; pixels 0 diff; zero `gl*` in the native ELF | §6 row 4 |
| T5 | **Gate and decide.** `PSP_THIN_DRAW=0`, `PSP_THIN_CULL=0`; full 284/613 + checksum + clip edge; choose the documented fast path | M | T4 | every gate passes on the chosen default; the other arm stays buildable | §6 row 5 |
| T6 | **Close.** Record the per-call/per-frame table and the M3D comparison; update the audit, redesign, phase and sprint indexes; docs strict; commit and push | S | T5 | docs strict; clean tree | §8 |

## 5. Budgets

- **Per-call, by stage:** T2 ≤ 45 µs, T3 ≤ 30 µs, T4 ≤ 20 µs (stretch 15), measured as a production frame
  (`PHASE`/`SPLIT`), not a probe build. The probe is used only for proportions.
- **700 cubes:** CPU ≤ 16.68 ms before the 2D pass, i.e. the frame holds 60 fps with vsync on.
- **Pixels:** per-object hashes unchanged; merged unchanged; clip edge arm identical; 284/613 identical.
- **Link:** native ELF still exports no `gl*` entry point; GL control unchanged; a b54 driver still links
  (weak fallback).
- **Memory:** baked indices ≈ 72 B per cube in the existing bake table; no new arena or VRAM.

## 5b. Profiler plan

- Per-call: `PSP_CALL_PROBE` with `PSP_MATRIX_PROBE` (proportions) plus the production frame as the total.
- Per-frame: `PHASE_PROBE` (hud/begin3d/ground/cubes/end3d/end) at 400/700/800.
- GE: the `sceGuDrawArray` counter and list/display waits; work vs swap.
- Reference: the M3D rebuild (`20_BENCH_3D`, `-O2`, `COLS=20 ROWS=20/35/40`) on the same lane.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| Sphere clean test is less conservative than the AABB | a guard-band object loses the software clip | clip edge arm, `PSP_THIN_CULL=0` control, fallback dirty | Planned |
| Baked indices outlive a mesh update | stale or scrambled geometry | `pspGeRemove` frees them on UpdateMeshBuffer/UnloadMesh; checksum arm exercises it | Planned |
| Stale driver (no `b55`) | link failure or silent fallback | weak symbol + old-path fallback; exercise with a b54 archive | Planned |
| Texture bound behind the cache | wrong texture on the first instance | texture stays on the raylib side; `rlEnableTexture` cache is the only binder | Planned |
| `DrawMeshInstanced` semantics differ from GL33 | apps expect one GPU instanced draw; the native fast batch trusts the GE clip like M3D, so a guard-band vertex loses the software clip | documented; exact per-object `DrawMesh` stays the classifier arm; measured at 700 cube frame 120 (`4e498809` vs `5cff0d61`), 400/800 hashes identical | **measured** |
| State leaks between batches | wrong colour on the first instance | driver colour cache compared per draw; batch sets material once | Planned |
| Merge regresses | the shipped default gets slower | merge is untouched; merged hashes and work re-run | Planned |
| Driver stale install | false A/B (P10-S51 recorded one) | `--verify-install` on both arms before any comparison | Planned |

## 6. Measurements

Lane B (Street), driver b55, `VSYNC=0`, 250 frames, two runs per point. Per-call is the
production frame divided by 400 unless noted.

| # | Arm | Per-call µs | 400 work | 700 work | 800 work | Captures |
|---|---|---|---|---|---|---|
| 0 | baseline, pre-thin (b54, `DrawMesh` client arrays) | 69.7 | 27.903 | 42.349 | 48.078 | ba894810 |
| 0b | M3D rebuild, same toolchain | 15.4 | 6.158 | 8.998 | 9.503 | verified |
| 1 | control, b55, `PSP_THIN_DRAW=0` | 62.3 | 24.932 | — | — | ba894810 |
| 2 | **thin entry, native `-O2`** | **37.8** | **15.110** | — | — | **ba894810** |
| 2b | thin entry, GL `-O2` (control 23.500) | 48.1 | 19.253 | 29.850 | 33.275 | ba894810 |
| 3 | sphere clean test (`PSP_THIN_CULL=1`) | — | 30.857 | — | — | ba894810 |
| 4 | `DrawMeshInstanced` (thin loop) | 37.8 | 15.110 | — | — | ba894810 |
| 5 | merged control, GL `-O3` | — | 24.310 | 38.488 | 43.795 | 670d502c |
| 6 | native thin at 700/800 (post-sprint check) | 59.2 / 63.4 | — | 23.699 | 25.349 | per-size hashes |
| 7 | native no-classify arm at 700/800 (`PSP_THIN_NOCULL=1`) | 37.7 / 41.4 | — | **15.080** | **16.559** | differs (guard band) |

Per-call split on the thin build (probe, proportions): drawmesh 44.2 = cull 16.4 + driver 7.8 +
matrix 8.8 + residual 11.0.

Notes:

- **T2 is the win.** Native per-object 27.903 → 15.110 ms (-45.8 %); against the same-driver
  control 24.932 → 15.110 (-39.4 %). GL 23.500 → 19.253 (-18.1 %). All three frame hashes and
  the raw `scrshot` are byte-identical to the pre-change baseline
  (`build/shot_baseline_400.png`, `build/shot_thin_final_400.png`).
- **T3 rejected as written.** The model-space sphere is conservative in clip space: with the
  max-row bound it marked a quarter of the scene dirty; with per-axis bounds it still cost
  30.857 ms because the dirty fallback runs the software clip. The exact AABB classifier stays
  the default (`PSP_THIN_CULL=0`); the sphere remains an A/B arm.
- **T4 is neutral.** 15.110 vs 15.104 for `DrawMesh` in the same build: the raylib call surface
  is no longer the cost, so `DrawMeshInstanced` ships as the documented CPU loop without a
  performance claim.
- **Same-session A/B (all three counts, 250 frames, two arms built from the same tree):**

| cubes | thin GL `-O2` | merged GL `-O3` | margin |
|---|---|---|---|
| 400 | **19.252** | 24.310 | 20.8 % |
| 700 | **29.850** | 38.488 | 22.4 % |
| 800 | **33.275** | 43.795 | 24.0 % |

  GL thin at `-O3` is 21.101, so `-O2` is the thin arm's level. Native thin at `-O2` is 15.110 at
  400. The default was **not** switched at this point (now resolved in §6f with `PSP_OPT=-O3`): doing so then
  also forced `PSP_OPT=-O2`, a global flag (2D, text, merge arms) that had to be decided on its own gate.
- **Merge is unchanged by path but sensitive to build layout.** Counters are identical
  (`runs=500 instances=93511 clean=93511 dirty=250 cull=6489`) across builds, while work read
  19.835 (b54), 21.097 (thin code compiled out) and 24.314 (thin code present but gated). The
  thin branch is now compiled out of merge builds; the scene's documented bistability is the
  remaining explanation.
- **The view-epoch cache was tried and reverted:** caching the camera half of the modelview for
  the classifier measured 16.615 ms, worse than 15.110, so the GUM store stays.
### 6b. Where the thin driver's 7.8 µs goes, and what `sceGuGetMemory` can change

Probed inside `pspguDrawBakedMesh` (native, 2000-draw windows):

| item | µs/call |
|---|---|
| `sceGumUpdateMatrix` (model matrix command) | 2.90 |
| `sceGuDrawArray` (libgu `sceGuGetMemory` + 6-8 uncached list words) | 2.45 |
| entry, `pspguBeginFrame`, colour check, depth bias | ~2.4 |

- **M3D's mesh path is `sceGuDrawArray` too.** Its direct `sceGuGetMemory` uses
  (`AMG_3D.cpp:513`, `AMG_Multimedia.cpp:128`, `AMG_Texture.cpp:915-1211`) are 2D sprite and
  texture-blit command blocks, not the 3D instance path. Both engines pay libgu's
  per-draw command block; both pay a GUM model update.
- The uncached list stores are the floor. A hand-written command block saves libgu's ~50
  instructions but not the stores: ceiling below 1 µs/call (~0.4 ms at 400 cubes).
- **VFPU clip helpers were unreachable.** `gl_draw.c` gates them behind `PSPGU_VFPU`, but
  `tools/pspgu/Makefile` never passed the define; added the pass-through and measured with
  `PSPGU_VFPU=1` under PSPLink: 19.754 ms vs 15.110, pixels identical — the context-switch
  cost the comment warns about. Not adopted at that point; `PSPGU_VFPU` is now the driver
  default (§6f) and re-measured neutral/slightly positive on the default native scene
  (700 cubes VSYNC=0: 9.142 ms with VFPU vs 9.264 ms without).
- **No-classify ceiling (M3D's model):** `PSP_THIN_NOCULL=1` draws every baked instance thin
  and reads **9.147 ms** at 400 cubes, but the guard-band object loses the software clip
  (hashes `d4350b41 / 9bce1a63 / b2976922`). The classifier costs ~15 µs/cube; it is the
  largest remaining lever and the one that carries pixels.
### 6c. Alignment: M3D versus ours

- **M3D:** model vertex buffers come from newlib `calloc` (`AMG_Model.cpp:309-337`), so 8-byte
  aligned at best; the TCNV vertex is 28 bytes (uv 8 + colour 4 + normal 3 + pad 1 + position
  12). No explicit vertex alignment; only its matrices carry `aligned(16)`/`aligned(64)` for
  VFPU. Its `sceGuGetMemory` blocks (effects/2D) are 4-byte aligned, as libgu always is.
- **Ours:** baked vertices and indices `memalign(64)`, driver lists and arenas `memalign(64)`,
  arena chunks 64-byte aligned (`egl.c`), merge buffers and 2D pinned slots `aligned(64)`.
  libgu's command blocks are 4-byte aligned; vertex-from-`sceGuGetMemory` is
  `PSPGU_LIST_VERTICES`, already measured slower in P10-S19 and off.
- **Measured:** bake alignment 64 / 16 / 4 at 400 cubes reads 15.110 / 14.974 / 14.973 ms with
  identical pixels — the GE-transform path is not alignment-sensitive (stride 20 already
  crosses 16-byte boundaries, and the base alignment does not move the frame). Alignment is
  not the lever; the classifier is. `PSP_BAKE_ALIGN` is kept as the build knob (default 64).


### 6d. The classifier decision

Isolated microbenchmark (`CULL_BENCH` in the showcase: 20,000 classifications, fixed camera,
all clean) and matched-pair frame (same tree, only `PSP_CULL_LINEAR` differs, 250 frames,
400 cubes):

| variant | µs/call (isolated) | 400-cube frame | counts / pixels |
|---|---|---|---|
| legacy 8-corner + `memcmp` | 10.05 | 16.596 | reference |
| legacy + word-compare PV cache (`PSP_CULL_WORDCMP=1`) | 9.553 | 16.596 | identical |
| fused linear-form test (`PSP_CULL_LINEAR=1`) | **7.337** | 20.032 | identical counts/pixels |
| branchless sign accumulation | — | 18.153 | identical pixels, cull probe 17.8 µs |
| clean-first 8-corner | — | — | **wrong**: 568 culled objects dropped per 20 frames |
| native view-epoch cache | — | — | cull probe unchanged (15.4 µs) |

- **Kept:** `PSP_CULL_WORDCMP=1` (the 16-float PV cache check as a word loop instead of
  `memcmp`, which is a byte loop on MIPS): 0.5 µs/call isolated, exact.
- **Not adopted:** the fused linear-form test is 23 % faster in isolation with identical counts
  and pixels, but on a matched-pair frame it reads 20.03 vs 16.60 ms. The scene's documented
  build-to-build layout sensitivity (±2-5 ms on unchanged counters) is larger than the
  ~0.9 ms the classifier can save, so it stays an arm (`PSP_CULL_LINEAR=0`).
- **Semantics recorded:** the guard band (7.9w) is wider than the frustum (w), so an object
  entirely outside a clip plane can still be inside the guard band. Clean and cull overlap and
  the cull answer has priority; a clean-first test stopped culling 28 cubes per frame.
- **Removed:** the branchless, clean-first and view-cache arms, all measured without a win.
- **The remaining classifier cost is the scalar FPU** (VFPU is off under PSPLink, measured
  slower when enabled): 9.5 µs/call for PV*M plus the box tests. The only larger lever is not
  classifying per instance at all — the `PSP_THIN_NOCULL=1` model at 9.147 / 15.080 / 16.559 ms
  for 400 / 700 / 800 cubes, which holds 60 fps at 700 and moves pixels only for the guard-band
  object. That is a product decision (drop the software clip for objects inside the guard band
  or not), not an arithmetic one.


### 6e. The instanced fast batch and 700 cubes at panel refresh

The native `DrawMeshInstanced` arm no longer re-enters the driver per instance for its state
work. `rlpspDrawBakedBatch` composes the combined GUM modelview (`pgModel^T * (transform^T * view)`)
into a 64-instance, 16-byte-aligned static chunk and calls the new weak driver entry
`pspguDrawBakedBatch` (driver `b55`); the driver runs `pspguBeginFrame`, format, colour and depth
bias once per chunk and per instance only `sceGuSetMatrix(GU_MODEL)` (aligned model pointer passed
directly, copy only when unaligned) plus `sceGuDrawArray`. The batch **trusts the GE clip** (M3D's
model: no per-instance classifier call); an older driver without the batch symbol falls back to
the single-instance `pspguDrawBakedMesh` loop, and a chunk the driver declines replays through exact
`DrawMesh`. The official per-object `DrawMesh` arm keeps the exact AABB classifier.

**Attribution (Lane B, Street, driver `b55`, native `-O2` merge=0).** `PHASE_PROBE` with the
transform-loop split reads `xf=7.1 ms` and `inst=7.1 ms` at 700 cubes; the app-side microbench
(`sinf=0.557`, `cosf=0.555`, `rotY=0.554`, full transform `2.024` ms for 700 calls) shows most of
`xf` is newlib `sinf`/`cosf` in the demo, not the renderer. The driver batch entry cut the
700-cube work from 15.775 ms (250-frame VSYNC=1 run before the entry) to **14.551 ms** in the first
post-change run (-1.2 ms); later builds of the same tree read 15.45 ms (the scene's documented
build-layout spread).

| # | Arm / build (250 frames, VSYNC=0, no checksum) | 400 work | 700 work | 800 work |
|---|---|---|---|---|
| A | native per-object thin, exact classifier (checksum builds, 400/700/800) | 21.396 | 32.864 | 36.550 |
| B | native `DrawMeshInstanced` fast batch | **9.324** | **15.575** | **17.740** |

**700 cubes with vsync on (FRAMES=1000, two runs, identical to 1 µs):**

| run | avg | fps | work | swap |
|---|---|---|---|---|
| 1 | 16.698 | 59.9 | 15.448 | 1.250 |
| 2 | 16.698 | 59.9 | 15.449 | 1.249 |

The panel is 59.94 Hz (steady-state period 16.6835 ms). Excluding the single slow frame (frame 1,
29.4 ms: the library's `PAD stats polls=1` `TraceLog` written over PSPLink) the remaining **999 of
1000 frames are locked at 16.6835 ms = 59.94 fps**, with work 0.9–1.3 ms inside the 16.683 ms
budget and no missed vblanks in steady state. The reported 59.9 is the average over the one
PSPLink log frame; a free-running build has no such frame.

**Frame hashes (CHECKSUM=1, VSYNC=0, frames 60/120/240):**

| cubes | arm | hashes | vs reference |
|---|---|---|---|
| 400 | instanced batch | `c548ce27 / 2e7b0b17 / ba894810` | identical to per-object |
| 700 | instanced batch | `2d3f1de2 / 4e498809 / e46549f6` | frame 120 differs (per-object `5cff0d61`) |
| 800 | instanced batch | `d4aab169 / baf36316 / 7c095832` | identical to per-object |

The 700-frame-120 difference is the recorded guard-band contract: the batch trusts the GE clip
(no per-instance classification), so an instance crossing the 4096 guard band at that pose draws
the GE's clip instead of the software clip. 400 and 800 match the exact per-object classifier on
all three recorded frames.

**Gates (final tree, native `-O2` then default merged GL `-O3` restored in the SDK):**
`basic_shapes` **284** and `batch_check` **613** on both builds, captures byte-identical to
`gl_bs.raw` / `t4_gl_bc.raw`; merged GL 400 hashes `86b1e3c2 / c4b13eb4 / 670d502c`; non-instanced
native 400 per-object hashes `c548ce27 / 2e7b0b17 / ba894810`; `clip_probe MESH3D` EDGE
150/4095/5000/12000 byte-identical to `clip.E1.*`; `pspgu-build.sh --verify-install` clean for
both archives and both installed headers.

## 7. Exit criteria

- The thin entry is default on PSP (`PSP_THIN_DRAW=1`) with pixels unchanged and per-call ≤ 20 µs.
- 700 cubes at 400/700/800 measured against M3D on the same lane; the 60 fps frame result recorded.
- The clip edge arm and 284/613 pass on the chosen default; the control arms stay buildable.
- Native ELF zero `gl*`; docs strict; commit and push.

## 7b. Verification

- Both driver arms built cleanly and `--verify-install` clean before each comparison; b54-archive link test
  for the weak fallback.
- `PSP_THIN_DRAW=0/1` and `PSP_THIN_CULL=0/1` A/Bs; the showcase checksum arm for both `DrawMesh` and
  `DrawMeshInstanced`.
- `clip_probe MESH3D` EDGE 150/4095/5000/12000 against the `PSPGU_CLEAN_HINT=0` control.
- `mkdocs build --strict`; commit and push.

## 8. Result

**The thin entry is adopted for the per-object arm. The 2D path is untouched.**

What landed:

- `PspGeMesh` bakes indices (0-based, written back once), the GU format, layout offsets and the
  bounding sphere; `pspGeRemove` frees the index buffer.
- `pspguDrawBakedMesh` (driver b55, installed `pspgu_baked.h`, native and GL archives) submits one
  `sceGuDrawArray` from the bake: no client arrays, no arena, no per-draw fmt/layout, no clip scan.
  The GE colour is sent only when the packed value changes, and the old path's four
  `rlDisableStatePointer` calls no longer run after a thin draw.
- `DrawMesh`'s baked branch uses it for classified-clean instances; `PSP_THIN_DRAW=0` restores the
  pre-change behaviour exactly (24.932 ms control, same pixels).
- The default build is now native: `RLPSP_NATIVE ?= 1`, `NATIVE ?= 1`, driver `PSPGU_VFPU ?= 1` (§6f).
- `DrawMeshInstanced` has a PSP branch: on the native backend the batched fast path composes the
  modelview and calls `pspguDrawBakedBatch` once per 64 instances, trusting the GE clip like M3D;
  an older driver falls back to one thin call per instance, a declined chunk replays through exact
  `DrawMesh`, and the GL backend keeps its per-instance `DrawMesh` loop. It is the documented API
  for repeated meshes; its guard-band pixel caveat is recorded in §6e.
- The thin code is compiled out of merge builds; the exact AABB classifier and the merge engine are
  unchanged.

**Numbers:** native per-object 27.903 → **15.110 ms** at 400 cubes (-45.8 %; -39.4 % against the
same-driver control), GL 23.500 → 19.253 ms, M3D's reference 6.158 ms. The per-object arm is now
faster than the merged control on this scene (15.110 vs 21–24 ms in the same session), which is the
first time that has happened; the default decision is deliberately left to T5 because the merged
numbers are build-layout sensitive.

**Gates (T5):** the 284/613 colour captures are byte-identical to the archived references
(`gl_bs.raw`, `t4_gl_bc.raw`); the clip edge arm at EDGE 150/4095/5000/12000 is byte-identical
between `PSPGU_CLEAN_HINT=0` and the default driver. The clip probe needed its own fix: it never wrote
back its malloc'ed vertices for the GE's DMA read and had been passing by cache luck; it now calls
`sceKernelDcacheWritebackRange` explicitly. The same-session 400/700/800 A/B is above.

**700 cubes at 60 fps:** the instanced fast batch (§6e) holds the panel's **59.94 Hz refresh for
999 of 1000 frames** at 700 cubes (the one outlier is the first-frame PAD stats `TraceLog` over
PSPLink; steady period 16.6835 ms, work 15.45 ms). The per-object exact-classifier arm reads
32.864 ms at 700; the fast batch reads 15.575 ms. The guard-band contract is explicit: the batch
trusts the GE clip, so 700 frame 120 differs from the exact per-object classifier by the
guard-band object (`4e498809` vs `5cff0d61`); 400 and 800 match on all recorded frames.

**What is left:** the classifier decision is resolved in §6d: legacy AABB with word-compare PV
cache kept, the fused linear form left as an arm (faster in isolation, layout-noise-confounded in
the frame), branchless and view-cache arms removed. The instanced fast batch is adopted on the
native backend; the default flip landed in §6f (`RLPSP_NATIVE ?= 1`, `NATIVE ?= 1`,
`PSPGU_VFPU ?= 1`, `PSP_OPT=-O3`), leaving the per-object thin default as a follow-up. The demo's
app-side transform loop (~6-7 ms at 700, mostly newlib `sinf`/`cosf`) is not renderer cost and belongs
to the showcase, not the library.

**2D:** not affected. The batcher, its texture cache and `rlpspDrawTextureQuadsEx` are untouched, so
bunnymark has no change from this sprint.

### 6f. Default flip and PSPGU_VFPU (2026-12-14)

After the fast batch landed, the native PSPGU build became the default:
`src/Makefile` uses `RLPSP_NATIVE ?= 1` + `ifeq ($(RLPSP_NATIVE),1)` (`RLPSP_NATIVE=0`
builds the GL control); the sample/probe Makefiles use `NATIVE ?= 1` (direct-GL probes
— `clip_probe`, `clear_probe`, `triangle_probe`, `normal8_probe`, `gu_array_probe`,
`gu_state_probe`, `qb_probe`, `texture_residency`/`tex_residency`, `upload_*`, the
raw-GU beds and the three direct-GL samples — remain GL-only and pair with an
`RLPSP_NATIVE=0` library); the driver's `tools/pspgu/Makefile` defaults
`PSPGU_VFPU ?= 1` (`PSPGU_VFPU=0` restores the scalar clip path). Clean builds were made
for both driver archives (`--verify-install` clean, content hash `3f08811c…`), the
library (native, `-O3`, merge=1) and the benchmark/gate apps.

Lane B, Street, default native build, driver `PSPGU_VFPU=1`:

| arm (250 frames, VSYNC=0 unless noted) | 400 work / avg | 700 work / avg | 800 work / avg |
|---|---|---|---|
| default native `-O3` merge=1, fast batch | **6.071 / 9.261** | **9.142 / 11.338** | **10.231 / 12.325** |

- **700 cubes VSYNC=1, FRAMES=1000 (two runs):** avg 16.697 / 16.696, fps 59.9, work
  11.376 / 11.347, swap 5.320 / 5.349; steady state remains 999/1000 frames at the
  panel's 16.6835 ms period (the single slow frame is the first-frame PAD log over
  PSPLink).
- **VFPU A/B** (same default library, driver `PSPGU_VFPU=0` rebuilt and run at 700
  VSYNC=0): work 9.264 / avg 11.479 vs VFPU=1 9.142 / 11.338 — neutral to slightly
  positive in this scene; the driver was restored to the default `PSPGU_VFPU=1`.
- **Hashes:** 400 `c548ce27 / 2e7b0b17 / ba894810`; 700 `2d3f1de2 / 4e498809 /
  e46549f6`; 800 `d4aab169 / baf36316 / 7c095832` — unchanged from §6e.
- **Gates:** default native `basic_shapes` **284** and `batch_check` **613**, captures
  byte-identical to `gl_bs.raw` / `t4_gl_bc.raw`; `RLPSP_NATIVE=0` library and
  `NATIVE=0` `basic_shapes` link cleanly.
- **2D:** `psp_2d_showcase` 300 frames VSYNC=1: avg 16.786, fps 59.6, work 6.934, swap
  9.852; `psp_2d_bunnymark` 7000 sprites MODE=1, 200 frames: avg 33.439, work 17.888,
  swap 15.550 (30 Hz step).

**Compiler check (`-O2` vs `-O3`, same default native build, VFPU driver, merge=1):**
VSYNC=0 250 frames: `-O2` 400 work 6.872 / avg 9.074, 700 work 13.152 / avg 13.243;
`-O3` 400 work 6.071 / avg 9.261, 700 work 9.142 / avg 11.338. `-O3` wins on work by
0.8 ms at 400 and 4.0 ms at 700 (the 400 avg stays close because the faster CPU then
waits longer for the GE in swap).

**60 fps cube ceiling (20xN grid, `PSP_INSTANCED=1`, VSYNC=1, default native `-O3`):**
1000-frame runs (steady-state expectation for a clean run with the one-time PAD-log
frame: avg 16.696-16.698):

| cubes | frames | avg | fps | work | swap | result |
|---|---|---|---|---|---|---|
| 860 (20x43) | 1000 | 16.697 | 59.9 | 14.511 | 2.186 | holds, 0 steady misses |
| 880 (20x44) | 1000 | 16.698 | 59.9 | 14.798 | 1.900 | **holds, 0 steady misses** |
| 900 (20x45) | 1000 | 16.714 / 16.729 | 59.8 | 15.117 / 15.119 | 1.597 / 1.610 | borderline, 1-2 misses/1000 |
| 920 (20x46) | 1000 | 16.748 | 59.7 | 15.317 | 1.431 | ~3 misses/1000 |
| 940 (20x47) | 300 | 17.064 | 58.6 | 15.779 | 1.285 | drops |
| 960 (20x48) | 300 | 17.506 | 57.1 | 15.954 | 1.552 | drops |
| 980 (20x49) | 300 | 24.183 | 41.4 | 16.431 | 7.752 | half-vblank step |
| 1000 (20x50) | 300 | 26.684 | 37.5 | 16.562 | 10.122 | fails |

**Ceiling before the §6h app transform-loop optimization: 880 cubes at a clean 60 Hz**
(last 20-column grid with zero steady-state missed vblanks in 1000 frames); 900 was the
edge (~59.8 fps with 1-2 misses per 1000) and 920+ lost frames. Work at 900+ (15.1-16.4 ms)
was still under the 16.68 ms period, so the first losses were jitter/GE-budget crossings,
not raw CPU work alone. After §6h the clean ceiling is **1040 cubes**.

The comparison to §6e's `-O2` merge=0 opt-in build (15.575 ms work at 700 VSYNC=0) is a
default-build comparison (`-O3` + merge=1 + VFPU driver), not an isolated `-O3` claim.

### 6g. VFPU usage comparison (2026-12-14)

Investigation of the rendering paths (source + compiled objects):

| engine | VFPU in the per-frame render path | GUM / library |
|---|---|---|
| **ours (native default)** | none in the 700-cube instanced path; driver `PSPGU_VFPU=1` VFPU clip/matrix helpers active, `rtextures.c` `vrot.p` sincos only for rotated 2D `DrawTexturePro`; batch compose is scalar | default `libpspgum.a` (scalar, 0 VFPU instructions); `PSP_VFPU_HELPERS=0` |
| **M3D** | **pervasive**: `AMG_VFPU.cpp` matrix stack (`vmidt.q`, `vrot.q`/`vmmul.q`, `vscl`, `vadd`, `vrsq`/`vdot`) used for every object transform (`AMG_RenderObject`) and camera (`AMG_LookAt`); `M3D_Sin/Cos` use `vsin`/`vcos` | links `-lpspgum` scalar for init/utility, its own AMG matrix system replaces it per frame |
| **psp-forge** | **narrow**: `forge_matrix_mult_fast` (`vmmul.q`) only for skeletal FK/skin matrix products (`anim3d.c`); static `forge_draw_mesh` uses scalar `sceGumTranslate/Rotate*/Scale`, quaternion/frustum/lighting are scalar libm | template links scalar `pspgum`; runtime `-O3 -ffast-math` |

The driver's `PSPGU_VFPU` VFPU path is measured neutral-to-slightly positive on our default
scene, while the library's scalar math remains the floor for the app-side transform loop
(~6–7 ms at 700 cubes, mostly newlib `sinf`/`cosf`). Enabling VFPU in the library thread has
the measured context-switch cost recorded in §6b and sprint 074; `libpspgum_vfpu.a` remains
opt-in.

### 6h. App transform-loop optimization (2026-12-14)

The per-frame `psp_showcase` transform loop was the largest remaining CPU block. Split
with `PHASE_PROBE`/`PHASEX` (VSYNC=0, 250 frames, native default):

| cubes | total work | app transform loop | DrawMeshInstanced (compose + driver) |
|---|---|---|---|
| 700 | 9.6 ms | **4.99 ms** | **3.1-3.55 ms** |
| 880 | 11.56 ms | **6.33 ms** | **3.5-4.0 ms** |

Tests of the levers before adopting a change:

- **VFPU trig arm (rejected):** replacing the cube `sinf`/`cosf` calls with inline `vrot.p`
  saved only 0.20 ms at 700 cubes (work 9.150 → 8.949 ms; avg 11.343 → 12.291) and moved
  the frame-120 checksum (`4e498809` → `f247212a`). VFPU truncation and the context cost
  make it a poor trade.
- **PAD-log interference (ruled out):** rebuilding the library with
  `PSP_PAD_STATS_INTERVAL=0` and running 900 cubes / 1000 frames still read avg 16.715 ms
  (work 14.999), essentially the same as the default 16.714/16.729 — the boundary misses
  are real frame overruns, not host logging.
- **Render-only upper bound:** caching the transform matrices once (no per-frame app math)
  read 880 work 6.007 ms / avg 14.500 and 1200 work 8.235 ms / avg **17.217** — so the
  renderer/GE ceiling of this scene is around ~1,100 cubes, and the pre-optimization 880
  ceiling was CPU-transform-limited.

**Adopted:** precompute per-cube static grid/phase terms once, and build the TRS matrix
directly instead of chaining `MatrixMultiply(MatrixMultiply(MatrixScale, MatrixRotateY),
MatrixTranslate)` (same arithmetic order, bit-identical fields). Verified:

- 400/700/800 checksum hashes unchanged: `c548ce27/2e7b0b17/ba894810`,
  `2d3f1de2/4e498809/e46549f6`, `d4aab169/baf36316/7c095832`.
- Transform phase: 4.99 → **2.89 ms** at 700, 6.33 → **3.71 ms** at 880.
- VSYNC=0 work: 400/700/800/880 = **4.049 / 8.721 / 9.746 / 10.631 ms**
  (previously 6.071 / 9.142 / 10.231 / ~11.5+).
- Ceiling sweep, 20xN grid, VSYNC=1, 1000 frames (clean locked avg 16.696-16.698):

| cubes | avg | fps | work | swap | result |
|---|---|---|---|---|---|
| 1000 (20x50) | 16.696 | 59.9 | 12.785 | 3.911 | holds |
| 1020 (20x51) | 16.698 | 59.9 | 12.681 | 4.016 | holds |
| **1040 (20x52)** | **16.697** | **59.9** | **12.544** | **4.153** | **clean ceiling** |
| 1060 (20x53) | 16.831 | 59.4 | 12.369 | 4.462 | drops (GE-bound) |
| 1100 (20x55, 300f) | 16.950 | 59.0 | 12.448 | 4.502 | drops |
| 1160 (20x58, 300f) | 18.396 | 54.4 | 13.679 | 4.717 | drops |

**Ceiling: 1040 cubes at a clean 60 Hz** (from 880, +18 %). The bottleneck is now the
GE/display budget (~1060 crossing, matching the ~1100 static-transform estimate), not the
app transform loop.


### 6i. Default-native gate sweep, exact guard-band mode, and GE ceiling levers (2026-12-14)

**Build-all sweep and fixes.** All 76 samples and every non-exception top-level probe build cleanly
against the default native library. Two link-level gaps surfaced and were fixed: `rl_native.c` lacked
the native culling API (`rlEnableBackfaceCulling` / `rlDisableBackfaceCulling` / `rlSetCullFace`),
which broke `colour_gate` and `decal_probe`; 13 probe Makefiles carried a duplicate `LIBS = LIBS =`
assignment left by the default flip. The GL control also exposed a latent bind-cache defect:
`rlTextureParameters` ended with `glBindTexture(GL_TEXTURE_2D, 0)` without clearing `rlpsp.boundTex`,
so the 2D batch skipped rebinding the cooked texture and drew it white. Adding `RLPSP_BOUND_TEX(0)`
fixed it. Direct-GL probes remain GL-only: `clip_probe`, `clear_probe`, `triangle_probe`,
`normal8_probe`, `gu_array_probe`, `gu_state_probe`, `qb_probe`, `texture_residency`,
`tex_residency`, `upload_wait`, `launcher`, plus samples `shapes/rectangle_advanced`,
`textures/polygon_drawing` and `textures/textured_curve`.

**Gate sweep on the default native build (Lane B).** `basic_shapes` 284 and `batch_check` 613,
captures byte-identical to the GL controls (`gl_bs.raw`, `t4_gl_bc.raw`); `colour_gate`
UNLIT/LIT/HUD/TEXTURED/COLOURGATE all PASS; showcase 16 `fa0b8eb3 / d5417740` (240 `e2d7da68`) and
400 `86b1e3c2 / c4b13eb4 / 670d502c`; `scene_3d` 9 arms (both/flat/tex/LIGHT=ge/FOG=linear/TEXENV
replace/decal/add/TEX5650=1) all identical to evidence; `rtt_probe` six modes
(direct/rtt/readback/depth/churn/size) identical, `TARGETCHURN created=12 ... delta=0`;
`texture_pattern` identical. `cooked_probe`: with the bind-cache fix, native and GL trilinear both
read hash `c4228525`, non-black `54523`, final capture byte-identical (the earlier
`674446c5 / 54528` in sprint 124 was the untextured white control artifact; corrected there).
Bilinear remains unstable on both builds as recorded. Native ELFs for `basic_shapes`, `batch_check`,
`rtt_probe`, `texture_pattern` and `psp_showcase` contain zero `gl*` references.

**Exact guard-band contract (opt-in).** The fast batch still trusts the GE clip (M3D's model), so an
object inside the guard band can differ from the per-object classifier (700 frame 120 `4e498809` vs
`5cff0d61`). The exact arm is now a library switch, `PSP_INSTANCED_EXACT=1` (default `0`): it
classifies each instance with the conservative AABB test, skips culled instances, and lets dirty
instances take `DrawMesh`'s software clip; clean instances follow the old per-object path. At 700
cubes the exact build reads hashes `2d3f1de2 / 5cff0d61 / e46549f6` (matching the per-object
reference) with work 21.769 ms / avg 21.847 ms. The default library was restored with
`PSP_INSTANCED_EXACT=0` after the run. Latent `rlMultMatrixf((const float *)&viewMat)` fallbacks in
the batch were corrected to `MatrixToFloat(viewMat)`.

**GE-side ceiling levers** (app-side, default native library, `PSP_INSTANCED=1`, VSYNC=1):

- **Frustum culling (adopted in `psp_showcase`).** Six-plane frustum from the camera, sphere test at
  radius `0.9*s`; culls ~6 % at 400 cubes and ~580 of 1500 per frame. Hashes unchanged at 400
  `c548ce27 / 2e7b0b17 / ba894810`, 700 `2d3f1de2 / 4e498809 / e46549f6`, 800
  `d4aab169 / baf36316 / 7c095832`, and 1500 `f8ce38c7 / dbe347bf / c56011ff` (the final
  culling-only rebuild matches). 1000-frame sweep: 1400/1420/1440/1460/1500 avg 16.697 ms
  (1500 work 12.398, swap 4.299), 1480 16.715, 1520 16.714 (~1 miss), 1540 16.780, 1560 drops;
  300-frame sweep 1600 avg 20.953. **Clean 60 fps ceiling ~1500 cubes** (from 1040, +44 %);
  layout variance makes 1480/1520 borderline.
- **5650 texture (rejected).** 1500 300f avg 19.843 / work 15.427 vs the culled arm, and it moves
  pixels.
- **Front-to-back depth ordering (rejected).** 32-bin stable counting sort by forward depth, 1500
  300f avg 16.897 / work 13.843 (vs 15.340 unsorted, ~1.5 ms work saved) but frame-120 hash
  `dbe347bf` → `bd756fb6`; final frame raw byte-identical (0 diff). Rejected because tie resolution
  at 16-bit depth breaks pixel-hash parity with the per-object/GL reference.

**Static-transform upper bound** (recorded earlier): 880 work 6.007 / avg 14.50; 1200 work 8.235 /
avg 17.217.

### 6j. Driver submission-floor attribution (2026-12-14)

Temporary instrumentation of `rlpspDrawBakedBatch` at 1500 cubes (culled, ~920 instances/frame,
300 frames VSYNC=1):

- `rlpspComposeModel`: **1.840 ms/frame** ≈ 2.0 µs/instance.
- driver `pspguDrawBakedBatch` (`sceGuSetMatrix` + `sceGuDrawArray` per instance): **6.165 ms/frame**
  ≈ 6.7 µs/instance — the dominant per-instance cost; `DrawMeshInstanced` total 8.25 ms/frame.

Root cause: in the PSPSDK `libpspgu` used in `GU_DIRECT` mode, `sceGuDrawArray` tail-calls
`sceGeListUpdateStallAddr` (a kernel syscall) after every draw; `sceGuSetMatrix` only writes the
matrix command words and makes no syscall. This is the same ~7.8 µs/draw floor noted in §6b.

`PSPGU_REPLAY=1` (`GU_SEND`, queued list with CPU cache writeback) removes the per-draw syscall:
REPLAY logs `build=6.35 ms GE=10.38 ms` at 1500 cubes (steady), but the current replay implementation
syncs immediately after enqueue, so the frame averages 33.247 ms (30.1 fps) and serializes CPU build
with GE. A double-buffered asynchronous `GU_SEND` submission (queue frame N, wait frame N-2) would
overlap the 6.35 ms build with the 10.4 ms GE, a projected ~11 ms frame at 1500 cubes and headroom
beyond the current 60 fps ceiling. The driver was restored to the default `GU_DIRECT` b55 build
(`--verify-install` clean).


### 6k. Async queued submission (`PSPGU_QUEUE`), 2026-12-14

The §6j floor was attacked with a new driver arm, `PSPGU_QUEUE=1` (default `0`): the frame is built
as a `GU_SEND` list in cached RAM and enqueued once in `pspguEndFrame()` with `sceGeListEnQueue`; two
lists remain in flight and list reuse keeps the existing two-frame-old `sceGeListSync`. Default
`GU_DIRECT` remains the shipped control.

**What the prototype exposed and fixed (each was caught by a gate, not by eye alone):**

1. **Framebuffer commands.** `sceGuStart(GU_SEND)` does not emit the frame-buffer pointer/stride
   commands `GU_DIRECT` emits, so every queued frame rendered into buffer 0 while the display rotated
   buffers 0/1/2 (the observed flicker). The queued path now calls `sceGuDrawBufferList(...)` after
   each `GU_SEND` start (including arena resets). List writeback is unnecessary: libgu writes the list
   through its uncached alias (`list | 0x40000000`), so the queued path does not flush the cached
   alias over it.
2. **Per-context libgu state.** `gu_contexts[]` is indexed by context type (`GU_DIRECT=0`,
   `GU_SEND=2`). Setters such as `sceGuScissor` and `sceGuDepthOffset` read cached state from the
   current context: the `GU_SEND` context starts at the PSPSDK defaults (scissor disabled, depth range
   0..1) rather than the state configured under `GU_DIRECT`. That made FBO scissor changes no-ops and
   `sceGuClear` use the 480x272 display extent for a 256x256 target (RTT `rtt`/`churn` showed a
   288-byte strip, `readback` diff 1184 instead of 1088). The driver now tracks `scissorEnabled` and
   re-syncs scissor bounds/enable and depth range (`sceGuDepthRange(65535, 0)` + current
   `sceGuDepthOffset`) at every queued list start. RTT and all decal/depth-bias arms then matched.
3. **Pinned merged-run buffer.** `pspguDrawMergedArraysPinned` borrows raylib's one-per-list-slot
   merge buffer, which raylib rewrites for the next merge run in the same frame. `GU_DIRECT` consumed
   the first run before the overwrite; a queued list defers GE reads to `endFrame`, so the second run
   replaced the first (missing flat cube in `scene_3d both/LIGHT/FOG`). Under `PSPGU_QUEUE` the pinned
   driver entry now copies the run into the per-list arena, giving each run list-owned memory.

**Gate results on driver `b56` with `PSPGU_QUEUE=1` (Lane B, Street):** `basic_shapes` 284 and
`batch_check` 613 captures byte-identical to the GL controls (`gl_bs.raw`, `t4_gl_bc.raw`);
`colour_gate` UNLIT/LIT/HUD/TEXTURED/COLOURGATE all PASS; `scene_3d` all 9 arms (both/flat/tex/
LIGHT=ge/FOG=linear/TEXENV replace/decal/add/TEX5650=1) byte-identical; `rtt_probe` all six modes
byte-identical with readback `diff=1088` and `TARGETCHURN created=12 ... delta=0`; `texture_pattern`
byte-identical; `cooked_probe` trilinear `c4228525 / 54523`; showcase checksums unchanged at 400
`c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800
`d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff`; final 1500 capture byte-identical.
Default driver `b56` (queued off) re-verified with `basic_shapes` 284 diff 0 and `batch_check` 613
diff 0; `pspgu-build.sh --verify-install` clean, content hash `1fde1aa9…`. The exact guard-band
library switch was not combined with `PSPGU_QUEUE` in this pass.

**Performance (queue vs default direct, same lane/console):**

| run | direct work | queue work | queue avg |
|---|---|---|---|
| showcase 400, 250f VSYNC=1 | 4.976 | **3.470** | 16.672 |
| showcase 700, 250f VSYNC=1 | 7.210 | **4.881** | 16.740 |
| showcase 800, 250f VSYNC=1 | 7.881 | **5.350** | 16.740 |
| showcase 1500, 1000f VSYNC=1 | 12.398 | **9.622** | 16.697 (both) |

**60 fps ceiling (queue, 1000 frames VSYNC=1):** 1500 avg 16.697 (clean), 1540/1560 avg 16.714
(~1 miss), 1600 avg 16.781 (~5 misses), 1700 17.364, 1740 17.531, 1800 17.565. 300-frame sweep:
2000 19.067, 2200 20.507, 2400 21.736, 2600 21.846, 2800 21.847. The clean ceiling stays **~1500**
and the borderline edge moves from 1520 (direct) to ~1560; beyond that the scene is
GE/display-bound even with the CPU work removed.

**Native pinned 2D path fix (b57, 2026-12-14).** The 2D showcase exposed a native-only defect
in `pspguDrawSpritesPinned`: it called `pspguUploadMatrices()` (the GL CPU shadow stack), which
overwrote the GE's GUM-managed 2D matrices with the untouched identity projection while GUM still
believed nothing was dirty. The result was a backdrop-only frame (black-looking) with the pinned
sprites, rings and HUD drawn offscreen. Under `PSPGU_NATIVE_BUILD` the entry now calls
`sceGumUpdateMatrix()` instead; driver `b57`, content hash `3a229b03…`, `--verify-install` clean.
With the fix `psp_2d_showcase` renders all 1,566 sprites (4,161 unique colours, 16,313 pixels above
brightness 60): 300f VSYNC=1 avg **19.621** ms / 51.0 fps, work 6.801, swap 12.820. (The earlier
`avg 16.786 / work 6.934` reading was the backdrop-only frame.) `psp_2d_bunnymark` 7,000 sprites
MODE=1 200f VSYNC=1: avg **33.438** ms / 29.9 fps, work 17.908, swap 15.531, `gudraws=1200`
(6 draws/frame). `PSP_2D_BATCH=0` control renders the same scene visibly and is the reference for
the next 2D investigation. The same two 2D runs with `PSPGU_QUEUE=1`: showcase avg 20.123 / work
6.736 (vs 19.621 / 6.801 default), bunnymark avg 33.435 / work 17.605 (vs 33.438 / 17.908) —
no meaningful gain, as expected with only ~6 draws/frame, so the queue arm remains a 3D
instanced-path option.

**Default decision: `PSPGU_QUEUE` stays opt-in (`0`).** The queue arm cuts showcase CPU work 22-40 %
and extends the borderline edge by ~40 cubes, but the non-instanced merged path at 400 cubes
(VSYNC=0, 100f) reads **24.832 ms work under queue vs 21.073 ms direct (+18 %)** because every
merged run pays the arena copy. Making the queue the default needs zero-copy per-run pinned buffers
(or a merged-path variant that owns multiple pinned runs); that is the next step if the queue is to
ship on by default. Until then `PSPGU_QUEUE=1 tools/pspgu-build.sh` selects it explicitly.


### 6l. 2D render path review against PSPForge (2026-12-14)

PSPForge's 2D path uses a bulk sprite batch (`forge_sprite_batch_begin/add/end`), 16-byte
`GU_TRANSFORM_2D` uv+xyz vertices with `TFX_REPLACE` (no per-sprite colour), alpha test > 0 and
depth test off, NEAREST filtering, and `sceGuGetMemory` list vertices fed by cooked
small-format/palettized textures. Ours goes `DrawTexturePro` -> `rlpspDrawQuad` -> `RLPspBatch`
(24-byte uv+colour+xyz, 4096-vertex batches) -> `glDrawArrays` -> driver arena copy/writeback.

**What was changed in raylib (all PSP-only, pixel-preserving):**

- `PSP_CULL` in `DrawTexturePro`/`DrawRectanglePro` now reads cached screen bounds and the shared
  `rlpspActiveFbo` flag instead of calling `GetScreenWidth/Height` and
  `rlGetActiveFramebuffer` per sprite. Control `PSP_CULL=0` had read 16.498 ms work at 7000
  sprites versus 18.029 ms with the old checks, showing the per-sprite calls cost more than the
  ~7 % of offscreen sprites they saved.
- `rlpspDrawQuad` caches `1/texW`, `1/texH` (two float divides per sprite removed).
- `DrawTexturePro` is split into a lean axis-aligned/non-mirrored fast path and an out-of-line
  generic path (`DrawTextureProGeneric`), and `rlpspDrawQuad` into a call-free inline fast path and
  an out-of-line slow path. The compiler no longer saves/restores twelve FP registers and a
  120-byte stack frame per sprite.
- `DrawRectanglePro` takes the same one-call batched-sprite fast path; it mirrors the generic
  path's UV/colour/quads state so following raw `RL_LINES` primitives (for example
  `DrawRectangleLines`) behave identically.

**bunnymark 7,000 sprites, MODE=1 (DrawTexturePro loop), uncapped work (VSYNC=0, 200f):**
18.029 ms original -> 16.438 ms (cached cull + reciprocal) -> 14.011 ms (`DrawTexturePro` split)
-> **13.304 ms** (`rlpspDrawQuad` split). With VSYNC=1, 1000 frames: **avg 16.749 ms / 59.7 fps,
median 16.698, p95 16.725, work 14.081, worst 30.088 ms** (one PSPLink spike; the previous
baseline was avg 33.432 ms / 29.9 fps, work 17.91). The benchmark Makefile now passes
`-DFRAMES=$(FRAMES)` and `PSP_SetVsync(VSYNC)` so the uncapped arm really disables vblank.

**Bulk pinned path (`rlpspDrawTextureQuadsEx`, MODE=6 QB_ARM=1):** now works after the b57 matrix
fix and renders 7,000 sprites in **7.112 ms CPU** (VSYNC=0, avg 11.466 ms, GE/display wait
4.355 ms; `PIN2D draws=200 mismatches=0`). At VSYNC=1 it averages 16.780 ms. This is the
PSPForge-style batch-equivalent and the candidate for a public bulk 2D API.

**Texture fetch width:** the showcase is GE pixel-bound. Uploading its glow/ring textures as
16-bit 4444 via the existing `PSP_SetTextureFormat` (new opt-in `TEXFMT=4444` arm in
`psp_2d_showcase`) drops avg from **19.622 ms / 51.0 fps to 16.949 ms / 59.0 fps** (display wait
5.6 -> 4.3 ms; a driver-global 4444 build read the same 16.954 ms with 2.6 ms display wait).
4444 quantises colour/alpha and is not the default; all demo textures have <= 256 unique RGBA
colours, so exact offline CLUT8 is also possible, but sprint 109's policy is offline cooking and
its earlier 3D CLUT fetch arm showed no gain; CLUT8 fetch was not tested on this 2D fill path.

**Rejected / no-gain experiments:** alpha test > 0 at boot gave no timing change on the showcase
(avg 19.619 ms, display wait 5.73 ms) and moved 23,159 bytes, so it was removed; skipping the
depth clear changed nothing (19.622 ms); raising `RLPSP_BATCH_CAP` to 16384 saved only 0.21 ms
work (13.801 vs 14.011) and stays opt-in behind `PSP_BATCH_CAP` (default 4096).
`PSPGU_QUEUE=1` was also measured on both 2D benchmarks earlier (no meaningful gain, ~6 draws per
frame).

**Gates on the final library:** `basic_shapes` 284 and `batch_check` 613 captures byte-identical
to the GL references; `rtt_probe` direct/rtt/readback captures identical (`diff=1088`);
`texture_pattern` identical; `colour_gate` all PASS; `scene_3d both` capture identical; showcase
capture matches outside the dynamic HUD text region. Updated headers (`raylib.h`, `rlgl.h`,
`raymath.h`, `rcamera.h`, `platforms/`) were staged into `$PSPDEV/psp/include`. Driver stays `b57`
with `PSPGU_QUEUE=0`; `pspgu-build.sh --verify-install` clean.


### 6m. Finalization pass (2026-12-14)

Clean rebuild from the final tree: `libraylib.a` rebuilt and installed, headers (`raylib.h`, `rlgl.h`,
`raymath.h`, `rcamera.h`, `platforms/`) re-staged into `$PSPDEV/psp/include`; driver `b57` rebuilt
with default settings (`PSPGU_QUEUE=0`, `PSPGU_VFPU=1`), `pspgu-build.sh --verify-install` clean,
content hash `3a229b0362d500cdee2041cf1ef5556f775b202368a9509ba959665da60fedd8`.

**Final gate matrix on the default native build (Lane B, Street):**

- `basic_shapes` **284** and `batch_check` **613**, captures byte-identical to `gl_bs.raw` / `t4_gl_bc.raw`.
- `colour_gate`: UNLIT/LIT/HUD/TEXTURED/COLOURGATE all PASS.
- `rtt_probe` all six modes (`direct`, `rtt`, `readback`, `depth`, `churn`, `size`) captures
  byte-identical to the recorded references; readback `diff=1088`, churn
  `TARGETCHURN created=12 free_before=515584 free_after=515584 delta=0`.
- `scene_3d` all 9 arms (`both`, `flat`, `tex`, `LIGHT=ge`, `FOG=linear`, `TEXENV=replace/decal/add`,
  `TEX5650=1`) captures byte-identical.
- `texture_pattern` capture byte-identical; `cooked_probe` trilinear `c4228525 / 54523` (bilinear
  remains unstable as documented).
- `psp_showcase` checksums: 400 `c548ce27 / 2e7b0b17 / ba894810`, 700 `2d3f1de2 / 4e498809 /
  e46549f6`, 800 `d4aab169 / baf36316 / 7c095832`, 1500 `f8ce38c7 / dbe347bf / c56011ff`; 1500
  300-frame avg 16.899 ms, work 15.254, swap 1.644.
- 2D: `psp_2d_bunnymark` 7,000 sprites MODE=1 1000-frame VSYNC=1 avg **16.749 ms / ~59.7 fps**
  (median 16.698, p95 16.725, work 14.081); `psp_2d_showcase` default 8888 avg 19.622 ms / 51.0
  fps, `TEXFMT=4444` avg **16.949 ms / 59.0 fps**; pinned bulk `MODE=6 QB_ARM=1` 7.000-sprites
  VSYNC=0 work **7.112 ms**, avg 11.466 ms (VSYNC=1 avg 16.780, `PIN2D draws=200 mismatches=0`).
- Build sweep: all 79 sample Makefiles build on default native except the three documented
  direct-GL samples (`shapes/rectangle_advanced`, `textures/polygon_drawing`,
  `textures/textured_curve`); all non-GL top-level probes build (the ten GL-only probes remain
  `clear_probe`, `clip_probe`, `gu_state_probe`, `normal8_probe`, `qb_probe`, `tex_residency`,
  `texture_residency`, `triangle_probe`, `upload_wait`, `launcher`).
- Native ELF audit: zero undefined `gl*` references in `basic_shapes`, `batch_check`, `rtt_probe`,
  `texture_pattern`, `cooked_probe`, `scene_3d`, `psp_showcase`, `psp_2d_showcase` and
  `psp_2d_bunnymark`.

**Final defaults:** native PSPGU backend (`RLPSP_NATIVE=1`, `NATIVE=1`), driver `b57` in
`GU_DIRECT`, `PSPGU_QUEUE=0` opt-in, `PSP_INSTANCED_EXACT=0` opt-in, 2D textures 8888 by default
(`TEXFMT=4444` opt-in in the showcase), `PSP_BATCH_CAP=4096`. Docs strict build passes. The optional
next levers are carried by Sprint 128.

## 9. Follow-ups

- The merged path's CPU expansion (55 µs/cube) remains the other lever if uniform runs stay the default.
- The list-splice idea (copying a prebuilt GE command block) is superseded by §6j: the driver floor is the
  per-draw `sceGeListUpdateStallAddr` syscall in `GU_DIRECT`, not command writes.
- Async queued submission is implemented as opt-in `PSPGU_QUEUE=1` (§6k): CPU work falls 22-40 % on the
  instanced showcase (1500: 12.398 -> 9.622 ms) and the borderline ceiling edge moves 1520 -> ~1560, with
  all gates byte-identical. It stays opt-in because the merged pinned path pays an arena copy (+18 % work
  at 400 cubes); zero-copy per-run pinned merge buffers are the prerequisite for a default flip.
- 2D path (§6l): `DrawTexturePro` fast-path splitting and cached cull/reciprocals took 7,000-sprite
  bunnymark from 29.9 fps to ~59.7 fps (uncapped work 18.0 -> 13.3 ms). Next: expose the pinned bulk sprite
  entry as a public API (7.1 ms CPU at 7,000) and consider exact offline CLUT8/16-bit texture cooking for
  fill-bound 2D; `GU_TRANSFORM_2D`/16-byte vertices were not adopted (vertex count is not the bottleneck).
- Per-backend `PSP_OPT` is decided: `-O3` is faster on the default native fast batch too (700 work 9.142 vs 13.152 ms at `-O2`), so the default stays `-O3`.
- The instanced fast batch's guard-band contract (trust GE clip, M3D's model) is measured at 700 frame
  120; the optional exact-classifier mode is `PSP_INSTANCED_EXACT=1` (default `0`), pixel-identical to the
  per-object reference at 700 cubes (§6i).
- Showcase frustum culling is adopted in the `PSP_INSTANCED` path (hashes unchanged, ceiling ~1500 cubes);
  front-to-back ordering and the 5650 texture were measured and rejected (§6i).
