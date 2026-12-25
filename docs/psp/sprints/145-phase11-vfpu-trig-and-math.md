# Sprint 145 (P11-S15) — VFPU trig policy, accuracy and app math

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation](../phases/11-general-optimisation.md) (follow-up to P11-S13/S14) |
| Sprint | P11-S15 |
| Branch / base commit | `master` @ `869e07b0f` (153 closed); driver pspgu `b64` content hash `4903f2d0…`; libmeaudio `main` @ `595b84f` leave; defaults `PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`, `PSP_RAYMATH_CORE=0`, `PSP_RAYMATH_VFPU=1` on PSP, `TRIG_VFPU=0`, `USE_PSP_RAYMATH=0`, `PSP_ALLOC=0`, `PSP_LOAD_IO=1` |
| Started / closed | 2026-12-20 (written) / 2026-12-25 |
| Build number(s) | baseline Lane A `9f955484…`, Lane B `77e1a643…`; final Lane A `cf75fa50…`, Lane B `d61e1e8a…` (text 1,792,088 / data 103,522 / bss 4,909,444 B; `PSP_RAYMATH_CORE=1` default); `src/psp_raymath.h` sha `a7379409…`; `basic_shapes.elf` text 1,392,724 / data 103,884 / bss 2,253,280; anchors `pspguDrawSpritesPinned=0x10bb3c`, `rlpsp_vfpu_init=0x100f30`, `LoadFileData=0x12420`, `rlpspMalloc=0x1e124`, `sinf=0x118de0`; 3D showcase ELF `MatrixMultiply=0x5790`, `Vector3Transform=0x3254`, `pspguDrawSpritesPinned=0x113034`, `rlpsp_vfpu_init=0x108428`, `sinf=0x1202d8` |
| Tasks | 6/6 done |
| Status | **Closed 2026-12-25** — 3-term Cody-Waite reduction + libm/NaN/zero guards in `psp_raymath.h`/`PSP_SinCos`, worker VFPU math probe, `PSP_SinCos` split to keep default layout exact; `PSP_RAYMATH_CORE=1` adopted default (3D showcase 14.52→9.33 ms exact); 2D/3D/storm opt-in arms and default gates clean |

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

**First action.** T0 baseline is archived in
`/home/psp/evidence/p11s15/readiness-summary.md` and the logs/captures beside it. Start T1 by
extending the probe with full-range/edge vectors and improving `PSP_SinCos`/`psp_rm_reduce`
range reduction, then T2's worker-thread VFPU-kernel + `PSP_SinCos` context test; T3 must
separate `static inline` linkage from VFPU and re-measure `PSP_RAYMATH_CORE=0/1` on this base.

**Readiness audit (2026-12-25).** Verified on `869e07b0f` + driver `b64` + libmeaudio `595b84f`; evidence `/home/psp/evidence/p11s15/readiness-summary.md` and logs/captures in that directory. Keep these facts pinned while implementing:

- **Parity/probe.** `python3 tools/psp-raymath-parity.py --check src/raymath.h src/psp_raymath.h` reports `functions=146/146 operators=63/63 types=7 macros=6 PARITY PASS`; `psp_raymath_probe` `PSP_RAYMATH_VFPU=1` `COVERAGE 146/146`, `CONTRACT init/fpuvfpu/nan/gum/align PASS`, `PARITY PASS fails=0`, max probe error `5.36e-7`; `=0` scalar `PARITY PASS`, contract skipped. Header sha `a4aac9a7…` is identical in `src/` and both toolchains; `src/rlpsp_math.h` sha `41431cfe…`, `src/platforms/rlpsp_math.c` sha `11cbdbb2…`, upstream `src/raymath.h` sha `f743fb91…`.
- **Probe coverage gap.** The 16 `jit` rows are only `0.1..1.2` rad; no large/negative angles, multiples of π/2, ±0, Inf/NaN function or worker-kernel test. T1 must extend the parity/accuracy suite; T2 must add actual worker-thread VFPU math. The extended probe needs ~75 s (`run ... 75`).
- **Range/accuracy baseline** (`trig_range_probe`, Lane B): `psp_rm_sinf/cosf` (2-term Cody-Waite, `psp_raymath.h:196-204`) max abs error 4.77e-7 / 5.36e-7 at ±2π, 4.17e-7 at ±1000π, 1.31e-6 at ±1e5, **0.495 at ±1e7** (int cast/float precision limit). `PSP_SinCos` (`rlpsp_sincosf`, `vrot.p`, **no range reduction**) is 5.36e-7 at ±2π, **2.40e-5 at ±100π**, **2.18e-4 at ±1000π** (returns 0 vs ref 1.198e-4), 7.01e-3 at ±1e5; ±0 sign, ±π/2, ±π edges recorded. T1's main lever is `PSP_SinCos` range reduction plus the `psp_raymath` large-angle guard; keep the bounded opt-in tolerance if no exact arm exists.
- **Thread/VFPU context.** `vfpu_attr_probe` shows `pspvfpu_initcontext()` sets attr `0x800000FF→0x800040FF`; `PSP_RaymathInit()` flips the same bits with zero heap. The probe's worker test only checks the attr flip, not VFPU math. `rlpsp_vfpu_init()` owns one process-wide `rlpspVfpuContext` (created once, 528 B via `pspvfpu_initcontext`); `PSP_SinCos()` lazily calls it only when NULL, and `DrawTexturePro` calls `rlpsp_vfpu_init()` on rotated draws. A worker without `THREAD_ATTR_VFPU` calling `PSP_SinCos` after main init would skip init and run VFPU unattr'd; T2 must test/document and fix or require `PSP_RaymathInit()`/thread attr. Library `update_thread` and audio decoder/feeder threads are created with `PSP_THREAD_ATTR_VFPU`; no library worker currently calls `PSP_SinCos`.
- **Workload baseline (Lane B, current lib `77e1a643…`).** 2D showcase `FRAMES=300 VSYNC=1`: control work **6.462 ms** / avg 19.673 / 50.8 fps; `TRIG_VFPU=1` **3.411 ms** / 19.228 / 52.0 fps; capture diff at frame 300 **18 px** (14 HUD fps digits + 4 scene), max Δ248; frame 60 (`FRAMES=61`) **32 px** (18 HUD + 14 scene), scene pixels near x354–361/y146–153 and x241–242/y144. Diff source is VFPU trig precision moving particle/glow subpixels plus HUD FPS text; 131's older 42 px number is not the current run. 3D instanced (`PSP_INSTANCED=1 FRAMES=120 VSYNC=1 CHECKSUM=1`): control work **4.125 ms**, FBHASH f60 `c548ce27`; `TRIG_VFPU=1` **2.567 ms**, FBHASH `f2709a64`; capture at frame 119 0 px. Default merged 3D `psp_showcase` does **not** reference `PSP_TRIG_VFPU` (guard is inside `PSP_INSTANCED`), so 3D trig arms require `PSP_INSTANCED=1`. Storm `FRAMES=120 VSYNC=1`: 9.282→9.019 ms (−2.8 %), 54.6 fps both, capture **0 px**. `USE_PSP_RAYMATH=1` is wired only in `psp_showcase` and `matrix_probe` Makefiles.
- **Matrix probe confound.** `MODE=api` control→`USE_PSP_RAYMATH=1`: `Vector3Transform`/`QuaternionTransform` 0.112→0.067 µs, `MatrixMultiply` 1.111→1.072, `GetScreenToWorld2D` 2.384→2.997 (worse), timer 2.643→3.583, other ops flat. `psp_raymath.h` changes `RMAPI` from upstream `inline` to `static inline`, so non-trig gains are inlining/layout effects, not VFPU; T3 must separate linkage from VFPU and use control→change→control. `PSP_RAYMATH_CORE=1` remains `0` default (old negative numbers; retest only under T3 after P10-S60, which is closed and in this base).
- **Layout/commands.** Current libs Lane A `9f955484…`/Lane B `77e1a643…`; probe ELF anchors `PSP_SinCos=0x116700`, `rlpsp_vfpu_init=0x116668`, `rlpsp_vfpu_shutdown=0x1166c4`; current instanced `psp_showcase.elf` `Vector3Transform=0x87e0`, `MatrixMultiply=0xad1c`, `PSP_SinCos=0x24174`. The parity command needs both header paths; build the library with `(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8)` under the lane env, then `./tools/psp-lane.sh --lane b install`; copy headers if `src/psp_raymath.h` changes. Probe/matrix/showcase run timings: probe SLIP 40, matrix 12, showcase/storm 16; captures require waiting for DONE then `pspsh -p 10000 -e "scrshot host0:/...raw"`. Storm requires `suspense.mod` in the lane root (present).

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
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

python3 tools/psp-raymath-parity.py --check src/raymath.h src/psp_raymath.h
make -C psp-tests/psp_raymath_probe clean && make -C psp-tests/psp_raymath_probe NATIVE=1 PSP_RAYMATH_VFPU=1
make -C psp-tests/matrix_probe clean && make -C psp-tests/matrix_probe NATIVE=1 MODE=api USE_PSP_RAYMATH=1
make -C psp-tests/samples/psp/psp_2d_showcase clean && make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1 TRIG_VFPU=1
make -C psp-tests/samples/psp/psp_showcase clean && make -C psp-tests/samples/psp/psp_showcase NATIVE=1 FRAMES=120 VSYNC=1 CHECKSUM=1 PSP_INSTANCED=1 TRIG_VFPU=1
make -C psp-tests/samples/psp/psp_2d_storm_street clean && make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=120 VSYNC=1 TRIG_VFPU=1

./tools/psp-lane.sh --lane b lock --purpose "P11-S15 VFPU trig policy"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run probe_vfpu1.prx 40
./tools/psp-lane.sh --lane b run matrix_probe.prx 12
./tools/psp-lane.sh --lane b run psp_2d_showcase.prx 16
./tools/psp-lane.sh --lane b run psp_showcase.prx 16
./tools/psp-lane.sh --lane b run psp_2d_storm_street.prx 16
# capture after DONE: timeout 15 pspsh -p 10000 -e "scrshot host0:/name.raw"
./tools/psp-lane.sh --lane b unlock

# library arms: always PLATFORM=PLATFORM_PSP under the lane env
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p11s15_build.log 2>&1
./tools/psp-lane.sh --lane b install
# if a public header changes: copy raylib.h rlgl.h raymath.h psp_raymath.h rcamera.h + src/platforms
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

- [x] Lane A/B free; baseline library/driver hashes, parity logs and gate
      hashes/captures archived (`/home/psp/evidence/p11s15/readiness-summary.md`).
- [x] `psp_raymath.h` sha256 (`a4aac9a7…`) and probe/parity goldens recorded;
      current `TRIG_VFPU`/`USE_PSP_RAYMATH` opt-in arms build on Lane B.
- [x] Thread attribute requirements/current VFPU context code audited (worker
      kernel + `PSP_SinCos` lazy-context gaps documented for T2).
- [x] P10-S60 (144) closed and included in base `869e07b0f`; current `.text`
      anchors recorded as the control.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and trig diff attribution.** Run parity/probe/baseline matrix; on `psp_2d_showcase` and 3D showcase/storm record `TRIG_VFPU=0/1` work, hashes and pixel diffs; identify where the 42 px diff originates (coordinate accumulation, range reduction, rounding) using a deterministic probe/fixture. Record VFPU/libm max error over used ranges. | `done` | baseline tables + pixel diff source identified; no code change | `readiness-summary.md`, `T2_vfpu.log`, `2d_*`, `3d_*`, `storm_*`, `trig_range_probe.log` |
| T1 | **Range reduction / accuracy study.** Test improved Cody-Waite/payne-hanek-lite or VFPU-friendly reduction for `PSP_SinCos`/`psp_raymath` `sinf`/`cosf` (and keep `atan2f` accuracy) against libm over full input ranges, ±0, Inf/NaN, large angles, multiples of π/2; record max ULP/abs error and speed. If an exact/zero-pixel arm exists at same or better speed, adopt for the opt-in path; otherwise record the bounded tolerance and keep opt-in. | `done` | parity suite 146/146 + edge tests; max error and speed table; mutation test still fails on broken reduction; no default gate movement without adoption | 3-term Cody-Waite + >1e5/non-finite fallback + `vfpu_atan2f` zero/non-finite guard; `TRIG_RANGE` ≤5.36e-7 to ±1000π / ≤1.26e-6 to ±1e7, scalar 5.96e-8, `TRIG_ATAN2` 4.77e-7, edges/NaN/Inf PASS; mutation `PARITY FAIL fails=7`; speed unchanged (`Vector2Rotate` 2.104 vs 2.108 µs) | `T1_probe_vfpu1_final.log`, `T1_probe_vfpu0_final.log`, `T1_probe_mutation.log` |
| T2 | **Thread-safe opt-in integration and documentation.** Verify `psp_raymath.h`/`PSP_SinCos` on main and worker threads (VFPU attribute/context requirements), lazy init behavior and `PSP_RaymathInit` contract; add/repair a documented per-app recipe (`docs/psp/recipes` or memory-map §15) showing `USE_PSP_RAYMATH=1`, `TRIG_VFPU=1`, accuracy/pixel policy, and thread rules. Add a probe/test for worker-thread use if missing. | `done` | probe passes main+worker thread; recipe builds/links; docs state accuracy/tolerance and default remain exact | `CONTRACT worker_math psp_rm=1 PASS`, `CONTRACT worker_vfpu_attr PASS`, `init` attr flip PASS; recipe `docs/psp/recipes/vfpu-math.md` (thread/context/accuracy/pixel rules); `PSP_SinCos` context split to `rlpsp_sincos.o` | `T1_probe_vfpu1_final.log`, recipe |
| T3 | **Targeted library math retest.** Re-test targeted hot call sites (e.g. `MatrixMultiply`/vector transform in `rcore`/`rmodels` behind an explicit switch) after P10-S60 layout work; only adopt if ≥0.5 ms or ≥5% work/ceiling gain with exact hashes and no layout regression; otherwise close `PSP_RAYMATH_CORE=0` with updated numbers. | `done` | control→change→control; exact hashes/captures; measured gain or recorded negative; `.text`/anchors recorded | **adopted default `PSP_RAYMATH_CORE=1`**: 3D showcase work 14.521/14.523→9.343/9.345 ms (avg 16.93→16.79, FBHASH `c548ce27`, capture `ece770ac…` exact, 0 px); matrix camera ops flat/slightly slower (`GetCameraMatrix2D` 1.402→1.539); 2D showcase 6.459→6.480 neutral; gates/build verified; text 1,792,088 | `T3_show_*`, `T3_matrix_*`, `T4_show3d_default.log` |
| T4 | **Opt-in sample arms and parity gates.** Configure and verify opt-in arms (`TRIG_VFPU=1`/`USE_PSP_RAYMATH=1`) for 2D showcase, 3D showcase and storm demos with recorded build flags, hashes and pixel-diff counts/tolerances; keep default arms exact (`TRIG_VFPU=0`). Do not change default sample gates/baselines. | `done` | default gates/captures exact; opt-in arms reproducible with documented diffs; no unintended source default changes | 2D `TRIG_VFPU=1` 6.478→5.085 ms (scene 0 px, 10 HUD fps px, known `8faf3e97…`/`674d6721…` HUD variant); 3D instanced 3.444→2.905 ms, FBHASH `c548ce27` same, capture 0 px; storm 9.132 vs 9.156 ms neutral 0 px; default 2D `674d6721…`, 3D `c548ce27`/`ece770ac…`, blend PASS, basic `16e3726d…`, batch `b69830b8…` | `T4_*`, `T4_lanea_2d.log` |
| T5 | **Docs, follow-ups and close.** Update phase 11/memory-map §10.1/§15, recipe, sprint task log/Result with the full matrix and rejected arms; `mkdocs build --strict`; archive evidence; lanes free; unrelated files untouched. | `done` | docs strict; evidence archived; lanes free | recipe + memory-map/environment/phase/execution updates; `mkdocs build --strict`; evidence `/home/psp/evidence/p11s15/final-summary.md`; Lane A 32 MB PASS |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `869e07b0f` + driver `b64` + libmeaudio `595b84f`: parity PASS `146/146` + `63/63`, probe VFPU=1 contracts PASS / VFPU=0 scalar PASS, header sha recorded in both toolchains; range probe recorded `psp_rm` 5.36e-7 to 1e5 and 0.495 at 1e7, `PSP_SinCos` 5.36e-7→2.18e-4 at 1000π→7.01e-3 at 1e5 (no reduction); Lane B baseline 2D work 6.462→3.411 ms with 18 px frame-300 diff (14 HUD +4 scene), 3D instanced 4.125→2.567 ms with FBHASH `c548ce27`→`f2709a64` and 0 px frame-119 capture, storm 9.282→9.019 ms 0 px; matrix_probe control→opt-in table recorded (inlining confound flagged); thread/context audit found missing worker VFPU-kernel test and global `PSP_SinCos` context gap; commands corrected (parity args, lane env, `PLATFORM=PLATFORM_PSP`, SLIP 40, `PSP_INSTANCED=1`, capture workflow); evidence `/home/psp/evidence/p11s15/readiness-summary.md`. Status → ready for implementation.
- 2026-12-25 — implemented T1–T5 on Lane B (primary) + Lane A (32 MB), driver `b64` unchanged. T1: 3-term Cody-Waite reduction + `|x|>1e5`/non-finite libm fallback + NaN return + `vfpu_atan2f` zero/non-finite guard in `psp_raymath.h` and `PSP_SinCos`; extended `psp_raymath_probe` with 8192/4096-sample ranges ±2π..±1e7, edge/NaN/Inf/atan2 grid; max abs err ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7, atan2 4.77e-7; scalar arm 5.96e-8; mutation `PARITY FAIL fails=7`; T2: worker `PSP_RaymathInit`+VFPU math and VFPU-attr worker contract PASS; `PSP_SinCos` moved to separate `rlpsp_sincos.o` + `rlpsp_math.o` 312-byte layout pad so default apps keep addresses; recipe `docs/psp/recipes/vfpu-math.md` documents accuracy/pixel/thread rules; T3: `PSP_RAYMATH_CORE=1` adopted default after control→change→control 3D showcase work 14.521/14.523→9.345/9.343 ms, FBHASH `c548ce27` and capture `ece770ac…` identical, 2D showcase neutral 6.459→6.480, matrix camera ops flat/slightly slower; T4: 2D `TRIG_VFPU=1` 6.478→5.085 ms (scene 0 px, 10 HUD fps px), 3D instanced 3.444→2.905 ms same FBHASH/capture 0 px, storm 9.132 vs 9.156 ms 0 px; default gates `blend PASS`, `16e3726d…`, `b69830b8…`, 2D `674d6721…`, 3D `c548ce27`/`ece770ac…`; Lane A 32 MB RAM free 782,336 PASS; final libs Lane A `cf75fa50…`/Lane B `d61e1e8a…` text 1,792,088/data 103,522/bss 4,909,444. T5: docs updated; `mkdocs build --strict`; evidence `/home/psp/evidence/p11s15/final-summary.md`. Status → Closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| parity | parity suite 146/146 + edge/contract tests; max error documented ≤ current bound or better | probe 146/146, contracts PASS (incl worker math/attr), ranges ±2π..±1e7 all PASS; max abs ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7, atan2 4.77e-7; mutation FAILs=7 | final |
| default gates | `TRIG_VFPU=0`/`PSP_RAYMATH_CORE=0` gates/hashes/captures byte-identical | `blend_gate PASS`, `basic_shapes 16e3726d…`, `batch_check b69830b8…`, 2D showcase `674d6721…`, 3D showcase FBHASH `c548ce27`/capture `ece770ac…` | final |
| opt-in gain | record work/hash/pixel diff for 2D/3D/storm arms; no default change without exact + measured win | 2D 6.478→5.085 ms (scene 0 px, 10 HUD fps px), 3D inst 3.444→2.905 ms (FBHASH/capture exact), storm 9.132 vs 9.156 ms (0 px); core default 14.52→9.33 ms | final |
| thread safety | main+worker VFPU probes pass; no fault without attribute | `CONTRACT init/worker_math/worker_vfpu_attr/fpuvfpu/nan/gum/align PASS`; worker uses `PSP_RaymathInit`; recipe states attr rule | final |
| layout | `.text`/anchors recorded for every arm | final Lane A/B text 1,792,088 / data 103,522 / bss 4,909,444; basic ELF text 1,392,724; anchors recorded in header; default 2D layout/capture preserved by `rlpsp_sincos.o` split | final |

## 7. Measurements

| arm | build | workload | work ms | fps/hash/pixels | notes |
|---|---|---|---|---|---|
| readiness baseline | `77e1a643…` | 2D showcase `TRIG_VFPU=0/1` | 6.462 / 3.411 | avg 19.673/19.228; 18 px f300 (14 HUD+4 scene) | before reduction |
| readiness baseline | same | 3D inst `TRIG_VFPU=0/1` | 4.125 / 2.567 | FBHASH `c548ce27`/`f2709a64`; capture 0 px | before reduction |
| readiness baseline | same | storm `TRIG_VFPU=0/1` | 9.282 / 9.019 | 54.6 fps; 0 px | before reduction |
| default header opt-in | final `d61e1e8a…` | 2D showcase `TRIG_VFPU=0/1` `FRAMES=300` | 6.478 / 5.085 | avg 19.674/19.507; 50.8/51.3 fps; scene 0 px, 10 HUD fps px | `TRIG_VFPU=0` capture `674d6721…`; opt HUD variant `8faf3e97…` |
| 3D instanced | final | `PSP_INSTANCED=1 FRAMES=120 CHECKSUM=1 TRIG_VFPU=0/1` | 3.444 / 2.905 | FBHASH `c548ce27` both; avg 16.790/16.789; capture 0 px | exact hash/capture |
| storm | final | `FRAMES=120 VSYNC=1 TRIG_VFPU=0/1` | 9.132 / 9.156 | avg 18.320 both / 54.6 fps; capture 0 px | neutral within noise |
| core math | control `PSP_RAYMATH_CORE=0` vs `=1` final | `psp_showcase FRAMES=120 CHECKSUM=1` | 14.521/14.523 → 9.343/9.345 | avg 16.931/16.940 → 16.790/16.788; FBHASH `c548ce27`, capture `ece770ac…` both | adopted default `=1` |
| matrix probe | `USE_PSP_RAYMATH=0/1` | `matrix_probe MODE=api` | — | Vector3/Quat 0.112→0.067 µs, MatrixMultiply 1.111→1.072, GetScreenToWorld2D 2.384→2.997; core `GetCameraMatrix2D` 1.402→1.539 | static-inline confound; core matrix ops flat/slower |
| range/accuracy | final probe VFPU=1 / =0 | 146 functions + ranges ±2π..±1e7 + edges | — | max abs ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7; scalar 5.96e-8; atan2 4.77e-7; mutation `PARITY FAIL fails=7` | 8192/4096 samples per range |

## 8. Exit criteria

- [x] Accuracy/range-reduction study complete; parity suite and probe green;
      default libm gates/captures unchanged. — 3-term reduction + fallbacks,
      full-range/edge tests PASS, mutation fails, default gates exact.
- [x] Opt-in path (`psp_raymath.h`, `PSP_SinCos`, `TRIG_VFPU`/`USE_PSP_RAYMATH`)
      works on main/worker threads and is documented with accuracy/pixel policy.
      — worker contract PASS, recipe `vfpu-math.md` added.
- [x] Targeted library math retested with control→change→control; adopted only
      on exact measured win, otherwise recorded negative. — adopted
      `PSP_RAYMATH_CORE=1` default: 3D showcase 14.52→9.33 ms with identical
      hash/capture; 2D neutral; matrix camera ops flat/slightly slower.
- [x] `mkdocs build --strict`, evidence archived, lanes free. — evidence
      `/home/psp/evidence/p11s15/final-summary.md`; Lane A 32 MB PASS.

## 9. Result

Closed 2026-12-25. `psp_raymath.h` and `PSP_SinCos` now use a three-term
Cody-Waite range reduction with libm fallback for finite `|x| > 100000`, NaN for
non-finite inputs, and a zero/non-finite guard around `vfpu_atan2f` (the pspsdk
helper divides internally and faults on zero denominators). The extended
`psp_raymath_probe` checks 8192/4096-sample ranges from ±2π to ±1e7, edge/sign
cases, NaN/Inf, an 81-point atan2 grid, and main/worker VFPU contracts; all pass
with max abs error 5.36e-7 to ±1000π, 1.26e-6 to ±1e7, scalar 5.96e-8, and a
mutated constant producing `PARITY FAIL fails=7`. `PSP_SinCos` was moved to
`platforms/rlpsp_sincos.o` (pulled only when referenced) and `rlpsp_math.o`
keeps its 312-byte layout, so default apps preserve their addresses; the default
2D showcase capture is `674d6721…` again. Worker `PSP_RaymathInit` + VFPU math
and VFPU-attr workers pass; the recipe `docs/psp/recipes/vfpu-math.md` documents
the thread/context/accuracy/pixel contract.

The T3 library retest found a large exact win from the opt-in core header:
`PSP_RAYMATH_CORE=1` reduced 3D showcase work **14.52→9.33 ms** (avg 16.93→
16.79 ms) with identical FBHASH `c548ce27` and capture `ece770ac…`; 2D showcase
stayed neutral (6.459→6.480 ms), camera ops were flat/slightly slower in
`matrix_probe`, and all gates (`blend`, `16e3726d…`, `b69830b8…`, `674d6721…`)
pass. `PSP_RAYMATH_CORE=1` is adopted as the default with `=0` as scalar control.
Opt-in sample arms: 2D `TRIG_VFPU=1` 6.478→5.085 ms with scene diff **0 px**
(10 HUD pixels are the FPS string, known `8faf3e97…`/`674d6721…` HUD variant);
3D instanced 3.444→2.905 ms with identical `c548ce27` and 0 px capture; storm
9.132 vs 9.156 ms (neutral) with 0 px. Lane A 32 MB boots/runs (`RAM free
782336 max 524288`). Final libs Lane A `cf75fa50…` / Lane B `d61e1e8a…` (text
1,792,088, data 103,522, bss 4,909,444). Evidence
`/home/psp/evidence/p11s15/final-summary.md`; `mkdocs build --strict` clean.

## 10. Follow-ups

- `PSP_RAYMATH_CORE=1` is now default; worker threads that call core math or
  `PSP_SinCos` must call `PSP_RaymathInit()` or have `THREAD_ATTR_VFPU`. Keep
  the recipe/thread rule in app reviews; `PSP_RAYMATH_CORE=0` remains the
  scalar-core fallback.
- 2D showcase `TRIG_VFPU=1` can show 10 HUD-only FPS pixels (`8faf3e97…` vs
  `674d6721…`); scene pixels are identical. Keep the HUD FPS policy in sample
  comparisons; no sample default changed from `TRIG_VFPU=0`.
- Combined hotpath adoption/headroom is P7-S14 (155), next in the execution
  plan.
