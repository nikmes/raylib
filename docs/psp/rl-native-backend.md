# rl-native backend — design proposal

> **Status:** Implemented backend (default `RLPSP_NATIVE=1`); 2D hotpath follow-ups closed 2026-12-24 —
> P7-S10 (148) additive `PspBatch` first slice opt-in, direct emitter rejected; P7-S11 (149) state
> change cache opt-in (`PSP_STATE_CACHE=0`), pixel-exact, CPU neutral. · **Date:** 2026-12-08 · **Depends on:**
> phase 5 (native GU backend), phase 4 (rlgl batcher), sprint 114 T3 (per-call cost)

## Context

The port has already moved the bottom of the stack twice:

- **Phase 4** put the 2D batcher inside rlgl's `OPENGL_11` implementation
  (`platforms/rlpsp_batch.h`): 1,600 sprites at 60 fps, then 2,375 in phase 5.
- **Phase 5** replaced pspGL with `pspgu` (`tools/pspgu`, `libGL.a`): a GL 1.1
  implementation over `sceGu`. No pspGL symbols in the ELF, VRAM accounted.

What remains is one translation layer that our own measurements say is not free:
`rl*` → GL 1.1 calls → `pspgu` → `sceGu`. Sprint 114 T3 priced the middle of
that path (per-draw GE ~0.5 µs, CPU submission 43 → 1,099 µs at 3,200 draws), and
the per-call work measured in phases 10 is in driver/`rmodels` bookkeeping
(matrix 1–4 µs, cull ~13 µs, clip ~47 µs per call).

The compatibility question is smaller than it looks: raylib's core files never
touch the `RLGL` globals; they call **104 distinct `rl*` functions** of the 174
`RLAPI` declarations in `rlgl.h`.

## What PSPRuntime teaches

PSPRuntime (`/home/psp/ref/PSPRuntime/PSPBasicPlatformer`) is the closest working reference, and its lesson is
about the **data model**, not the code style:

- it is **2D only** — there is no `Camera3D` anywhere in the tree;
- `GPUManager::BeginMode2D` (`src/gpumanager.cpp:1875`) composes no matrix on the CPU: it pushes
  `sceGumTranslate(offset)`, `sceGumRotateZ`, `sceGumScale(zoom)`, `sceGumTranslate(-target)` onto the GE stack,
  with `sceGumOrtho` set once at init (`:154`);
- every draw is a stream of vertices appended to one buffer and submitted with `sceGumDrawArray(... |
  GU_TRANSFORM_3D)` — **one camera matrix per frame, zero per-object matrices, zero per-object cull tests**;
- the CPU maths that remains is picking (`GetWorldToScreen2D`), which is raylib's formula unchanged.

Contrast with this port, measured in phases 10 and sprint 114:

| Cost | Where it comes from |
|---|---|
| ~95 µs per thin call | per-object state, compose, clip path (`P10-S21`) |
| cull ~13 µs/call, compose ~1.7 µs, multiply 3.5 µs scalar / 1.1 VFPU | the per-object slice (`P10-S8`) |
| 282 submitted calls/frame at 400 cubes | the per-object draw count (`096`) |
| CPU submission 43 → 1,099 µs from 1 → 3,200 draws | sprint 114 T3; the **GE** side of the same sweep was 0.5 µs/draw |

The conclusion inverts the obvious optimisation: making the matrix multiply faster moves 3.5 µs of a ~95 µs
call. **The prize is removing the per-object CPU path** — merging, baking and batching — which is what
PSPRuntime has by construction, not by micro-optimising matrices.

Camera execution is a small, safe win on top of that: `sceGum*` for the camera and `sceGumPerspective` for the
projection, while `GetCameraMatrix`/`GetCameraMatrix2D` stay on the CPU for picking and gameplay.

## Reference evidence

Checked 2026-12-08 across the trees in `/home/psp/ref` and the official 6.6.0 SDK.

| Source | Finding |
|---|---|
| **Sony SDK 6.6.0** (`/home/psp/psp_sdk_660`) | no `instancing` anywhere in the docs; no GE instance command. The only "one stream, many transforms" hardware feature is **skinning**: `SCE_GE_MTXNO_BONE0…BONE7` + `SCE_GE_CMD_WEIGHT0..2`, `sceGuBoneMatrix` (`include/libgu.h:830`). `libgmo`/`libgmq` are skeletal loaders, not instancing. `INSTANCE` macros appear only in NP networking |
| **openstrike / pocket3d** | camera computed on the CPU, uploaded **once** per frame: `sceGuSetMatrix(Projection, cam.proj())`, `(View, cam.view())` (`pocket3d-gu/src/lib.rs:64-65`); world vertices **baked in place**, model = `Scale(32768)` (`world.rs:158-161`); the frame is **per-batch indexed `sceGuDrawArray`** after PVS + frustum culling per cluster (`world.rs:168-202`); entities are extra runs, not hardware instances (`world.rs:244`) |
| **portal64** | 3D: one `sceGumDrawArray` per model with bone matrices (`psp_model_render.c:1064`); 2D: batched sprites, `batch->count * 2` vertices per draw (`psp_render.c:141`) |
| **PSPRuntime** | a concrete software-instancing batch API: `DrawTextureQuads(texture, source, quads, count, stride, …)` — "the texture bind and UV normalisation happen once; the loop emits every instance without a per-bunny engine call" (`include/gpumanager.h:113`, `src/gpumanager.cpp:1663-1675`) |
| M3D, 3D-PSP-Tutorials, CppGalaga | the `instanc*` hits are desktop GLEW headers, a C++ `Instance()` singleton and Windows `hInstance` — none is GPU instancing |

Two patterns recur in every PSP codebase that ships: **static geometry is baked in place** and **per-instance
data is expanded on the CPU into one batched stream**. That is exactly the shape proposed below — the
`PspBatchAddSprites`/`AddMesh` calls are PSPRuntime's `DrawTextureQuads` generalised, and the baked path is
openstrike's in-place world data.

### Other practices the same trees establish

| Concern | What the references do | Consequence for this design |
|---|---|---|
| **State per pass, not per object** | openstrike's `begin_3d` sets projection/view/model, depth range and func, clip planes, texture func/filter/wrap, level mode, scale/offset **once** per 3D pass (`pocket3d-gu/src/lib.rs:60-95`); portal64 caches GE registers and only re-emits on change — `guValueChanged(GuTexFilter/GuBlendFunc/GuTexMapMode/…)`, with material binds skipped when the same one is already bound (`psp_model_render.c`, `sBatchMaterial`) | the native backend should own a **state block + change cache**, and a frame should emit tens of state words, not one set per draw |
| **Camera** | CPU-computed, uploaded once per pass: `sceGuSetMatrix(Projection, cam.proj())`, `(View, cam.view())` (`lib.rs:64-65`); PSPRuntime instead stacks `sceGum*` for 2D | camera maths stays on the CPU for picking; execution is one upload (or one `sceGum*` sequence) per pass |
| **Geometry** | openstrike bakes world vertices **in place**, model = `Scale(32768)`, per-batch indexed draws (`world.rs:158-202`); `FramePool` owns GE vertex memory (`pool.rs`); portal64 draws each model with `sceGumDrawArray` + bone matrices | static → bake; dynamic → CPU expand into a pool; the arena is a first-class object, not an afterthought |
| **Textures / mips / CLUT** | openstrike cooks CLUT8 + full mip chains offline, binds **per level**: `sceGuClutLoad(32, palette)`, `sceGuTexMode(PsmT8, levels-1, 0, swizzled)`, `sceGuTexImage(level, w>>lv, h>>lv, mip_stride(width, lv), ptr)` (`pocket3d-gu/src/texture.rs:25-45`), plus `sceGuTexLevelMode(Auto, -1.0)` for a negative LOD bias | confirms our per-level binding and 32-block palette load (109 T3/T4) — the scene parity failure is **not** the binding model; copy the negative LOD bias idea and the offline cooker shape |
| **Depth** | both use the inverted range (`sceGuDepthRange(65535, 0)`, GEQUAL); portal64 manages a depth **window** with headroom and binds `sceGuDepthOffset` with the material, using the same metres→units derivative as sprint 111 | our 111 implementation matches the reference; a depth window with headroom is the next refinement if far decals ever clip |
| **Diagnostics** | PSPRuntime counts flushes per frame (`GetFrameFlushes`, `frameFlushes++` in `FlushBuffer`); openstrike has a `profile` feature around the draw loop | the design's "submissions per frame" gate has precedent; make the counter part of the public diagnostics |

The one thing **none** of them has: a per-object matrix for every draw. That is raylib's API shape, and it is
the cost this design exists to move.

## Decision to take

Add a **PSP-native backend** that implements the same `rl*` surface directly on
`pspgu`'s internal entry points. `RLPSP_NATIVE=1` is now the default PSP build
(`RLPSP_NATIVE ?= 1`); `RLPSP_NATIVE=0` keeps the GL 1.1 path as the parity/control
reference. The three
implementation questions this left open — flag vs switch, GL linkage, and where
`RLGL` compatibility ends — are decided in [Decisions](#decisions-closed-2026-12-13).

Not in scope: changing raylib's public API, removing rlgl's declarations, or
forking upstream files in the default build.

## Architecture

```
raylib core (unchanged)            calls the same 104 rl* functions
   ↓
rlgl declarations (unchanged)      rlgl.h keeps its API and types
   ↓
implementation, selected by flag
   ├── rl-native        (default)  ── pspgu internals (no GL entry points) ── sceGu
   └── upstream GL 1.1  (control, RLPSP_NATIVE=0) ── pspgu (libGL.a) ── sceGu
```

The native implementation lives in `platforms/rl_native.*` and includes the
driver's internal header (or a new `pspgu_native.h`) for the parts that must not
be re-invented: texture residency and format, the CLUT/cooked path, the depth
bias, the vertex arena, and the submission model.

### Module ownership under the flag

| Layer | Owner | Notes |
|---|---|---|
| Matrix stack | `platforms/rl_native_math.c` | VFPU throughout; measured 3.5 → 1.1 µs per multiply; float32, no GE precision trap |
| 2D batch | reuse `rlpsp_batch.h` | the layout and sprite fast path are already proven; the native path only skips GL typing |
| 3D mesh | reuse `rlpsp_mesh.c` | bake + merge stay; the per-draw call becomes one `pspguDrawBakedMesh`-shaped call with no GL state block |
| Textures | driver internals | upload, format choice, residency, cooked blobs — the same code, called directly |
| Framebuffer/RTT | driver internals | `gl_fbo.c`'s logic moves behind a `pspgu*` entry; the surface is small but parity-critical |
| Immediate mode | native | `rlBegin/rlVertex*` writes into the batcher's buffer, not GL's |

## Compatibility contract

1. `rlgl.h` keeps every declaration, type and enum it has today.
2. The implementation block is chosen by the flag; the default build is the
   native backend and `RLPSP_NATIVE=0` builds the GL control archive.
3. The **110** `rl*` functions raylib core calls must behave identically at the
   gates; the **52** declared-but-unused entries may share the default
   implementation (counted in the tree, 2026-12-13; the earlier 104/70 was an
   estimate).
4. `RLPSP_NATIVE` builds must pass the same gate set as the default: `basic_shapes`
   284, `batch_check` 613, `scene_2d`, `scene_3d`, `showcase` FBHASH, capture
   parity.

## What this buys, and what it costs

**Buys:** one less translation per call; a matrix stack on the VFPU; a 3D draw
that is one call with no GL state block; fewer places where PSP limits (512-texel
windows, no shaders, float24) are encoded twice.

**Costs:** a second implementation to keep at parity; drift from upstream raylib
when rlgl's API changes; the driver's internals become a public surface of the
backend, so `pspgu_internal.h` needs a stable subset; every gate has to run
twice.

## The batch-first API question

Switching the contract — from "draw this object" to "here is my frame's geometry" — is the priced part of this
design. It needs an API, a runtime behind it, data from the app, and a willingness to give something up.

### The API (additive, outside upstream raylib)

```c
PspBatch *PspBatchBegin(const PspBatchConfig *cfg);       // queues, sort policy, list budget
void      PspBatchAddMesh(PspBatch*, MeshId mesh, const Matrix *xform,
                          const PspMaterialKey *mat);     // static or dynamic instance
void      PspBatchAddSprites(PspBatch*, const SpriteRun *run);
void      PspBatchAddCustom(PspBatch*, const void *verts, int n, uint32_t fmt,
                            const PspMaterialKey *mat);
void      PspBatchEnd(PspBatch*);                         // sort, build lists, submit
```

The contract has three parts: a **render key** (texture/palette, blend, depth, fog, transform space), a
**lifetime rule** (static data baked once, dynamic expanded per frame), and a **submission model** (two lists,
pinned per-list buffers, one writeback). raylib's per-object API stays for HUD, one-offs and unported code.

**Implementation status (first slice, Sprint 148).** `src/platforms/rlpsp_2d.h` now ships
`PspBatchBegin/AddSprites/AddCustom/End` over a bounded RUN table (texture-id key, stable sort, sprite runs
through the pinned `rlpspDrawTextureQuadsEx`, custom quads through the direct emitter). Mixed-texture parity
PASS; 7,000 sprites match bulk within residual (+0.18 % second round). `AddMesh`, static-run baking and
per-instance culling in the batch are not implemented yet; `PspBatchMaterial.blend` is reserved. The native
state change cache is implemented behind `PSP_STATE_CACHE=0` and stays opt-in (pixel-exact, CPU neutral).

### What has to exist behind it

| Piece | Requirement |
|---|---|
| Vertex arena + pinned buffers | the batch owns its vertices until the GE finishes; no per-draw copies |
| Transform policy | **static** → world-space bake; **dynamic** → CPU expansion into the batch (the GE has no instancing) |
| Sort pass | group by render key; opaque front-to-back, alpha back-to-front; every state change is a list split |
| Culling | per-instance AABB against the frustum, once per frame, never per draw call |
| Residency hooks | a texture the batch references must not be evicted while a list is in flight |
| Double buffering + sync | the existing two-list model, with a visible counter for list splits |

### What the app has to supply

Mesh handles with bounds and stable identity, a transform per instance plus its static/dynamic flag, a material
key small enough to sort on, and — for 2D — sprite runs in the batcher's format. That is an authoring cost:
raylib users currently pass a texture and colour per call; a batch API makes them think in keys and runs.

### What is given up

Per-object state changes mid-frame (A, B, A becomes two runs), draw-order-dependent tricks that rely on
immediate submission, and immediate-mode code that expects `DrawCube` inside a loop to appear. The internal
merge path keeps those cases working, just not faster.

### Options

| Option | What it is | Cost | Verdict |
|---|---|---|---|
| **A — additive batch API** | the header above beside raylib; internal merge/bake remains for unported code | one runtime, one header, tests and docs ours; upstream untouched | **recommended** |
| B — retained scene graph | owns the frame; raylib becomes a maths/asset library | abandons raylib's idiom; every app rewritten | only if the port stops being a port |
| C — keep per-object, merge harder | what exists today | cannot merge objects with unique transforms, which is exactly where the CPU wall is (096, 114 T3) | not sufficient |

### Verification

The same three numbers as above — submissions per frame, CPU µs per submitted call, objects that never touch a
per-object matrix or cull — plus pixel parity against the per-object path. A batch API is justified only if it
moves a real scene's CPU submission cost per frame without changing a pixel.

## Risks

| Risk | Mitigation |
|---|---|
| Two backends diverge silently | gates run both; pixel parity is the acceptance, not the timing |
| Upstream rlgl changes | the flag keeps the default on upstream; the native file only implements the subset core uses, and a build fails loudly on a missing symbol |
| RTT parity | treat `gl_fbo` parity as its own task with captures, before the 3D path |
| Driver internals churn | define `pspgu_native.h` as the allowed subset and keep it small |
| Third-party GL code on a native build | it uses `RLPSP_NATIVE=0`; the matrix is one line (D2) |
| Advanced `rlgl` batch users | the four batch-object calls log once and no-op; internals are not contract (D3) |

## Proposed phases

| Sprint | Scope | Exit |
|---|---|---|
| N1 | skeleton: flag, `platforms/rl_native.c`; 2D camera and projection on `sceGum*`; batch-first 2D path | `basic_shapes` 284, `batch_check` 613 identical; submissions/frame equal or lower than default. **Done 2026-12-14** (sprint 122): 284 / 613, captures byte-identical, 4 GE draws/frame both arms, binds 4 = 4, CPU neutral (0.509 vs 0.510 µs/call) |
| N2 | 3D: baked-mesh draw with no GL state block; camera via `sceGumPerspective`; lighting/fog — **scoped merged-first** in [sprint 123](sprints/123-phase10-rl-native-n2-3d.md) | `scene_3d` capture identical; **CPU µs per call** and per-object matrix/cull counts measured against the default. **Done 2026-12-14**: every arm byte-identical, 94 = 94 GE draws, CPU 100.0 vs 103.35 µs/call (−3.2 % after cached readback), so a modest positive for N4 |
| N3 | textures: reuse driver residency/cooked path; RTT via `gl_fbo` logic — **done in [sprint 124](sprints/124-phase10-rl-native-n3-textures.md)** | `showcase` FBHASH identical; cooked texture parity. **2026-12-14:** all six RTT modes byte-identical, showcase 16/400 hashes equal, 284/613; vendor-string and clip-MVP corrections; depth-unload leak fixed in driver `b53` |
| N4 | gates and decision: adopt only if default-build parity holds and the per-call cost is lower beyond the run spread — **closed in [sprint 125](sprints/125-phase10-rl-native-n4-adoption.md): opt-in, not adopted**; **default flipped 2026-12-14** after sprint 127's thin/instanced batch: `RLPSP_NATIVE ?= 1`, `NATIVE ?= 1` (direct-GL probes excepted), driver `PSPGU_VFPU ?= 1`, GL remains behind `RLPSP_NATIVE=0` / `NATIVE=0` | default-arm 284/613 captures byte-identical, showcase hashes equal, 700-cube work 9.142 ms at `-O3`; GL control archive and sample link re-verified |

## Decisions (closed 2026-12-13)

### D1 — Build-time flag, one archive per build

`RLPSP_NATIVE=1` selects the backend at compile time. One `libraylib.a` per build; the GL
build is the control and the parity reference. No runtime switch, and no archive that carries
both backends.

**Evidence.** There is no release or packaging step to multiply — apps build against the tree,
so "two archives per release" is not a cost we pay. Every A/B in this repository is a compile-time
arm (`PSP_BATCH`, `PSP_MERGE_DIRECT`, `PSP_BAKE_NORMAL8`, the driver's `PSPGU_*` flags), because
the measurement method needs clean arms. A runtime switch buys a branch on every `rl*` call and two
coherent states in every binary, for a need no app has expressed.

**Consequence.** N4 flipped the default on 2026-12-14 after sprint 127's fast batch made the
native arm faster and the full gate set passed on both builds; `RLPSP_NATIVE=0` stays buildable as
the regression reference. The flag is a build input, not an API.

### D2 — The native build does not link `libGL.a`

The native build compiles out rlgl's GL block and the link line loses the GL entry points. The GL
build remains for third-party code that calls OpenGL directly.

**Evidence.** The backend's point is one owner of the engine ("no pspGL symbols in the ELF, VRAM
accounted"). No app in the corpus calls GL directly: the games and samples use raylib, and the
direct-GL users are separate probe binaries (`gu_array_probe`, `normal8_probe`, `scene_2d`'s
instrumented arms) which keep the GL build. Linking `libGL.a` anyway keeps a second renderer and
its state in the process with no consumer.

**Consequence.** The compatibility matrix is one line: a third-party GL app uses `RLPSP_NATIVE=0`.
The native file implements exactly the `rl*` subset raylib core calls (104 functions); a missing
symbol fails the build loudly, which is the design's own rule.

### D3 — Compatibility ends at the `rl*` surface core calls; `RLGL` internals are not contract

The native backend guarantees behaviour for the `rl*` functions raylib core calls — including
`rlDrawRenderBatchActive`, the flush. It does not reproduce the layout of `rlglData` or
`rlRenderBatch`, and the four batch-object calls (`rlLoadRenderBatch`, `rlUnloadRenderBatch`,
`rlDrawRenderBatch`, `rlSetRenderBatchActive`) are provided as **one-diagnostic no-ops**. Code that
reads `RLGL` internals uses the GL build.

**Evidence.** Core calls `rlDrawRenderBatchActive` but none of the four batch-object functions
(`grep` in `src/*.c`, `src/platforms/*.c`). No file in the tree reads `rlglData` or `rlRenderBatch`.
Those structs are not stable across upstream raylib versions; replicating them would freeze our
internal layout to someone else's.

**Consequence.** `rlgl.h` keeps every declaration (compatibility rule 1); the no-op path logs the
function name once, so an advanced user learns why nothing happened instead of guessing. If upstream
raylib ever starts calling the batch API from core, that is a new decision, not a silent gap.

### Resolved earlier

The batch-first question (formerly open question 4) is **Option A**: an additive, key-sorted batch
API beside raylib, with the internal merge/bake kept for unported code. Adoption depends on the
phase gates.
