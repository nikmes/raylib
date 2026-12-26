# Phase 18 — CPU efficiency and headroom

| | |
|---|---|
| State | **closed** — all sprints P18-S1..S4 (165–168) closed |
| Depends on | Phase 12 (native PSPGU final), Phase 15/16/17 (cooked loaders/default, corpus, measured baselines), Phase 7/10/11 (2D/3D/optimisation history) |
| Exit criterion | CPU consumption per frame, boot/load time and/or memory footprint is measurably lower than the Sprint 164 baseline on the targeted workloads, with pixels unchanged or any deliberate visual change recorded; **no FPS-increase requirement or FPS gate is part of adoption** |

## What this phase is about

raylib-psp is native PSPGU, cooked-assets-by-default and gate-clean. The remaining CPU cost is
mostly **per-call API overhead, app-side math/formatting, and boot/load overhead**, not a missing
renderer feature. This phase lowers CPU consumption for the same scenes and workloads — useful for
headroom, responsiveness, battery/thermals, load stalls and memory pressure — without requiring the
frame rate to rise. When a workload is GE- or vsync-bound, CPU work can fall while FPS stays flat;
that is a successful outcome, not a failed gate.

The Sprint 155 combined profile (`/home/psp/evidence/p7s14/final-summary.md`) and the Sprint 164
bunnymark A/B (`/home/psp/evidence/p17s1/bunny-m{1,6}.log`) define the starting point:

- 2D per-sprite path: `psp_2d_bunnymark` MODE=1 work 13.38 ms (7,000 sprites: `DrawTexturePro`
  60.3 % + app loop 30.1 % + cull getter 5.3 %); same-scene bulk arm 7.75 ms work / 11.77 ms avg
  with 360 vs 720 draw submissions.
- 2D rectangle path: storm street work 9.15 ms, `DrawRectanglePro` 49.5 % of user; lights
  `DrawRectanglePro` 26.8 % of user.
- Trig: 2D showcase work 6.48 ms, libm `sinf`/`cosf`/`rem_pio2f` 62 % of user; `TRIG_VFPU=1`
  already measures 6.478 → 5.085 ms (−1.39 ms).
- Text/formatting: `text_stress` work 0.93 ms; `DrawTextEx` 47.8 %, `memset` 10.6 %,
  `_svfprintf_r` 5.3 % of user; `TextFormat()` memsets 1 KB per call.
- Boot/load: default font eager load 5.7 ms + 65 KB VRAM; `load_path` font atlas ~50 ms; cooked
  sibling `FileExists` probe 0.25 ms miss / 0.57 ms hit (25 Galaga assets ≈ 14 ms probing);
  BSS 4.9 MB including 1.18 MB of pinned 2D slots.
- Audio and 3D: meaudio already offloaded (p95 0.03 ms, 0 underruns); 3D merged 400 cubes work
  9.35 ms is classifier/merge CPU — lower priority than the 2D/API and load wins.

## Adoption rule (important)

Every sprint in this phase adopts a change when it **reduces measured CPU cost** (profile user
samples and/or `work` ms), boot/load time, or memory footprint, and passes the correctness gates
(captures/probes/RAM/VRAM). **No FPS target, FPS increase, or frame-rate comparison is an adoption
gate.** A GE/vsync-bound scene may keep the same FPS while CPU `work` falls; record both and adopt
on CPU. If a change alters pixels deliberately (for example VFPU trig edge rounding), record the
delta against the baseline and keep the change opt-in or re-baseline only with the delta documented.

## Scope

**In:** `src/rshapes.c`, `src/rtextures.c`, `src/rtext.c`, `src/rcore.c`, `src/platforms/`
(`rlpsp_2d`, `rlpsp_batch`, `rl_native_math`, `rlpsp_asset`, `rcore_psp`, `rlpsp_mem`,
`rlpsp_light2d` as needed), `src/Makefile`, public `raylib.h` additive PSP APIs, sample/probe code
needed for A/B and gates, docs/evidence.

**Out:** driver/GE feature work or a driver bump unless a proven CPU defect requires it (driver
stays `b64` `4903f2d0…`); non-native GL/pspGL control builds (all builds are native PSPGU);
upstream desktop behaviour; FPS-increase goals; audio rework; re-opening rejected Phase 7 switch
arms without a new measurement.

## Sprints

| sprint | scope | state |
|---|---|---|
| [P18-S1 — 165 — 2D CPU fast paths and bulk emission](../../sprints/165-phase18-2d-cpu-fast-paths.md) | inline/identity cull, direct rectangle wrappers, bulk solid-rect + public bulk sprite API, shape trig fast path | **closed** (2026-12-26): bunnymark M1 work 13.377→11.694 ms, storm 9.148→7.588 ms, shape-heavy 9.598→7.870 ms/f, gates exact |
| [P18-S2 — 166 — Text formatting, UI cache and timing overhead](../../sprints/166-phase18-text-format-and-timing.md) | TextFormat/DrawFPS fast paths, cache fast lookups, static text cache, GetFPS/GetTime caching, lazy/pre-baked default font | **closed** (2026-12-26): text_stress 0.952→0.801 ms, TextFormat 36.18→5.22 µs, GetFPS 13.33→0.564 µs, GetTime 9.48→3.209 µs, lazy font −65,536 B VRAM / −98,144 B heap unused; gates exact |
| [P18-S3 — 167 — Asset load I/O, cooked probe and memory footprint](../../sprints/167-phase18-load-and-memory-efficiency.md) | single-open cooked probe, allocator/arena evaluation, BSS/pinned-slot capacity, cooked index/pack | **closed** (2026-12-26): Galaga cooked boot 1,919→1,566 ms (−18.4 %), BSS −384 KiB (slots 8,192 default, 12,288 opt-in), allocator/arena kept opt-in, index/pack negative; cooked probes + gates exact |
| [P18-S4 — 168 — VFPU trig adoption, 3D CPU and codegen/I-cache](../../sprints/168-phase18-vfpu-trig-3d-and-codegen.md) | app/library fast trig adoption, 3D classifier/merge CPU, compiler/code-size/I-cache experiments | **closed** (2026-12-26): 2D showcase work 6.261→4.896 ms, storm 7.456/7.279→7.256 ms, 3D 400/700/800 work 10.696/15.174/16.715→8.005/13.677/14.961 ms (`PSP_CULL_FAST=3` + matrix-copy removal), library text 1,811,057→1,810,410 B and sample PRX 1.79→0.50 MB (−72 %; `-ffunction-sections`/`--gc-sections` with kcall `.lib.stub` retain); gates exact |

Use the [sprint template](../../templates/sprint.md) for follow-up work.

## Non-goals

- Raising FPS or adding FPS-based adoption gates; CPU/work/load/memory are the metrics.
- New renderer features or driver changes beyond proven CPU defects.
- GL/pspGL control builds; every build and verification in this phase is native PSPGU.
- Committing third-party game assets/ports; local Galaga experiments stay in `/home/psp/galaga-psp`.
