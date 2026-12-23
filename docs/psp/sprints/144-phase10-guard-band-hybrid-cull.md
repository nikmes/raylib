# Sprint 144 (P10-S60) — Guard-band hybrid cull, classifier shrink and code layout

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S60 |
| Branch / base commit | `master` @ `ea2b90dcc` (docs/samples housekeeping; `src/`, `tools/` and probes identical to `4452aad3e`); driver pspgu `b63` (content hash `0fc304b3…`), unchanged; defaults `PSP_MERGE_GE=1`, `PSP_MERGE_DRAWS=1`, `PSP_CULL_FAST=1`, `PSP_THIN_DRAW=1`, `RLPSP_NATIVE=1` |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild per switch arm; record `libraylib.a` sha256 per lane |
| Tasks | 7/7 done |
| Status | **Done** — 2026-12-23 |

## 0. Handover

**Situation.** Sprint 140/141 moved the standard `DrawMesh`/`DrawModel` path to
the GE-transform batch and cut the per-instance classifier from 9.94 to
2.86 µs/call. Current default Lane B numbers: 400 cubes 10.01–10.07 ms work
(VSYNC=0), 700 cubes 16.05 ms work VSYNC=0 / 57.1 fps VSYNC=1 (15.99 ms work),
800 cubes 17.45 ms work VSYNC=0 / 40.0 fps VSYNC=1; the instanced fast batch
holds 700 cubes at 59.94 fps (15.45 ms). The residual profile is classifier
family **22.6 % of user samples** (`pspGeClassifyFastCore` 7.8 %,
`pspBoxMin4/Max4` noinline 8.9 %, `pspGeClassifyMesh` wrapper 4.2 %,
`rlpspNativeGetMVPRef` 1.7 %). The trust-GE-clip arm (`PSP_CULL_FAST=2`) reads
**15.18 ms at 700 cubes VSYNC=0** but skips classification and culling, so it
moves guard-band pixels/hashes and zeroes the class counters. A +3.5 KiB code
prototype in Sprint 141 shifted hot functions and cost ~5.6 ms despite a faster
classifier; `pspCullLayoutPad[440]` currently pads the compact fast region to
control `.text` size (`1,382,096` B) and keeps `DrawMesh`/`sinf` addresses equal.

**What `=1` already does.** `pspGeClassifyFastCore` returns `0` = wholly outside
one NDC clip plane (cull), `1` = whole AABB inside the guard band (clean: the
GE may transform and clip it; the merge path uses this to build a
`pspguDrawBakedBatch` run), `2` = dirty (per-object software-clip path). So `=1`
already trusts the GE for proven-clean instances; it pays the full 6 cull +
7 clean box evaluations on every instance. This sprint adds a **cheaper
conservative pre-accept** before that exact evaluation (accept as clean without
the full test; fall through to the existing exact core for everything else),
shrinks the classifier, and replaces the fragile layout pad with a measured
rule.

**Implementation seams / traps already in the tree (fix in T1 before adding `=3`):**

- `src/rmodels.c:1499` currently reads
  `#if ... (PSP_CULL_FAST >= 2) ...` and sets `pspClass = 1` to skip all
  classification. That is the measurement-only `=2` seam. A new `=3` arm would
  be swallowed by `>= 2` and silently take the wrong path. Narrow that guard to
  `PSP_CULL_FAST == 2` (or split `== 2` / `== 3` explicitly) before adding `=3`.
- `src/platforms/rlpsp_mesh.c` compiles the fast core under
  `PSP_CULL_FAST == 1 && RLPSP_NATIVE` (around the legacy `pspGeClassifyMeshPV`
  block, the fast core, `pspCullLayoutPad[440]` and `pspGeClassifyMesh`). All
  those guards must treat `=3` as fast-exact too (e.g. a helper macro), or `=3`
  silently falls back to the legacy classifier and loses the shrink win.
- `pspGeClassifyFastCore` culls first when bounds came from an uploaded mesh
  (`fromUpload != 0`), but skips the cull for lazily computed merge bounds
  (`pspMergeBoundsFor`, `fromUpload == 0`). Keep that distinction: a pre-accept
  must only return a class the exact core would also return for the same
  `fromUpload` path.
- `PSP_CULL_FAST=3` with `RLPSP_NATIVE` unset or `PSP_MERGE_DRAWS=0` must fall
  back to the existing exact/legacy behavior; never compile a hybrid-only path
  that assumes merge is enabled.
- Guard-band constants (`src/platforms/rlpsp_mesh.c:377-385`):
  `PSP_MERGE_CLEAN_XY 7.9f`, `PSP_MERGE_CLEAN_NEAR 0.001f`,
  `PSP_MERGE_CLEAN_FAR 0.00001f`; the driver clips at `PSPGU_CLIP_XY 8.0f`
  (`tools/pspgu/gl_draw.c:445`), while the GE's own guard band is GU 4096
  (`NDC |x| ≈ 8.53`, `|y| ≈ 15.0` on a 480-wide viewport,
  `docs/psp/memory-map.md` §9). Do not widen any margin in this sprint.

**Read before acting**, in this order:

1. [Sprint 141](141-phase10-per-instance-classifier.md) §7/§9/§10 — fast
   classifier, `CLASSHASH a4b76078`, trust-clip ceiling, layout trap, follow-ups.
2. [Sprint 140](140-phase10-drawmesh-standard-path.md) — standard merge batch,
   `PspMergeRun`, `pspguDrawBakedBatch`, hashes and gates.
3. [Sprint 127 §6e](127-phase10-thin-instanced-path.md) — guard-band contract
   (`PSP_INSTANCED_EXACT=0`), frame hashes 400/700/800, M3D comparison.
4. `src/platforms/rlpsp_mesh.c/.h` — `pspBoxMin4/Max4`, legacy
   `pspGeClassifyMeshPV`, `pspGeClassifyFastCore`, `pspGeClassifyMesh`,
   `pspCullLayoutPad[440]`, `pspGeSphereClassify`, `pspMergeRun` /
   `rlpspMergeFlush`, `pspMergeGeBatch`; `src/platforms/rl_native_math.*`
   (`rlpspNativeGetMVPRef`); `src/platforms/rl_native.c`; `src/rmodels.c`
   (`DrawMesh` classification/merge branch around line 1499);
   `tools/pspgu/gl_draw.c` (baked batch helpers; read-only, no driver change);
   `psp-tests/classifier_probe/`, `psp-tests/drawmesh_batch_probe/`,
   `psp-tests/scene_3d`, `psp-tests/clip_probe`.
5. `docs/psp/memory-map.md` §9/§10.1 (GE/float24/guard-band/clip rules, layout
   trap, VFPU thread context) and `psp-tests/samples/psp/psp_showcase/main.c`.

**First action.** Run T0 baseline on Lane B: verify driver `b63`
(`./tools/pspgu-build.sh --check` → content `0fc304b3…`), build current default
library, record `libraylib.a` sha256, `.text` size (baseline `1,382,096` B) and
anchor addresses (`DrawMesh`, `sinf`, `main`, `pspGeClassifyFastCore`,
`pspBoxMin4`, `pspBoxMax4`), confirm `pspCullLayoutPad[440]`, run `psp_showcase`
400/700/800 VSYNC=0 and VSYNC=1, `scene_3d`, `clip_probe`, `classifier_probe`,
`drawmesh_batch_probe`; archive hashes/captures/`CLASSHASH` before editing.

**Hard rules.**

- **Driver `b63` unchanged.** Do not touch `tools/pspgu/` driver submission or
  reserve `b64` (Phase 15 P15-S1 owns it). Weak-symbol fallbacks to existing
  merged/per-object paths are mandatory if a helper is unavailable.
- **Pixel contract.** The standard path's current references must stay exact:
  400 `c548ce27/2e7b0b17/ba894810`, 800 `d4aab169/baf36316/7c095832`, 700
  `2d3f1de2/4e498809/e46549f6` (the recorded 11 px frame-120 composition delta
  from Sprint 140 is the accepted baseline; do not introduce a new delta).
  `scene_3d` 9/9, `clip_probe` edges 150/4095/5000/12000, `basic_shapes` 284,
  `batch_check` captures, `classifier_probe` `CLASSHASH a4b76078 clean=481
  dirty=66 cull=3549 ortho2=64/64` must remain identical unless an explicit
  adoption decision records a justified change.
- **Hybrid safety contract (hard).** The hybrid pre-accept evaluates the same
  guard-band clean inequalities as the exact core (`w > 0`, `7.9*w ± x/y`,
  `0.001` near, `1e-5` far) and returns clean (class `1`) as soon as they hold;
  otherwise it runs the exact cull test and returns `0`/`2` unchanged. Its
  accepted set is therefore exactly the exact core's guard-band clean set: no
  dirty object can be accepted. Objects wholly outside the screen but inside the
  guard band move from exact cull (`0`) to clean (`1`) — pixel-safe because the
  GE clips everything inside the guard band to zero pixels — so the dirty set
  and `rlpspClassDirty` must be identical to `=1`, `clean + cull` is constant,
  and any clean/cull movement is only that guard-band `0→1` and is quantified in
  the evidence. `rlpspCulling == 0` and non-perspective/ortho cases must return
  `2` exactly as today. The margin derivation (7.9 XY / 0.001 near / 1e-5 far,
  `w > 0`) goes in the task log.
- **Code layout is a measured resource.** Record `.text` size and anchor
  addresses for every arm; do not grow hot regions blindly. Replace or justify
  `pspCullLayoutPad[440]` only with measured evidence; keep each arm's `.text`
  within the control layout budget or record the address/layout delta and a
  control → change → control measurement.
- **Switches and control.** Keep `PSP_CULL_FAST=0` (control), `=1` (current
  exact fast), `=2` (measurement-only trust clip) and add the hybrid as a
  documented arm `PSP_CULL_FAST=3` (default only in T5 after gates and
  measurements). `=2` must remain exactly its current skip-classification
  behavior. `=3` must reuse the same classifier and merge/GE-batch submission
  path as `=1` (a class-1 return, not a second enqueue path).
- **Lane discipline & scope.** Check → lock → work → unlock; Lane B primary,
  Lane A 32 MB boot check; evidence `/home/psp/evidence/p10s60/`. Do not touch
  audio, asset pipeline, 2D/lighting, or `psp_raymath` (P11-S15).
- **Harness rule.** No ad-hoc timing without a build hash; use control →
  change → control, same lane/clocks; note build-layout spread.

**Do not touch.** `tools/pspgu/*` (driver `b63`), public `raylib.h` API,
unrelated sample WIP, `examples/plants/` (untracked assets), Phase 13/15 docs,
or the Sprint 141 evidence/archives.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check            # driver b63 content hash 0fc304b3..., no rebuild

# current default library (PSP_MERGE_GE=1, PSP_MERGE_DRAWS=1, PSP_CULL_FAST=1)
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p10s60/build_default.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"    # or: ./tools/psp-lane.sh --lane b install

# per-arm libraries: rebuild src with PSP_CULL_FAST=0 / 1 / 2 / 3, copy each archive aside
# (e.g. /tmp/p10s60/libB-cull0.a ... libB-cull3.a) and install the arm under test

# probes (rebuild after each library arm change)
make -C psp-tests/classifier_probe clean
make -C psp-tests/classifier_probe NATIVE=1 PSP_CULL_FAST=<arm>   # 0/1/3
make -C psp-tests/drawmesh_batch_probe clean
make -C psp-tests/drawmesh_batch_probe NATIVE=1
make -C psp-tests/clip_probe MESH3D=1 EDGE=150                    # repeat EDGE=4095/5000/12000
# psp-tests/scene_3d, basic_shapes, batch_check, blend_gate, light2d_probe: as in their Makefiles

# showcase arms (repeat for ROWS=20/35/40 -> 400/700/800 cubes)
make -C psp-tests/samples/psp/psp_showcase clean
make -C psp-tests/samples/psp/psp_showcase NATIVE=1 VSYNC=0 FRAMES=100 COLS=20 ROWS=20
make -C psp-tests/samples/psp/psp_showcase NATIVE=1 VSYNC=1 FRAMES=200 COLS=20 ROWS=35
make -C psp-tests/samples/psp/psp_showcase NATIVE=1 VSYNC=0 FRAMES=241 CHECKSUM=1 COLS=20 ROWS=20
# instanced parity arm: add PSP_INSTANCED=1 to the showcase build

./tools/psp-lane.sh --lane b lock --purpose "P10-S60 guard-band hybrid cull"
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** §8, with evidence in each task row. Run device work under the lane
lock and with user approval before touching the console; capture only after
`DONE`.

## 1. Objective

Make the standard `DrawMesh`/`DrawModel` 3D path approach the trust-GE-clip
ceiling while keeping exact pixel/hash parity and the exact classifier's class
counters/decisions: add a cheaper conservative clean pre-accept (safe set =
subset of exact class 1; fall through to `pspGeClassifyFastCore` otherwise),
shrink the exact classifier's box/wrapper overhead, and adopt a principled,
measured code-layout policy. Target: standard 700 cubes reaches the 60 fps
panel budget (VSYNC=1 avg ≤16.75 ms, ~59.9 fps; `=2` ceiling is 15.18 ms
VSYNC=0) or records the exact remaining gap, with 400/700/800 gates exact,
isolated classifier ≤2.0 µs/call and classifier family share ≤18 % of user,
and no driver change.

## 2. Why now

Sprint 141 named the classifier residual and the trust-clip arm as the next
3D levers; the standard path is now at 400-cube parity with M3D (~10 ms) but
still 57 fps at 700 cubes while the instanced arm holds 60 fps. A pixel-safe
hybrid closes that gap without changing the API, driver, or scene authoring,
and the layout finding is a cross-workload hazard that must be turned into a
repeatable rule before further renderer micro-optimization.

## 3. Scope

**In:** `src/platforms/rlpsp_mesh.c/.h` (classifier, hybrid pre-accept,
merge eligibility/flush), `src/platforms/rl_native_math.*` (MVP/classifier
input caching only), `src/platforms/rl_native.c` if native matrix/state hooks
need exposure, small PSP-guarded plumbing in `src/rmodels.c` (the
`PSP_CULL_FAST` seam and pointer-entry call site), build switches in
`src/Makefile`, probes/tests, docs/results.

**Out:** driver `tools/pspgu/*` changes (b63 fixed), `PSP_MERGE_GE` architecture
rewrite, instanced API removal, VFPU trig/raymath work (P11-S15), 2D/light/
texture/asset work, changing clip planes/near-plane policy or widening
`PSP_MERGE_CLEAN_*`, changing public `raylib.h` API, adding new public API.

## 4. Preconditions

- [ ] Lane A/B free; `./tools/pspgu-build.sh --check` reports `b63` content
      `0fc304b3…`; baseline `libraylib.a` hash, `.text` size (1,382,096 B) and
      anchor addresses recorded; gates/hashes/captures archived (§7).
- [ ] `classifier_probe` and `drawmesh_batch_probe` build and run on Lane B;
      current `classifier_probe` gives `CLASSHASH a4b76078 clean=481 dirty=66
      cull=3549 ortho2=64/64`.
- [ ] Driver `b63` exported symbols verified (`pspguDrawBakedBatch` etc.);
      no driver rebuild needed.
- [ ] Current `PSP_MERGE_GE=1` / `PSP_MERGE_DRAWS=1` / `PSP_CULL_FAST=1` /
      `PSP_THIN_DRAW=1` / `RLPSP_NATIVE=1` default controls archived, plus the
      recorded `=2` trust-clip ceiling reference (Sprint 141 §7d).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, anchors and layout audit.** Done. Baseline archive `/tmp/p10s60/libB-baseline.a` `f566e47f…`; `.text` 1,720,149 B (archive total), anchors `DrawMesh` 0x4376c, `pspGeClassifyFastCore` 0x56c, `pspBoxMin4/Max4` 0x404/0x4b8, `pspCullLayoutPad[440]` 0x5290; baseline `=0` probe re-verified (`CLASSHASH a4b76078`). | `done` | baseline tables + anchors archived; no code change | `/home/psp/evidence/p10s60/`, Sprint 141 §7 baseline |
| T1 | **Guard-band hybrid classifier (`PSP_CULL_FAST=3`).** Implemented as a visible-frustum interior pre-accept (`1.0*w` xy, exact near/far margins, then exact cull+guard-band clean fallback); seam `rmodels.c` narrowed to `== 2`; fast guards accept `1`/`3`; probe `CLASSEDGE` boundary block added. First 7.9-wide clean-first variant rejected (+12k off-screen cubes, +1.25 ms at 700). | `done` | `=0`/`=1`/`=3` probe `CLASSHASH a4b76078 clean=481 dirty=66 cull=3549 ortho2=64/64`, `CLASSEDGE d9c48ef6 clean=3 dirty=3 cull=60 n=66`; checksums 400/700/800 exact both arms; scene 9/9, clip 4/4, 284/613, blend/light2d PASS, drawbatch 17/17 both arms; `=3` measured vs `=1`/`=2`; default decision keep `=1` | `/home/psp/evidence/p10s60/` logs and `.raw` captures |
| T2 | **Classifier shrink.** Implemented `pspGeClassifyMeshRef` pointer entry used by `DrawMesh`/probe; kept by-value wrapper. Full `pspBoxMin4/Max4` inline (+1,496 B `.text`) rejected on layout budget; VFPU transform multiply measured 3.203 µs/call vs 2.452 and rejected. Isolated classifier `=1` 2.452 µs/call vs 2.855 in Sprint 141; ≤2.0 target missed and recorded; per-class clean `=3` 3.662 vs `=1` 4.097. | `done` | `CLASSHASH a4b76078` exact; isolated classifier improved to 2.452 µs; no pixel/class change; pointer entry verified in `DrawMesh` | `/home/psp/evidence/p10s60/probe_final_c1.log`, `probe_final_c3.log`, `probe_vfpu1.log` |
| T3 | **Principled code-layout policy.** Measured baseline → `=1` (+36 B `.text`, 1,720,185 B) and `=3` (+408 B, 1,720,557 B); `DrawMesh` 0x4376c and `pspGeClassifyFastCore` 0x56c unchanged; pad `pspCullLayoutPad[440]` retained at 0x52ec (`=1`) / 0x5460 (`=3`). Policy: record archive `.text` and anchor addresses per classifier arm; do not grow the fast region without a layout-matched measurement; keep the pad unless a measured alternative proves stable across control → change → control. | `done` | layout arms measured with text size/anchors; adopted policy has 0 hash/pixel change; pad retained with evidence and re-check rule | local `psp-size`/`psp-nm` table; evidence logs |
| T4 | **Standard vs instanced parity check.** Standard `=1` VSYNC=0 work 9.17 / 13.79 / 15.17 ms (400/700/800); instanced `PSP_INSTANCED=1` 4.13 / 6.87 / 7.62 ms work (swap 4.34 / 3.76 / 4.00); standard `=3` 7.90 / 13.94 / 16.10 ms. Hashes/bytes exact for both; `drawmesh_batch_probe` 17/17 `batches=52 instances=80 fallbacks=8` both arms; `REGRESS` identical to Sprint 141. | `done` | standard/instanced tables + hash comparison; fallback probe 17/17 both arms; no dropped draws | `/home/psp/evidence/p10s60/{final_c1_*v0,final_c3_*v0,inst_*}.log`, `final_drawbatch_c*.log` |
| T5 | **Adoption decision and full gates.** Decision: **keep default `PSP_CULL_FAST=1`** (adoption rule ≥0.5 ms/≥3 % at 700 cubes not met; `=3` better only at 400 cubes 7.90 vs 9.17 ms v0, slower at 700/800). Lane B gates pass on both `=1` and `=3`: `basic_shapes` 284, `batch_check` 613, `scene_3d` 9/9, `clip_probe` 4/4, `classifier_probe`, `drawmesh_batch_probe` 17/17, checksums 400/700/800 exact, `blend_gate`/`light2d_probe` PASS, `REGRESS` identical; `=1` VSYNC=1 holds 59.7 fps at 400/700/800 (work 7.532/12.310/13.975). Lane A 32 MB (PSP-1000, port 11000): probe `CLASSHASH a4b76078` exact, 3.705 µs/call, RAM free 782,336 B; showcase 400-cube boot `DONE`. | `done` | all gates exact/0 diff both lanes; default decision recorded; archives hashed | `/home/psp/evidence/p10s60/` (110 files), Lane A logs `laneA_probe_c1.log`, `laneA_show_c1_400v0.log` |
| T6 | **Docs, follow-ups and close.** Updated Phase 10 page row/state, `phases/index.md`, `memory-map.md` §8/§9/§15 switch table and dated log; `mkdocs.yml` already links `P10-S60`; `mkdocs build --strict` passes; evidence archived; Lane A bridge stopped and both lanes unlocked; commit only scope paths; `examples/plants/` left untracked. | `done` | docs strict; evidence archived; lanes free | commit `090336add` + close commit; `mkdocs build --strict` |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.
- 2026-12-23 — reviewed for implementation: base commit updated to `ea2b90dcc`
  (code unchanged from `4452aad3e`); `PSP_CULL_FAST >= 2` seam trap and
  fast-core `== 1` guards documented as T1 prerequisites; hybrid safety
  contract (accepted set ⊆ exact clean set), probe boundary cases, concrete
  commands and adoption threshold added; `b64` follow-up corrected (`b64` is
  P15-S1's cooked-texture loader, white-colour fix stays library-side).
- 2026-12-23 — T1/T2 `doing`: seam fix (`rmodels.c` `== 2`, fast guards accept `3`),
  guard-band clean-first `=3` arm, `pspGeClassifyMeshRef` pointer entry and
  probe `CLASSEDGE` block implemented; `=0`/`=1`/`=3` libraries and probes
  build locally. Baseline archive `f566e47f…`, `.text` 1,720,149 B (archive
  total); `=1` `a9a43ca6…` +36 B, `=3` `917bec3d…` +48 B, `DrawMesh`/`fast core`
  addresses unchanged. Full box-helper inline tested (+1,496 B) and reverted.

- 2026-12-23 — T0–T4 `done` on Lane B: `=0/1/3` probe parity (`CLASSHASH a4b76078`,
  `CLASSEDGE d9c48ef6`); `=3` keeps exact classes/counters; checksums 400/700/800
  exact both arms; scene 9/9, clip 4/4, 284/613, blend/light2d, drawbatch 17/17
  all pass both arms; `REGRESS` identical. Keep default `=1` (700 cubes `=3`
  13.94 vs `=1` 13.79 ms v0; `=1` 59.7 fps VSYNC=1 at 400/700/800). First
  7.9 guard-band clean-first variant rejected (+12k draws, +1.25 ms); VFPU
  mat4mul rejected (3.203 µs/call); full box inline rejected (+1,496 B).
  Evidence `/home/psp/evidence/p10s60/`. T5 remains `doing` for Lane A.
- 2026-12-23 — final archive hashes: `=1` `87364898…` (1,720,185 B), `=3`
  `5cd2c6ac…` (1,720,557 B); anchors unchanged.

- 2026-12-23 — T5 Lane A `done`: PSP-1000 32 MB (port 11000, driver b63) probe
  `CLASSHASH a4b76078`, `CLASSEDGE d9c48ef6`, 3.705 µs/call, RAM free 782,336 B;
  400-cube showcase boot `MERGEPROBE clean=7432 dirty=20 cull=568`, `DONE`.
- 2026-12-23 — T6 `done`: memory-map, phase page/index and sprint docs updated;
  `mkdocs build --strict` passes; Lane A/B bridges stopped and unlocked. Sprint closed
  with default `PSP_CULL_FAST=1`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | 400/700/800 hashes and captures unchanged vs current baseline | exact both arms; scene/clip/284/613 raw identical | `[measured: device]` |
| hybrid safety | same guard-band clean set; dirty set identical to `=1` | exact classes (`a4b76078`, 481/66/3549); edge `d9c48ef6` | `[measured: device]` |
| standard 700 cubes | VSYNC=1 avg ≤16.75 ms (~59.9 fps) or record exact gap | `=1` 59.7 fps (work 12.310 ms); `=3` 59.7 fps; `=2` ceiling 14.852 ms VSYNC=0 (slower than `=1` 13.790) | `[measured: device]` |
| classifier | isolated ≤2.0 µs/call; family share ≤18 % user | 2.452 µs/call (from 2.855); ≤2.0 missed; family share not rerun | `[measured: device]` |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | baseline 1,720,149 B (archive); `=1` +36 B; `=3` +408 B; anchors unchanged; pad 440 B | `[measured: build]` |
| gates | scene_3d 9/9, clip 4/4, 284/613, probes, captures/hashes unchanged | all pass on Lane B both arms | `[measured: device]` |
| fallbacks | stripped/old-driver and non-eligible fallback paths pass | `drawmesh_batch_probe` 17/17 both arms | `[measured: device]` |

## 7. Measurements

Protocol: Lane B PSP Street 333/166 MHz, driver pspgu `b63` (`0fc304b3…`), lane locked,
reset between sessions, same-session arms; captures only after `DONE`. Evidence directory
`/home/psp/evidence/p10s60/`.

### 7a. Libraries and layout

| arm | archive sha256 | `.text` total | anchor notes |
|---|---|---|---|
| baseline (pre-change) | `f566e47f…` | 1,720,149 B | `DrawMesh` 0x4376c, fast core 0x56c, pad 0x5290 |
| `=1` final | `87364898…` | 1,720,185 B (+36) | anchors unchanged; pad 0x52ec |
| `=3` final | `5cd2c6ac…` | 1,720,557 B (+408) | anchors unchanged; pad 0x5460 |
| `=2` ceiling | `abd6d9d5…` | — | seam `== 2` |

### 7b. `psp_showcase` A/B (work in ms, SPLIT)

VSYNC=0, `FRAMES=100`:

| cubes | `=1` work r1/r2 | `=3` work r1/r2 | `=2` ceiling work |
|---|---|---|---|
| 400 | 9.165 / 9.170 | **7.896 / 7.898** | — |
| 700 | 13.790 / 13.792 | 13.949 / 13.960 | 14.852 |
| 800 | 15.175 / 15.174 | 16.100 / 16.114 | — |

VSYNC=1, `FRAMES=200` (averages ~16.75 ms for 59.7 fps):

| cubes | `=1` work / fps | `=3` work / fps |
|---|---|---|
| 400 | 7.532 / 59.7 | 6.872 / 59.7 |
| 700 | 12.310 / 59.7 | 12.376 / 59.7 |
| 800 | 13.975 / 59.7 | 15.922 / 56.9 |

Checksum (`CHECKSUM=1 FRAMES=241 VSYNC=0`), both arms identical: 400
`c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800
`d4aab169/baf36316/7c095832`.

Standard vs instanced reference (VSYNC=0, `=1` library, instanced `PSP_INSTANCED=1`):

| cubes | standard `=1` work | instanced work (swap) |
|---|---|---|
| 400 | 9.165 | 4.126 (4.339) |
| 700 | 13.790 | 6.866 (3.758) |
| 800 | 15.175 | 7.621 (4.003) |

### 7c. Probe and class counters

| arm | `CLASSHASH` | clean/dirty/cull | ortho2 | `CLASSEDGE` | all µs | clean µs |
|---|---|---|---|---|---|---|
| `=0` legacy | `a4b76078` | 481 / 66 / 3549 | 64/64 | `d9c48ef6` 3/3/60 | 9.707 | 10.048 |
| `=1` pointer | `a4b76078` | 481 / 66 / 3549 | 64/64 | `d9c48ef6` 3/3/60 | **2.452** | 4.097 |
| `=3` interior | `a4b76078` | 481 / 66 / 3549 | 64/64 | `d9c48ef6` 3/3/60 | 2.901 | 3.662 |

`CLASSEDGE` has 66 transforms (96-entry cap): clean 3, dirty 3, cull 60. The rejected
7.9 guard-band clean-first arm gave `9ea35f68` 2383/66/1647 (dirty same, clean+cull
constant) and was not kept. Rejected VFPU transform multiply: `=1` probe 3.203 µs.

### 7d. Visual gates (both `=1` and `=3`, byte-identical to Sprint 141 references)

`basic_shapes` 284 raw identical; `batch_check` 613 raw identical; `scene_3d` 9/9 raw
identical (`both/flat/tex/light/fog/treplace/tdecal/tadd/tex5650`); `clip_probe MESH3D`
edges 150/4095/5000/12000 raw identical; `drawmesh_batch_probe` 17/17 PASS
(`batches=52 instances=80 fallbacks=8`); `blend_gate` PASS; `light2d_probe` PASS;
`REGRESS` line identical to Sprint 141.

## 8. Exit criteria

- [x] Hybrid `PSP_CULL_FAST=3` is pixel-exact on the full Lane B gate matrix, uses the
      exact guard-band clean set (0 dirty accepts; 481/66/3549 and edge hash identical
      to `=1`), and its work vs `=1`/`=2` is recorded; default decision keep `=1` under
      the ≥0.5 ms/≥3 % rule.
- [x] Classifier overhead reduced (2.855→2.452 µs/call) or negative arms recorded
      (inline +1,496 B, VFPU 3.203 µs); `CLASSHASH a4b76078` unchanged; isolated
      µs/call measured (family profile not rerun this session).
- [x] Code-layout policy measured and documented; `.text`/anchors recorded for
      baseline/`=1`/`=3`; pad retained with evidence and a written re-check rule.
- [x] Full gates, fallbacks and archive hashes done on Lane B; Lane A 32 MB check,
      T6 docs and strict-docs close done; lanes free.

## 9. Result

**Closed 2026-12-23** — Lane B and Lane A complete.

- Implemented `PSP_CULL_FAST=3` visible-frustum interior pre-accept over the exact
  classifier, the `rmodels.c == 2` seam fix, fast guards accepting `1`/`3`, and
  `pspGeClassifyMeshRef` pointer entry in `DrawMesh`/probe. Default stays
  **`PSP_CULL_FAST=1`**: `=3` is faster at 400 cubes VSYNC=0 (7.90 vs 9.17 ms) but
  slower at 700/800 (13.94 vs 13.79; 16.10 vs 15.17 ms); the first 7.9-wide
  clean-first variant was worse (+12k draws, +1.25 ms) and was rejected.
- The `=2` trust-clip ceiling measured **14.852 ms** at 700 cubes VSYNC=0, slower than
  `=1`'s 13.79 ms because merging all 170 culled cubes costs more than classifying
  them; `=1` holds **59.7 fps VSYNC=1** at 400/700/800 in this session.
- Classifier: pointer entry cut isolated `=1` from 2.855 to **2.452 µs/call**;
  full box-helper inline (+1,496 B) and VFPU transform multiply (3.203 µs) were
  rejected; ≤2.0 µs target recorded as missed.
- Layout: `=1` +36 B, `=3` +408 B `.text`; `DrawMesh`/`pspGeClassifyFastCore` anchors
  unchanged; `pspCullLayoutPad[440]` retained with the re-check rule.
- Gates on Lane B: probe parity, checksums 400/700/800, scene 9/9, clip 4/4, 284/613,
  blend/light2d, drawbatch 17/17, `REGRESS` identical — on both `=1` and `=3`.
- Lane A 32 MB: probe `CLASSHASH a4b76078`, `CLASSEDGE d9c48ef6`, 3.705 µs/call,
  RAM free 782,336 B; showcase 400-cube boot `DONE`.
- Docs updated (`memory-map.md`, Phase 10 page/index, switch table); strict docs pass;
  driver `b63` unchanged; both lanes unlocked.

## 10. Follow-ups

- App-side transform/trig residual belongs to P11-S15.
- Driver `b63` white-colour cache workaround remains library-side
  (`pspGeWhiteColorGuard()` from Sprint 140). `b64` is reserved by Phase 15
  P15-S1 (Sprint 137) for the cooked-texture loader; if the driver fix is still
  wanted, it needs a later driver number and is not part of this sprint.
- Static world display-list/command-list baking and additive batch API remain
  longer-term Phase 10 candidates only if a real workload hits them.
- If a future scene has many uniquely transformed objects, revisit the
  additive `PspBatch` API design in `rl-native-backend.md`.
