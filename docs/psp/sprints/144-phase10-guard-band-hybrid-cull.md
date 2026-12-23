# Sprint 144 (P10-S60) — Guard-band hybrid cull, classifier shrink and code layout

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S60 |
| Branch / base commit | `master` @ `ea2b90dcc` (docs/samples housekeeping; `src/`, `tools/` and probes identical to `4452aad3e`); driver pspgu `b63` (content hash `0fc304b3…`), unchanged; defaults `PSP_MERGE_GE=1`, `PSP_MERGE_DRAWS=1`, `PSP_CULL_FAST=1`, `PSP_THIN_DRAW=1`, `RLPSP_NATIVE=1` |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild per switch arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done — T1/T2 code written, device verification pending |
| Status | **In progress** — T1/T2 implemented locally; awaiting Lane B run |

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
| T0 | **Baseline, anchors and layout audit.** On Lane B verify driver `b63` and build current default library; run `psp_showcase` 400/700/800 (`VSYNC=0` and `VSYNC=1`), `scene_3d`, `clip_probe`, `classifier_probe`, `drawmesh_batch_probe`; record work/fps/hashes/`CLASSHASH`/`MERGEPROBE`/`CALLPROBE`. Record library sha256, `.text` size and addresses of hot anchors (`DrawMesh`, `sinf`, `main`, `pspGeClassifyFastCore`, `pspBoxMin4`, `pspBoxMax4`) and the current `pspCullLayoutPad[440]` value; one `PSP_CULL_FAST=2` reference run (VSYNC=0). Profile `=1` with Studio/`psp-profile.sh`. | `todo` | complete baseline tables + anchors archived; no code change | `/home/psp/evidence/p10s60/t0-*` |
| T1 | **Guard-band hybrid classifier (`PSP_CULL_FAST=3`).** First fix the seam: in `src/rmodels.c` narrow the trust-clip guard from `PSP_CULL_FAST >= 2` to `== 2`; in `rlpsp_mesh.c` make every fast-core/`pspGeClassifyMesh`/pad guard accept `1` and `3` (keep `=0`/`=2` behavior unchanged, and keep non-native / `PSP_MERGE_DRAWS=0` fallback). Add the guard-band clean-first arm: evaluate the exact clean inequalities (7.9 XY / 0.001 near / 1e-5 far, `w > 0`); if clean, increment `rlpspClassClean` and return class 1 through the existing merge/GE-batch path; otherwise run the exact cull test and dirty fallback. Extend `psp-tests/classifier_probe` with the `=3` arm and a separate `CLASSEDGE` boundary block (guard-band 7.7–9.0, off-screen-in-band, near/far; the 4096 `CLASSHASH` stays comparable for `=0`/`=1`); record hybrid vs exact class invariants. Document the margin derivation and false-negative guarantee in the task log. | `doing` | `=0`/`=1` `CLASSHASH a4b76078` and totals 481/66/3549, ortho 64/64; `=3` records its own hash/counts with dirty count identical to `=1`, `clean + cull` constant and every movement a guard-band cull→clean; `CLASSEDGE` recorded; 400/700/800 hashes/captures exact vs baseline, `scene_3d` 9/9, `clip_probe` 4/4; `=3` work measured vs `=1` and `=2` ceiling | local: `=0`/`=1`/`=3` libraries build; `=1` +36 B `.text`, `=3` +48 B vs baseline |
| T2 | **Classifier shrink.** Add a pointer-based internal caller entry (e.g. `pspGeClassifyMeshRef(Mesh*, const Matrix*)`/direct `const Matrix*` use from `DrawMesh`) so the 64-byte by-value `Matrix` copy is removed, keeping the existing `pspGeClassifyMesh` wrapper for the probe/other callers; inline/compact `pspBoxMin4/Max4` (linear-form/VFPU evaluator or compact loop) while preserving the exact float expression order. Any VFPU evaluator must run only on a VFPU-enabled caller thread (`PSP_THREAD_ATTR_VFPU` / existing main-thread init) and preserve bit-exact decisions. Keep bit-exact classification results (`CLASSHASH a4b76078` identical on all probe cases). Track isolated classifier µs/call (`CLASSBENCH`) and classifier-family share; target ≤2.0 µs/call and ≤18 % user without crossing the layout budget; re-tune or replace the pad in T3 if code size changes. | `doing` | `CLASSHASH a4b76078` exact; isolated classifier and classifier share improved or recorded; no pixel/class change; pointer entry verified in `DrawMesh` | local: `pspGeClassifyMeshRef` added and used by `DrawMesh`/probe; full `pspBoxMin4/Max4` inline grows `.text` by 1,496 B (+1.8 KB core) — reverted, needs compact/VFPU alternative and device timing |
| T3 | **Principled code-layout policy.** Measure the `.text`/anchor sensitivity with control → change → control: current `pspCullLayoutPad[440]`, pad sizes/zero pad, function/section alignment (`-falign-functions` / `__attribute__((section))` if supported by `psp-gcc`), and ordered hot-section placement. Record `.text` size, anchor addresses, 400/700/800 work and hashes for each arm. Keep only a measured policy that removes or bounds the fragile pad; document the rule in the sprint and `memory-map.md` §9/§15.1 so future changes check anchors. | `todo` | layout arms measured with text size/anchors; adopted policy has 0 hash/pixel change and stable control numbers; otherwise pad retained with recorded evidence and a written re-check rule | logs, text/anchor table |
| T4 | **Standard vs instanced parity check.** With hybrid + shrink, run both standard `DrawMesh` and instanced (`PSP_INSTANCED=1`) at 400/700/800; record remaining gap, work/avg/fps and any frame-hash differences; verify fallbacks (stripped/old driver missing baked helper, non-eligible meshes, blend/2D interleaving) still route to exact merged/per-object paths and pass `drawmesh_batch_probe` 17/17 (`batches=52 instances=80 fallbacks=8` or recorded baseline). | `todo` | standard/instanced tables + hash comparison; fallback probe 17/17; `MERGEPROBE` counters exact; no dropped draws | logs |
| T5 | **Adoption decision and full gates.** Default switch decisions (keep `=1` or adopt hybrid `=3`; keep shrink) based on measured gain and gate parity. Adopt `=3` as default only on a repeatable two-run control → change → control gain of ≥0.5 ms (≥3 %) at 700 cubes VSYNC=0 over `=1`, with no regression at 400/800 and byte-identical gates; a smaller gain stays opt-in and the residual is recorded. If adopted, run the full gate matrix: `basic_shapes` 284, `batch_check`, `cooked_probe`/`scene_3d` 9/9, `clip_probe` 4/4, `classifier_probe` (0/1/3 parity), `drawmesh_batch_probe`, `psp_showcase` checksums/captures, `blend_gate`/`light2d_probe`, `REGRESS` alloc/df unchanged; Lane A 32 MB probe/showcase boot; record archive hashes and restore lane libraries. | `todo` | all gates exact/0 diff; Lane A PASS; default decision recorded with numbers and threshold; archives hashed; lane libs restored | evidence |
| T6 | **Docs, follow-ups and close.** Update Phase 10 page row/state, `memory-map.md` §9/§10.1/§15 switches (add `PSP_CULL_FAST=3`), `environment.md` if switches change, sprint task log/Result; confirm `mkdocs.yml` already links `P10-S60`; `mkdocs build --strict`; archive evidence; unlock lanes; commit only scope paths if requested; leave unrelated files (including `examples/plants/`) untouched. | `todo` | docs strict; evidence archived; lanes free | docs log, commit sha |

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

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | 400/700/800 hashes and captures unchanged vs current baseline | — | — |
| hybrid safety | same guard-band clean set; dirty set identical to `=1`; only guard-band cull→clean movement (pixel-safe) | — | — |
| standard 700 cubes | VSYNC=1 avg ≤16.75 ms (~59.9 fps) or record exact gap; current `=1` 16.05 ms work VSYNC=0 / 57.1 fps VSYNC=1, `=2` ceiling 15.18 ms VSYNC=0 | measured | `[measured: P10-S60]` |
| classifier | isolated ≤2.0 µs/call; family share ≤18 % user | current 2.86 µs/call / 22.6 % user (isolated 9.94→2.86) | `[measured: P10-S59]` |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | baseline `.text` 1,382,096 B; pad 440 B | `[measured: P10-S59]` |
| gates | scene_3d 9/9, clip 4/4, 284/613, probes, captures/hashes unchanged | — | — |
| fallbacks | stripped/old-driver and non-eligible fallback paths pass | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | VSYNC=0/1 |
| change (`=3`) | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | hybrid/shrink |
| control again | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | |
| `=1` / `=3` | | `classifier_probe` | µs/call / CLASSHASH / false positives | | exact, 0 false positives |
| control (`=1`) / `=2` / `=3` | | `psp_showcase` 700 VSYNC=0 | work vs ceiling | | ceiling gap closed |
| control/change | | layout arms | text size / anchors / work | | |

## 8. Exit criteria

- [ ] Hybrid `PSP_CULL_FAST=3` is pixel-exact on the full gate matrix, uses the
      exact guard-band clean set (0 dirty accepts; dirty count identical to `=1`,
      `clean + cull` constant; any movement is guard-band cull→clean on the probe
      including near/behind/ortho/zoomed cases), and it measurably closes
      part/all of the trust-clip gap; default decision recorded under the
      ≥0.5 ms/≥3 % rule.
- [ ] Classifier overhead reduced or exact negative recorded; `CLASSHASH
      a4b76078` unchanged; isolated µs/call and family share measured.
- [ ] Code-layout policy measured and documented; no fragile unmeasured pad
      growth; anchors/text sizes recorded; pad retained only with evidence and
      a re-check rule.
- [ ] Full gates, fallbacks, Lane A 32 MB check, archive hashes, docs strict and
      evidence archived; lanes free.

## 9. Result

Pending — no implementation yet.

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
