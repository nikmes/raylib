# Sprint 155 (P7-S14) — 2D hotpath integration, CPU headroom and combined adoption

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (integration gate consuming the post-close wave) |
| Sprint | P7-S14 |
| Branch / base commit | `master` @ `d1a211ca9` plus adopted sprint changes; `examples/plants/` untracked — leave; driver pspgu `b63` content hash `0fc304b3…`, unchanged |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | combined library rebuild; record `libraylib.a` sha256 per lane and per profile |
| Tasks | 0/5 done |
| Status | **Written — not started** |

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
- **Driver b63 fixed.** No driver changes. `b64` stays P15-S1's.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; evidence `/home/psp/evidence/p7s14/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s14_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/light2d_probe NATIVE=1
make -C psp-tests/scene_3d NATIVE=1
make -C psp-tests/clip_probe NATIVE=1
make -C psp-tests/classifier_probe NATIVE=1
make -C psp-tests/drawmesh_batch_probe NATIVE=1
make -C psp-tests/profile/text_stress NATIVE=1
make -C psp-tests/load_path NATIVE=1
make -C psp-tests/audio_smoke NATIVE=1
# samples: psp_2d_showcase, psp_2d_bunnymark MODE=1/6, psp_2d_lights,
# psp_2d_storm_street, psp_showcase 400/700/800 as in their Makefiles
# profile builds: PSP_COOKED_ONLY=1 / allocator-on as adopted
./tools/psp-lane.sh --lane b lock --purpose "P7-S14 combined hotpath integration"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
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

- [ ] 148–154 have completed or declared their tasks blocked/dropped with
      evidence; each switch's documented default/opt-in state is recorded.
- [ ] Lane A/B free; driver `b63` verified; combined baseline build hash,
      `.text`/anchors and T0 tables/captures archived.
- [ ] All gate probes/samples used by the workloads build and run on Lane B.
- [ ] Lane A 32 MB setup available for the final boot/memory check.
- [ ] If a sprint is incomplete, its switch stays off/opt-in and the sprint
      records the combination as partial.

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
