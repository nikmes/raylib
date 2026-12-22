# Sprint 145 (P11-S15) — VFPU trig policy, accuracy and app math

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation](../phases/11-general-optimisation.md) (follow-up to P11-S13/S14) |
| Sprint | P11-S15 |
| Branch / base commit | `master` @ `4452aad3e`; driver `b63`; `PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`, `PSP_RAYMATH_CORE=0`, `TRIG_VFPU` opt-in |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild per arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The PSP has VFPU-accelerated math in two forms: the internal
header helper layer `src/rlpsp_math.h` (`PSP_SinCos`, `rlpsp_sinf/cosf`,
built with `PSP_VFPU_SINCOS=1` by default) and the opt-in public
`src/psp_raymath.h` fork (146/146 functions, VFPU `sinf/cosf/atan2f`,
`max error 5.36e-7`). Sprint 131 measured `TRIG_VFPU=1` on the showcase:
2D showcase work 6.368→3.166 ms (−50.3%) but 42 px diff (32 outside HUD) at
frame 60; 3D instanced work 8.694→4.833 ms (−44.4%) with 2/3 hashes moved;
`PSP_RAYMATH_CORE=1` was slower and rejected (Sprint 136). Sprint 141's residual
profile of the 3D showcase still shows app-side `__ieee754_rem_pio2f` 10.0%,
`MatrixMultiply` 9.8% and trig ~12% of user samples. This sprint decides the
policy with numbers: improve/verify the VFPU trig accuracy and range reduction
against libm, make the opt-in path safe and easy for apps (thread/attribute and
docs), and retest targeted library math only where a measured win exists.
Default library remains exact libm unless an exact-parity win is proven.

**Read before acting**, in this order:

1. [Sprint 135](135-phase11-psp-raymath.md) — `psp_raymath.h` layout, parity
   suite, `PSP_RaymathInit`, VFPU function list, rejected VFPU `MatrixMultiply`.
2. [Sprint 136](136-phase11-core-raymath-adoption.md) — core adoption rejected,
   attribute/code-layout cost, opt-in app arm numbers.
3. [Sprint 131 §8.2 T4](131-phase10-profiling-followups.md) — trig parity table
   and moved pixels/hashes; [Sprint 141 §7/§9](141-phase10-per-instance-classifier.md)
   — app-side transform/trig residual.
4. `src/psp_raymath.h`, `src/platforms/psp_raymath_abi.c`, `src/rlpsp_math.h`,
   `src/platforms/rlpsp_math.c`, `src/Makefile` (`PSP_VFPU_HELPERS`,
   `PSP_VFPU_SINCOS`, `PSP_RAYMATH_CORE`, sample `TRIG_VFPU`/`USE_PSP_RAYMATH`),
   `psp-tests/psp_raymath_probe/`, `tools/psp-raymath-parity.py`,
   `psp-tests/samples/psp/psp_showcase`, `psp-tests/samples/psp/psp_2d_showcase`,
   2D/3D storm demos.
5. `docs/psp/memory-map.md` §10.1 (VFPU/FPU context, thread attribute),
   §15.1/§15.3 build switches.

**First action.** Run T0 baseline on Lane B: `psp-raymath-parity.py --check`,
`psp_raymath_probe`, `matrix_probe MODE=api` with `USE_PSP_RAYMATH=0/1`, and
`psp_showcase`/`psp_2d_showcase` with `TRIG_VFPU=0/1` (fixed frames/hashes,
captures); confirm current `PSP_VFPU_SINCOS=1` / `PSP_RAYMATH_CORE=0` values and
record the diff/pixel counts.

**Hard rules.**

- **No silent default math change.** The library default stays exact libm /
  `PSP_RAYMATH_CORE=0` unless a VFPU path is shown both exact at the gates and a
  measured win; any sample opt-in must be explicit and documented with its
  pixel/hash policy.
- **Parity is a contract.** `psp-raymath-parity.py --check` (146/146 functions,
  63/63 operators, 16 input rows, max error bound), probe contract/edge tests and
  the `RAYMATH_H` bridge must stay green. Any range-reduction change needs a new
  accuracy table and mutation test.
- **VFPU context/threads.** VFPU state must be initialized per calling thread
  (`PSP_THREAD_ATTR_VFPU` / `PSP_RaymathInit` / `rlpsp_vfpu_init`); do not add
  VFPU use in library worker threads without an attribute audit. Respect GUM's
  matrices 0–3 and reserved 6–7.
- **Layout discipline.** Code-size/anchor shifts have cost up to ~5.6 ms in
  Sprint 141; record `.text` size and anchors for each arm and keep changes
  measured with control→change→control.
- **No new public API without need.** `psp_raymath.h` and `PSP_SinCos` already
  exist; prefer fixing/documenting them over adding functions. raylib core
  upstream files stay untouched outside existing PSP guards.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  boot; evidence `/home/psp/evidence/p11s15/`. Do not touch audio, asset
  pipeline, or the 3D cull/layout sprint (P10-S60).

**Commands.**

```sh
cd /home/psp/raylib-psp
python3 tools/psp-raymath-parity.py --check
make -C psp-tests/psp_raymath_probe clean && make -C psp-tests/psp_raymath_probe NATIVE=1
make -C psp-tests/matrix_probe clean && make -C psp-tests/matrix_probe USE_PSP_RAYMATH=1
make -C src clean && make -C src -j4 && sha256sum src/libraylib.a
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b lock --purpose "P11-S15 VFPU trig policy"
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** §8, with evidence in each task row.

## 1. Objective

Establish and document a measured policy for VFPU trig/math on PSP: verify and,
if possible, reduce the VFPU `sinf`/`cosf` divergence from libm; make the
existing opt-in (`psp_raymath.h`, `PSP_SinCos`, `TRIG_VFPU`/`USE_PSP_RAYMATH`)
safe and clearly documented for apps; retest targeted library/hot-path math
with layout control; adopt nothing that moves default gates unless exact and
measurably faster; record every rejected arm with its number.

## 2. Why now

Trigh-heavy 2D/3D demos show 40–50% work reduction from VFPU trig, and the 3D
standard-path residual is now dominated by app-side math after the classifier
work. Developers targeting PSP need a clear, safe opt-in story and a known
accuracy bound; the library's default must remain exact. This sprint finishes
the P11-S13/S14 math arc short of any silent behavior change.

## 3. Scope

**In:** `src/psp_raymath.h` (trig/range reduction and APIs already present),
`src/platforms/psp_raymath_abi.c`, `src/rlpsp_math.h`,
`src/platforms/rlpsp_math.c`, tiny PSP-guarded core math experiments if
measured (`rcore.c`/`rmodels.c` call sites only via an explicit switch),
sample Makefile flags/docs for `TRIG_VFPU`/`USE_PSP_RAYMATH`, probes under
`psp-tests/`, docs/recipes/phase notes.

**Out:** upstream raylib math behavior changes, new general-purpose math
library/API, audio/libmeaudio work, renderer culling/layout (P10-S60),
changing demo content/default look, `PSP_RAYMATH_CORE=1` default flip without
T3 proof.

## 4. Preconditions

- [ ] Lane A/B free; baseline library/driver hashes, parity logs and gate
      hashes/captures archived.
- [ ] `psp_raymath.h` sha256 and probe/parity goldens recorded; current
      `TRIG_VFPU`/`USE_PSP_RAYMATH` opt-in arms build on Lane B.
- [ ] Thread attribute requirements/current VFPU context code audited.
- [ ] P10-S60 layout results known if it lands first; otherwise record current
      `.text` anchors as the control.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and trig diff attribution.** Run parity/probe/baseline matrix; on `psp_2d_showcase` and 3D showcase/storm record `TRIG_VFPU=0/1` work, hashes and pixel diffs; identify where the 42 px diff originates (coordinate accumulation, range reduction, rounding) using a deterministic probe/fixture. Record VFPU/libm max error over used ranges. | `todo` | baseline tables + pixel diff source identified; no code change | `/home/psp/evidence/p11s15/t0-*` |
| T1 | **Range reduction / accuracy study.** Test improved Cody-Waite/payne-hanek-lite or VFPU-friendly reduction for `PSP_SinCos`/`psp_raymath` `sinf`/`cosf` (and keep `atan2f` accuracy) against libm over full input ranges, ±0, Inf/NaN, large angles, multiples of π/2; record max ULP/abs error and speed. If an exact/zero-pixel arm exists at same or better speed, adopt for the opt-in path; otherwise record the bounded tolerance and keep opt-in. | `todo` | parity suite 146/146 + edge tests; max error and speed table; mutation test still fails on broken reduction; no default gate movement without adoption | probe/parity logs |
| T2 | **Thread-safe opt-in integration and documentation.** Verify `psp_raymath.h`/`PSP_SinCos` on main and worker threads (VFPU attribute/context requirements), lazy init behavior and `PSP_RaymathInit` contract; add/repair a documented per-app recipe (`docs/psp/recipes` or memory-map §15) showing `USE_PSP_RAYMATH=1`, `TRIG_VFPU=1`, accuracy/pixel policy, and thread rules. Add a probe/test for worker-thread use if missing. | `todo` | probe passes main+worker thread; recipe builds/links; docs state accuracy/tolerance and default remain exact | probe log, docs |
| T3 | **Targeted library math retest.** Re-test targeted hot call sites (e.g. `MatrixMultiply`/vector transform in `rcore`/`rmodels` behind an explicit switch) after P10-S60 layout work; only adopt if ≥0.5 ms or ≥5% work/ceiling gain with exact hashes and no layout regression; otherwise close `PSP_RAYMATH_CORE=0` with updated numbers. | `todo` | control→change→control; exact hashes/captures; measured gain or recorded negative; `.text`/anchors recorded | profile/bench logs |
| T4 | **Opt-in sample arms and parity gates.** Configure and verify opt-in arms (`TRIG_VFPU=1`/`USE_PSP_RAYMATH=1`) for 2D showcase, 3D showcase and storm demos with recorded build flags, hashes and pixel-diff counts/tolerances; keep default arms exact (`TRIG_VFPU=0`). Do not change default sample gates/baselines. | `todo` | default gates/captures exact; opt-in arms reproducible with documented diffs; no unintended source default changes | sample logs/captures |
| T5 | **Docs, follow-ups and close.** Update phase 11/memory-map §10.1/§15, recipe, sprint task log/Result with the full matrix and rejected arms; `mkdocs build --strict`; archive evidence; lanes free; unrelated files untouched. | `todo` | docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| parity | parity suite 146/146 + edge/contract tests; max error documented ≤ current bound or better | current max 5.36e-7 | — |
| default gates | `TRIG_VFPU=0`/`PSP_RAYMATH_CORE=0` gates/hashes/captures byte-identical | — | — |
| opt-in gain | record work/hash/pixel diff for 2D/3D/storm arms; no default change without exact + measured win | 2D 6.368→3.166 ms, 3D 8.694→4.833 ms | measured |
| thread safety | main+worker VFPU probes pass; no fault without attribute | — | — |
| layout | `.text`/anchors recorded for every arm | — | — |

## 7. Measurements

| arm | build | workload | work ms | fps/hash/pixels | notes |
|---|---|---|---|---|---|
| libm default | | 2D showcase | | | control |
| `TRIG_VFPU=1` | | 2D showcase | | | opt-in |
| libm default | | 3D showcase | | | control |
| `TRIG_VFPU=1` | | 3D showcase | | | opt-in |
| `USE_PSP_RAYMATH=1` | | matrix/showcase | | | opt-in |

## 8. Exit criteria

- [ ] Accuracy/range-reduction study complete; parity suite and probe green;
      default libm gates/captures unchanged.
- [ ] Opt-in path (`psp_raymath.h`, `PSP_SinCos`, `TRIG_VFPU`/`USE_PSP_RAYMATH`)
      works on main/worker threads and is documented with accuracy/pixel policy.
- [ ] Targeted library math retested with control→change→control; adopted only
      on exact measured win, otherwise recorded negative.
- [ ] `mkdocs build --strict`, evidence archived, lanes free.

## 9. Result

Pending — no implementation yet.

## 10. Follow-ups

- If a zero-pixel VFPU trig implementation is found and measured faster,
  consider a future default opt-in for specific samples/apps with updated gates;
  core raymath default stays `PSP_RAYMATH_CORE=0` unless separately justified.
- Renderer app-side transform wins from P10-S60/P11-S15 should be reflected in
  demo/sample defaults only after their own A/B and user-facing parity decision.
