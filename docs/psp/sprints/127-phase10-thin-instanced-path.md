# Sprint 127 (P10-S52) — the thin baked entry and the instanced API

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S52 |
| Branch / base commit | `master` @ the P10-S52 review commit (after `4adfe14ad`); driver pspgu `b55` |
| Started / closed | 2026-12-14 (written, reviewed) / — |
| Build number(s) | driver `b55` (new entry + installed header); `PSP_THIN_DRAW` is the library control |
| Tasks | 0/6 |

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
| `src/platforms/rlpsp_mesh.c` | bake fills idx/fmt/layout/sphere; free in `pspGeRemove`; weak extern; sphere test; `rlpspDrawBakedMesh*` |
| `src/rmodels.c` | `DrawMesh` baked branch routes to the thin entry; PSP branch of `DrawMeshInstanced`; `PSP_THIN_DRAW` control |
| `tools/pspgu/pspgu_baked.h` | **new**, installed header with `PspGuBakedDraw` |
| `tools/pspgu/pspgu_internal.h` | driver version `b55`; entry declaration |
| `tools/pspgu/gl_draw.c` | `pspguDrawBakedMesh` body (shared by both archives) |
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
| `DrawMeshInstanced` semantics differ from GL33 | apps expect one GPU instanced draw | document the CPU-loop semantics on the PSP branch; same pixels | Planned |
| State leaks between batches | wrong colour on the first instance | driver colour cache compared per draw; batch sets material once | Planned |
| Merge regresses | the shipped default gets slower | merge is untouched; merged hashes and work re-run | Planned |
| Driver stale install | false A/B (P10-S51 recorded one) | `--verify-install` on both arms before any comparison | Planned |

## 6. Measurements

Lane B (Street), driver b55, `VSYNC=0`, 250 frames, two runs per point.

| # | Arm | Per-call µs | 400 work | 700 work | 800 work | Captures |
|---|---|---|---|---|---|---|
| 0 | baseline, DrawMesh per-object | 62 (production) | 27.879 | 42.349 | 48.078 | ba894810 |
| 0b | M3D rebuild, same toolchain | 15.4 | 6.158 | 8.998 | 9.503 | verified |
| 1 | T1 baked facts | | | | | |
| 2 | T2 thin entry | | | | | |
| 3 | T3 sphere clean test | | | | | |
| 4 | T4 instanced API | | | | | |
| 5 | merged control | — | 19.762 native `-O2` / 19.826 GL `-O3` | 31.424 / 31.463 | 34.777 / 34.587 | 670d502c |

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

Not started. The per-call/per-frame table, the M3D comparison and the fast-path decision land here.

## 9. Follow-ups

- The merged path's CPU expansion (55 µs/cube) remains the other lever if uniform runs stay the default.
- A list-splice variant (copying a prebuilt GE command block per instance) is only worth measuring if the
  thin entry leaves ≥5 µs of submission cost.
- Per-backend `PSP_OPT` (`-O2` for native, `-O3` for GL) is a separate build decision.
