# Sprint 144 (P10-S60) — Guard-band hybrid cull, classifier shrink and code layout

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S60 |
| Branch / base commit | `master` @ `4452aad3e`; driver pspgu `b63` (content hash `0fc304b3…`), unchanged; default `PSP_MERGE_GE=1`, `PSP_CULL_FAST=1`, `RLPSP_NATIVE=1` |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild per switch arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Sprint 140/141 moved the standard `DrawMesh`/`DrawModel` path to
the GE-transform batch and cut the per-instance classifier from 9.94 to
2.86 µs/call (400 cubes 10.01 ms work, 700 cubes 16.05 ms / 57 fps VSYNC=1,
800 cubes 17.45 ms), while the instanced fast batch holds 700 cubes at 59.94 fps
(15.45 ms). The residual profile is classifier family **22.6% of user samples**
(`pspGeClassifyFastCore` 7.8%, `pspBoxMin4/Max4` noinline 8.9%, wrapper copy
4.2%, `GetMVPRef` 1.7%), and the trust-GE-clip arm (`PSP_CULL_FAST=2`) reads
**15.18 ms at 700 cubes** but moves guard-band pixels/hashes. A +3.5 KiB code
prototype in Sprint 141 shifted hot functions and cost ~5.6 ms despite a faster
classifier; `pspCullLayoutPad[440]` currently masks that I-cache layout effect.
This sprint turns the trust-clip ceiling into a pixel-safe hybrid (trust the GE
for interior instances, classify only guard-band/near-plane/edge cases), shrinks
the classifier, and replaces the fragile layout pad with a measured rule.

**Read before acting**, in this order:

1. [Sprint 141](141-phase10-per-instance-classifier.md) §7/§9/§10 — fast
   classifier, `CLASSHASH a4b76078`, trust-clip ceiling, layout trap, follow-ups.
2. [Sprint 140](140-phase10-drawmesh-standard-path.md) — standard merge batch,
   `PspMergeRun`, `pspguDrawBakedBatch`, hashes and gates.
3. [Sprint 127 §6e](127-phase10-thin-instanced-path.md) — guard-band contract
   (`PSP_INSTANCED_EXACT=0`), frame hashes 400/700/800, M3D comparison.
4. `src/platforms/rlpsp_mesh.c/.h` (`pspGeClassifyMesh*`, `pspGeClassifyFastCore`,
   `pspMergeRun`/`rlpspMergeFlush`, `rlpspDrawBakedBatch`), `src/platforms/rl_native_math.*`
   (`rlpspNativeGetMVPRef`), `src/platforms/rl_native.c`, `src/rmodels.c`
   (`DrawMesh`/`DrawModel` merge branch), `tools/pspgu/gl_draw.c` (baked batch
   helpers; no driver change), `psp-tests/classifier_probe/`,
   `psp-tests/drawmesh_batch_probe/`, `psp-tests/scene_3d`, `psp-tests/clip_probe`.
5. `docs/psp/memory-map.md` §9/§10.1 (GE/float24/guard-band/clip rules) and
   `psp-tests/samples/psp/psp_showcase/main.c`.

**First action.** Run T0 baseline on Lane B: build current default library,
record `libraylib.a` sha and `.text` size/anchors (`DrawMesh`, `sinf`,
classifier), run `psp_showcase` 400/700/800 VSYNC=0 and VSYNC=1, `scene_3d`,
`clip_probe`, `classifier_probe`, `drawmesh_batch_probe`; archive
hashes/captures/`CLASSHASH` before editing.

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
- **Guard-band rule.** A hybrid may trust the GE clip only for an instance whose
  geometry is provably inside the safe window/guard band for every screen corner
  and clear of the near plane; any object whose bounds touch the guard band,
  near plane, or unprojected/behind-camera region must use the exact classifier
  and software clip path. The decision must be conservative (false negatives
  only) and documented with the margin (e.g. 4096-window edge minus object AABB
  and perspective divide requirements).
- **Code layout is a measured resource.** Record `.text` size and anchor
  function addresses for every arm; do not grow hot regions blindly. Replace or
  justify `pspCullLayoutPad[440]` only with measured evidence; keep the arm's
  `.text` within the control layout budget or record the address/layout delta.
- **Switches and control.** Keep `PSP_CULL_FAST=0` (control), `=1` (current
  exact fast), `=2` (measurement-only trust clip), and add the hybrid as a new
  documented arm (`PSP_CULL_FAST=3` or `PSP_GE_GUARD=1`); default changes only
  in T5 after gates and measurements.
- **Lane discipline & scope.** Check → lock → work → unlock; Lane B primary,
  Lane A 32 MB boot check; evidence `/home/psp/evidence/p10s60/`. Do not touch
  audio, asset pipeline, 2D/lighting, or `psp_raymath` (P11-S15).
- **Harness rule.** No ad-hoc timing without a build hash; use control →
  change → control, same lane/clocks; note build-layout spread.

**Commands.**

```sh
cd /home/psp/raylib-psp
make -C src clean && make -C src -j4
sha256sum src/libraylib.a
make -C psp-tests/classifier_probe clean && make -C psp-tests/classifier_probe NATIVE=1
make -C psp-tests/drawmesh_batch_probe clean && make -C psp-tests/drawmesh_batch_probe NATIVE=1
# psp_showcase/scene_3d/clip_probe as in their Makefiles
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b lock --purpose "P10-S60 guard-band hybrid cull"
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** §8, with evidence in each task row.

## 1. Objective

Make the standard `DrawMesh`/`DrawModel` 3D path reach the trust-GE-clip
ceiling's performance while keeping exact pixel/hash parity: classify only
guard-band/near-plane objects, trust the GE for provably interior objects;
shrink the exact classifier's box/wrapper overhead; and adopt a principled,
measured code-layout policy. Target: standard 700 cubes reaches the 60 fps
panel budget (or records the exact remaining gap) with 400/700/800 gates exact,
classifier share reduced from 22.6% toward ≤18%, and no driver change.

## 2. Why now

Sprint 141 named the classifier residual and the trust-clip arm as the next
3D levers; the standard path is now at 400-cube parity with M3D (~10 ms) but
still 57 fps at 700 cubes while the instanced arm holds 60 fps. A pixel-safe
hybrid closes that gap without changing the API, driver, or scene authoring,
and the layout finding is a cross-workload hazard that must be turned into a
repeatable rule before further renderer micro-optimization.

## 3. Scope

**In:** `src/platforms/rlpsp_mesh.c/.h` (classifier, hybrid guard-band decision,
merge eligibility/flush), `src/platforms/rl_native_math.*` (MVP/classifier
input caching only), `src/platforms/rl_native.c` if native matrix/state hooks
need exposure, small PSP-guarded plumbing in `src/rmodels.c` if required,
build switches in `src/Makefile`, probes/tests, docs/results.

**Out:** driver `tools/pspgu/*` changes (b63 fixed), `PSP_MERGE_GE` architecture
rewrite, instanced API removal, VFPU trig/raymath work (P11-S15), 2D/light/
texture/asset work, changing clip planes/near-plane policy, adding new public
raylib API.

## 4. Preconditions

- [ ] Lane A/B free; baseline `libraylib.a` hash, `.text` size and anchor
      addresses recorded; gates/hashes/captures archived (§7).
- [ ] `classifier_probe` and `drawmesh_batch_probe` build and run on Lane B.
- [ ] Driver `b63` exported symbols verified (`pspguDrawBakedBatch` etc.);
      no driver rebuild needed.
- [ ] Current `PSP_MERGE_GE=1` / `PSP_CULL_FAST=1` default controls archived.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, anchors and layout audit.** On Lane B run current default `psp_showcase` 400/700/800 (`VSYNC=0` and `VSYNC=1`), `scene_3d`, `clip_probe`, `classifier_probe`, `drawmesh_batch_probe`; record work/fps/hashes/`CLASSHASH`/`MERGEPROBE`/`CALLPROBE`. Record `.text` size and addresses of hot anchors (`DrawMesh`, `sinf`, `pspGeClassifyFastCore`, `pspBoxMin4/Max4`) and note the layout-pad current value. Profile fast1c with Studio/`psp-profile.sh`. | `todo` | complete baseline tables + anchors archived; no code change | `/home/psp/evidence/p10s60/t0-*` |
| T1 | **Guard-band hybrid classifier.** Add the hybrid arm (e.g. `PSP_CULL_FAST=3`): compute per-instance conservative screen-space/guard-band and near-plane safety from cached `P*V`, cached AABB/sphere and transform; if safe, enqueue/trust GE clip (same submission path as instanced batch, batch/merge-compatible); otherwise run exact `pspGeClassifyFastCore` + software clip. Document margin derivation and false-negative guarantee. Add probe checks for objects crossing the 4096 window edge, behind-camera/near-plane, orthographic and zoomed cases. | `todo` | 400/700/800 hashes/captures exact vs current baseline; `scene_3d` 9/9, `clip_probe` 4/4, new boundary cases exact; `PSP_CULL_FAST=3` work measured vs `=1` and `=2` ceiling | probe + lane logs |
| T2 | **Classifier shrink.** Inline or compact `pspBoxMin4/Max4` (linear-form/VFPU evaluator or compact loop) and add a pointer-based caller entry to remove the ABI-copy share; keep bit-exact classification results (`CLASSHASH` identical on all probe cases). Track isolated classifier µs/call and classifier family share; target ≤2.0 µs/call and ≤18% user without crossing the layout budget (re-tune or remove the pad in T3). | `todo` | `CLASSHASH a4b76078` exact; isolated classifier and classifier share improved or recorded; no pixel change | probe/profile logs |
| T3 | **Principled code-layout policy.** Measure the `.text`/anchor sensitivity: A/B `pspCullLayoutPad` padding vs section/function alignment or ordered hot-section placement (`__attribute__((section))`, `-falign-functions`, where supported by `psp-gcc`), and record addresses/text size/work for each arm. Keep only a measured policy that removes or bounds the fragile pad; document the rule in the sprint/phase/memory notes so future changes check anchors. | `todo` | layout arms measured with text size/anchors; adopted policy has 0 hash/pixel change and stable control numbers; otherwise pad retained with recorded evidence | logs, text/anchor table |
| T4 | **Standard vs instanced parity check.** With hybrid + shrink, run both standard `DrawMesh` and `PSP_INSTANCED=1` at 400/700/800; record remaining gap and any frame hash differences; verify fallbacks (stripped/old driver missing baked helper, non-eligible meshes, blend/2D interleaving) still route to exact merged/per-object paths and pass `drawmesh_batch_probe` 17/17. | `todo` | standard/instanced tables + hash comparison; fallback probe 17/17; no dropped draws | logs |
| T5 | **Adoption decision and full gates.** Default switch decision (keep `=1` or adopt hybrid `=3`) based on measured gain and gate parity; if adopted, run full gate matrix: `basic_shapes` 284, `batch_check`, `cooked_probe`/`scene_3d` 9/9, `clip_probe` 4/4, `classifier_probe` 17/17, `drawmesh_batch_probe`, `psp_showcase` checksums/captures, `blend_gate`/`light2d_probe`; Lane A 32 MB probe/showcase boot; record archive hashes. | `todo` | all gates exact/0 diff; Lane A PASS; default decision recorded with numbers; archives hashed | evidence |
| T6 | **Docs, follow-ups and close.** Update phase 10 page, `memory-map.md` §10/build switches, `environment.md` if switches change, sprint task log/Result, nav if needed; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | 400/700/800 hashes and captures unchanged vs current baseline | — | — |
| standard 700 cubes | VSYNC=1 reach ~60 fps (≤16.7 ms avg) or record exact gap | current 16.05 ms work / 57 fps; `=2` ceiling 15.18 ms | measured |
| classifier | isolated ≤2.0 µs/call; family share ≤18% user | current 2.86 µs/call / 22.6% user (isolated 9.94→2.86) | measured |
| layout | `.text`/anchors recorded per arm; no unexplained hot-address shift | — | — |
| gates | scene_3d 9/9, clip 4/4, 284/613, probes, capture hashes unchanged | — | — |
| fallbacks | stripped/old-driver and non-eligible fallback paths pass | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | VSYNC=0/1 |
| change | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | hybrid/shrink |
| control again | | `psp_showcase` 400/700/800 | work/avg/fps/hashes | | |
| control/change | | `classifier_probe` | µs/call / CLASSHASH | | exact |
| control/change | | layout arms | text size / anchors / work | | |

## 8. Exit criteria

- [ ] Hybrid guard-band classifier is pixel-exact on the full gate matrix and
      measurably closes part/all of the trust-clip gap; default decision recorded.
- [ ] Classifier overhead reduced or exact negative recorded; `CLASSHASH` unchanged.
- [ ] Code-layout policy measured and documented; no fragile unmeasured pad
      growth; anchors/text sizes recorded.
- [ ] Full gates, fallbacks, Lane A 32 MB check, archive hashes, docs strict and
      evidence archived; lanes free.

## 9. Result

Pending — no implementation yet.

## 10. Follow-ups

- App-side transform/trig residual belongs to P11-S15.
- Static world display-list/command-list baking and additive batch API remain
  longer-term Phase 10 candidates only if a real workload hits them.
- Driver `b64` white-colour cache fix belongs to Phase 15 P15-S1.
- If a future scene has many uniquely transformed objects, revisit the
  additive `PspBatch` API design in `rl-native-backend.md`.
