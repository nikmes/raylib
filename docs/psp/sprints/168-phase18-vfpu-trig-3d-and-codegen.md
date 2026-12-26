# Sprint 168 (P18-S4) — VFPU trig adoption, 3D CPU and codegen/I-cache

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S4 |
| Branch / base commit | `master` @ `37e1e0999` (Sprint 167 closed); native libraries Lane B `a869c13a…` / Lane A `7262ff31…`, `PSP_COOKED_ASSETS=1`, `PSP_CULL_FAST=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-26 (reviewed + implemented) / 2026-12-26 |
| Build number(s) | final Lane B `d56986c3…` / Lane A `da740906…` (same text/data/BSS); sample PRXs 0.50 / 0.51 MB with GC link |
| Tasks | 5/5 done |
| Status | **Closed** — implemented, verified on Lane B; Lane A built/installed only (device unreachable); all builds native PSPGU |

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

### Readiness review (2026-12-26)

Reviewed at `37e1e0999` with Lane B `a869c13a…` (`f3cf3c12c-dirty`), driver `b64`,
`PSP_COOKED_ASSETS=1`, `PSP_CULL_FAST=1`. T0 re-measured fresh: 2D showcase work 6.261 ms
default / 4.909 ms `TRIG_VFPU=1` (0 px diff); storm 7.456 / 7.279 ms (both capture `4c091358…`);
3D showcase 400/700/800 work 10.696 / 15.174 / 16.715 ms (all FBHASH exact); classifier `=1`
`a4b76078`/`2.453/4.096/2.801/2.261`/`d9c48ef6`; drawbatch `52/80/8` PASS 17/0; PRX 1,785,554 /
1,817,486 B; library text 1,811,057 / data 103,542 / BSS 4,516,232. Decisions pinned for T1–T3:
app fast trig default via `TRIG_VFPU ?= 1` with libm control; `PSP_CULL_FAST=3` + matrix-copy
removal as the T2 candidate with `=1` control; codegen arms limited to function/data sections +
`--gc-sections`, `-fno-math-errno`, LTO, alignment. Lane B free; Lane A device unreachable
(build/install + parity hashes only). Evidence `/home/psp/evidence/p18s4/t0-baseline.md`.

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

- [x] Lane B free; driver `b64`; current default library hashes recorded (`a869c13a…` /
      `7262ff31…`); all builds native PSPGU.
- [x] Baselines refreshed: 2D showcase default vs `TRIG_VFPU=1`; 3D 400/700/800 work/checksums;
      classifier/batch probes; library text/data/BSS and gate captures.
- [x] Accuracy/parity test vectors from Sprint 145 available (`psp_raymath_probe`, NaN/range).
- [x] T0 baseline written under `/home/psp/evidence/p18s4/` (`t0-baseline.md`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline CPU/codegen census.** Record 2D showcase default vs `TRIG_VFPU=1` work/user; 3D merged 400/700/800 work, classifier/batch probes and frame hashes; library/PRX text/data/BSS; existing captures. | `done` | baseline archived with exact numbers/hashes | `t0-baseline.md`, `t0-*.log` |
| T1 | **Fast trig adoption for PSP apps.** Decide and implement the supported app path: promote `TRIG_VFPU`/`PSP_SinCos` in showcase/storm/sample templates and/or an opt-in `PSP_FAST_TRIG` compile option; preserve the accuracy contract and VFPU thread attribute; measure 2D showcase CPU/work with identical pixels or documented HUD delta; document when to use it. | `done` | showcase/shape work lower; trig accuracy tests PASS; pixel parity exact or delta recorded; no FPS gate | `TRIG_VFPU ?= 1` in showcase/storm Makefiles; 2D 6.261→4.896 ms, storm 7.456/7.279→7.256 ms, captures 0 px / exact; `psp_raymath_probe` PARITY PASS fails=0 |
| T2 | **3D classifier/merge CPU reduction.** Evaluate adaptive/instance-count culling selector (400 vs 700/800), classifier/result caching for unchanged transforms, or instance batching; keep `PSP_CULL_FAST=1` default unless a measured win is general; verify `classifier_probe`, `drawmesh_batch_probe`, `scene_3d` 9/9, `clip_probe`, 400/700/800 checksums; record negative results. | `done` | 3D CPU work/user lower at target rows without parity drift; all 3D gates exact | `PSP_CULL_FAST ?= 3` default + direct `transform`/`xf` access in `rlpsp_mesh.c`; 3D 10.696/15.174/16.715→8.005/13.677/14.961 ms; hashes exact; classifier `a4b76078`; scene_3d 9/9; clip 4/4; drawbatch 17/0 |
| T3 | **Codegen/I-cache experiment.** A/B `-ffunction-sections -fdata-sections -Wl,--gc-sections`, `-fno-math-errno`, LTO or cold-code ordering on representative workloads; compare text/PRX size and CPU/work; check anchors/gates; adopt only clear measured wins with safe build behaviour, else record negative. | `done` | measured CPU/work and size deltas; all gates/builds pass or explicit rejection recorded | adopted `PSP_GC_SECTIONS=1` + `PSP_GC_LINK=1`: text 1,811,057→1,810,410 B, PRX 1.79→0.50 MB (−72 %); rejected `-fno-math-errno` (3D 10.924/15.880/19.217), LTO (link failure), `-falign-functions=16` (3D R20 11.284/R35 18.727); GC/ME kcall defect fixed via `tools/psp-elf-retain.py` (storm audio `backend=2`, 182 blocks, 92 writes, 7.256 ms) |
| T4 | **Validation, docs and close.** Re-run gates/probes/captures on Lane B; update Phase 18 page/memory-map/vfpu recipe; `mkdocs build --strict`; commit/push; lanes unlocked; archive evidence. | `done` | docs strict; gates exact/documented; evidence complete; no FPS gate used | gates exact (basic `16e3726d…`, batch `b69830b8…`, blend PASS, scene_2d `1124a11b…`/`4298c836…`, 3D hashes, scene_3d 9/9, clip 4/4, lights `4fcf7049…`, raymath PARITY PASS); Lane A `da740906…` built/installed; `final-summary.md`; commit |

### Task log (append-only)

- 2026-12-26 — readiness reviewed at `37e1e0999`; T0 baseline recorded; T1–T3 decisions pinned;
  status → ready for implementation.
- 2026-12-26 — T1: `TRIG_VFPU ?= 1` default in `psp_2d_showcase` and `psp_2d_storm_street`
  (`=0` preserves libm control); `TRIG_VFPU` docs updated; 2D showcase default 4.896 ms, storm
  7.256 ms, 0 px / exact captures.
- 2026-12-26 — T2: `PSP_CULL_FAST ?= 3` default (visible-frustum interior pre-accept; `=1`
  control), matrix copies removed in `rlpsp_mesh.c`; 3D 8.005/13.677/14.961 ms with all hashes
  and 9/9 scene_3d + 4/4 clip + probes exact.
- 2026-12-26 — T3: `PSP_GC_SECTIONS ?= 1` (`-ffunction-sections -fdata-sections`) and
  `PSP_GC_LINK ?= 1` (`-Wl,--gc-sections`); `-fno-math-errno`, LTO and `-falign-functions=16`
  measured and rejected (recorded below). During final validation, storm audio was silent with
  GC link: `kcall.S.obj`'s unreferenced `.lib.stub` was dropped (OSABI System V ignored retain),
  leaving `kinit`/`kcall_2` as `jr ra; nop`; added `tools/psp-elf-retain.py` (OSABI GNU +
  `SHF_GNU_RETAIN` on `.lib.stub`) invoked during the libmeaudio merge; storm audio restored
  (`backend=2`, 182 blocks, 92 stream writes, capture exact).
- 2026-12-26 — T4: full Lane B gate matrix + raymath probe exact; Lane A library `da740906…`
  built/installed (device unreachable); docs + evidence updated; commit/push.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| trig accuracy | Sprint 145 contract; exact libm fallback for large/non-finite | `PARITY PASS fails=0`; TRIG_RANGE ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7; `TRIG_EDGE`/`TRIG_ATAN2 OK` | final |
| showcase CPU | `work`/user lower with `PSP_SinCos`/fast trig (no FPS target) | 6.261 → **4.896 ms** (default path); storm 7.456/7.279 → **7.256 ms** | final |
| 3D CPU | classifier/merge work lower at targeted rows; hashes exact | 10.696/15.174/16.715 → **8.005/13.677/14.961 ms**; all FBHASH exact | final |
| codegen | text size/I-cache CPU measured; gates/builds safe | library text 1,811,057→1,810,410 B; sample PRX 1.79→0.50 MB (−72 %); gates exact | final |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `a869c13a…`, b64 | 2D showcase | work default / TRIG_VFPU | 6.261 / 4.909 ms | 0 px diff; capture 4.909 ms exact |
| baseline | Lane B | storm | work TRIG=0 / 1 | 7.456 / 7.279 ms | capture `4c091358…` both |
| baseline | Lane B | 3D showcase | work 400/700/800 | 10.696 / 15.174 / 16.715 ms | hashes exact |
| baseline | Lane B | library / PRX | text / data / BSS; PRX 2D/3D | 1,811,057 / 103,542 / 4,516,232 B; 1,785,554 / 1,817,486 B | default link |
| change T1 | `d56986c3…` | 2D showcase | work default (TRIG_VFPU=1) | **4.896 ms** | 0 px vs baseline trig; gudraws 2100, binds 904 |
| change T1 | `d56986c3…` | storm | work default (TRIG_VFPU=1) | **7.256 ms** | ME audio `backend=2 blocks=182 writes=92`; capture exact |
| change T2 | `d56986c3…` | 3D showcase | work 400/700/800 | **8.005 / 13.677 / 14.961 ms** | hashes `c548ce27…`/`2d3f1de2…`/`d4aab169…` exact; c3 without micro-opt 10.364/13.962/16.091; c1+mopt 10.717/14.842/16.838 |
| change T2 | `d56986c3…` | classifier `=3` | CLASSHASH/BENCH/EDGE | `a4b76078`; `2.903/3.662/2.949/2.833`; `d9c48ef6` | matches c3 baseline |
| change T3 | `d56986c3…` | library / PRX | text / data / BSS; PRX 2D/3D | 1,810,410 / 103,540 / 4,516,149 B; **497,734 / 512,822 B** | `--gc-sections`; 2D −72.1 %, 3D −71.8 % |
| change T3 | rejected | `-fno-math-errno` | text; 2D work; 3D work | 1,811,237; 4.899; 10.924/15.880/19.217 ms | 3D regression |
| change T3 | rejected | LTO (`-O3 -flto`) | archive; link | 7,038,864 B; `undefined reference to GetTime/TraceLog` | plugin warnings |
| change T3 | rejected | `-falign-functions=16` | text; 2D; 3D R20/R35 | 1,823,425; 4.914; 11.284/18.727 ms | regression |
| gates | `d56986c3…` | basic/batch/blend/scene_2d/raymath | hashes/PASS | `16e3726d…`, `b69830b8…`, PASS, `1124a11b…`/`4298c836…`, PARITY PASS | exact |
| gates | `d56986c3…` | 3D gates | 9/9 + 4/4 | scene_3d 9/9 sha-match, clip 4/4 sha-match (1681/233/189/80) | exact |

## 8. Exit criteria

- [x] Fast trig app path implemented/documented with accuracy tests and measured CPU reduction;
      pixels exact or documented delta; no FPS gate.
- [x] 3D CPU experiment yields a measured win adopted, or all negative results recorded with
      gates exact.
- [x] Codegen/I-cache experiments measured; adopted only if CPU/size wins with safe builds/gates,
      otherwise negative recorded.
- [x] Evidence/docs/commit complete; lanes free; `mkdocs build --strict` PASS.

## 9. Result

T1 adopted `TRIG_VFPU ?= 1` as the default in the 2D showcase and storm Makefiles (`TRIG_VFPU=0`
keeps the libm control): 2D showcase work **6.261 → 4.896 ms** (−1.365 ms) with 0 px capture
difference against the T0 TRIG arm, storm **7.256 ms** with an exact `4c091358…` capture; the
Sprint 145 `PSP_SinCos` accuracy contract still passes (`psp_raymath_probe`: `PARITY PASS fails=0`,
`COVERAGE 146/146`, TRIG_RANGE max 5.36e-7 to ±1000π and 1.26e-6 to ±1e7). T2 adopted
`PSP_CULL_FAST=3` as default (visible-frustum interior pre-accept; `=1` exact control) plus direct
`transform`/`xf` access in `rlpsp_mesh.c` (removing four 64-byte matrix copies): 3D showcase
**10.696/15.174/16.715 → 8.005/13.677/14.961 ms** with every FBHASH, `scene_3d` 9/9, `clip_probe`
4/4, `classifier_probe` (`a4b76078`) and `drawmesh_batch_probe` (17/0, `52/80/8`) exact. T3 adopted
function/data sections (`PSP_GC_SECTIONS=1`) and app `--gc-sections` (`PSP_GC_LINK=1`): library text
1,811,057 → 1,810,410 B, data 103,542 → 103,540 B, BSS 4,516,232 → 4,516,149 B; sample PRX
1,785,554 → 497,734 B (2D) and 1,817,486 → 512,822 B (3D). Validation caught that plain
`--gc-sections` dropped the hand-written `kcall` import stub table (OSABI System V made ld ignore
retain), silently disabling the ME audio backend; `tools/psp-elf-retain.py` now marks
`kcall.S.obj`'s `.lib.stub` `SHF_GNU_RETAIN` during the libmeaudio merge, restoring storm audio
(`backend=2`, 182 blocks, 92 stream writes) with the exact capture. `-fno-math-errno`, LTO and
`-falign-functions=16` were measured and rejected. Final Lane B library `d56986c3…`, Lane A
`da740906…` (build/install only; device unreachable); driver `b64` unchanged; all gates and docs
strict pass. Evidence `/home/psp/evidence/p18s4/final-summary.md`.
