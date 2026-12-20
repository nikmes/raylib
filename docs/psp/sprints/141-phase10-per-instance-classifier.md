# Sprint 141 (P10-S59) — Per-instance classifier: cut the clean/cull cost and settle the trust-GE-clip option

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S59 |
| Branch / base commit | `master` @ `3b4d9e6ae` (Sprint 140 committed) + sprint 141 working tree; driver pspgu `b63` (`0fc304b3…`, unchanged on both lanes); default library `PSP_MERGE_GE=1`, `PSP_CULL_FAST=1` |
| Started / closed | 2026-12-18 / 2026-12-18 (implementation-readiness review folded in 2026-12-18) |
| Build number(s) | driver unchanged `b63`; Lane B archives: control `PSP_CULL_FAST=0` `797f3d62…`, fast `=1` `f497f0b2…`, default rebuild `bd6c43e7…` (object bytes identical to `=1`), trust-clip `=2` `2efc68fb…`, linear arm `a090f9bc…`; Lane A `=1` `0c8125d9…` |
| Tasks | 5/5 done — `PSP_CULL_FAST=1` adopted as default; gates byte-identical; driver `b63` unchanged |

## 0. Handover

**Situation.** Sprint 140 moved eligible standard `DrawMesh`/`DrawModel` runs onto
`pspguDrawBakedBatch`, cutting 400-cube `psp_showcase` work from 22.34 ms to **15.15 ms** and
VSYNC=1 average from 33.35 ms / 30.0 fps to **16.75 ms / 59.7 fps** (700: 23.31 ms / 30.0 fps;
800: 25.77 ms / 29.9 fps). The merge flush is now 5.1 % of user samples; the **per-instance
clean/cull classifier** is the largest remaining block: `pspGeClassifyMeshPV` 21.9 % +
`pspGeClassifyMesh` 3.5 % + its VFPU helpers (`pspguTransformPointsVfpu` 7.9 %,
`pspguMat4MulVfpu` 3.2 %) ≈ **36.5 % of user samples**. The instanced fast batch at 400 cubes is
4.26 ms work, so ~10.9 ms remains between the standard path and the no-classifier ceiling.

**Why the classifier is the seam.** `DrawMesh` calls `pspGeClassifyMesh(&mesh, transform)` for every
instance before it decides cull / merge / per-object. That answer is the pixel contract: culled
objects emit nothing, clean objects go into the merged GE batch (guard band 7.9w, GE clips inside
8.0w), and dirty objects flush the run and take the software clipper. Any speedup must preserve the
0/1/2 result on the gate corpus.

**What exists to reuse.**

- `pspGeClassifyMeshPV`, `pspGeClassifyMesh`, `pspGeSphereClassify`, `pspGeFindBounds`,
  `pspGeStoreBounds`, `pspGeRemoveBounds`, `pspGeFind`, `pspMergeBoundsFor` in
  `src/platforms/rlpsp_mesh.c` / `.h`.
- Existing classifier switches and arms in `src/Makefile`: `PSP_CULL_WORDCMP` (default 1),
  `PSP_CULL_LINEAR` (default 0, linear-form arm), `PSP_THIN_CULL` (sphere clean test, default 0),
  `PSP_THIN_NOCULL` (trust-GE-clip arm for the per-object path, default 0),
  `PSP_INSTANCED_EXACT` (instanced exact-classifier arm, default 0), `PSP_MERGE_DRAWS` (1),
  `PSP_MERGE_GE` (1).
- Driver helpers (weak in `rlpsp_mesh.c`, defined in `tools/pspgu/gl_draw.c`):
  `pspguMat4MulVfpu` (4 `vtfm4`s after a matrix transpose), `pspguTransformPointsVfpu` (transposes
  the MVP, then transforms each point through aligned locals), both active on Street with
  `PSPGU_VFPU=1`.
- **Existing matrix cache:** `rl_native_math.c` already caches `cachedModelview`, `cachedProjection`
  and `cachedMVP = P*V` (`rlpspNativeGetMVP`), invalidated by every matrix operation through
  `invalidateCurrent()`. `MatrixMultiply(P,V)` memory equals the classifier's `mat4Mul(P,V)`
  (host-verified equality on a perspective view/product). A native fast path can call
  `rlpspNativeGetMVP()` instead of fetching P and V separately, comparing 32 floats and multiplying
  P*V every instance; it still needs the ortho/perspective check (`P[11] == 0` in the current code)
  from a small library-side accessor on `rl_native_math.c/.h` (e.g. a perspective flag or cached
  projection accessor). The GL-control branch uses `glGetFloatv` and has no such cache; keep it on
  the current path or record the GL fallback explicitly.
- **Bounds lookup facts:** `GenMeshCube`/`GenMeshPlane` call `UploadMesh`, which allocates
  `mesh->vboId` and stores bounds in `pspBounds`; `pspGeFindBounds(mesh->vboId)` is a short pointer
  scan in the showcase (a few meshes), while a never-uploaded procedural mesh falls back to
  `pspMergeBoundsFor(mesh)` keyed by `mesh->vertices` and gets `fromUpload=0` (no cull). A one-entry
  bounds cache helps many-mesh apps but is not expected to explain the 21.9 % symbol share in the
  showcase; T1 must decompose the share before crediting it.
- **Double transpose / copies:** each classification currently does `MatrixToFloat(transform)`
  (transposes the raymath struct to a GL array), `clipBuildVm` inside the driver (transposes again
  to the VFPU row layout), builds `float c[8][4]` on the stack and copies each corner through
  aligned locals in `pspguTransformPointsVfpu`. Eliminating one transpose/copy and the 8-corner
  stack loop is a prime candidate; verify layout equality on the probe rather than assuming.
- Instrumentation: `CULL_BENCH` in `psp-tests/samples/psp/psp_showcase/main.c` (20,000
  classifications, built with `CULL_BENCH=1`; runs once in the first 3D frame); `PSP_CALL_PROBE`
  **with `PSP_MATRIX_PROBE`** in `src/Makefile`/`rlpsp_mesh.h`/`rmodels.c` prints `CALLPROBE`
  every 2,000 `DrawMesh` calls (`cull=` is only populated when `PSP_MATRIX_PROBE` is also
  defined; `compose/mult` cover only the per-object path, not merged cubes); `tools/psp-profile.sh`
  (Studio sampler); `psp-tests/drawmesh_batch_probe`, `scene_3d`, `clip_probe`, `basic_shapes`,
  `batch_check`, `blend_gate`, `light2d_probe`.
- **Trust-clip seam:** `PSP_THIN_NOCULL` is compiled only when `!(PSP_MERGE_DRAWS == 1)` in
  `src/rmodels.c:1499`, so it does not affect the default merged path. The standard-path
  measurement seam must be explicit in the `PSP_MERGE_DRAWS == 1` branch (T2/T4), not an assumption
  that `PSP_THIN_NOCULL` covers it.
- Current measurements/evidence: [Sprint 140](140-phase10-drawmesh-standard-path.md) §7,
  `/home/psp/evidence/p10s58/final/`.

**Prior classifier experiments (do not repeat blindly).** Sprint 127 §6d on the older merged path:

| variant | isolated µs/call | 400-cube frame | result |
|---|---|---|---|
| legacy 8-corner + `memcmp` | 10.05 | 16.596 | reference |
| legacy + word-compare PV cache (`PSP_CULL_WORDCMP=1`) | 9.553 | 16.596 | kept |
| fused linear form (`PSP_CULL_LINEAR=1`) | **7.337** | 20.032 | isolated win, frame lost to build-layout noise; kept as arm |
| branchless sign accumulation | — | 18.153 | dropped |
| clean-first 8-corner | — | — | **wrong**: dropped 568 culls/20 frames |
| sphere clean (`PSP_THIN_CULL=1`) | — | 30.857 (thin arm) | too loose; marks many dirty |
| `PSP_THIN_NOCULL=1` trust GE clip | — | 9.147 (400, per-object) | moves guard-band hashes; measurement only |

Re-test on the current `PSP_MERGE_GE=1` build with two-run matched pairs; the wrapper changed the
frame composition and the classifier share is now much larger.

**Read before acting**, in this order:

1. [Sprint 140 §7/§9](140-phase10-drawmesh-standard-path.md#7-measurements) — baseline numbers,
   the ge1 profile, gate hashes and the bounded 700-frame-120 composition delta.
2. [Sprint 127 §6d/§6f](127-phase10-thin-instanced-path.md) — classifier microbench, linear-form
   result, sphere/trust-clip contracts, and why the exact AABB test owns merge.
3. `src/platforms/rlpsp_mesh.c:360-720` (`pspBoxMin4/Max4`, `pspGeClassifyMeshPV`,
   `pspGeClassifyMesh`, `pspGeSphereClassify`, bounds tables), `src/rmodels.c:1496-1530`
   (`DrawMesh` classification/merge branch), `tools/pspgu/gl_draw.c:250-370`
   (`pspguMat4MulVfpu`, `pspguTransformPointsVfpu`, VFPU context).
4. [Memory map §9](../memory-map.md#9-traps-that-will-bite-here) — guard-band semantics, VFPU
   matrix ownership and the `pspgu` colour cache trap.

**First action.** Rebuild the current default library (`PSP_MERGE_GE=1`, driver `b63`); run a
two-run Lane B baseline of `psp_showcase` 400 cubes VSYNC=0/1 with `PSP_CULL_LINEAR=0` and `=1`,
and archive `CULL_BENCH` + `PSP_CALL_PROBE` (or `tools/psp-profile.sh`) per-call attribution into
`/home/psp/evidence/p10s59/T1/` before editing any classifier code.

**Hard rules.**

- **Pixels and classes are the contract.** `pspGeClassifyMesh*` must return the same 0/1/2 class
  as the control on every gate scene and the deterministic classifier probe grid. Do not change
  `PSP_MERGE_CLEAN_XY`/`NEAR`/`FAR` margins or the cull-over-clean priority. A different float
  association that flips a borderline class is a regression until proven bounded and explicitly
  accepted in T4.
- **No driver change unless T4 stops.** Do not collide with Phase 15's planned `b64`. Keep the new
  code in the library (`rlpsp_mesh.c/.h`) using existing weak driver helpers or library VFPU/asm with
  its own context; if a new driver entry is truly required, stop that task, record the exact
  signature/need as a `b64` follow-up and keep the scalar/current path as the control.
- **VFPU ownership.** GUM owns matrices 0–3; `rlpsp_vfpu_init()` reserves 6–7. Any library VFPU
  classifier must not clobber GUM's registers/matrices, must tolerate `pspvfpu_initcontext` being
  called lazily, must add no new application link dependency (check the probe/showcase link lines
  already include `-lpspvfpu` if calling pspvfpu entry points), and must fall back cleanly when
  VFPU is unavailable (GL/control builds).
- **One switch, safe control.** Add `PSP_CULL_FAST ?= 0` beside `PSP_CULL_LINEAR` in `src/Makefile`:
  `0` = current classifier (control), `1` = native fast exact path (GL-control stays on the current
  `glGetFloatv` path or explicitly falls back to it), `2` = measurement-only trust-GE-clip (skip
  classification in the standard `PSP_MERGE_DRAWS == 1` branch; record cull/guard-band pixel deltas,
  never default). Keep `PSP_CULL_LINEAR`/`PSP_CULL_WORDCMP`/`PSP_THIN_*` as independent controls;
  `PSP_CULL_FAST=1` must not silently depend on another arm's setting. `=0` must keep the current
  classes/counters/captures (byte-identical gates; binary layout may move with compiled-out code).
- **No per-frame allocation / no new GE waits / no VRAM.** Reuse existing static storage and
  stack-local aligned buffers; record BSS delta and `REGRESS` counts.
- **Do not touch.** `tools/pspgu/` driver sources, public `raylib.h` API, unrelated Phase 13/15
  docs, audio/sample WIP outside the listed test/sample files.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

# baseline control (before T2 adds PSP_CULL_FAST; default PSP_MERGE_GE=1, driver b63)
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 PSP_MERGE_GE=1) \
  > /tmp/p10s59/build_control.log 2>&1
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

# attribution builds (T1):
#   make ... PSP_MERGE_GE=1 PSP_MATRIX_PROBE=1 PSP_CALL_PROBE=1   # CALLPROBE cull= ...
#   psp_showcase: make NATIVE=1 CULL_BENCH=1 ...                  # CULLBENCH us=...
#   make ... PSP_MERGE_GE=1 PSP_CULL_LINEAR=1                     # linear-form arm

# showcase arms / classifier probe (T3): Sprint 140 recipes
#   psp-tests/samples/psp/psp_showcase  FRAMES=100 VSYNC=0 COLS=20 ROWS=20/35/40
#   psp-tests/classifier_probe, drawmesh_batch_probe, scene_3d, clip_probe MESH3D
# run with tools/psp-lane.sh or the pspsh reset/run/capture recipe; capture only after DONE
```

**Done means** §8 below, with evidence in each task row and the new probe in the tree.

## 1. Objective

Make the per-instance clean/cull classifier at least **2× cheaper per call** and cut its share of
`psp_showcase` user samples from **36.5 % to ≤18 %** while returning the identical 0/1/2 class on
the full gate corpus and a deterministic classifier parity probe. Target on the Sprint 140 default:
400-cube `psp_showcase` work **15.15 → ≤13.0 ms** (stretch ≤12.0 ms) with VSYNC=1 holding 59.9 fps
and no regression at 700/800 cubes; otherwise keep `PSP_CULL_FAST=0` and record the residual.

## 2. Why now

Sprint 140 removed the merge-expansion cost (`rlpspMergeFlush` 32.6 % → 5.1 % user) and left the
classifier as the dominant renderer cost (~36.5 % user including its VFPU helpers). The benchmark
gap to the instanced batch is now ~10.9 ms at 400 cubes, so the classifier is the biggest bounded
lever before moving to app-side transform/trig or multi-mesh batching. It also serves the
per-object (`PSP_MERGE_DRAWS=0`) and instanced-exact paths because they share the same classifier.

## 3. Scope

**In:**

- `src/platforms/rlpsp_mesh.c/.h`: classifier fast path (PV/matrix query caching, bounds lookup
  caching, linear-form and/or fused VFPU corner/plane test), `PSP_CULL_FAST` arm, class counters and
  parity-safe fallbacks.
- `src/Makefile`: `PSP_CULL_FAST ?= 0` (plus `CUSTOM_CFLAGS`), control kept.
- `psp-tests/classifier_probe/`: deterministic class-parity + isolated µs/call probe for on-device
  control vs change.
- `psp-tests/samples/psp/psp_showcase` instrumentation only if a classifier microbench/phase split
  needs extending (`CULL_BENCH`/`CALLPROBE` already exist); no sample transform rewrite.
- Gates: `psp_showcase` 400/700/800 VSYNC=0/1 two runs, `CHECKSUM=1` 400/700/800,
  `scene_3d` 9 arms, `clip_probe MESH3D` edges, `drawmesh_batch_probe`, `basic_shapes`,
  `batch_check`, `blend_gate`, `light2d_probe`; Lane B primary, Lane A 32 MB spot-check if BSS grows.
- Docs/memory-map/phase updates and the sprint close.

**Out:**

- Driver changes (`tools/pspgu/`), new public API, `b64` (Phase 15 reserved; record rather than
  collide).
- Changing the guard-band margins or software-clip semantics; adopting a trust-GE-clip default.
- `MatrixMultiply`/trig app-side optimisation (separate follow-up), multi-mesh `DrawModel`
  batching, dynamic/skinned mesh paths.
- Reworking GUM or the merge flush queue (Sprint 140 settled those).

## 4. Preconditions

- [x] Sprint 140 committed (`3b4d9e6ae`); unrelated working-tree WIP left untouched.
- [x] Lane B (PSP Street 333/166 MHz) locked with `tools/psp-lane.sh`; bridge serving
      `/home/psp/psp-lanes/street`; Lane A used for the 32 MB spot-check; both lanes unlocked at close.
- [x] Driver `b63` verified (`tools/pspgu-build.sh --check` content `0fc304b3…`, both lanes);
      `pspguMat4MulVfpu`/`pspguTransformPointsVfpu` resolve in `libpspgu_native.a`; no driver rebuild.
- [x] Baseline archived in §7: Sprint 140 `40-cube` numbers plus this session's control build
      (`PSP_CULL_FAST=0`) two-run showcase, Studio profile, `CULL_BENCH`, `PSP_CALL_PROBE` and
      `PSP_CULL_LINEAR=1` matched-pair; classifier probe control `CLASSHASH a4b76078`.
- [x] Gate baseline recorded: 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`,
      800 `d4aab169/baf36316/7c095832`; `scene_3d` 9/9, `clip_probe` 4/4, 284/613, blend/light2d PASS.
- [x] `psp-tests/classifier_probe/` builds with `-G0` and `PSP_LARGE_MEMORY=0`; both library arms link.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Baseline, attribution and parity harness.** On the committed Sprint 140 default (`3b4d9e6ae`, `PSP_MERGE_GE=1`, driver b63): Lane B two-run `psp_showcase` 400/700/800 VSYNC=0/1; Studio profile (1 kHz × 5 s) on 400 VSYNC=1; `CULL_BENCH=1` isolated µs/call; `PSP_MATRIX_PROBE=1 PSP_CALL_PROBE=1` split (`CALLPROBE cull=`; compose/mult are per-object-only); re-measure existing `PSP_CULL_LINEAR=0/1` on the current layout with two runs. Add `psp-tests/classifier_probe/` (Makefile patterned on `drawmesh_batch_probe`, `-G0`, `PSP_LARGE_MEMORY=0`, native link) that sets a perspective and ortho camera, calls `pspGeClassifyMesh` on a deterministic transform grid (in-frustum clean, screen-edge/guard-band, culled, near/far planes, rotated/translated/scaled, off-origin uploaded mesh), prints a `CLASSHASH` FNV over all classes, per-class totals, isolated `CLASSBENCH` all/clean/dirty/cull µs/call and `DONE`. Establish control results and prove sensitivity with a deliberately perturbed margin/build (or known boundary transform) before any code change; decompose the classifier symbol share before crediting any component | `done` | baseline table filled (two runs each); profile shares match Sprint 140 §7c; `CALLPROBE cull=` and `CULLBENCH` µs/call recorded; linear-arm two-run frame/counts recorded; control probe `CLASSHASH`/totals/µs recorded and a deliberate perturbation moves the hash | Control3: 400/700/800 VSYNC=0 work 11.988/21.389/23.389 ms; VSYNC=1 59.7/30.0/30.0 fps; probe `CLASSHASH a4b76078 clean=481 dirty=66 cull=3549 ortho2=64/64`; `CLASSBENCH` all 9.936 / clean 10.281 / dirty 9.157 / cull 9.934 µs; `CULLBENCH us=10.264 acc=20000`; `CALLPROBE cull=14.8 us`; `PSP_CULL_LINEAR=1` 400v0 work 11.859/11.875 ms, hashes/counts identical (no meaningful gain) |
| T2 | **Fast classifier path (library-only).** Add `PSP_CULL_FAST ?= 0` in `src/Makefile` (`0` control, `1` fast exact native path, `2` measurement-only trust-GE-clip). Under `=1` on `RLPSP_NATIVE`: (a) use existing `rlpspNativeGetMVPRef()` cached `P*V` + library-side perspective flag (preserves `P[11]==0`; removes per-instance P/V getter copies, 32-float compare and P*V multiply); (b) read the transform in raymath memory layout directly (no `MatrixToFloat`/double transpose/corner stack); (c) evaluate the exact linear-form AABB guard-band/frustum tests with compact noinline box helpers and the replaced legacy classifier region; (d) preserve class counters/`CULL` logging and GL-control fallback. No driver change | `done` | probe parity 0 mismatches; isolated classifier ≥~2× lower µs/call; class counts identical on gates; no per-frame alloc; BSS delta ≤1 KiB; GL-control builds | Implemented: `rlpspNativeGetMVPRef` (cached MVP + perspective flag; also fixed `rlpspNativeSetMatrix` not clearing `mvpValid`), fast core computes `pv * transform_mem` directly in mat4Mul order, linear-form boxes via noinline `pspBoxMin4/Max4`; replaces legacy classifier code under `=1`; compact region matched to control text size with `pspCullLayoutPad[440]` in `.text`; probe `CLASSHASH a4b76078` identical, `CLASSBENCH` all 2.855 / clean 4.519 / dirty 3.212 / cull 2.650 µs (3.5× lower); `CALLPROBE cull=7.1-7.2 us` (control 14.8); GL-control `RLPSP_NATIVE=0 PSP_CULL_FAST=1` builds; BSS delta 0 (pad is `.text`) |
| T3 | **Ordering, budgets and gates.** Build `PSP_CULL_FAST=0` and `=1` libraries; run `classifier_probe` parity both arms, `drawmesh_batch_probe` 17 checks, `scene_3d` 9 arms 0 px vs control, `clip_probe MESH3D` edges 150/4095/5000/12000 0 px, `basic_shapes` 284, `batch_check` 613, `blend_gate`/`light2d_probe` PASS, `psp_showcase CHECKSUM=1` 400/700/800 hashes; record class-count/hash movement. Lane A 32 MB probe. Measure `REGRESS` unchanged | `done` | probe hash identical; `DRAWBATCH PASS`; scene/clip/gates byte-identical; checksums 400/800 exact and 700 bounded contract recorded; `REGRESS` unchanged; Lane A check | probe fast1c 17/17 `batches=52 instances=80 fallbacks=8`; `scene_3d` 9/9 0 px vs `fin_scene_*`; `clip_probe` 4/4 byte-identical; `basic_shapes` 284 and `batch_check` 613 byte-identical; blend/light2d PASS; checksums 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832` exact; `MERGEPROBE` clean=90159/cull=6241 at 400 identical to control; Lane A classifier probe `CLASSHASH a4b76078` exact (all/clean/dirty/cull 4.364/6.829/4.833/4.069 µs, RAM free 782,336 B); `REGRESS` alloc/df identical |
| T4 | **A/B, trust-clip ceiling and adoption decision.** Same-session Lane B two-run A/B: `psp_showcase` 400/700/800 VSYNC=0/1, `PSP_CULL_FAST=0` vs `1`, plus instanced reference; record work/avg/swap/fps, `MERGEPROBE` counts and profile classifier share. Measure `PSP_CULL_FAST=2` (skip classification in the `PSP_MERGE_DRAWS==1` branch; standard-path analogue of `PSP_THIN_NOCULL`) for the ceiling and record work/hash/capture deltas (including 700 frame 120); never default. Decide default on the Phase 10 rule | `done` | 400 work ≤13.0 ms (stretch ≤12.0) or shortfall explained; classifier family ≤18 % user or explained; 700/800 no regression and 700 ≥30 fps; adoption decision and trust-clip deltas recorded | **Adopted `PSP_CULL_FAST=1` default**: VSYNC=0 control→fast work 400 11.988/11.985→**10.013/10.069 ms (−16.3 %)**, 700 21.389→16.050 (−25.0 %), 800 23.389→17.453 (−25.4 %); VSYNC=1 400 work 11.57→7.99 ms (59.7 fps), 700 18.89→15.99 ms (**57.1/56.6 fps** vs 30.0), 800 20.89→15.88 ms (**40.0/39.9 fps** vs 30.0); `MERGEBATCH`/counts exact. Profile fast1c: classifier family `FastCore` 7.8 + `pspGeClassifyMesh` 4.2 + box helpers 8.9 + `GetMVPRef` 1.7 = **22.6 % user** (control 37.8 %; absolute 643 vs 1669 samples; 2.86 µs/call) — 4.6 pp above the 18 % target, explained by the noinline box helpers (8.9 %) and 64 B Matrix wrapper attribution (4.2 %) while frame target is exceeded. Trust-clip ceiling (`=2`): 400v0 7.475 ms, 700 15.183, 800 17.695; hashes 400 `d4350b41/9bce1a63/b2976922`, 700 `ef59003c/3833f87b/c16eef5d`, 800 `d687fdf7/6b6daa02/2fb6d380`; `MERGEPROBE clean=0 dirty=0 cull=0`; captures differ — measurement only, not default. Default rebuild `bd6c43e7…` object bytes identical to `f497f0b2…` |
| T5 | **Docs, memory-map, close.** Update `memory-map.md` (§8 decision log, §9 traps, §15.1 `PSP_CULL_FAST` default), Phase 10 page row/state, sprint result; `mkdocs build --strict`; record driver/library hashes; verify `b63` unchanged; restore lane libraries; unlock lane; leave last frame; stage only sprint scope (commit/push only if requested) | `done` | strict docs clean; hashes recorded; `git status` clean for scope; driver `b63` unchanged; lane unlocked | Docs, memory-map (§1/§4/§5/§8/§9/§15.1), Phase 10 page updated; `mkdocs build --strict` passes; driver `b63` `0fc304b3…` unchanged both lanes; Lane B library restored `f1cf817b…`, Lane A restored `60422631…`; both lanes free; working tree left uncommitted (no commit requested) |


### Task log (append-only)

- 2026-12-18 — sprint written after Sprint 140 close (`3b4d9e6ae`); all tasks `todo`; default
  `PSP_CULL_FAST=0`; driver b63 unchanged; baseline/profile references in Sprint 140 §7.
- 2026-12-18 — implementation-readiness review folded in: `PSP_THIN_NOCULL` is gated off for
  `PSP_MERGE_DRAWS=1`, so the trust-clip ceiling arm needs an explicit standard-path seam
  (`PSP_CULL_FAST=2`); `PSP_CALL_PROBE` needs `PSP_MATRIX_PROBE=1` for `cull=` and compose/mult
  measure only per-object draws; native `rlpspNativeGetMVP()` already caches `P*V` (and
  `MatrixMultiply == mat4Mul` verified), with ortho flag needed; bounds lookup is short in the
  showcase and must be measured, not assumed; double transpose (`MatrixToFloat` + `clipBuildVm`)
  and 8-corner stack copies called out; T1/T2 split control before the switch exists; switch
  semantics (`0/1/2`) and GL fallback made explicit; probe output (`CLASSHASH`/counts/µs) and
  sensitivity negative control specified.
- 2026-12-18 — T1/T2 implementation and device results: first fast prototype (inlined
  `pspGeClassifyMeshFast`, +3.5 KiB text) was 2.8 µs/call in the probe but made the frame
  **slower** (18.4/18.7 ms vs 13.1 ms) because the added text shifted `DrawMesh`/`sinf` by +0xd98
  and changed I-cache mapping; a layout control with the fast code present but old classifier
  used stayed slow (18.7 ms), proving layout, not algorithm. Restructured the fast path as a
  compact `pspGeClassifyFastCore` that replaces the legacy `pspGeClassifyMeshPV` body under
  `PSP_CULL_FAST=1`, with noinline `pspBoxMin4/Max4`, `rlpspNativeGetMVPRef` cached MVP, and a
  440-byte `.text` `pspCullLayoutPad` so total text size equals control (`1,382,096` bytes;
  `DrawMesh`/`sinf` addresses match control). Result: probe parity `a4b76078` exact, 2.855 vs
  9.936 µs/call, 400-cube checksum work 11.678 vs 13.112 ms (layout-matched), full two-run A/B
  10.01 vs 11.99 ms; `PSP_CULL_LINEAR=1` measured only 11.86 ms (−0.11 ms), so the new path is
  the real win.
- 2026-12-18 — T3/T4 device matrix: probe 17/17, scene_3d 9/9 0 px, clip 4/4 identical,
  basic_shapes 284/batch_check 613 identical, blend/light2d PASS, checksums 400/700/800 exact;
  `PSP_CULL_FAST=2` ceiling 7.475/15.183/17.695 ms with moved hashes/captures recorded as
  measurement-only; profile classifier family 22.6 % user (control 37.8 %) — above the 18 %
  target, explained by noinline box helpers (8.9 %) and wrapper attribution (4.2 %); frame
  targets exceeded (400 ≤13/stretch ≤12, 700 59→57 fps, 800 40 fps). Adopted `PSP_CULL_FAST=1`
  default (`src/Makefile`); default archive object bytes identical to `=1`. Lane A 32 MB probe
  ran clean (`CLASSHASH` identical, 4.364 µs/call, RAM free 782,336 B). T5 docs updated; no
  commit/push requested.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| 400-cube `psp_showcase` work | goal ≤13.0 ms (≥14 % cut from 15.15 ms); stretch ≤12.0 ms; adopt only on repeatable two-run A/B ≥0.5 ms/≥5 % with class/pixel parity | control 11.988/11.985 → fast **10.013/10.069 ms** (−16.3 %); checksum build 13.112→11.678; VSYNC=1 work 11.57→7.99 ms (59.7 fps) | `[measured: device]` |
| classifier share (profile) | ≤18 % user total or explained | **22.6 %** user (`FastCore` 7.8 + `pspGeClassifyMesh` 4.2 + boxes 8.9 + `GetMVPRef` 1.7), vs control 37.8 %; absolute samples 643 vs 1669; 2.86 vs 9.94 µs/call; missed by 4.6 pp because noinline box helpers/wrapper split | `[measured: device]` |
| isolated classifier | ≥2× lower µs/call than measured control | probe all 9.94→**2.86**, clean 10.28→**4.52**, dirty 9.16→3.21, cull 9.93→2.65 µs/call; `CALLPROBE cull=` 14.8→7.1 µs | `[measured: device]` |
| 700/800 cubes | no work/avg regression; 700 ≥30 fps floor | VSYNC=0 work 700 21.39→**16.05 ms**, 800 23.39→**17.45 ms**; VSYNC=1 700 avg 33.35→17.51/17.67 ms (57.1/56.6 fps), 800 33.35→25.01 ms (40.0 fps) | `[measured: device]` |
| frame time | VSYNC=1 400 stays 59.9 fps class; 700/800 recorded | 400 avg 16.75/59.7 fps (work 7.99 vs 11.57); 700 ~57 fps; 800 40 fps | `[measured: device]` |
| memory | BSS delta ≤1 KiB; no per-frame alloc; `REGRESS` unchanged | no BSS delta (`.text` pad only); `REGRESS alloc=0.3/frame`, `df=76.6/frame`, static sites identical | `[measured: device]` |
| VRAM | 0 delta | unchanged boot ledger | `[measured: device]` |
| GE waits | 0 added | driver unchanged; same submit/wait pattern | `[practice]` |
| driver | unchanged `b63` `0fc304b3…`; no new symbol | `--check` content `0fc304b3…` on both lanes; driver untouched | `[measured: device]` |
| pixels / gates | class parity 0 mismatches; scene/clip 0 diff; checksums 400/800 exact; trust-clip arm opt-in only | probe hash exact; scene 9/9 0 px; clip 4/4 identical; 284/613 identical; checksums exact; `=2` hashes/captures recorded separately | `[measured: device]` |

## 7. Measurements

Protocol: Lane B PSP Street 333/166 MHz, driver b63, lane locked, reset between sessions,
same-session control → change → control, two runs per point; captures only after `DONE`. Control
build `PSP_CULL_FAST=0` (legacy classifier), change `PSP_CULL_FAST=1`; both libraries built from
the same source; text size matched (`1,382,096` bytes) so `DrawMesh`/`sinf` addresses are identical.

### 7a. Build and driver identity

| item | value |
|---|---|
| driver (both lanes) | pspgu `b63`, content hash `0fc304b3…`, unchanged; no rebuild |
| Lane B control `PSP_CULL_FAST=0` | `/tmp/p10s59/libB-control3.a`, sha256 `797f3d62a48f825f2aac9f1ce8b7e3811f9c7f688e322bfcc7349acd3c68d757` |
| Lane B fast `PSP_CULL_FAST=1` | `/tmp/p10s59/libB-fast1c.a`, sha256 `f497f0b27ab1c7fc7d4027775fccfe5af335449ab0486956a527cf08bc6bb71d` |
| Lane B default rebuild (`PSP_CULL_FAST ?= 1`) | `/tmp/p10s59/libB-default.a`, sha256 `bd6c43e78617a6dd02870c99bbf2b3bb500bbc1e0dd98efb2696fbfc82a91c16`; object bytes identical to `=1` |
| Lane A fast `=1` | `/tmp/p10s59/libA-fast1c.a`, sha256 `0c8125d9741b07c1f83ad40b53e8c232d852d8add885751cdf44ea182214e540` |
| Lane B trust-clip `=2` | `/tmp/p10s59/libB-fast2.a`, sha256 `2efc68fba19000ee6713ad2bce02621b81363e8848a401005258501183c6c59a` |
| Lane B linear arm `PSP_CULL_LINEAR=1` | `/tmp/p10s59/libB-linear.a`, sha256 `a090f9bccad366544507a71f1b0f0459c5b06f25ee686412aafe41aade8037cc` |
| evidence | `/home/psp/evidence/p10s59/{T1,ab,gates}` |

### 7b. `psp_showcase` A/B (two runs per point, `SPLIT` work in ms)

VSYNC=0, `FRAMES=100`:

| cubes | control work r1/r2 | fast work r1/r2 | Δ work | control fps | fast fps | `MERGEBATCH` (fast) |
|---|---|---|---|---|---|---|
| 400 | 11.988 / 11.985 | 10.013 / 10.069 | −1.95 ms (−16.3 %) | 82.8 | 99.0 / 98.5 | 200 batches, 37158 inst, 0 fb |
| 700 | 21.389 / 21.394 | 16.051 / 16.049 | −5.34 ms (−25.0 %) | 46.6 | 62.0 | 200 batches, 52970 inst, 0 fb |
| 800 | 23.389 / 23.386 | 17.447 / 17.460 | −5.94 ms (−25.4 %) | 42.6 | 57.0 | 200 batches, 57857 inst, 0 fb |

VSYNC=1, `FRAMES=200`:

| cubes | control work | fast work | control avg / fps | fast avg / fps |
|---|---|---|---|---|
| 400 | 11.570 / 11.581 | 7.990 / 7.987 | 16.754 / 59.7 | 16.753 / 59.7 |
| 700 | 18.890 / 18.895 | 16.018 / 15.962 | 33.354 / 30.0 | 17.505 / 57.1; 17.672 / 56.6 |
| 800 | 20.888 / 20.893 | 15.847 / 15.904 | 33.355 / 30.0 | 25.014 / 40.0; 25.091 / 39.9 |

Checksum `CHECKSUM=1 FRAMES=241 VSYNC=0` (control3/fast1c): 400
`c548ce27 / 2e7b0b17 / ba894810`, 700 `2d3f1de2 / 4e498809 / e46549f6`, 800
`d4aab169 / baf36316 / 7c095832` — identical to each other and the recorded references;
`MERGEPROBE` at 400 `runs=482 instances=90159 clean=90159 dirty=241 cull=6241` identical; final
400 captures byte-identical; work checksum build 13.112→11.678 ms.

### 7c. Probe, classifier microbench and profile

`psp-tests/classifier_probe` (4096 deterministic transforms + 64 ortho):

| arm | `CLASSHASH` | clean/dirty/cull | ortho2 | all µs | clean µs | dirty µs | cull µs |
|---|---|---|---|---|---|---|---|
| control (`=0`) | `a4b76078` | 481 / 66 / 3549 | 64/64 | 9.936 | 10.281 | 9.157 | 9.934 |
| fast (`=1`) | `a4b76078` | 481 / 66 / 3549 | 64/64 | **2.855** | **4.519** | 3.212 | **2.650** |

`CULLBENCH=1` control: `us=10.264 acc=20000` (includes app transform build). `CALLPROBE`
(`PSP_MATRIX_PROBE=1 PSP_CALL_PROBE=1`, 400 cubes): control `drawmesh=24.1 us cull=14.8 us`,
fast `drawmesh=16.4 us cull=7.1-7.2 us` (timer overhead included). `PSP_CULL_LINEAR=1` arm:
400v0 work 11.859/11.875 ms, hashes/counts identical (≤0.11 ms win; not adopted).

Studio profile fast1c (400 cubes, 1 kHz × 5 s): samples 4863, user 2843, kernel 2020, unknown 0;
classifier family `pspGeClassifyFastCore` 7.8 %, `pspGeClassifyMesh` 4.2 %, `pspBoxMin4` 5.0 %,
`pspBoxMax4` 3.9 %, `rlpspNativeGetMVPRef` 1.7 % = **22.6 % user** (control profile 37.8 %:
PV 893 + TransformPoints 372 + Mat4Mul 177 + classify 137 + getters 90 = 1669 samples vs 643
absolute; 2.86 µs/call). `rlpspMergeFlush` 9.7 %, MatrixMultiply 9.8 %, trig ~21 %.

### 7d. Trust-clip ceiling arm (`PSP_CULL_FAST=2`, measurement only)

`pspClass = 1` in the standard `PSP_MERGE_DRAWS == 1` branch; no classification/cull (analogue of
`PSP_THIN_NOCULL=1`, which is compiled out when merge is on). VSYNC=0 one run: 400 7.475 ms,
700 15.183, 800 17.695 (800 slightly worse than fast1 17.45 due to no culling). Checksum hashes:
400 `d4350b41 / 9bce1a63 / b2976922`; 700 `ef59003c / 3833f87b / c16eef5d`; 800
`d687fdf7 / 6b6daa02 / 2fb6d380`; `MERGEPROBE clean=0 dirty=0 cull=0`, instances 96641/168459/
192559; captures differ. Kept opt-in, never default.

### 7e. Gates and Lane A

Fast arm: `drawmesh_batch_probe` 17/17 PASS `batches=52 instances=80 fallbacks=8`; `scene_3d`
9/9 0 px vs `fin_scene_*`; `clip_probe` edges 150/4095/5000/12000 byte-identical to Sprint 140
captures (nonblack 1681/233/189/80); `basic_shapes` 284 and `batch_check` 613 byte-identical;
`blend_gate`/`light2d_probe` PASS; `REGRESS` unchanged. Lane A (PSP-1000 32 MB, 222/111 MHz)
`classifier_probe` fast: `CLASSHASH a4b76078` exact, all 4.364 / clean 6.829 / dirty 4.833 /
cull 4.069 µs, DONE, RAM free 782,336 B; Lane A library restored `60422631…`.

### 7f. Layout finding (why the first prototype was rejected)

The initial fast prototype (`pspGeClassifyMeshFast` inlined, +3.5 KiB text) measured 2.8 µs/call
in the probe but **18.4-18.7 ms** in the frame (control 13.1 ms). A layout control keeping the
fast code present while routing to the old classifier stayed at 18.7 ms, proving instruction
layout/cache conflict: adding text shifted `DrawMesh`/`sinf` by +0xd98 and `main`'s hot loop
conflicted in I-cache. Final implementation replaces the legacy `pspGeClassifyMeshPV` body under
`PSP_CULL_FAST=1`, uses compact noinline box helpers, and pads the `.text` region to exactly the
control size (`pspCullLayoutPad[440]`, total text 1,382,096 bytes; `DrawMesh`/`sinf` addresses
match control), restoring the win. The pad is a layout-sensitive constant to re-check if the
classifier region changes (recorded in memory-map §9).

## 8. Exit criteria

- [x] The new classifier path returns the identical 0/1/2 class on the deterministic classifier
      probe (`CLASSHASH a4b76078`, totals 481/66/3549, ortho 64/64) and all gates; `clean`/`dirty`/
      `cull` counters match control.
- [x] Isolated classifier µs/call is ~3.5× lower (9.94→2.86 all, 10.28→4.52 clean); profile
      classifier family is 22.6 % user vs 37.8 % control (absolute samples 643 vs 1669) — above
      the 18 % target and explained by noinline box helpers (8.9 %) plus wrapper attribution (4.2 %),
      while the frame target is exceeded.
- [x] Same-session 400-cube work is 10.01 ms (≤13.0 goal, ≤12.0 stretch); 700/800 improve 25 % and
      hold 57/40 fps at VSYNC=1; `PSP_CULL_FAST=1` adopted as default; trust-clip `=2` ceiling
      recorded and kept opt-in.
- [x] `PSP_CULL_FAST=0` matches Sprint 140 control (hashes/captures/counts); `=1` keeps scene_3d
      9/9, clip_probe 4/4, 284/613, blend/light2d and 400/700/800 checksum parity; trust-clip arm
      hashes/captures recorded separately.
- [x] No driver change (`b63` verified both lanes), no new public API, no per-frame allocation,
      BSS delta 0, 0 VRAM, 0 added GE waits, Lane A 32 MB probe clean, lane unlocked, docs strict
      clean, memory-map/phase/sprint updated; source changes staged only if commit requested (left
      uncommitted for review).

## 9. Result

**Sprint 141 closed 2026-12-18. `PSP_CULL_FAST=1` is the new default for the per-instance
classifier; driver `b63` unchanged.**

What landed:

- `src/platforms/rlpsp_mesh.c/.h`: `pspGeClassifyFastCore` (cached native `P*V` via new
  `rlpspNativeGetMVPRef` + perspective flag, direct raymath-memory `pv * transform` product, exact
  linear-form AABB clean/cull tests with noinline `pspBoxMin4/Max4`), replacing the legacy
  `pspGeClassifyMeshPV` body under `PSP_CULL_FAST=1`; compact core region padded to control text
  size (`pspCullLayoutPad[440]`) for address/cache parity; `PSP_CULL_FAST` switch in `src/Makefile`
  (`0` control, `1` fast exact, `2` measurement-only trust-GE-clip).
- `src/platforms/rl_native_math.c/.h`: `rlpspNativeGetMVPRef()` pointer cache (+ perspective flag)
  and `mvpValid` invalidation on `rlpspNativeSetMatrix`.
- `src/rmodels.c`: `PSP_CULL_FAST=2` measurement seam (skip classification in standard merge path).
- `psp-tests/classifier_probe/`: deterministic parity/hash + all/clean/dirty/cull timing probe.
- Docs: memory map, Phase 10 page, sprint links and this record.

Outcome: 400-cube standard showcase work **11.99 → 10.01 ms (−16.4 %)** at VSYNC=0 (fps 82.8 →
99.0), 700 **21.39 → 16.05 ms (−25.0 %)**, 800 **23.39 → 17.45 ms (−25.4 %)**; VSYNC=1 700 rises
from 30.0 fps to **57.1/56.6 fps** (work 18.89→15.99 ms) and 800 from 30.0 to **40.0 fps** (work
20.89→15.88 ms), while 400 stays at 59.7 fps with work 11.57→7.99 ms. Probe parity is exact
(`CLASSHASH a4b76078`), isolated classifier 9.94→2.86 µs/call, `CALLPROBE cull=` 14.8→7.1 µs;
profile classifier family 37.8→22.6 % user (absolute 1669→643 samples; target ≤18 % missed by
4.6 pp due to noinline box-helper + wrapper attribution, explained). All gates are byte-identical
(scene_3d 9/9, clip 4/4, 284/613, blend/light2d, probe 17/17, checksums 400/700/800). The
measurement-only trust-clip arm (`=2`) reaches 7.475/15.183/17.695 ms at 400/700/800 with moved
hashes/captures and stays opt-in. The initial +3.5 KiB prototype exposed the I-cache layout trap:
extra text shifted `DrawMesh`/`sinf` and cost ~5.6 ms; the final compact region matches the
control text size and restores the win. Lane A 32 MB probe passes (`CLASSHASH` identical, 4.36
µs/call). Working tree left uncommitted (no commit requested).

## 10. Follow-ups

- **Box helper inlining / classifier further shrink (18 % target).** `pspBoxMin4/Max4` now account
  for 8.9 % of user samples as noinline calls; a compact loop/VFPU linear-form evaluator could
  recover that without growing the region past control (which would need the layout pad re-tuned),
  and a pointer-based caller entry could remove the 4.2 % ABI-copy attribution.
- **Layout pad fragility.** `pspCullLayoutPad[440]` compensates the compact fast region to the
  legacy text size; if the classifier region changes, re-check total `.text` size and
  `DrawMesh`/`sinf` addresses (or adopt a principled function-alignment/linker approach).
- **Driver `b64` white-colour cache trap.** Library-side `pspGeWhiteColorGuard()` remains the
  workaround until Phase 15's `b64` initializes `appliedColor` to GU's reset colour or always
  applies the first draw.
- **App-side transform/trig residual.** Profile fast1c: `__ieee754_rem_pio2f` 10.0 %,
  `MatrixMultiply` 9.8 %, trig ~12 %; after the classifier these are the largest renderer-side
  shares; plan a separate narrow VFPU `MatrixMultiply`/sincos sprint or showcase `TRIG_VFPU` A/B.
- **Trust-GE-clip arm.** `PSP_CULL_FAST=2` remains measurement-only (skips culling too; moves
  guard-band hashes/captures); a future cull-only/guard-band decision needs explicit pixel policy.
- **700 frame-120 11 px composition delta.** Unchanged from Sprint 140; re-check if matrix
  composition is touched.
