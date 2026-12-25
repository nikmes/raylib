# Sprint 155 (P7-S14) — 2D hotpath integration, CPU headroom and combined adoption

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (integration gate consuming the post-close wave) |
| Sprint | P7-S14 |
| Branch / base commit | `master` @ `9b4a05363` (145 closed; 146–154 closed); `examples/plants/` untracked — leave; driver pspgu `b64` content hash `4903f2d0…` unchanged; libmeaudio `main` @ `595b84f` leave; final baseline libs Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B); defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_LIGHT2D_BATCH=1`, `PSP_LIGHT2D_SKIP=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_MERGE_GE=1`, `PSP_MERGE_DRAWS=1`, `PSP_MERGE_DIRECT=1`, `PSP_CULL_FAST=1`, `PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`, `PSP_RAYMATH_CORE=1`, `PSP_RAYMATH_VFPU=1` (header), `PSP_STATE_CACHE=0`, `PSP_2D_DIRECT=0`, `PSP_ALLOC=0`, `PSP_LOAD_IO=1`, `PSP_COOKED_ASSETS=0`, `PSP_COOKED_ONLY=0`, `PSP_AUDIO_BACKEND=meaudio`, `PSP_MUSIC_BACKEND=auto`, `PSP_AUDIO_EVENT_WAKE=0`, sample `TRIG_VFPU=0`, `USE_PSP_RAYMATH=0` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | baseline Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B); rebuild per profile/fallback arm and record `libraylib.a` sha256 per lane |
| Tasks | 0/5 done |
| Status | **Ready for implementation** — readiness review 2026-12-25 on 145-close base; prerequisites closed, default switch table and current gate/sample baselines archived, `clip_probe` native link fix applied, remaining full matrix/fallback/profile work scoped to T0–T4 |

## 0. Handover

**Situation.** Sprints 148–151 (P7-S10..S13), 152 (P15-S5), 153 (P11-S16)
and 154 (P9-S11) each deliver an opt-in or default hotpath/profile change
with their own gates and measurements. This sprint is the integration gate:
it turns the measured wins into one coherent default configuration, checks
cross-sprint interactions/fallbacks, and publishes the CPU-headroom and
memory/load budget for 2D games at 60 fps. It adds no new feature.

**Read before acting**, in this order:

1. Results of [148](148-phase7-2d-direct-emitter-and-batch.md),
   [149](149-phase7-native-2d-state-block.md),
   [150](150-phase7-text-run-and-cooked-font.md),
   [151](151-phase7-light-batching-and-bake.md),
   [152](152-phase15-cooked-only-profile.md),
   [153](153-phase11-allocator-and-direct-io.md),
   [154](154-phase9-fixed-voice-and-me-streams.md) — switch decisions,
   evidence hashes, residuals, blocked/dropped tasks.
2. [Sprints 146 (P7-S9)](146-phase7-2d-solid-rect-and-light-composite.md)
   and [147 (P10-S61)](147-phase10-text-and-runtime-texture.md) — concurrent
   2D/light/text work that must be folded into the combined control.
3. [memory-map.md](../memory-map.md) §7/§8/§9/§11/§15 and
   [phases/index.md](../phases/index.md) — current default switch table,
   gates, phase statuses.
4. Gate probes/samples: `psp-tests/basic_shapes`, `batch_check`, `blend_gate`,
   `light2d_probe`, `psp-tests/samples/psp/psp_2d_showcase`,
   `psp_2d_bunnymark`, `psp_2d_lights`, `psp_2d_storm_street`,
   `psp-tests/profile/{text_stress,texture_stress}`, `psp-tests/load_path`,
   `psp-tests/audio_smoke`, `psp-tests/audio_demo`, `psp-tests/scene_2d`,
   `psp-tests/scene_3d`, `psp-tests/clip_probe`,
   `psp-tests/classifier_probe`, `psp-tests/drawmesh_batch_probe`,
   `psp-tests/cooked_probe`/cooked asset probes.

**First action.** Run T0 on Lane B with the best known per-sprint switches
(or current defaults if not yet adopted): verify driver `b63`, build the
combined library and every probe/sample, record sha256/`.text`/anchors and
baseline tables (work/avg/fps, user share/top symbols, heap/VRAM, PRX/BSS,
load/boot) for the gate workload set; then run the combined-arm comparison.

**Readiness audit (2026-12-25).** Verified on `9b4a05363` + driver `b64` (`4903f2d0…`) + libmeaudio `595b84f`; evidence `/home/psp/evidence/p7s14/readiness-summary.md`, `readiness-*.log`, `p7s14_*.raw`. Keep these pinned while implementing:

- **Prerequisites closed.** 146–154 and 145 are closed; 144 (P10-S60) is in the base; all six 148–154 plus 146/147/150–154 defaults are already the current build defaults (`PSP_RAYMATH_CORE=1` added by 145). No incomplete sprint remains.
- **Baseline library/driver.** Lane B `d61e1e8a…`, Lane A `cf75fa50…`; driver `b64` `4903f2d0…`; both lanes free. Current library includes 153 allocator wrappers (default `PSP_ALLOC=0`), open+lseek aligned `LoadFileData`, 154 audio slot/stream layer, 145 VFPU reduction/core raymath, 150 text/cooked font, 151 light batching/skip, 152 cooked-only profile, 146/147/149 2D paths.
- **Current gate baseline (Lane B, current default library):** `basic_shapes` `16e3726d…`; `batch_check` `b69830b8…`; `blend_gate PASS`; `light2d_probe PASS` + capture `74229c0f…`; `psp_2d_lights LIGHTS=4 FRAMES=600 VSYNC=1` avg 16.675 ms / 59.97 fps capture `4fcf7049…`; storm `FRAMES=120 VSYNC=1` work 9.148 ms capture `4c091358…`; 2D showcase `FRAMES=300 VSYNC=1` capture `674d6721…` (clean run; opt-in/timing HUD FPS variant `8faf3e97…`, scene identical); 3D showcase merged `FRAMES=120 CHECKSUM=1` FBHASH `c548ce27`, capture `ece770ac…`, work 9.347 ms; `classifier_probe` `CLASSHASH a4b76078 clean=481 dirty=66 cull=3549 ortho2=64/64`; `drawmesh_batch_probe` 17/17 PASS (`batches=52 instances=80 fallbacks=8`); `scene_3d` default DONE; `clip_probe MESH3D EDGE=150` DONE, capture nonblack 1681; `text_stress VSYNC=0` 0.931 ms; `load_path` main_stall 118318 / read_png 1930 / read_ttf 3502 / font_atlas 50445; `psp_2d_bunnymark` MODE=1 work 13.378 ms / MODE=6 0.417 ms (COUNT=7000, FRAMES=120, VSYNC=0); `audio_smoke MODE=api` 0 underruns/clips.
- **Readiness fix: `clip_probe` Makefile.** It linked GL-control libs while the default library is native; `make -C psp-tests/clip_probe` failed with undefined `pspguNative*`/`sceGumUpdateMatrix`. Added the standard `NATIVE ?= 1` / `=0` LIBS branch; default `MESH3D=1 EDGE=150` builds and runs (1681 nonblack). Keep the 4-edge capture matrix (150/4095/5000/12000; prior nonblack 1681/233/189/80) in T2.
- **Gate-list corrections.** The FBHASH list in the draft's hard rules labelled `psp_2d_showcase` is the 3D `psp_showcase` reference set (400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832` from 140/141); verify 400/700/800 at `ROWS=20/35/40` under the current core1 default in T2. 2D showcase capture is `674d6721…`; `psp_2d_lights`/storm/light2d captures above replace older draft wording. `scene_3d` 9-arm, `clip_probe` 4-edge, cooked probes, full audio matrix and fallback builds are T0/T2 work.
- **Interaction traps.** `PSP_RAYMATH_CORE=1` is the current default (3D showcase 14.52→9.33 ms exact; 2D neutral; matrix camera ops flat/slightly slower); `PSP_SinCos` is in `rlpsp_sincos.o` so default apps keep their link addresses; do not pull it into non-TRIG apps. `psp_2d_showcase` HUD FPS text can differ by 10–14 px (`674d6721…` vs `8faf3e97…`) while scene pixels are identical; use the recorded HUD policy. `PSP_BATCH=0`, `RLPSP_NATIVE=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0`, `PSP_COOKED_ONLY=1`, `PSP_ALLOC=1` are the fallback/control arms to build in T2; `PSP_ALLOC=1` heap/guard mode remains opt-in.
- **Probe commands/SLIPs.** Build/install under lane env (`(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8)`, `./tools/psp-lane.sh --lane b install`); `light2d_probe` run 10 s then capture; `psp_2d_lights` needs SLIP>=14 after DONE; storm/2D/3D showcase 16 s; `psp_raymath_probe` 75 s; `classifier_probe`/`drawmesh_batch_probe` 10 s; `clip_probe` captures after DONE; `psp-profile.sh --lane b --prx ... --elf ... --module ... --seconds 5 --rate 1000 --warmup 2 --out ...` for profiles. `examples/plants/` untouched.

**Hard rules.**

- **No new functionality.** Changes in this sprint are switch defaults,
  fixes to interactions, measurement, docs and gates; any new optimization
  found belongs in a follow-up sprint.
- **Cross-sprint parity.** All existing gate captures/hashes must stay
  byte-identical on the combined default: `basic_shapes` 284/capture,
  `batch_check` capture (`b69830b8…`), `blend_gate PASS`, `light2d_probe`
  PASS + capture (`74229c0f…`), `psp_2d_lights` capture (`4fcf7049…`),
  `psp_2d_showcase` FBHASH references (`c548ce27/2e7b0b17/ba894810`,
  `2d3f1de2/4e498809/e46549f6`, `d4aab169/baf36316/7c095832`), storm
  capture/hash, `scene_3d` 9/9, `clip_probe` 4/4, `classifier_probe`
  `CLASSHASH a4b76078`, `drawmesh_batch_probe` 17/17, `scene_2d`, text/load
  captures, audio gates, cooked probes. Any known accepted delta must match
  the sprint's record.
- **Fallback controls stay.** Standard non-cooked/default profile,
  `RLPSP_NATIVE=0`, `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`,
  `PSP_LOAD_IO=0` and every opt-in switch's old value must remain buildable
  and gated.
- **Adoption rule.** Flip a switch to default only on the sprint's recorded
  measured gain and byte-identical gates; record every rejected/residual arm
  and keep it opt-in or off. No undocumented switch defaults.
- **Driver b64 fixed.** No driver changes. `b64` (`4903f2d0…`) stays P15-S1's.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; evidence `/home/psp/evidence/p7s14/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 content 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s14_build.log 2>&1
sha256sum src/libraylib.a
./tools/psp-lane.sh --lane b install
# headers only if public headers change: cp raylib.h rlgl.h raymath.h psp_raymath.h rcamera.h "$PSPDEV/psp/include/"; cp -r src/platforms "$PSPDEV/psp/include/"

make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/light2d_probe NATIVE=1
make -C psp-tests/scene_3d NATIVE=1
make -C psp-tests/clip_probe NATIVE=1 MESH3D=1 EDGE=150
make -C psp-tests/classifier_probe NATIVE=1 PSP_CULL_FAST=1
make -C psp-tests/drawmesh_batch_probe NATIVE=1 PSP_MERGE_GE=1
make -C psp-tests/profile/text_stress NATIVE=1 FRAMES=600 VSYNC=0
make -C psp-tests/load_path NATIVE=1
make -C psp-tests/audio_smoke NATIVE=1 MODE=api
# samples: psp_2d_showcase FRAMES=300 VSYNC=1, psp_2d_bunnymark MODE=1/6 FRAMES=120 VSYNC=0,
# psp_2d_lights FRAMES=600 VSYNC=1 LIGHTS=4, psp_2d_storm_street FRAMES=120 VSYNC=1,
# psp_showcase ROWS=20/35/40 (400/700/800) FRAMES=120 VSYNC=0/1 CHECKSUM=1
# fallbacks: RLPSP_NATIVE=0, PSP_BATCH=0, PSP_AUDIO_BACKEND=cpu, PSP_LOAD_IO=0,
# PSP_COOKED_ONLY=1, PSP_ALLOC=1 (profile arms; install only after saving default lib)
./tools/psp-lane.sh --lane b lock --purpose "P7-S14 combined hotpath integration"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <prx> 10          # 16 for showcase/storm, 20 lights, 75 raymath probe
# capture after DONE: timeout 15 pspsh -p 10000 -e "scrshot host0:/name.raw"; sha256sum "$HOSTFS/name.raw"
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Do not touch.** New feature/optimization code (follow-ups), driver
`tools/pspgu/*`, P15 cookers/format, `examples/plants/`, unrelated sample WIP,
or replacing upstream API behaviour.

**Done means** §8, with evidence in each task row.

## 1. Objective

Combine the adopted hotpath/profile switches into a single default
configuration, resolve cross-sprint interactions, verify the full gate matrix
and fallback controls remain exact, and publish a measured CPU-headroom,
memory and load budget for representative 2D workloads at 60 fps (with
audio/3D/load smoke gates). Where a sprint's gain did not survive combination,
record the negative and restore the prior default/opt-in state.

## 2. Why now

The post-close wave changes the same 2D frame path, state handling, text
emission, lighting, asset loading and audio in overlapping ways; per-sprint
A/B results can interact (state cache vs batch flush, cooked profile vs
allocator, text emitter vs lighting pass, audio slots vs heap). A single
integration gate is needed before the work becomes the default and before
Phase 12 release reporting.

## 3. Scope

**In:** default switch decisions in `src/Makefile`/`config.h`/platform
headers for the sprints above, interaction fixes limited to those seams,
`memory-map.md` §7/§8/§9/§11/§15 switch/status tables, phase/index pages,
`environment.md`, profiles/recipes as verified, probes/samples building and
gate evidence, results.

**Out:** new optimizations/features, driver changes, new asset formats or
cookers, public raylib API changes, unrelated sample work, `examples/plants/`.

## 4. Preconditions

- [x] 148–154 (and 145/144/146/147) have completed; each switch's documented
      default/opt-in state is recorded in the readiness audit.
- [x] Lane A/B free; driver `b64` verified; baseline build hashes
      (`d61e1e8a…`/`cf75fa50…`), `.text`/anchors and baseline captures archived.
- [x] All gate probes/samples used by the workloads build and run on Lane B
      (`clip_probe` Makefile native link fixed during readiness).
- [x] Lane A 32 MB setup available (145 close: RAM free 782,336) for the final check.
- [x] No prerequisite sprint is incomplete; combination proceeds on the full set.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Combined baseline and workload matrix.** Build the combined control (best per-sprint switches or current defaults), record library sha256/`.text`/anchors; run the full 2D/audio/load/3D smoke gate set and `psp-profile.sh` on `psp_2d_showcase`, `psp_2d_bunnymark` MODE=1/6, `psp_2d_lights`, storm, `text_stress`, `load_path`, `audio_smoke`; record work/avg/fps, user share/top symbols, heap/VRAM, PRX/BSS, load/boot. | `todo` | baseline matrix and captures archived; no new feature code | `/home/psp/evidence/p7s14/t0-*` |
| T1 | **Combined switch adoption and interaction fixes.** Review each sprint's default decision; enable adopted defaults consistently; fix cross-seam interactions (batch flush/order with state cache/lighting, text emitter with batch/state, cooked profile with allocator/loaders, audio slots with heap/profile); document every switch default and rationale in the switch table. | `todo` | combined build compiles for all fallback controls; no conflicting defaults; documented switch table matches build outputs | build logs, switch table |
| T2 | **Full gate matrix and fallback controls.** Run the complete default gate matrix (list in hard rules) plus affected samples/probes; verify byte-identical covers/hashes (or accepted recorded deltas), `light2d_probe`/`blend_gate`/audio/cooked probes; run fallback builds (`RLPSP_NATIVE=0`, `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0`, non-cooked/standard profile) and at least their smoke gates. | `todo` | all default gates exact; fallback builds/smokes pass; no unresolved regression; control → change → control same lane/clocks | evidence |
| T3 | **CPU headroom, memory and load report.** From T0/T2 profiles, report per-workload frame work/avg/fps, user CPU share and saved ms, remaining top symbols, heap/VRAM/PRX/BSS and load/boot; derive the 2D 60 fps headroom (`16.7 ms − work`, and user CPU/headroom) and state the next residual follow-ups. | `todo` | headroom/memory/load table filled with build hashes; numbers consistent across control/change runs; residuals named | report, profiles |
| T4 | **Maintainability/upstream-sync and Lane A checks.** Audit new core-file diff vs upstream (should be small/PSP-guarded; bulk in platforms/), verify switch documentation in `memory-map.md` §15, `environment.md` and phase pages, run Lane A 32 MB boot/probe/showcase, leak/cycle checks, audio soak smoke; update docs, `mkdocs build --strict`, archive evidence, unlock lanes. | `todo` | upstream diff bounded/documented; docs strict; Lane A PASS; leaks 0; evidence archived; lanes free | docs log, evidence, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `9b4a05363` + driver `b64` + libmeaudio `595b84f`: 146–154 and 145 closed; default switch table pinned (`PSP_RAYMATH_CORE=1` from 145, `PSP_ALLOC=0`, `PSP_COOKED_ASSETS=0`, etc.); current baseline re-measured on Lane B (`basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, `blend PASS`, `light2d_probe` PASS `74229c0f…`, lights 16.675 ms/59.97 fps `4fcf7049…`, storm 9.148 ms `4c091358…`, 2D showcase `674d6721…`, 3D showcase `c548ce27`/`ece770ac…` 9.347 ms, classifier `CLASSHASH a4b76078`, drawbatch 17/17, clip150 nonblack 1681, text_stress 0.931 ms, load_path, bunnymark M1 13.378/M6 0.417 ms, audio api 0/0); fixed stale `clip_probe` Makefile (`NATIVE=1` native libs; build/run verified); corrected hard-rule 3D FBHASH labelling, driver/base, commands/SLIPs and remaining T0/T2 matrix/fallback/profile scope; evidence `/home/psp/evidence/p7s14/readiness-summary.md`. Status → ready for implementation.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| gates | every existing default gate capture/hash byte-identical or accepted delta matches sprint record | — | — |
| combined CPU | combined adopted work ≤ each sprint's control; no regression on any measured workload; headroom reported | — | — |
| frame time | 60 fps panel budget maintained for showcase/bunnymark/storm/light demo | — | — |
| memory/load | heap/VRAM/PRX/BSS/load/boot recorded; no leak; Lane A 32 MB free baseline or better | — | — |
| fallbacks | all fallback/control builds compile and pass smoke gates | — | — |
| docs | `mkdocs build --strict`; switch table matches build defaults | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| readiness baseline | `d61e1e8a…` (Lane B) | current default gate matrix | captures/hashes/work | `16e3726d…`, `b69830b8…`, blend PASS, `74229c0f…`, `4fcf7049…`, `4c091358…`, `674d6721…`, `c548ce27`/`ece770ac…`, `a4b76078`, drawbatch 17/17; 3D work 9.347 ms; lights 16.675; storm 9.148; text 0.931 | readiness 2026-12-25; details `readiness-summary.md` |
| control | | combined gate matrix | work/avg/fps, user share, memory, gates | | per-sprint switches |
| combined | | combined gate matrix | work/avg/fps, user share, memory, gates | | all adopted defaults |
| control again | | combined gate matrix | work/avg/fps, user share, memory, gates | | |
| headroom | | 2D showcase/bunnymark/storm | free ms at 60 fps, top symbols | | report |

## 8. Exit criteria

- [ ] Combined default builds and passes the full gate matrix and fallback
      control smoke gates; every switch default is documented and matches the
      measured decision.
- [ ] Cross-sprint interactions are resolved; no measured regression is
      unrecorded; rejected/residual arms remain opt-in or off with evidence.
- [ ] CPU-headroom, memory/load and Lane A 32 MB reports are filled with
      build hashes; upstream-core diff audit only shows small PSP-guarded
      hooks.
- [ ] Docs strict, evidence archived, lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Remaining top symbols and memory/load residuals become new sprints in the
  owning phases.
- Release-gate/reporting (Phase 12) consumes the headroom/memory/load tables.
