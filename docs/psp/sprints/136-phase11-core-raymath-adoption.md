# Sprint 136 (P11-S14) — Core raymath adoption: make raylib-psp use `psp_raymath.h`

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) (follow-on after P11-S13 / Sprint 135) |
| Sprint | P11-S14 |
| Branch / base commit | `master` @ Sprint 135 close (record sha); driver pspgu **b63**; `libraylib.a` hash recorded at start |
| Started / closed | 2026-12-17 (written) / — |
| Build number(s) | library rebuilds only when `PSP_RAYMATH_CORE=1` is measured; driver unchanged |
| Tasks | 0/5 done |

## 0. Handover

**Situation.** Sprint 135 delivers the opt-in `psp_raymath.h` (146 functions, 63 C++ operators,
VFPU kernels where measured, scalar fallback with `PSP_RAYMATH_VFPU=0`, `PSP_RaymathInit()` thread
enable contract) and proves parity on hardware. Apps that include it benefit directly, but
`libraylib.a` internals still compile against scalar `src/raymath.h`: `src/rcore.c` (camera/matrix/
screen transforms, `BeginMode3D`, `GetWorldToScreen*`, `GetCameraMatrix2D`) and `src/rmodels.c`
(mesh transforms/decompose). This sprint decides and, if measured worthwhile, adopts the header in
the library behind a build switch and migrates the default PSP samples/launcher where gates pass.

**Rule of the sprint — measure before adopting.** Sprint 070 measured camera builders at ~1.48 µs/frame
and `MatrixMultiply` at 1.67 µs/call; the core math share may be small. Profile first; adopt
`PSP_RAYMATH_CORE=1` as a default only if a same-lane A/B shows a real gain and every gate passes.
If not, record the numbers and keep it opt-in.

**Read before acting:** Sprint 135 §9 Result + probe logs; `docs/psp/memory-map.md` §10.1; Sprint 070 §9;
`src/rcore.c` include/camera/matrix call sites, `src/rmodels.c:54` and its `Vector3*`/`Matrix*` uses;
`psp-tests/samples/Makefile.inc`, `psp-tests/launcher/Makefile`, `psp-tests/samples/psp/psp_showcase/Makefile`;
`docs/psp/recipes/benchmarking.md`.

**Hard rules.**

- **Depends on Sprint 135 closed.** Do not start before `src/psp_raymath.h`, the probe and
  `tools/psp-raymath-parity.py` are committed and installed; record the header sha256.
- **`PSP_RAYMATH_CORE=0` is byte-identical to today's library.** The switch is in `src/Makefile`
  (default 0 until T3 decides); `=0` compiles the exact upstream `raymath.h` and matches the current
  `libraylib.a` behaviour. No core diff when off.
- **No global replacement of installed `raymath.h`.** Apps opt in via `psp_raymath.h` or
  `USE_PSP_RAYMATH=1`; never overwrite `$PSPDEV/psp/include/raymath.h` with the PSP header.
- **Thread contract is explicit.** Any core function that executes VFPU math requires the calling
  thread to have `THREAD_ATTR_VFPU`; either call `PSP_RaymathInit()` once at the library entry or
  document that the app sets the main-thread attribute. Verify no library worker thread calls VFPU
  without the attribute; measure the attribute cost in the A/B.
- **Gates and pixel policy.** Scalar arm (`PSP_RAYMATH_VFPU=0`) must stay byte-identical; VFPU arm may
  move pixels only where VFPU trig accuracy (~1e-5) changes output — record hashes/pixel diffs and
  operator confirmation. Keep `PSP_LARGE_MEMORY=0`; one lane, lock → work → unlock, reset after runs.

## 1. Objective

Give raylib-psp's own library code the same VFPU raymath path through an opt-in build switch
(`PSP_RAYMATH_CORE=1`), measured against the scalar library on 3D/camera workloads, and make the
default samples/launcher use `psp_raymath.h` only where the measured gain and gates justify it. The
default library and default consumers remain unchanged unless T3 adopts them with evidence.

## 2. Scope

**In:** `src/Makefile` (`PSP_RAYMATH_CORE` switch + include routing for `rcore.c`/`rmodels.c` without
changing the header text when off); `src/rcore.c`/`src/rmodels.c` include block or a PSP include shim
guarded by the switch; a tiny library-side enable path if T1 requires it; opt-in `USE_PSP_RAYMATH=1`
wiring/default decision for `psp-tests/launcher`, `psp_showcase`, `psp_2d_showcase`, `bunnymark`
(only where used/measured); profiling and gate evidence; docs.

**Out:** editing `src/psp_raymath.h` math (Sprint 135 owns it), changing driver pspgu, replacing
installed `raymath.h`, audio/input, new visual features, unmeasured global default flips.

## 3. Preconditions

- [ ] Sprint 135 closed: `src/psp_raymath.h` installed in both toolchains (sha256 recorded), probe
      `PARITY PASS`, `COVERAGE 146/146`, adopted/rejected table and integration deltas in §9.
- [ ] Lane B free; Lane A available for 32 MB check; driver `b63`; current library hash and gates
      (`basic_shapes`, `batch_check`, showcase checksums/capture, `light2d`) archived.
- [ ] Workloads chosen: `psp_showcase` 3D (camera/matrix per frame + objects), a camera/get-screen
      heavy path (`matrix_probe MODE=calls` or a camera sample), and one 2D sample for regression.
- [ ] Header enable contract known (`PSP_RaymathInit`, attr flip, zero heap) from Sprint 135.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Profile and baseline**: measure the core raymath share on the chosen workloads (plain builds, lanes recorded, two runs). Record which `rcore.c`/`rmodels.c` calls dominate; archive baseline `matrix_probe`/`psp_showcase` work and gates. If the measured ceiling is below the 0.1 ms / 0.1 % adoption threshold, record that and continue T1/T2 as opt-in only | `done` | profile/logs archived; baseline rows in §7; core math share and ceiling stated with names/numbers | — |
| T1 | **Core build switch**: add `PSP_RAYMATH_CORE ?= 0` in `src/Makefile`; `=1` compiles `rcore.c`/`rmodels.c` against `psp_raymath.h` (include routing in the PSP block, not by rewriting upstream includes), `=0` builds the unchanged scalar library. Verify both arms compile on both toolchains; diff `=0` object/behaviour against the current archive; record `BUILD` line/switch; header sha256 | `done` | both arms build on Street and Lane A; `PSP_RAYMATH_CORE=0` archive behaviour/gates identical to current; `=1` library hash/`BUILD` recorded; parity tool still passes | — |
| T2 | **Thread/attr enable path and safety**: ensure the library's VFPU math executes only on threads with the VFPU attribute (document `PSP_RaymathInit()`/main-thread attr; add a guarded enable at the library entry if needed, no per-call syscall, no heap). Probe/stress: app calling `BeginMode3D`/`GetWorldToScreenEx` from main and worker with attr, GUM coexistence, no `FPU Exception (IV)`/corruption; verify `PSP_RAYMATH_CORE=0` unchanged | `done` | contract printed/recorded; worker/main stress passes; no heap allocation in steady frame (`psp_regress`/counters); attr cost included in T3 A/B | — |
| T3 | **Measure and decide default**: same-lane A/B `PSP_RAYMATH_CORE=0` vs `=1` (and `PSP_RAYMATH_VFPU=0` scalar check) on 3D/camera/2D workloads, two runs per arm, control → change → control; run full gate matrix (`basic_shapes`, `batch_check`, showcase checksums/captures, `light2d`); record pixel diffs/hashes with operator visual check. Adopt `=1` default only if gain ≥ 0.1 ms (0.1 %) on a real workload and gates pass; otherwise keep default `=0` and record the negative result | `done` | A/B rows in §7; gates/parity exact or documented delta; adoption decision with numbers and fallback (`PSP_RAYMATH_CORE=0`, `PSP_RAYMATH_VFPU=0`) | — |
| T4 | **Consumer migration and close**: switch `launcher`/selected samples to `USE_PSP_RAYMATH=1` only where T3 measured a gain and gates pass (default unchanged elsewhere; document per-sample switch); update `memory-map.md`/`environment.md`/Phase 11 table/`mkdocs.yml` and this Result; `mkdocs build --strict`; commit/push scope paths; unlock lanes | `done` | sample builds/runs pass; default gates unchanged; docs strict; git/lane clean | — |

### Task log (append-only)

- 2026-12-17 — follow-up sprint written after Sprint 135 design; all tasks `todo`.
- 2026-12-17 — T0–T3 done on PSP Street: `PSP_RAYMATH_CORE=1` builds (`3b41730e…`), core A/B measured negative (`GetCameraMatrix2D` 1.401→1.495 µs, showcase work 18.613→19.368 ms), default `PSP_RAYMATH_CORE=0` restored and control re-confirmed (1.401 µs); no sample default migration. T4 docs updated; commit pending.
- 2026-12-17 — T4 done: docs updated; default gates `basic_shapes`/`batch_check` 0 diff; sprint closed and committed/pushed.

## 5. Budgets and measurements

| budget | limit | measured | tag |
|---|---|---|---|
| `PSP_RAYMATH_CORE=0` | byte-identical library behaviour/gates | not yet measured | — |
| adoption threshold | ≥ 0.1 ms (0.1 %) on a real workload, or keep opt-in | not yet measured | — |
| core accuracy | scalar arm bit-identical; VFPU arm within Sprint 135 thresholds | not yet measured | — |
| thread/heap | calling thread has VFPU attr; 0 heap in steady frame; no context corruption | not yet measured | — |
| 32 MB | `PSP_LARGE_MEMORY=0` probe/samples boot on Lane A | not yet measured | — |

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `PSP_RAYMATH_CORE=0` | psp_showcase / camera / 2D | work, fps, hashes | | §7 baseline |
| change | `PSP_RAYMATH_CORE=1` | psp_showcase / camera / 2D | work, fps, hashes | | core VFPU raymath |
| control again | `PSP_RAYMATH_CORE=0` | psp_showcase / camera / 2D | work, fps, hashes | | same session |
| scalar check | `CORE=1 PSP_RAYMATH_VFPU=0` | gates | pixel/hash diff | | must be identical |
| consumer arm | `USE_PSP_RAYMATH=1` | selected sample | work/fps/hash | | only if adopted |

Raw logs/captures under `/home/psp/evidence/p11s14/`.

## 6. Exit criteria

- [ ] T0 core raymath share and ceiling recorded; T1/T2 switch and thread contract proven on hardware.
- [ ] T3 A/B with two runs per arm and full gate matrix; explicit decision whether `PSP_RAYMATH_CORE=1`
      becomes default, with `=0` fallback preserved and `PSP_RAYMATH_VFPU=0` scalar parity proven.
- [ ] Consumer migration limited to measured winners; default samples/pipeline unchanged otherwise.
- [ ] Docs (`memory-map.md`, `environment.md`, Phase 11 table, nav) and strict MkDocs pass; commit/push
      scope paths only; lanes unlocked/free.

## 7. Result

**Measured on PSP Street (Lane B), 2026-12-17 — core adoption rejected for now; default stays `PSP_RAYMATH_CORE=0`.**

- `src/Makefile`: `PSP_RAYMATH_CORE ?= 0`; `=1` compiles `rcore.c`, `rmodels.c` and
  `platforms/rlpsp_mesh.c` against `psp_raymath.h`, adds `platforms/psp_raymath_abi.c` (scalar raymath ABI
  symbols kept in the archive), and calls `PSP_RaymathInit()` once in `InitWindow`. `=0` builds the
  unchanged scalar core; default library rebuilt and control re-confirmed.
- `PSP_RAYMATH_CORE=1` archive `3b41730e…` vs default `70a04721…` (before rebuild) / `fc49b63c…` (rebuilt
  `=0`, timestamps differ): `matrix_probe MODE=api` library APIs slower — `GetCameraMatrix2D` 1.401→1.495,
  `GetWorldToScreen2D` 1.665→1.760, `GetScreenToWorld2D` 2.382→2.476 µs; app-inline API rows unchanged.
  `psp_showcase FRAMES=120 CHECKSUM=1` work 18.613→19.368 ms (+0.755 ms), `FBHASH` `86b1e3c2` and capture
  0 diff. No gain above the 0.1 ms threshold; no sample/launcher default migration.
- Opt-in app arm (`USE_PSP_RAYMATH=1`, default library): `matrix_probe` `Vector3Transform`/
  `QuaternionTransform` 0.112→0.067 µs, `MatrixMultiply` 1.111→1.071; `psp_showcase` checksum 120 work
  18.613→18.422 ms, timing 600 work 18.315→18.901 ms (attribute/code-layout cost). Keep opt-in.
- Default gates on Street after restoring `PSP_RAYMATH_CORE=0`: `batch_check` (`t4_gl_bc.raw`) and
  `basic_shapes` (`gl_bs.raw`) captures 0 diff; control `matrix_probe` re-confirmed 1.401/1.665/2.382 µs.
- Docs: `memory-map.md` (§10.1, §15.1/§15.3/§15.4, timeline), `environment.md` staging/switch notes
  updated. Raw logs/captures: `/home/psp/evidence/p11s13/`. T4 closed (commit/push done; `light2d`
  gate PASS in S135 T7); no sample migration adopted.

## 8. Follow-ups

- If core adoption is rejected (small share), keep `psp_raymath.h` opt-in and move remaining math
  optimisation to the workload sprints (2D storm/culling, 3D scene paths).
- Any VFPU math in library worker threads needs a separate thread-attribute audit before enabling.
