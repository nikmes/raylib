# Sprint 155 (P7-S14) — 2D hotpath integration, CPU headroom and combined adoption

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (integration gate consuming the post-close wave) |
| Sprint | P7-S14 |
| Branch / base commit | `master` @ `9b4a05363` (145 closed; 146–154 closed); `examples/plants/` untracked — leave; driver pspgu `b64` content hash `4903f2d0…` unchanged; libmeaudio `main` @ `595b84f` leave; final baseline libs Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B); defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_LIGHT2D_BATCH=1`, `PSP_LIGHT2D_SKIP=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_MERGE_GE=1`, `PSP_MERGE_DRAWS=1`, `PSP_MERGE_DIRECT=1`, `PSP_CULL_FAST=1`, `PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`, `PSP_RAYMATH_CORE=1`, `PSP_RAYMATH_VFPU=1` (header), `PSP_STATE_CACHE=0`, `PSP_2D_DIRECT=0`, `PSP_ALLOC=0`, `PSP_LOAD_IO=1`, `PSP_COOKED_ASSETS=0`, `PSP_COOKED_ONLY=0`, `PSP_AUDIO_BACKEND=meaudio`, `PSP_MUSIC_BACKEND=auto`, `PSP_AUDIO_EVENT_WAKE=0`, sample `TRIG_VFPU=0`, `USE_PSP_RAYMATH=0` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B); fallback arms rebuilt and default reinstalled after each; final `libraylib.a` sha256 `d61e1e8a…` on Lane B |
| Tasks | 5/5 done |
| Status | **Closed** — combined default verified byte-identical on the full gate matrix and fallbacks; CPU-headroom, memory/load and upstream-diff reports published; docs strict; lanes free |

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
| T0 | **Combined baseline and workload matrix.** Build the combined control (best per-sprint switches or current defaults), record library sha256/`.text`/anchors; run the full 2D/audio/load/3D smoke gate set and `psp-profile.sh` on `psp_2d_showcase`, `psp_2d_bunnymark` MODE=1/6, `psp_2d_lights`, storm, `text_stress`, `load_path`, `audio_smoke`; record work/avg/fps, user share/top symbols, heap/VRAM, PRX/BSS, load/boot. | `done` | profiles for showcase, bunnymark M1/M6, lights, storm, text (1000 Hz, 5 s, warmup 2 s); `load_path` 0 % attribution and `audio_smoke` 60-frame API ended early → plain logs used; ELF layout recorded per workload | `/home/psp/evidence/p7s14/t0-prof-*.log`, `final-summary.md` |
| T1 | **Combined switch adoption and interaction fixes.** Review each sprint's default decision; enable adopted defaults consistently; fix cross-seam interactions (batch flush/order with state cache/lighting, text emitter with batch/state, cooked profile with allocator/loaders, audio slots with heap/profile); document every switch default and rationale in the switch table. | `done` | audit: all adopted defaults from 145–154 already coherent in the tree; no default changed in 155; rejected/opt-in arms stay at recorded values; no cross-seam conflict, combined gates exact | `final-summary.md` §T1, `readiness-summary.md` |
| T2 | **Full gate matrix and fallback controls.** Run the complete default gate matrix (list in hard rules) plus affected samples/probes; verify byte-identical covers/hashes (or accepted recorded deltas), `light2d_probe`/`blend_gate`/audio/cooked probes; run fallback builds (`RLPSP_NATIVE=0`, `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0`, non-cooked/standard profile) and at least their smoke gates. | `done` | default matrix exact (basic/batch/blend/light2d/lights/storm/showcase 2D+3D 400/700/800/scene_3d 9/9/clip 4/4/scene_2d/classifier/drawbatch/text/load/bunnymark/audio matrix + 18000-frame soak/cooked probes); fallbacks `RLPSP_NATIVE=0`, `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0`, standard probe PASS; default lib restored `d61e1e8a…` | `/home/psp/evidence/p7s14/gate-*.log`, `fallback-*.log`, `t4-soak_musicmix.log` |
| T3 | **CPU headroom, memory and load report.** From T0/T2 profiles, report per-workload frame work/avg/fps, user CPU share and saved ms, remaining top symbols, heap/VRAM/PRX/BSS and load/boot; derive the 2D 60 fps headroom (`16.7 ms − work`, and user CPU/headroom) and state the next residual follow-ups. | `done` | headroom/memory/load table in §7 and `final-summary.md` §T3; residuals named (2D showcase libm trig, bunnymark `DrawTexturePro`, storm `DrawRectanglePro`, text vertex/format, lights GE fill, load font atlas/PNG) | §7, `final-summary.md` |
| T4 | **Maintainability/upstream-sync and Lane A checks.** Audit new core-file diff vs upstream (should be small/PSP-guarded; bulk in platforms/), verify switch documentation in `memory-map.md` §15, `environment.md` and phase pages, run Lane A 32 MB boot/probe/showcase, leak/cycle checks, audio soak smoke; update docs, `mkdocs build --strict`, archive evidence, unlock lanes. | `done` | upstream diff: 36 files, 19,168+/231−; 26 platform files 15,801+; 10 core files 3,367+/231− all PSP-guarded; Lane A 32 MB heap/showcase PASS (RAM free 782,336, capture `a78a2451…`); audio 18000-frame soak 0/0, cycles 0; docs strict; lanes free | `final-summary.md` §T4, `t4-lanea-*.log`, `t4-heap_b.log`, docs log |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `9b4a05363` + driver `b64` + libmeaudio `595b84f`: 146–154 and 145 closed; default switch table pinned (`PSP_RAYMATH_CORE=1` from 145, `PSP_ALLOC=0`, `PSP_COOKED_ASSETS=0`, etc.); current baseline re-measured on Lane B (`basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, `blend PASS`, `light2d_probe` PASS `74229c0f…`, lights 16.675 ms/59.97 fps `4fcf7049…`, storm 9.148 ms `4c091358…`, 2D showcase `674d6721…`, 3D showcase `c548ce27`/`ece770ac…` 9.347 ms, classifier `CLASSHASH a4b76078`, drawbatch 17/17, clip150 nonblack 1681, text_stress 0.931 ms, load_path, bunnymark M1 13.378/M6 0.417 ms, audio api 0/0); fixed stale `clip_probe` Makefile (`NATIVE=1` native libs; build/run verified); corrected hard-rule 3D FBHASH labelling, driver/base, commands/SLIPs and remaining T0/T2 matrix/fallback/profile scope; evidence `/home/psp/evidence/p7s14/readiness-summary.md`. Status → ready for implementation.
- 2026-12-25 — T0: profiles (1000 Hz, 5 s, warmup 2 s) for `psp_2d_showcase` (4902 samples, user 1693/34.5 %, top `__ieee754_rem_pio2f` 32.5 %), bunnymark M1 (4998/4189, `DrawTexturePro` 60.3 %) and M6 (4869/95, user 1.95 %), `psp_2d_lights` (4896/168, `DrawRectanglePro` 26.8 %), storm (4866/2317, `DrawRectanglePro` 49.5 %), `text_stress` (4890/207, `DrawTextEx` 47.8 %); `load_path` profile 0 % attribution and `audio_smoke` API ended before sampler → plain logs used; profile ELF layouts recorded (`t0-prof-*.log`).
- 2026-12-25 — T1: switch audit found all adopted defaults coherent (`PSP_RAYMATH_CORE=1`, `PSP_ALLOC=0`, `PSP_COOKED_*` off, light batch/skip/pinned on, solid-rect on, state cache/2D direct/scissor/5650 off, meaudio); no default changed and no cross-seam fix needed.
- 2026-12-25 — T2: default gate matrix exact on `d61e1e8a…` (basic `16e3726d…`, batch `b69830b8…`, blend PASS, light2d PASS `74229c0f…`, lights 16.675 ms `4fcf7049…`, storm 9.148 ms `4c091358…`, 2D showcase `674d6721…` + opt-in TRIG 5.085 ms, 3D showcase 400/700/800 `c548ce27…`/`2d3f1de2…`/`d4aab169…` work 11.415/17.432/18.246, classifier `a4b76078`, drawbatch 17/17, clip 4/4 diff 0 nonblack 1681/233/189/80, scene_3d 9/9 diff 0 (`tex5650` = `SCENE=both TEX5650=1`), scene_2d text/font `1124a11b…`/`4298c836…`, text 0.931 ms, load_path 118318/1930/3502/50445, bunnymark 13.378/0.417 ms); audio matrix all 0 underruns/clips + 18000-frame `musicmix` soak (blocks=26221, p95=0.037 ms, slots peak=8); cooked probes PASS (assets1 `ccd8638f`/`0935e146`, cooked-only scene `5dc6e80c`, heap delta 7312); fallbacks `PSP_LOAD_IO=0` (124215/3501/7513), `PSP_AUDIO_BACKEND=cpu` PASS, `PSP_BATCH=0` PASS, `RLPSP_NATIVE=0` PASS; default library restored and verified.
- 2026-12-25 — T3: headroom/memory/load table published (§7, `final-summary.md` §T3): show2d work 6.478 → 10.19 ms headroom; bunnymark M1 13.378 → 3.29; M6 0.417 → 16.25; storm 9.148 → 7.52; text 0.931 → 15.74; 3D merged 9.347 → 7.32. Memory: libs text 1,792,088/data 103,522/bss 4,909,444; Lane B heap window 782,336/524,288 mainFree 257,696, VRAM assets used 1,180,160 free 916,992, REGRESS df 152.3 alloc 0 io 0; Lane A heap window 782,336/524,288 mainFree 257,696, REGRESS df 66.2, showcase work 9.955/34.2 fps RAM free 782,336; residuals named.
- 2026-12-25 — T4: upstream diff audit (`upstream/master` merge-base `1bae02e46…`): 36 files, 19,168+/231−; 26 platform files 15,801+; 10 core files 3,367+/231− PSP-guarded (rcore 18, rtext 65, rtextures 15, rshapes 11, rlgl 83, rmodels 52, raudio 72). Lane A 32 MB heap/showcase PASS, audio soak 0/0, cycles 0; docs updated (sprint 155, phase 7, execution plan, memory-map), `mkdocs build --strict` PASS; lanes unlocked. Sprint closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| gates | every existing default gate capture/hash byte-identical or accepted delta matches sprint record | all exact: `16e3726d…`/`b69830b8…`/blend PASS/`74229c0f…`/`4fcf7049…`/`4c091358…`/`674d6721…`/400-800 `c548ce27…`/`2d3f1de2…`/`d4aab169…`/`a4b76078`/17/17/clip 4/4/scene 9/9/scene_2d `1124a11b…`+`4298c836…` | `[measured: Lane B, P7-S14]` |
| combined CPU | combined adopted work ≤ each sprint's control; no regression on any measured workload; headroom reported | same workload values as each sprint's adopted state (no default changed); headroom 10.19/3.29/16.25/7.52/15.74/7.32 ms | `[measured: Lane B, P7-S14]` |
| frame time | 60 fps panel budget maintained for showcase/bunnymark/storm/light demo | lights 59.97 fps, 3D showcase 59.6 fps, bunnymark M1 13.378 ms (74 fps), storm 54.6 fps at VSYNC=1 (work 9.148 ms) | `[measured: Lane B, P7-S14]` |
| memory/load | heap/VRAM/PRX/BSS/load/boot recorded; no leak; Lane A 32 MB free baseline or better | libs text 1,792,088/data 103,522/bss 4,909,444; Lane B heap 782,336/524,288, VRAM used 1,180,160 free 916,992, REGRESS alloc 0 io 0; Lane A RAM free 782,336 (baseline), cycles 0 | `[measured: Lane A/B, P7-S14]` |
| fallbacks | all fallback/control builds compile and pass smoke gates | `RLPSP_NATIVE=0`, `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0` build/run PASS; standard/cooked probes PASS | `[measured: Lane B, P7-S14]` |
| docs | `mkdocs build --strict`; switch table matches build defaults | PASS; memory-map §15.1 snapshot matches readiness defaults | `[measured: P7-S14]` |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| readiness baseline | `d61e1e8a…` (Lane B) | current default gate matrix | captures/hashes/work | `16e3726d…`, `b69830b8…`, blend PASS, `74229c0f…`, `4fcf7049…`, `4c091358…`, `674d6721…`, `c548ce27`/`ece770ac…`, `a4b76078`, drawbatch 17/17; 3D work 9.347 ms; lights 16.675; storm 9.148; text 0.931 | readiness 2026-12-25; details `readiness-summary.md` |
| combined | `d61e1e8a…` (Lane B) | combined gate matrix | gates work/avg/fps | exact (T2 list); show2d work 6.478/avg 19.674/50.8 fps; storm 9.148/18.320/54.6; bunnymark M1 13.378/13.455; M6 0.417/0.489; text 0.931; 3D 400/700/800 11.415/17.432/18.246 (VSYNC=0); 3D merged 9.347/16.788/59.6 | all adopted defaults; `gate-*.log` |
| profiles | `d61e1e8a…` (Lane B) | 6 workloads + load/audio | samples/user/top | show2d 4902/1693 (34.5 %) `rem_pio2f` 32.5 %; M1 4998/4189 (83.8 %) `DrawTexturePro` 60.3 %; M6 4869/95 `memset` 11.6 %; lights 4896/168 (3.4 %) `DrawRectanglePro` 26.8 %; storm 4866/2317 (47.6 %) `DrawRectanglePro` 49.5 %; text 4890/207 (4.2 %) `DrawTextEx` 47.8 % | `t0-prof-*.log` |
| load/memory | `d61e1e8a…` (Lane B) | `load_path`, `heap_probe`, Lane A | µs/B | main_stall 118,318 / read_png 1,930 / read_ttf 3,502 / font_atlas 50,445; heap window 782,336/524,288 mainFree 257,696; VRAM used 1,180,160 free 916,992; REGRESS df 152.3 alloc 0 io 0; Lane A heap 782,336/524,288 df 66.2, showcase 29.281 ms/34.2 fps/RAM free 782,336 | `t4-heap_b.log`, `t4-lanea-*.log` |
| audio | `d61e1e8a…` (Lane B) | audio matrix + 18000-frame soak | underruns/clips | all 0/0; soak blocks 26,221, p95 0.037 ms, slots peak 8, routes me_music=1 | `gate-audio_*.log`, `t4-soak_musicmix.log` |
| headroom | `d61e1e8a…` | 2D showcase/bunnymark/storm/text/3D | free ms at 60 fps | 10.19 / 3.29 / 16.25 / 7.52 / 15.74 / 7.32 ms | report §T3 |

## 8. Exit criteria

- [x] Combined default builds and passes the full gate matrix and fallback
      control smoke gates; every switch default is documented and matches the
      measured decision.
- [x] Cross-sprint interactions are resolved; no measured regression is
      unrecorded; rejected/residual arms remain opt-in or off with evidence.
- [x] CPU-headroom, memory/load and Lane A 32 MB reports are filled with
      build hashes; upstream-core diff audit only shows small PSP-guarded
      hooks.
- [x] Docs strict, evidence archived, lanes free.

## 9. Result

**Closed — one coherent default verified end to end and the 2D headroom
budget published.**

- **T1:** all adopted defaults from 145–154 are already coherent in the
  combined build (`PSP_RAYMATH_CORE=1`, `PSP_ALLOC=0`, cooked off, light
  batch/skip/pinned on, solid-rect on, state cache/2D direct/scissor/5650
  off, meaudio); no default changed in 155, no cross-seam conflict.
- **T2:** the complete default gate matrix is byte-identical on `d61e1e8a…`
  (see §7 and `final-summary.md` §T2), including 3D showcase 400/700/800
  hashes, `scene_3d` 9/9, `clip_probe` 4/4 (nonblack 1681/233/189/80),
  `scene_2d` text/font, classifier `a4b76078`, drawbatch 17/17, audio matrix
  and 18000-frame soak (0/0), and cooked probes (scene `5dc6e80c`,
  decoders absent, cycle 0). Fallback builds `RLPSP_NATIVE=0`,
  `PSP_BATCH=0`, `PSP_AUDIO_BACKEND=cpu`, `PSP_LOAD_IO=0` and the standard
  non-cooked probe all build/run PASS; default library restored.
- **T3:** 60 fps headroom (16.667 − work): 2D showcase 10.19 ms (opt-in
  TRIG 11.58), bunnymark M1 3.29 ms, M6 16.25 ms, storm 7.52 ms, text
  15.74 ms, 3D merged 7.32 ms. Profiles name the next residuals: 2D showcase
  libm trig (62 % of user), bunnymark `DrawTexturePro`+`main` (91 %), storm
  `DrawRectanglePro` (49.5 %), text `DrawTextEx` (47.8 %), lights GE fill.
  Memory: libs text 1,792,088/data 103,522/bss 4,909,444; Lane B heap window
  782,336/524,288, VRAM used 1,180,160 free 916,992, 0 alloc/io per frame;
  Lane A 32 MB RAM free 782,336; load main_stall 118,318 µs / read_png 1,930
  / read_ttf 3,502 / font_atlas 50,445. Saved-ms ledger from 146/147/150/151/145/153/154
  in `final-summary.md` §T3.
- **T4:** upstream diff bounded (`upstream/master` merge-base `1bae02e46…`):
  36 files, 19,168+/231−, 26 platform files 15,801+, 10 core files
  3,367+/231− PSP-guarded; Lane A 32 MB heap/showcase PASS; audio soak
  clean; docs updated and `mkdocs build --strict` PASS; lanes unlocked.

## 10. Follow-ups

- Remaining top symbols become new sprints in the owning phases: 2D showcase
  libm trig by default (`rem_pio2f`/cosf/sinf 62 % of user; app opt-in
  `TRIG=1` is −1.39 ms), bunnymark `DrawTexturePro` generic path (60 % of
  user), storm `DrawRectanglePro` (49.5 % of user), text `DrawTextEx`
  vertex/format residual (`_svfprintf_r`/`memset` 16 %).
- Release-gate/reporting (Phase 12) consumes the headroom/memory/load tables.
- Baked/5650 light2d arms and `PSP_ALLOC=1` remain opt-in with recorded
  evidence; `load_path` font atlas/PNG decode is covered by the 152 cooked
  profile for release assets.
