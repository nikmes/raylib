# Sprint 168 (P18-S4) — VFPU trig adoption, 3D CPU and codegen/I-cache

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S4 |
| Branch / base commit | `master` @ `1c1496c88` (Sprint 164 closed); native libraries Lane B `55d1ef03…` / Lane A `db1e557a…`, `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | one library per codegen arm + sample builds; record sha256, text/data/BSS and captures |
| Tasks | 0/5 done |
| Status | **Open** — written, not started |

## 0. Handover

**Situation.** The remaining CPU outside the 2D/API/load work is (a) application and shape math
using libm `sinf`/`cosf` (2D showcase 62 % user; `TRIG_VFPU=1` already measures −1.39 ms), (b) 3D
merged-path classifier/merge CPU (400 cubes work 9.35 ms; prior classifier family ~22.6 % user at
4× culled cost), and (c) code size/I-cache/codegen effects (library text ~1.79 MB; layout has
previously moved workloads by milliseconds). `PSP_SinCos` exists with three-term reduction and
libm fallback; `PSP_CULL_FAST=1` is default and `=3` is opt-in (faster at 400, slower at 700/800);
`PSP_OPT=-O3` is canonical.

**Read before acting**, in this order:

1. [Phase 18](../phases/18-cpu-efficiency/index.md) — adoption rule (no FPS gate).
2. [Sprint 145](../sprints/145-phase11-vfpu-trig-and-math.md) (VFPU trig accuracy/policy),
   [Sprint 141](../sprints/141-phase10-per-instance-classifier.md),
   [Sprint 144](../sprints/144-phase10-guard-band-hybrid-cull.md),
   [Sprint 155](../sprints/155-phase7-hotpath-integration-and-headroom.md); recipes
   `recipes/vfpu-math.md`.
3. `/home/psp/evidence/p11s15/final-summary.md`, `/home/psp/evidence/p10s59/final-summary.md`,
   `/home/psp/evidence/p10s60/final-summary.md`, `/home/psp/evidence/p7s14/final-summary.md`.
4. `src/psp_raymath.h`, `src/platforms/rlpsp_sincos.c`, `src/raylib.h` (`PSP_SinCos`),
   `src/rshapes.c` (trig loops; shared with Sprint 165), `src/platforms/rl_native_math.c`,
   `src/platforms/rlpsp_2d.c` (classifier hooks), `src/platforms/rlpsp_light2d.c`, `src/Makefile`
   (`PSP_OPT`, codegen flags), `psp-tests/samples/psp/psp_2d_showcase/main.c`,
   `psp-tests/samples/psp/psp_showcase/main.c` (3D), `psp-tests/classifier_probe`, `drawmesh_batch_probe`.

**First action.** Run T0: baseline showcase default vs `TRIG_VFPU=1`, 3D 400/700/800 work/user/
classifier run, library text/BSS and representative gate captures; record in
`/home/psp/evidence/p18s4/`.

**Hard rules.**

- **Native PSPGU only** (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver `b64`).
- **No FPS gate.** Adopt on CPU `work`/user samples, code size or I-cache-sensitive timing; FPS is
  context only.
- **Trig accuracy contract.** `PSP_SinCos` keeps finite/out-of-range libm fallback and accuracy
  limits from Sprint 145 (`≤5.36e-7` to ±1000π, `≤1.26e-6` to ±1e7); global libm symbol override
  is not made silently — any default fast-trig path is opt-in/document or gated with a recorded
  pixel delta. VFPU users still need the VFPU thread attribute/`PSP_RaymathInit()`.
- **3D parity.** Any classifier/merge change must keep `scene_3d` 9/9, `clip_probe`, 400/700/800
  checksums and `drawmesh_batch_probe`/`classifier_probe` results identical or documented.
- **Codegen safety.** Compiler/flag experiments build on both lanes, keep driver `b64`, record
  text/size/anchors and gates; adopt only measured wins that do not violate layout/ABI assumptions.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1 -j8
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 TRIG_VFPU=1 FRAMES=300 VSYNC=1 -j8
make -C psp-tests/samples/psp/psp_showcase clean
make -C psp-tests/samples/psp/psp_showcase NATIVE=1 FRAMES=120 ROWS=20 CHECKSUM=1 -j8
make -C psp-tests/classifier_probe clean && make -C psp-tests/classifier_probe NATIVE=1 -j8
make -C psp-tests/drawmesh_batch_probe clean && make -C psp-tests/drawmesh_batch_probe NATIVE=1 -j8
make -C src clean && make -C src PLATFORM=PLATFORM_PSP PSP_OPT=-O3 -j8
```

**Do not touch.** 2D bulk/cull fast paths (165), text/format/default font (166), load/probe/BSS
(167), driver/GE code, upstream desktop behaviour, third-party assets; no GL/pspGL builds.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Lower CPU on trig-heavy apps/shapes and 3D merged workloads and test whether codegen/code-size
changes reduce CPU/I-cache cost, with measured deltas and exact or documented parity — **no FPS
increase gate.**

## 2. Why now

After Sprints 165–167, these are the remaining material CPU candidates: app/trig math (1.4 ms
measured on showcase), 3D classifier/merge overhead (9.35 ms work at 400 cubes), and code-layout
sensitivity already observed in earlier sprints. They are independent of the 2D/API work and can be
measured with existing probes.

## 3. Scope

**In:** `src/rshapes.c` trig call sites (coordinated with Sprint 165; only app/trig policy and
optional library fast paths here), `src/psp_raymath.h`/`src/platforms/rlpsp_sincos.c`,
`src/raylib.h` additive opt-in helper if needed, `src/platforms/rl_native_math.c` / `rlpsp_2d.c`
classifier/merge experiments, `src/Makefile` codegen flags, samples/probes (`psp_2d_showcase`,
`psp_showcase`, `classifier_probe`, `drawmesh_batch_probe`), docs/evidence.

**Out:** driver/GE changes; renderer algorithm changes already settled; load/boot/BSS (167); text
formatting (166); audio rework; non-native builds; third-party assets.

## 4. Preconditions

- [ ] Lane B free; driver `b64`; current default library hashes recorded; all builds native PSPGU.
- [ ] Baselines refreshed: 2D showcase default vs `TRIG_VFPU=1`; 3D 400/700/800 work/checksums;
      classifier/batch probes; library text/data/BSS and gate captures.
- [ ] Accuracy/parity test vectors from Sprint 145 available (`psp_raymath` parity, NaN/range).
- [ ] T0 baseline written under `/home/psp/evidence/p18s4/`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline CPU/codegen census.** Record 2D showcase default vs `TRIG_VFPU=1` work/user; 3D merged 400/700/800 work, classifier/batch probes and frame hashes; library/PRX text/data/BSS; existing captures. | `todo` | baseline archived with exact numbers/hashes | `/home/psp/evidence/p18s4/t0-baseline.md` |
| T1 | **Fast trig adoption for PSP apps.** Decide and implement the supported app path: promote `TRIG_VFPU`/`PSP_SinCos` in showcase/storm/sample templates and/or an opt-in `PSP_FAST_TRIG` compile option; preserve the accuracy contract and VFPU thread attribute; measure 2D showcase CPU/work with identical pixels or documented HUD delta; document when to use it. | `todo` | showcase/shape work lower; trig accuracy tests PASS; pixel parity exact or delta recorded; no FPS gate | profile/logs, accuracy test |
| T2 | **3D classifier/merge CPU reduction.** Evaluate adaptive/instance-count culling selector (400 vs 700/800), classifier/result caching for unchanged transforms, or instance batching; keep `PSP_CULL_FAST=1` default unless a measured win is general; verify `classifier_probe`, `drawmesh_batch_probe`, `scene_3d` 9/9, `clip_probe`, 400/700/800 checksums; record negative results. | `todo` | 3D CPU work/user lower at target rows without parity drift; all 3D gates exact | probe/logs |
| T3 | **Codegen/I-cache experiment.** A/B `-ffunction-sections -fdata-sections -Wl,--gc-sections`, `-fno-math-errno`, LTO or cold-code ordering on representative workloads; compare text/PRX size and CPU/work; check anchors/gates; adopt only clear measured wins with safe build behaviour, else record negative. | `todo` | measured CPU/work and size deltas; all gates/builds pass or explicit rejection recorded | build logs, size/anchors |
| T4 | **Validation, docs and close.** Re-run gates/probes/captures on Lane B; update Phase 18 page/memory-map/vfpu recipe; `mkdocs build --strict`; commit/push; lanes unlocked; archive evidence. | `todo` | docs strict; gates exact/documented; evidence complete; no FPS gate used | commit, `/home/psp/evidence/p18s4/` |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| trig accuracy | Sprint 145 contract; exact libm fallback for large/non-finite | — | — |
| showcase CPU | `work`/user lower with `PSP_SinCos`/fast trig (no FPS target) | — | — |
| 3D CPU | classifier/merge work lower at targeted rows; hashes exact | — | — |
| codegen | text size/I-cache CPU measured; gates/builds safe | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | 2D showcase | work default / TRIG_VFPU | 6.478 / 5.085 ms | p7s14 |
| baseline | Lane B | 3D merged | work 400/700/800 | 9.347 / 17.432 / 18.246 ms | p7s14 |
| baseline | Lane B | library | text/data/BSS | 1,794,736 / 103,522 / 4,909,444 B | p17s1 |
| change | | | | | |

## 8. Exit criteria

- [ ] Fast trig app path implemented/documented with accuracy tests and measured CPU reduction;
      pixels exact or documented delta; no FPS gate.
- [ ] 3D CPU experiment yields a measured win adopted, or all negative results recorded with
      gates exact.
- [ ] Codegen/I-cache experiments measured; adopted only if CPU/size wins with safe builds/gates,
      otherwise negative recorded.
- [ ] Evidence/docs/commit complete; lanes free; `mkdocs build --strict` PASS.

## 9. Result

_Not implemented yet._
