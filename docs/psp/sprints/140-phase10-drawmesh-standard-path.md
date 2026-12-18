# Sprint 140 (P10-S58) — Standard DrawMesh/DrawModel path: automatic GE-transform batch wrapper

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S58 |
| Branch / base commit | `master` @ `edc6d2975` + current working-tree WIP (Phase 13/15 docs, audio/sample edits — untouched); driver pspgu `b63` content hash `0fc304b38d306739f2130b7356cdc4edf89ac671b7d465d49df216d1eca09c8f` verified on both lanes; Lane B builds `PSP_MERGE_GE=0` archive sha256 `8470404bef3719f806f216df7489ba8c67dbdb7c228e3fe88d6afc37de244e2b`, `PSP_MERGE_GE=1` archive `03761f696fb52674af56c590168ec9f4bc8582f106dc0ff7ad7ac86d0b64665f`, default `1` rebuild archive `e82d0b160a1cfd6028c0ddd8931aefb9e6bc120c2911030785354b6b15c6db56` (38/38 member object bytes identical to the `=1` archive; ar metadata differs); Lane A `=1` archive `36a712c1a70d73137f94e1098b76f23d1e5d6777aaacae206d41f5ae66d3db2b` |
| Started / closed | 2026-12-18 (written, implementation-readiness review folded in) / 2026-12-18 |
| Build number(s) | driver unchanged `b63` (`0fc304b3…`, both lanes `--check` clean, no rebuild); library default **`PSP_MERGE_GE=1`**; `=0` remains the merged-path control; GL-control `RLPSP_NATIVE=0 PSP_MERGE_GE=1` builds and stays on the merged fallback |
| Tasks | 5/5 done — implementation, device gates, A/B adoption (`PSP_MERGE_GE=1`), Lane A 32 MB check, docs/memory-map/phase updates; working tree left uncommitted for review |

## 0. Handover

**Situation.** The default 3D path for ordinary raylib code — repeated `DrawMesh` / `DrawModel` /
`DrawModelEx` calls — still uses the CPU-expanded merged path. In `psp_showcase` at 400 cubes it costs
**21.537 ms work / 30.0 fps**, against **10.135 ms work / 59.9 fps** for the `DrawMeshInstanced` fast
batch at 1500 cubes (Sprint 130 §8.3 R6). The instanced fast path already exists (`rlpspDrawBakedBatch`
→ `pspguDrawBakedBatch`, driver `b63`), but ordinary raylib apps never call `DrawMeshInstanced`. This
sprint makes the existing deferred merge queue (`PspMergeRun`) flush eligible consecutive standard
`DrawMesh`/`DrawModel` draws through the existing baked GE-transform batch instead of `pspMergeBuild`'s
CPU vertex expansion.

**Why the existing queue is the right seam.** `DrawMesh` already classifies each instance, skips culled
ones, appends clean instances sharing `(mesh.vertices, mesh.indices, diffuse texture, diffuse colour)`
to `pspMergeRun`, and flushes it on every `RLPSP_MERGE_FLUSH()` hook when the key/state changes. The run
already holds transforms (`Matrix xf[PSP_MERGE_MAX_INST]`, max 1024), the view at the first instance,
and the texture/colour state. Today `rlpspMergeFlush` expands the run into world-space vertices
(`pspMergeBuild`) and submits with `pspguDrawMergedArraysPinned*`; the new arm keeps the same queue and
order hooks and instead composes per-instance modelviews and calls `pspguDrawBakedBatch`.

**What already exists to reuse.**

- `pspMergeRun`, `pspMergeEligible`, `pspMergeRoom`, `pspMergeAppend`, `rlpspMergeFlush`,
  `RLPSP_MERGE_FLUSH()` hooks — `src/platforms/rlpsp_mesh.c` / `src/platforms/rlpsp_mesh.h` and
  `src/rlgl.h` call sites.
- `PspGeMesh` baked geometry (`verts`, `idx`, `idxCount`, `vertCount`, `fmt`, `model`, `bsphere`) and
  `pspGeFind(pspGeKey(&mesh))` — populated by `pspGePack` at `UploadMesh` and lazily in `DrawMesh`.
- `pspguDrawBakedBatch(const PspGuBakedDraw *d, const float *models, int count)` — driver `b63`, both
  archives, declared in installed `tools/pspgu/pspgu_baked.h`; one state/colour/depth-bias setup and
  one `sceGuDrawArray` per instance from per-instance row-major modelviews. Caller owns texture bind,
  `glColor4ub`, pending-2D flush, and the projection/GUM state.
- `rlpspDrawBakedBatch` / `rlpspComposeModel` in `src/platforms/rlpsp_mesh.c` — the existing
  composition convention for `view × bake × transform` used by `DrawMeshInstanced`.
- `pspGeClassifyMesh` — cull/clean/dirty classification that decides what enters the run and what
  keeps the per-object software-clip path.

**Read before acting**, in this order:

1. [Sprint 130 §8.3 R6 and §8](130-phase10-whole-library-hotpaths.md#8-result) — the merged-path
   profile (`rlpspMergeFlush` 32.6 %, classifier 17.4 %, `MatrixMultiply` 7.6 %, transform VFPU
   4.9 %) and the 400 vs 1500 comparison.
2. [Sprint 127 §3b](127-phase10-thin-instanced-path.md) — thin baked entry, `pspguDrawBakedBatch`,
   GUM matrix ownership, weak-symbol fallback, and the per-object vs merged pixel references.
3. [Sprint 126 §4.1/§9](126-phase10-per-object-ge-transform.md) — why merge stays the default and the
   existing per-object/thin pixel hashes.
4. `src/rmodels.c:1483-1680` (`DrawMesh` merge branch), `src/rmodels.c:4196-4246` (`DrawModel` /
   `DrawModelEx`), `src/platforms/rlpsp_mesh.c:720-1250` (merge queue and flush), `src/platforms/rlpsp_mesh.c:100-225`
   (`rlpspDrawBakedBatch`, `rlpspComposeModel`), `src/platforms/rlpsp_mesh.h`, `tools/pspgu/pspgu_baked.h`,
   `tools/pspgu/gl_draw.c:1547-1650` (`pspguDrawBakedMesh` / `pspguDrawBakedBatch`).
5. [Memory map §9](../memory-map.md#9-traps-that-will-bite-here) — state/order/lifetime traps,
   especially "A baked batch needs the GUM projection pushed first" and
   "`DrawMeshInstanced` with an off-origin baked mesh" (fixed in current tree).
6. `psp-tests/samples/psp/psp_showcase/main.c:319-400` and its `Makefile` — the standard merged arm vs
   `PSP_INSTANCED=1` reference; `psp-tests/scene_3d`, `psp-tests/clip_probe`, `psp-tests/batch_check`.

**First action.** Build and run the current control (`PSP_MERGE_GE` not yet present) on Lane B:
`psp_showcase COLS=20 ROWS=20 FRAMES=200 VSYNC=0` and `PSP_INSTANCED=1 COLS=20 ROWS=20 FRAMES=200
VSYNC=0`; record `SPLIT work`, `MERGEPROBE`, and `CHECKSUM=1` hashes. Then confirm the installed driver
is `b63` and exports `pspguDrawBakedBatch` before changing `rlpsp_mesh.c`.

**Hard rules.**

- **No driver change in this sprint.** Use the existing `pspguDrawBakedBatch` / `pspgu_baked.h`
  (driver `b63`; `b64` is reserved by Phase 15's Sprint 137). If a driver addition becomes necessary,
  stop and record it as a follow-up rather than colliding with P15.
- **Native-first; GL-control must prove parity or fall back.** Existing `rlpspDrawBakedBatch` runs only
  under `RLPSP_NATIVE`. The GL archive's `pspguDrawBakedBatch` copies `models[i]` straight into its
  column-major GL matrix via `pspguLoadModelview`, while `rlpspComposeModel` was written for native
  GUM layout (`view × bake × transform`); this branch has never been exercised. Implement the GE-batch
  flush for `RLPSP_NATIVE`; the GL-control build must still compile and either verify the same layout
  parity or fall back to the existing merged path, with the result recorded. Do not block the native
  default on GL parity.
- **One switch, safe control.** `PSP_MERGE_GE` (`0` = existing CPU-expanded merged flush, `1` = GE
  transform batch). `=0` must be byte-for-byte the current path and keep every existing gate/reference.
  Default stays `0` until T4's measured adoption decision. Add the switch beside the other
  `PSP_MERGE_*` defaults in `src/Makefile` (`?= 0` plus `CUSTOM_CFLAGS`).
- **Bake procedural meshes on append.** The merge branch of `DrawMesh` returns before its lazy
  `pspGePack`, so a procedural mesh drawn through the standard path (including `psp_showcase`'s
  cube/ground) has no `PspGeMesh`. Under `PSP_MERGE_GE=1`, call `pspGePack(mesh, false)` once per new run in
  `pspMergeAppend` (when the run key changes and `pspGeFind(pspGeKey(mesh))` is NULL; `pspGePack` refuses repeats); otherwise
  the GE-batch flush always misses its bake and falls back. This discovery is implemented in the
  current tree and is required for the standard path to benefit at all.
- **Do not reorder draws.** The run is flushed through the existing `RLPSP_MERGE_FLUSH()` hooks; keep
  every state/draw/2D/3D transition hook intact. Any key change, dirty/culled neighbour, pending 2D
  draw, mode end, or non-eligible mesh must flush/settle in the same order as today.
- **Keep per-instance classification.** Culled instances emit nothing; clean instances queue; dirty
  instances flush the run and take the existing per-object software-clip path. Do not adopt the
  instanced fast batch's trust-the-GE-clip shortcut in this sprint; measure the residual separately.
- **Pixels are a contract.** Control hashes are `psp_showcase` merged 400 `86b1e3c2 / c4b13eb4 /
  670d502c`; per-object/thin reference is `c548ce27 / 2e7b0b17 / ba894810`; `clip_probe MESH3D` edge
  cases 150/4095/5000/12000 must stay clipped identically. If the GE batch arm changes the old merged
  frame, quantify the diff and match the per-object/thin reference where required; a default change
  must be an explicit T4 decision, never a silent baseline edit.
- **Ordering with 2D and state.** Flush `rlPspBatchFlush()` before the first batch draw; bind the
  diffuse texture through `rlEnableTexture` and set the material colour with `glColor4ub` once per
  run; call `rlpspNativeMathFlush()` so the GUM projection is current before
  `pspguDrawBakedBatch`; do not leak texture/colour/client-array/GUM state.
- **Weak fallback is mandatory.** If `pspguDrawBakedBatch` is unavailable, the baked `PspGeMesh` is
  missing, or the bake/format is unusable, fall back to the existing `pspMergeBuild` +
  `pspguDrawMergedArraysPinned*` path (or `pspMergeReplay`); never crash or drop draws. Look the bake up
  at flush time with `pspGeFind(pspGeKey(&r->mesh))` (never cache a `PspGeMesh *` across calls: the bake
  table can be removed/replaced by `UpdateMeshBuffer`/`UnloadMesh`/the `PSP_GE_MAX` table). Require
  `pg->verts != NULL`, `pg->fmt != 0`, `pg->idx != NULL` (merge eligibility requires indices), and
  `pg->vertCount == mesh.vertexCount` / `pg->idxCount == triangleCount*3`; otherwise take the old
  merged path.
- **Restore the modelview after a batch.** `pspguDrawBakedBatch` sets `GU_MODEL` to the last instance's
  matrix and does not restore it. Wrap the batch in the existing GUM push/pop pattern (`rlPushMatrix` /
  `rlPopMatrix`, as `rlpspDrawBakedBatch` does) and re-push the current modelview (or flush the GUM
  state) before returning; a subsequent `DrawMesh`/`DrawModel` must draw under the unchanged camera
  matrix. Probe this explicitly. Reuse `rlpspComposeModel` rather than writing a second matrix
  convention, and verify `PspGeMesh.model` translation indices are the raymath layout (m12/m13/m14 at
  3/7/11, fixed in the current tree).
- **Flush-hook contract.** The currently active hooks are `rlEnableDepthTest()`/`rlDisableDepthTest()`,
  `rlSetBlendMode()`, `rlDrawRenderBatchActive()` (reached by `EndMode3D`/`EndDrawing`), and the
  `DrawMesh` non-merged/dirty path (`rlpspMergeFlush` before the per-object draw); the `rlBegin` hook is
  compiled only in immediate mode (`!RLPSP_BATCH_ENABLED`). Confirm these and any frame/2D/state entry
  during T1 before editing; do not remove hooks. Flush pending 2D with `rlPspBatchFlush()` before the
  first batch draw so 2D/3D order is preserved.
- **Stage only this sprint's paths.** Other uncommitted WIP (Phase 13/15 docs, audio/sample edits)
  stays untouched. Commit messages carry the task ID: `sprint 140 T2: ...`.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
cd /home/psp/raylib-psp

# Driver state (must be b63 for this sprint)
tools/pspgu-build.sh --check
git status --short

# Build the two library arms and keep both archives (stage headers after each)
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 PSP_MERGE_GE=0 \
  && cp libraylib.a /tmp/libraylib-ge0.a \
  && cp libraylib.a $PSPDEV/psp/lib/libraylib.a )
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 PSP_MERGE_GE=1 \
  && cp libraylib.a /tmp/libraylib-ge1.a \
  && cp libraylib.a $PSPDEV/psp/lib/libraylib.a )
for h in raylib.h rlgl.h raymath.h psp_raymath.h rcamera.h; do cp src/$h $PSPDEV/psp/include/$h; done
cp -r src/platforms $PSPDEV/psp/include/
# Before each run: cp /tmp/libraylib-ge0.a $PSPDEV/psp/lib/libraylib.a (or ge1)

# Lane-pinned device session
PSP_LANE_OWNER=studio-1 L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P10-S58"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"

# Baseline/candidate showcase (standard path = no PSP_INSTANCED)
( cd psp-tests/samples/psp/psp_showcase && make clean && make COLS=20 ROWS=20 FRAMES=200 VSYNC=0 )
cp psp-tests/samples/psp/psp_showcase/psp_showcase.prx "$HOSTFS/app.prx"
( cd "$HOSTFS" && ( printf './app.prx\n'; sleep 20 ) | timeout 45 pspsh ) > /tmp/p10s58.log 2>&1
$L --lane b unlock
```

Use unique PRXs/evidence paths (`/home/psp/evidence/p10s58/`); never send shell `exit` and never
capture while rendering. Device runs require the user's explicit approval (`PSP_DEVICE_APPROVED=1` only
for the approved session).

**Do not touch.** `tools/pspgu/` (no driver changes), `src/raylib.h`/`rcore.c`/`rlgl.h` public API unless
a guarded call site is proven necessary; audio files; Phase 13/15 WIP; existing sample gate references;
`PSP_MERGE_GE=0` behavior or existing gates.

**Done means** §8 with recorded baseline, A/B table, probe/gate evidence, and adopted default (or
documented opt-in with the residual).

## 1. Objective

Make the **standard** raylib 3D path — repeated `DrawMesh` / `DrawModel` calls without
`DrawMeshInstanced` — use the existing baked GE-transform batch for eligible consecutive runs, with no
public API change and no driver change, and answer on hardware whether it becomes the default:

- `PSP_MERGE_GE=1` routes consecutive clean, compatible (`mesh`, diffuse texture, diffuse colour)
  `DrawMesh`/`DrawModel` instances through `pspguDrawBakedBatch` instead of `pspMergeBuild`'s CPU
  vertex expansion; it preserves classification, order, 2D interleaving, fallbacks, and state.
- Same-session `psp_showcase` standard arm (400 cubes, no `PSP_INSTANCED`): work drops by **≥35 %**
  from the current ~21.5 ms baseline (target ≤14 ms), the 60 fps capacity improves, and 700/800-cube
  numbers are recorded; an instanced reference row is recorded for context.
- `DrawModel` / `DrawModelEx` callers benefit for single-mesh models and consecutive compatible
  meshes; multi-mesh alternating models are measured and their limitation is documented (no reordering
  across meshes).
- Every existing gate remains unchanged with `PSP_MERGE_GE=0`; the `=1` arm is compared against the
  per-object/thin reference and the old merged reference with a recorded decision. Default becomes `1`
  only if T4 proves parity + gates + the performance win; otherwise it stays `0` with the result
  recorded.

## 2. Why now

Sprint 130's whole-library profile ranked the **3D merged path (R6)** as the largest remaining
renderer follow-up: `rlpspMergeFlush` is 32.6 % of `psp_showcase` merged user samples and total work is
21.537 ms / 30 fps at 400 cubes, while the instanced fast path already runs 1500 cubes at 10.135 ms /
59.9 fps. Sprint 131 deliberately left R6 out of its non-renderer scope. The standard path's raw
materials — the merge queue, baked 20-byte meshes, and `pspguDrawBakedBatch` — are all in the tree, so
wrapping the flush is the shortest path to a broad 3D library win.

## 3. Scope

**In:**

- `src/platforms/rlpsp_mesh.c/.h`: a GE-transform flush arm for `PspMergeRun`, shared matrix-compose
  helper reuse, chunked `pspguDrawBakedBatch` submission, batch counters/log (`MERGEBATCH`), and
  weak/fallback behavior.
- `src/Makefile`: `PSP_MERGE_GE ?= 0` (+ `CUSTOM_CFLAGS`), default decided in T4.
- A deterministic probe `psp-tests/drawmesh_batch_probe/` and any minimal `psp_showcase` logging needed
  (no sample transform rewrites).
- Measurements on Lane B (Lane A boot spot-check), gate matrix, memory-map/phase/nav updates and the
  sprint close.

**Out:**

- Driver changes (use `b63`; `b64` belongs to Phase 15), new GL entry points, or public `raylib.h` API
  additions. `DrawMeshInstanced` already provides the explicit multi-instance API.
- Reordering draws across different meshes/materials/tints/2D state to batch multi-mesh models;
  transparent/opaque order is part of the contract.
- Instanced-fast-batch trust-the-GE-clip semantics (`PSP_INSTANCED_EXACT=0`) for the standard path;
  classification stays per instance in this sprint.
- Replacing the CPU-expanded merged path as a fallback/control; keeping `PSP_MERGE_GE=0` byte-identical
  is required.
- App-side transform/trig optimisation in `psp_showcase` (`MatrixMultiply`/`sinf` loop cost is part of
  the control and target comparison; instanced reference has its own optimised loop).

## 4. Preconditions

- [x] Current tree state recorded (`master` @ `edc6d2975` + working-tree WIP; driver `b63` content
      `0fc304b3…`; library hashes recorded above; unrelated WIP untouched).
- [x] Lane B (PSP Street 333/166 MHz) locked with `tools/psp-lane.sh` for the session, bridge serving
      `/home/psp/psp-lanes/street`; lane A (PSP-1000 32 MB) used for the spot-check; device session
      explicitly approved by the user; both lanes unlocked at close.
- [x] `tools/pspgu-build.sh --check` reports `b63` content `0fc304b3…` and `pspgu_baked.h` installed on
      both lanes; `pspguDrawBakedBatch` resolves in `libpspgu_native.a`; no driver rebuild.
- [x] Baseline captures/hashes archived: `basic_shapes` 284, `batch_check` 613 (`b69830b8…`),
      `blend_gate PASS`, `light2d_probe PASS`, `clip_probe MESH3D` edges 150/4095/5000/12000,
      `scene_3d` 9 arms (`fin_scene_*.raw`), `psp_showcase` merged 400
      `86b1e3c2 / c4b13eb4 / 670d502c`, per-object/thin 400 `c548ce27 / 2e7b0b17 / ba894810`,
      instanced 400/700/800 hashes as in Sprint 129.
- [x] `PSP_MERGE_GE=0` build reproduces the baseline `psp_showcase` hashes and all gate captures; it
      was built and run after the source work (no control moved: 284/613, blend/light2d pass,
      scene_3d 9/9, 400 merged hashes exact).

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Baseline and decomposition.** Record same-session control (`psp_showcase` standard merged, 400/700/800, VSYNC=0/1, two runs), `PSP_INSTANCED=1` reference, `MERGEPROBE`, and per-symbol work (`rlpspMergeFlush`, classifier, matrix, transform). Inventory every `RLPSP_MERGE_FLUSH()` hook and confirm which state/draw/2D transitions settle the run. Verify driver `b63` `pspguDrawBakedBatch` and that `pspGeFind` returns a bake for eligible meshes | `done` | baseline table 400/700/800 work/avg/fps; symbol shares; flush-hook list; hash/capture archive; `PSP_MERGE_GE=0` reproduces baseline | §7 tables (two-run control 400/700/800 VSYNC=0/1; instanced reference); Sprint 130 §8 symbol shares + ge1 profile in §7; flush hooks: `rlBegin` (immediate only), `rlEnableDepthTest`, `rlDisableDepthTest`, `rlSetBlendMode`, `rlDrawRenderBatchActive` (reached by `EndMode3D`/`EndDrawing`), plus `DrawMesh` key-change/dirty flushes; b63 verified both lanes, lazy bake verified in `pspMergeAppend`; `=0` matches 284/613/9 arms/`86b1e3c2`; evidence `/home/psp/evidence/p10s58/final/` |
| T2 | **GE-transform flush arm.** Add `PSP_MERGE_GE ?= 0` in `src/Makefile` beside the `PSP_MERGE_*` flags; lazy-bake procedural meshes once per new run in `pspMergeAppend` (when the key changes and `pspGeFind` is NULL); in `rlpsp_mesh.c/.h` add a flush path (native-first under `RLPSP_NATIVE`) that looks up the run mesh's `PspGeMesh` at flush, validates counts/fmt/idx, composes per-instance modelviews with the existing `rlpspComposeModel` convention from the run's stored view, chunks (64) into a 16-byte-aligned shared static model buffer and calls `pspguDrawBakedBatch` with `PspGuBakedDraw`; flush pending 2D, bind the run texture via `rlEnableTexture`, set colour via `glColor4ub`, call `rlpspNativeMathFlush()` before and restore current modelview (GUM push/pop/re-push) after; add `MERGEBATCH` counters/log; weak-driver/missing-bake/GL-unusable fallback to the existing `pspMergeBuild` + pinned path. No `DrawMesh` semantics change, no driver change | `done` | `=1` native logs non-zero `MERGEBATCH`; `=0` native and GL keep gates byte-identical; native next-3D-draw matrix correctness probe passes; fallback paths exercised (missing symbol / no bake / count mismatch); GL-control builds and either passes a matrix-layout parity probe or is explicitly left on the merged fallback, recorded; no new driver symbol/change | `pspMergeGeBatch` + shared 4 KiB `rlpspBakedModels` (BSS delta 0: moved from function-static to file scope, used by both batch loops) + `MERGEBATCH` counters; dev run: ge1 probe `batches=52 instances=80 fallbacks=8`, fallback phases `countmismatch` + `nobake` 4+4; stripped-driver missing-symbol probe links and runs 17/17 with `batches=0 fallbacks=60`; `=0` gates byte-identical; GL-control builds (`c8bf4ef6…`), explicitly left on the merged fallback (stub returns 0); found and fixed b63 white-colour cache trap in `pspGeWhiteColorGuard` (§10) |
| T3 | **Ordering, DrawModel coverage and gates.** Add `psp-tests/drawmesh_batch_probe/` (bounded frames, `DONE` + sleep, Makefile patterned on `psp-tests/light2d_probe/Makefile` with `-lraylib -lpspmath ...`, `PSP_LARGE_MEMORY=0`, `-G0` for small-data) covering: consecutive same key batching, key/tint/texture change flush, interleaved 2D before/after 3D, single-mesh `DrawModel`/`DrawModelEx`, multi-mesh alternating model limitation, dynamic/coloured/non-baked mesh fallback, offscreen/corner/guard-band edge object, a subsequent 3D draw after a batch to verify modelview restore, and `PSP_MERGE_GE=0/1` arms (probe expects the matching `MERGEBATCH` counter via `EXPECT_MERGE_GE`). Run `scene_3d` 9-arm gate, `clip_probe MESH3D` edges, `psp_showcase CHECKSUM=1` against control/per-object reference, and existing `basic_shapes`/`batch_check`/`blend_gate`/`light2d_probe` | `done` | probe `DRAWBATCH PASS` both arms; 2D interleave/order and post-batch 3D draw identical to control; `clip_probe` edges identical; `scene_3d` 9/9 identical vs control; existing gates unchanged on `=0`; `=1` compared to per-object/thin reference and diff vs old merged captured/quantified; no state/texture/GUM leak | Probe 17/17 PASS ge0 and ge1 (`whitefirst`, `samekey_l/m/r`, `keyorder`, `2d_interleave`, `modelview`, `nonbaked`, `drawmodel`, `multimesh`, `cullorder`, `cullcount`, `countmismatch`, `nobake`, arm); ge1 `batches=52 instances=80 fallbacks=8`, ge0 0/0/0; scene_3d 9/9 ge0==ge1==`fin_scene_*.raw` 0 px; clip_probe 4 edges ge0==ge1 0 px (nonblack 1681/233/189/80); `basic_shapes` 284 and `batch_check` 613 byte-identical; `blend_gate`/`light2d_probe` PASS; checksums: 400/800 ge1 equal per-object (`c548ce27/2e7b0b17/ba894810`, `d4aab169/baf36316/7c095832`), 700 ge1 equals instanced batch (`2d3f1de2/4e498809/e46549f6`) with 11 px frame-120 rounding delta vs per-object `5cff0d61` (bbox x41..57 y68..134, 0.008 %); old-merged vs ge1 capture diff at final checksum frame 492/726/724 px |
| T4 | **A/B, residual and adoption decision.** Same-session Lane B two-run A/B: standard `psp_showcase` 400/700/800, VSYNC=0/1, `PSP_MERGE_GE=0` vs `=1`, plus instanced reference; record work/avg/swap/fps/GE draws and `MERGEBATCH`/`MERGEPROBE`; run full gates on the chosen arm. Decide default using the Phase 10 rule (≥0.5 ms work or ≥5 % ceiling on a repeatable same-session A/B): adopt `1` only if the win is real, per-object/thin pixel parity and gates pass, and document the old-merged hash movement (`86b1…` → per-object/thin reference) explicitly; otherwise keep `0` and record the residual. Record classifier share and whether it now bounds the wrapper | `done` | 400-cube work ≤14 ms (≥35 % cut goal) or shortfall explained; 700/800 numbers recorded; adoption decision meets the Phase 10 rule; hashes in §8/§7; full gate matrix on chosen default; Lane A 32 MB boot check | Adopted `PSP_MERGE_GE=1` (22.34→15.15 ms work, −32.2 %; VSYNC=1 avg 33.35→16.75 ms, 30.0→59.7 fps; 700 −30.8 %, 800 −33.3 %); all pairs within 0.01 ms; ≤14 ms goal hit on phase build (13.13 ms) but v0 build read 15.15 ms (1.15 ms short, build-layout spread + classifier residual explained in §9); hashes 400/800 exact per-object, 700 frame120 11 px documented; profile ge1: classifier 25.4 % user (+ VFPU helpers 11.1 %), `rlpspMergeFlush` 5.1 % (was 32.6 %), MatrixMultiply 11.7 % + trig ~13 % app-side; full gates on both arms; Lane A 32 MB probe 17/17 and showcase 400v0 `batches=200`, DONE, RAM free 782,336 B |
| T5 | **Docs, memory-map, close.** Update `memory-map.md` (§5/§8/§15.1 switch and default; observed numbers), Phase 10 page row/state, `mkdocs.yml` nav already added; write recipe/feature notes if adopted; run `mkdocs build --strict`; record driver/library hashes; commit/push only scope paths; unlock lane; leave last frame on screen | `done` | strict docs clean; hashes recorded; `git status` clean for scope; lane unlocked; driver `b63` unchanged verified | Docs, memory-map (§1/§4/§5/§8/§9/§15.1), Phase 10 page and nav updated; `mkdocs build --strict` passes; driver b63 unchanged both lanes; lanes unlocked; hashes recorded in header/§7; source changes limited to sprint scope (working tree left uncommitted — no commit requested); last frame left on screen |

### Task log (append-only)

- 2026-12-18 — sprint opened; all tasks `todo`; design investigated against `rlpsp_mesh.c`,
  `rmodels.c`, `pspgu_baked.h`, Sprint 127/130/131 records and the current memory map.
- 2026-12-18 — implementation-readiness review folded in: existing `PspMergeRun` as the ordering seam;
  `pspguDrawBakedBatch` reused with no driver change (avoids Phase 15's reserved `b64`); GUM projection
  flush, 2D flush and weak-symbol fallback made explicit; per-instance classification retained;
  control hashes and per-object/thin reference named; multi-mesh `DrawModel` limitation scoped out of
  reordering.
- 2026-12-18 — readiness review corrections: GL-control `pspguDrawBakedBatch` matrix layout is
  unexercised (native-first, GL parity or merged fallback); batch leaves `GU_MODEL` at the last
  instance (modelview restore + probe added); look up the bake at flush and validate counts/fmt/idx
  (never cache `PspGeMesh *`); known flush hooks listed; T4 adoption uses the Phase 10 ≥0.5 ms/≥5 %
  rule; probe Makefile/link pattern and commands' arm archive handling specified.
- 2026-12-18 — T2/T3 `doing`: `PSP_MERGE_GE` switch, native GE-batch flush with lazy `pspGePack`
  on merge append, shared aligned model buffer, `MERGEBATCH` counters/log and fallback are in the tree;
  `drawmesh_batch_probe` added. Local builds: native `PSP_MERGE_GE=0` and `=1`, GL-control
  `RLPSP_NATIVE=0 PSP_MERGE_GE=1`, and probe links against both native archives all succeed. Device
  runs (T1/T3/T4) remain pending user approval; default stays `PSP_MERGE_GE=0`.
- 2026-12-18 — T1/T3 first device pass on Lane B: probe (10 checks then), basic_shapes 284,
  batch_check 613, blend_gate, light2d_probe and all `clip_probe` edges pass on ge0/ge1.
  `scene_3d` ge1 exposed a real b63 bug: every arm with a white material rendered black while
  `treplace` matched. Root cause: `pspgu`'s GE colour cache starts at `0xFFFFFFFF` although GU
  boots transparent black, so the first white global-colour draw skips `sceGuColor` and draws
  black through `pspguDrawBakedMesh`/`pspguDrawBakedBatch`; texture replace hides it. Fixed
  library-side without a driver change: `pspGeWhiteColorGuard()` writes white directly when
  the packed material colour is `0xFFFFFFFF` (merge GE batch, instanced batch, per-object thin);
  probe phase `whitefirst` added. Re-run: all 9 `scene_3d` arms 0 px vs reference.
- 2026-12-18 — T3/T4 device matrix (Lane B, ge0 vs ge1, two runs/point): showcase work
  400 22.344→15.151 ms (−32.2 %), 700 33.666→23.306 (−30.8 %), 800 38.662→25.774 (−33.3 %);
  VSYNC=1 400 33.35→16.75 ms (30.0→59.7 fps), 700 39.02→33.35 (30.0 fps), 800 50.03→33.44
  (29.9 fps); `MERGEBATCH` 200 batches / 0 fallbacks per 100-frame press. Checksums: 400
  `c548ce27/2e7b0b17/ba894810` and 800 `d4aab169/baf36316/7c095832` match per-object exactly;
  700 `2d3f1de2/4e498809/e46549f6` matches the instanced batch (per-object frame 120 `5cff0d61`).
  Frame-120 capture (FRAMES=122): ge1 == instanced byte-identical, vs per-object 11 px
  (bbox x41..57 y68..134, 0.008 %) with identical classifier counts (clean=64033 dirty=121
  cull=20667): the delta is `rlpspComposeModel` float association on a cube edge, inherited from
  the adopted instanced path. Probe extended to 17 checks (nonbaked, cullorder/cullcount,
  countmismatch, nobake; whitefirst) — 17/17 both arms; stripped-driver missing-symbol fallback
  17/17 (`batches=0 fallbacks=60`); profile ge1: `pspGeClassifyMeshPV` 21.9 % + `pspGeClassifyMesh`
  3.5 % + VFPU helpers 11.1 %, `rlpspMergeFlush` 5.1 % (was 32.6 %), MatrixMultiply 11.7 %.
- 2026-12-18 — T4 decision: adopt `PSP_MERGE_GE=1` as default (`src/Makefile`); default rebuild
  object-bytes identical to the `=1` arm. Shortfall: v0 build 15.15 ms vs ≤14 ms goal, but phase
  build read 13.13 ms and VSYNC=1 14.48 ms (documented ±2 ms build-layout spread); residual is
  classifier (25.4 % user + helpers) and app-side transform/trig, not the wrapper.
- 2026-12-18 — T5: Lane A (PSP-1000 32 MB) probe 17/17 `batches=52 fallbacks=8`, showcase 400v0
  `batches=200`, work 22.765 ms, DONE, RAM free 782,336 B; driver b63 content `0fc304b3…`
  unchanged on both lanes; lane A/B libraries restored to session originals, lanes unlocked.
  Full docs/memory-map/phase updates and `mkdocs build --strict`; no commit/push requested.

Rules:

- **IDs are stable.** Never renumber; a task that no longer applies becomes `dropped` with the reason.
- **`done` requires evidence.** Verification must have run and be recorded (measurement row, capture
  path, commit sha). Code written is `doing`.
- **`blocked` names its dependency** — e.g. "blocked: driver lacks `pspguDrawBakedBatch`" (not expected
  at `b63`), not just the word.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| standard `psp_showcase` 400 cubes | goal work ≤14.0 ms (≥35 % cut from ~21.5 ms); adopt only if two-run same-session A/B wins ≥0.5 ms work or ≥5 % ceiling; 60 fps capacity recorded | ge0 22.344/22.346 ms → ge1 **15.151/15.153 ms** (−7.19 ms, −32.2 %); phase-probe build 13.128 ms, VSYNC=1 14.480/14.488 ms; VSYNC=1 avg 33.350/33.354 → **16.751/16.749 ms**, 30.0 → **59.7 fps** (60 Hz panel, 59.94 nominal) | `[measured: device]` |
| 700/800 cubes | record work/fps; no regression vs control; target 700-cube 30 fps floor remains | VSYNC=0 work 700 33.666→23.306 ms, 800 38.662→25.774 ms; VSYNC=1 700 39.02→33.35 ms (**30.0 fps**), 800 50.03→33.44 ms (**29.9 fps**) | `[measured: device]` |
| frame time | no new vblank-step regression; VSYNC=1 pacing recorded | 400 drops 2→1 vblank; 700 2 vblanks; 800 3→2 vblanks; two-run agreement ≤0.01 ms | `[measured: device]` |
| memory | static model chunk ≤4 KiB (64 × 16 floats, 16-byte aligned); no per-frame alloc; BSS delta recorded | 4 KiB `rlpspBakedModels[64*16]` aligned(16), shared with instanced loop; **BSS delta 0** (old function-static scratch moved to file scope); `REGRESS alloc=0.3/frame` unchanged | `[measured: device]` |
| VRAM | 0 delta | no new texture/target allocations; same boot VRAM ledger | `[measured: device]` |
| GE waits / stalls | 0 added; no per-frame full wait | driver unchanged; no new wait calls; submit/wait counters unchanged in shape | `[practice]` |
| driver | unchanged `b63`; `--verify-install` clean | `--check` content hash `0fc304b3…` on both lanes; `libpspgu_native.a`/`pspgu_baked.h` installed; no rebuild | `[measured: device]` |
| pixels / gates | `PSP_MERGE_GE=0` byte-identical to existing references; `=1` per-object/thin parity + bounded/explained old-merged diff; `clip_probe` edges identical | `=0`: 284/613, blend/light2d, scene_3d 9/9, 400 hashes `86b1…` exact; `=1`: scene_3d 9/9, clip 4/4, 400/800 checksum exact per-object, 700 frame120 11 px vs per-object (matches instanced capture byte-for-byte); 400/700/800 old-merged capture diff 492/726/724 px at final checksum frame | `[measured: device]` |

## 7. Measurements

Protocol: Lane B PSP Street 333/166 MHz, lane locked, reset between sessions, same-session interleaved
control/change, two runs per point; captures only after `DONE`; record driver build, library hash,
`opt=`, `PSP_MERGE_GE`, `MERGEPROBE`, `MERGEBATCH`. Use `VSYNC=0` for attribution and `VSYNC=1` for
presentation; quote `work` from `SPLIT`, not only median frame time.

### 7a. Build and driver identity

| item | value |
|---|---|
| driver (both lanes) | pspgu `b63`, content hash `0fc304b3…`, `pspgu_baked.h` installed; no rebuild |
| Lane B `PSP_MERGE_GE=0` | `/tmp/p10s58/libB-ge0-final.a`, sha256 `8470404bef3719f806f216df7489ba8c67dbdb7c228e3fe88d6afc37de244e2b` |
| Lane B `PSP_MERGE_GE=1` | `/tmp/p10s58/libB-ge1-final.a`, sha256 `03761f696fb52674af56c590168ec9f4bc8582f106dc0ff7ad7ac86d0b64665f` |
| Lane B default (`PSP_MERGE_GE=1` via Makefile) | `/tmp/p10s58/libB-default-final.a`, archive sha256 `e82d0b160a1cfd6028c0ddd8931aefb9e6bc120c2911030785354b6b15c6db56`; 38/38 member object bytes identical to `=1` archive |
| Lane A `PSP_MERGE_GE=1` | `/tmp/p10s58/libA-ge1-final.a`, sha256 `36a712c1a70d73137f94e1098b76f23d1e5d6777aaacae206d41f5ae66d3db2b` |
| GL-control `RLPSP_NATIVE=0 PSP_MERGE_GE=1` | builds (`c8bf4ef6…`); `pspMergeGeBatch` is the native-only stub, explicitly left on the merged fallback |
| evidence | `/home/psp/evidence/p10s58/final/{logs,shots,profile_ge1,build}` |

### 7b. `psp_showcase` A/B (Lane B Street, two runs per point, `SPLIT` work in ms)

VSYNC=0, `FRAMES=100`:

| cubes | ge0 work r1/r2 | ge1 work r1/r2 | Δ work | ge0 fps | ge1 fps | ge1 `MERGEBATCH` | ge1 `MERGEPROBE` |
|---|---|---|---|---|---|---|---|
| 400 | 22.344 / 22.346 | 15.151 / 15.153 | −7.19 ms (−32.2 %) | 44.6 | 65.6 | 200 batches, 37234 inst, 0 fb | runs=200 inst=37234 replays=0 clean=37234 dirty=100 cull=2766 |
| 700 | 33.666 / 33.669 | 23.306 / 23.308 | −10.36 ms (−30.8 %) | 29.6 | 42.8 | 200 batches, 52871 inst, 0 fb | runs=200 inst=52871 clean=52871 dirty=100 cull=17129 |
| 800 | 38.662 / 38.668 | 25.774 / 25.773 | −12.89 ms (−33.3 %) | 25.8 | 38.7 | 200 batches, 57733 inst, 0 fb | runs=200 inst=57733 clean=57733 dirty=100 cull=22267 |

VSYNC=1, `FRAMES=200`:

| cubes | ge0 work | ge1 work | ge0 avg / fps | ge1 avg / fps | swap ge0 → ge1 |
|---|---|---|---|---|---|
| 400 | 19.551 / 19.546 | 14.480 / 14.488 | 33.350 / 30.0 | 16.751 / 59.7 | 13.80 → 2.27 |
| 700 | 32.076 / 32.066 | 20.345 / 20.352 | 39.019 / 25.6 | 33.353 / 30.0 | 6.94 → 13.01 |
| 800 | 34.290 / 34.271 | 22.657 / 22.664 | 50.030 / 20.0 | 33.438 / 29.9 | 15.74 → 10.78 |

Same-session `PSP_INSTANCED=1` reference (VSYNC=0, ge0 lib, `FRAMES=100`, work/avg/fps):
400 4.263/8.455/118.3; 700 7.320/10.810/92.5; 800 9.223/12.103/82.6 (`MERGEPROBE runs=0`).
The remaining ~10.9 ms gap at 400 cubes is per-instance classification + the app-side
`MatrixMultiply`/trig transform loop + merge-queue bookkeeping.

Phase probe (`PHASE_PROBE=1`, 400 cubes, 50-frame averages, build-layout spread noted):
ge0 body 16.829/16.948 ms (cubes 16.477/16.528, ground 0.357/0.411, end3d 3.711/3.770), work 21.276;
ge1 body 11.964/11.976 ms (cubes 11.637/11.723, ground 0.331/0.260, end3d 0.536/0.543), work 13.128.
`REGRESS` identical (`alloc=0.3/frame`, `df=76.6/frame`), so no allocation or soft-float added.

### 7c. Profile residual (ge1, 400 cubes VSYNC=1, 1 kHz × 5 s, `tools/psp-profile.sh`)

samples=4852, user=3455, kernel=1397, unknown=1, attributed 100.0 %:
`pspGeClassifyMeshPV` 21.9 %, `MatrixMultiply` 11.7 %, `main` 8.6 %, `pspguTransformPointsVfpu`
7.9 %, `DrawMesh` 5.8 %, `__ieee754_rem_pio2f` 5.4 %, `rlpspMergeFlush` **5.1 %** (was 32.6 % in
Sprint 130), `__kernel_cosf` 5.0 %, `pspMergeAppend` 4.2 %, `pspGeClassifyMesh` 3.5 %,
`pspguMat4MulVfpu` 3.2 %, `sinf` 2.5 %, `pspMergeEligible` 2.2 %, `__kernel_sinf` 1.7 %,
`sceGuSetMatrix` 1.2 %, matrix getters 1.8 %, `sceGuDrawArray` 0.6 %. The classifier family
(`pspGeClassifyMeshPV`+`pspGeClassifyMesh` 25.4 % user, plus its VFPU transform helpers 11.1 %)
is now the dominant residual and bounds the wrapper; app-side transform/trig is next (~30 %).

### 7d. Checksums, captures and gates

`CHECKSUM=1 FRAMES=241 VSYNC=0`, frames 60/120/240:

| cubes | ge0 control (merged) | ge1 arm | reference |
|---|---|---|---|
| 400 | `86b1e3c2 / c4b13eb4 / 670d502c` | `c548ce27 / 2e7b0b17 / ba894810` | per-object/thin exact (400) |
| 700 | `ba48717b / aca2d225 / 938332f5` | `2d3f1de2 / 4e498809 / e46549f6` | instanced batch exact; per-object frame120 `5cff0d61` |
| 800 | `8784a4d0 / 02b5ee53 / 7f66d735` | `d4aab169 / baf36316 / 7c095832` | per-object/thin exact (800) |

700 frame 120 (FRAMES=122 capture, displayed frame 120): ge1 capture is byte-identical to the
instanced batch capture and differs from current-tree per-object (`2d3f1de2/5cff0d61/e46549f6`) by
**11 pixels** (bbox x41..57, y68..134, 0.008 % of 130,560) in a cube edge; classifier counts are
identical (`clean=64033 dirty=121 cull=20667` over 121 frames). The delta is float association in
the shared `rlpspComposeModel` composition used by the adopted instanced path, not a clipping or
ordering change. Old-merged vs ge1 capture diff at the final checksum frame (FRAMES=241, displayed
frame 239): 400 492 px, 700 726 px, 800 724 px.

`scene_3d` 9 arms (`both/flat/tex/light/fog/treplace/tdecal/tadd/tex5650`): ge0 == ge1 ==
`fin_scene_*.raw`, 0 diff on all 9; multi-run arms log `MERGEBATCH batches=200 instances=200
fallbacks=0`. `clip_probe MESH3D` EDGE 150/4095/5000/12000: ge0 == ge1 0 diff (nonblack
1681/233/189/80). `basic_shapes` 284 colours byte-identical, `batch_check` 613 byte-identical,
`blend_gate` PASS, `light2d_probe` `LIGHT2D_GATE PASS` on both arms.

`drawmesh_batch_probe` (17 checks): ge0 17/17 PASS `batches=0 fallbacks=0`; ge1 17/17 PASS
`batches=52 instances=80 fallbacks=8` (4 count-mismatch + 4 missing-bake fallback frames);
stripped-driver (`pspguDrawBakedBatch` localized in `gl_draw.o`) ge1 lib probe 17/17 PASS
`batches=0 fallbacks=60`, exercising the missing-symbol fallback to the CPU-expanded path.
Probe covers white-first material, same-key run, key/tint order, 2D interleave, post-batch
modelview restore, coloured/non-baked exclusions, `DrawModel`, multi-mesh alternation, culled
offscreen insertion, count mismatch and missing bake.

### 7e. Lane A (PSP-1000 32 MB, 222/111 MHz, `PSP_LARGE_MEMORY=0`)

Probe ge1: 17/17 PASS, `MERGEBATCH batches=52 instances=80 fallbacks=8`, DONE frames 40.
Showcase 400v0 ge1: `MERGEBATCH batches=200 instances=37445 fallbacks=0`, DONE frames 100,
work 22.765 ms / avg 22.883 ms / 43.7 fps (slower console), boot `RAM free=782336 bytes`.

## 8. Exit criteria

- [x] `PSP_MERGE_GE=1` routes eligible consecutive `DrawMesh`/`DrawModel` runs through
      `pspguDrawBakedBatch` via the existing `PspMergeRun` queue, with counters proving the arm ran.
- [x] ordering is preserved across key/state changes, 2D interleaving, dirty/culled objects, and mode
      end; `drawmesh_batch_probe` passes both arms (17/17); `clip_probe MESH3D` edges identical.
- [x] `DrawModel`/`DrawModelEx` benefit measured for single-mesh models (probe `drawmodel` and
      `multimesh`); multi-mesh alternating limitation recorded with no cross-mesh reordering.
- [x] `PSP_MERGE_GE=0` is byte-identical to the pre-sprint control and all existing gates; `=1` matches
      the per-object/thin reference at 400/800 (and 700 frames 60/240), with the 700 frame-120 11 px
      composition-rounding delta and old-merged hash/capture diff recorded.
- [x] same-session 400-cube work meets ≤14 ms (≥35 % cut) or the shortfall is explained: v0 build
      15.15 ms (−32.2 %, 1.15 ms short of 14 ms), phase build 13.13 ms, VSYNC=1 14.48 ms; residual
      breakdown in §7c. 700/800 numbers and 60 fps capacity recorded.
- [x] no driver change (`b63` verified), no new public API, no per-frame allocation, 0 added GE waits,
      lanes unlocked, docs strict clean, memory-map/phase/nav updated, chosen default recorded with hashes.

## 9. Result

**Sprint 140 closed 2026-12-18. `PSP_MERGE_GE=1` is the new default for the standard
`DrawMesh`/`DrawModel` path; driver `b63` unchanged.**

What landed:

- `src/platforms/rlpsp_mesh.c/.h`: `pspMergeGeBatch()` native GE-transform flush of `PspMergeRun`
  (validates bake counts/fmt/idx, composes with `rlpspComposeModel`, chunks 64 into the shared
  16-byte-aligned 4 KiB `rlpspBakedModels`, calls `pspguDrawBakedBatch`, restores GUM modelview),
  lazy `pspGePack` on merge append, `MERGEBATCH` counters; weak/fallback to the CPU-expanded merged
  path; `pspGeWhiteColorGuard` b63 white-colour workaround on the merge/instanced/per-object thin
  entries.
- `src/rmodels.c`: passes the packed material colour to `rlpspDrawThinBaked`.
- `src/Makefile`: `PSP_MERGE_GE ?= 1` (control `=0`).
- `psp-tests/drawmesh_batch_probe/`: 17-check device probe; `psp_showcase` logs `MERGEBATCH`.
- Docs: memory map, Phase 10 page, sprint links and this record.

Outcome: 400-cube standard showcase **22.344 → 15.151 ms work (−32.2 %)** and VSYNC=1 **30.0 →
59.7 fps** (16.75 ms avg, one vblank); 700 **33.666 → 23.306 ms** (−30.8 %, 25.6 → 30.0 fps);
800 **38.662 → 25.774 ms** (−33.3 %, 20.0 → 29.9 fps); `MERGEBATCH` active with 0 fallbacks in
the normal path. All 9 `scene_3d` arms, 4 `clip_probe` edges and the existing gates are
byte-identical across arms; 400/800 checksum hashes match the per-object reference exactly
(`c548ce27/2e7b0b17/ba894810`, `d4aab169/baf36316/7c095832`); 700 frame 120 matches the instanced
batch with a bounded 11 px edge-rounding delta from the shared composition helper. The ≤14 ms goal
was met on the phase build (13.13 ms) and VSYNC=1 read (14.48 ms) but not on the v0 build
(15.15 ms, 1.15 ms short); the residual is the per-instance classifier (25.4 % user + 11.1 %
VFPU helpers) and app-side transform/trig (~30 %), with `rlpspMergeFlush` down from 32.6 % to 5.1 %.
The white-first scene bug found during the run is fixed library-side; pspgu's stale colour cache
remains a driver follow-up for `b64`. Fallback paths were exercised: count mismatch + no bake
(8 fallbacks) and a stripped-driver missing-symbol build (60 fallbacks, 17/17 pixels PASS).
Lane A 32 MB probe 17/17 and showcase boot clean. No commit/push was made (not requested).

## 10. Follow-ups

- **Classifier residual.** Profile ge1: `pspGeClassifyMeshPV` 21.9 % + `pspGeClassifyMesh` 3.5 %
  (+11.1 % VFPU transform/matrix helpers) of user samples, now the dominant cost and the wrapper's
  bound. Next: cached PV/AABB/sphere classification or an opt-in trust-GE-clip arm (as
  `PSP_INSTANCED_EXACT=0` already does for instanced) with an explicit pixel-parity decision.
- **Driver `b63` white-colour cache (for `b64`).** `appliedColor` initialises to `0xFFFFFFFF` while
  GU boots transparent black, so the first white global-colour draw skips `sceGuColor` through
  `pspguDrawBakedMesh`/`pspguDrawBakedBatch` (untextured/white meshes render black; TFX_REPLACE
  hides it). Library-side `pspGeWhiteColorGuard()` works around it now; the driver should initialise
  the cache to the real GU reset colour or always emit on the first draw. Evidence: `scene_3d`
  flat/tex/light/fog black before the guard, 0 px after; probe `whitefirst`.
- **700 frame-120 11 px composition delta.** `rlpspComposeModel`'s float association differs from
  per-object GUM multiply on one cube edge (matches instanced batch exact); examine whether a
  per-object-equivalent compose order can remove it without changing instanced hashes, or accept
  and document as the shared batch contract.
- **Multi-mesh `DrawModel` batching.** Alternating mesh keys cannot be grouped without reordering;
  consider an explicit model-instance batch wrapper or opaque-only sorted runs as a separate design.
- **App-side transform/trig cost.** `psp_showcase`'s per-cube `MatrixMultiply` (11.7 %) and libm
  trig (~13 %) remain app-side; a batched TRS library entry or `TRIG_VFPU` opt-in is separate.
- **Dynamic/skinned/coloured meshes.** They stay on the existing path; a dynamic batch/update path is
  out of scope. GL-control is explicitly left on the merged fallback.
