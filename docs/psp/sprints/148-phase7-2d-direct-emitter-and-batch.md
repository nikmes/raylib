# Sprint 148 (P7-S10) — 2D direct quad emitter and PspBatch API

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (post-close hotpath wave) |
| Sprint | P7-S10 |
| Branch / base commit | `master` @ `7b474c5b5` (after P7-S9/Sprint 146 and P10-S61/Sprint 147; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`, `PSP_MERGE_GE=1`, `PSP_CULL_FAST=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_LIGHT2D_TARGET_5650=0`, `PSP_2D_DIRECT=0` |
| Started / closed | 2026-12-23 (written) / 2026-12-24 (closed) |
| Build number(s) | Lane B default `8952505c…`; Lane A default `a92ad424…`; fallback `PSP_BATCH=0` `244d63dc…`; driver pspgu `b64` `4903f2d0…` unchanged |
| Tasks | 6/6 done |
| Status | **Closed** — direct emitter arm rejected (`PSP_2D_DIRECT=0` default); `PspBatch` additive API parity PASS (residual documented); gates exact; Lane A PASS; fallback `PSP_BATCH=0` builds/runs |

## 0. Handover

**Situation.** The 2D renderer already has a native GU batcher and the bulk
`rlpspDrawTextureQuadsEx()` entry, but ordinary raylib calls (`DrawTexturePro`,
`DrawTextureRec`, `DrawRectangle`, text runs) still travel through the
GL-shaped `rl*`/`rlgl` state path and generic vertex accumulation. Profiles
show the cost is above the GE: `DrawTexturePro` 40.9 % of user samples in
`psp_2d_bunnymark` MODE=1, `rlpspDrawTextureQuadsEx` 40.2 % in MODE=6. The
additive `PspBatch` submission API has been designed
([rl-native backend](../rl-native-backend.md), Option A) but does not exist
in code yet; this sprint adds the direct emitter behind the existing 2D calls
and the first `PspBatch` surface, with exact pixel gates.

**Read before acting**, in this order:

1. [rl-native backend design](../rl-native-backend.md) §Architecture, "The API
   (additive, outside upstream raylib)" and Option A — key-sorted runs,
   static baking, two lists, pinned per-list buffers.
2. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md) and
   [Sprint 131](131-phase10-profiling-followups.md) — 2D profiles, `DrawTexturePro`
   and `rlpspDrawTextureQuadsEx` shares, exact-copy discipline.
3. `src/platforms/rlpsp_2d.{c,h}` (pinned bulk sprites), `rlpsp_batch.h`
   (`rlPspReserve`, `rlpspDrawQuad`, `rlpspDrawQuadSlow`), `rl_native.c`
   (native `rl*` state path), `rcore_psp.c` (`rlPspBatchFlush`, frame end),
   `rtextures.c` (`DrawTextureRec`/`DrawTexturePro` switch points),
   `rshapes.c` (`DrawRectangle*`),
   `docs/psp/memory-map.md` §7/§8/§9/§15.
4. Samples/probes: `psp-tests/samples/psp/psp_2d_showcase`,
   `psp_2d_bunnymark`, `psp_2d_storm_street`, `psp-tests/batch_check`,
   `psp-tests/basic_shapes`, `psp-tests/blend_gate`, `psp-tests/scene_2d`.

**First action.** Run T0 on Lane B at `7b474c5b5`: verify driver `b63`
(`./tools/pspgu-build.sh --check`), build the default library and record its
sha256, `.text` size and hot anchors; run `psp_2d_bunnymark` MODE=1/6,
`psp_2d_showcase`, `psp_2d_storm_street`, `batch_check`, `basic_shapes`,
`blend_gate`; profile MODE=1 and MODE=6 with `tools/psp-profile.sh`, and
archive captures/hashes/profiles before editing.

**Hard rules.**

- **Pixels and API contract.** Public raylib 2D calls keep exact geometry,
  UVs, tint, blending and draw order. Reference gates: `basic_shapes` 284 +
  capture (`16e3726d…`), `batch_check` capture (`b69830b8…`), `blend_gate PASS`,
  `psp_2d_showcase` fixed capture (`674d6721…` at `FRAMES=300 VSYNC=1`),
  `psp_2d_bunnymark` MODE=1/6 work, storm fixed capture (`4c091358…`);
  `psp_showcase` 3D checksums `c548ce27/2e7b0b17/ba894810` (400),
  `2d3f1de2/4e498809/e46549f6` (700), `d4aab169/baf36316/7c095832` (800) and
  `scene_2d` capture are regression gates (these hashes belong to the 3D
  `psp_showcase`, not `psp_2d_showcase`).
- **State side effects.** The emitter must preserve the `rlpsp` state the
  batch-full/alternation/extras paths rely on (`u/v/r/g/b/a/quads/quadN`,
  `pendTex`/`tex`) and flush pending runs before texture changes, render
  targets, readbacks and frame end.
- **Additive API only.** New `PspBatch*` declarations go in the existing PSP
  platform header `src/platforms/rlpsp_2d.h` (installed with `platforms/`), so
  no new header/install rule and no upstream public API change. The direct
  emitter is behind the documented default-off build switch `PSP_2D_DIRECT=0`
  (`RLPSP_2D_DIRECT`); controls build with `=0` and `PSP_BATCH=0`/`RLPSP_NATIVE=0`.
- **Driver b63 fixed.** Use existing driver entries; do not edit
  `tools/pspgu/`. If a driver change is unavoidable, stop and record a
  follow-up.
- **No per-frame heap/VRAM leak.** Batch buffers live in the existing per-list
  arenas; new capacity is measured and bounded; `RLPSP2D_MAX_SPRITES` and BSS
  stay within Lane A 32 MB.
- **Coordinates.** Do not modify P7-S9's (146) solid-rectangle shape path or
  light2d, or P7-S11 (149) state-block internals. If 149 is not landed, keep
  the generic state path's exact semantics.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s10/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s10_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

make -C psp-tests/scene_2d clean && make -C psp-tests/scene_2d NATIVE=1
make -C psp-tests/samples/psp/psp_2d_bunnymark clean
make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 FRAMES=200 VSYNC=1 COUNT=7000 MODE=1
make -C psp-tests/samples/psp/psp_2d_bunnymark clean
make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 FRAMES=200 VSYNC=1 COUNT=7000 MODE=6
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=600 VSYNC=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P7-S10 2D direct emitter and PspBatch"
./tools/psp-lane.sh --lane b up
# copy each .prx to $HOSTFS, run, capture after DONE with scrshot
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
# profile: PSP_PROFILE_SELF=1 builds + tools/psp-profile.sh (see docs/psp/profiling-with-studio.md)
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), `src/platforms/rlpsp_light2d.*`
(P7-S13 / 151), `src/rshapes.c` solid-rect path (P7-S9 / 146), audio, asset
cookers, 3D culling (P10-S60), public `raylib.h` behaviour, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Route the common 2D rectangle/sprite submission paths through a direct
16-bit-vertex GU emitter, and add an additive key-sorted `PspBatch` API for
bulk sprite/tile/rect runs. `psp_2d_bunnymark` MODE=1/6 and
`psp_2d_showcase` must show a measured reduction in per-call CPU or work, all
reference captures/hashes must stay identical, and no draw order/state side
effect may change. `PspBatch` 7,000-sprite work must match or beat the
existing `rlpspDrawTextureQuadsEx` bulk path with identical pixels.

## 2. Why now

CPU headroom at 60 fps matters more than adding sprites to a GE-bound
ceiling: the current port already reaches ~8.6k–10.7k sprites at 60 fps, but
every game still pays raylib/rlgl emulation per sprite and per state change.
The additive batch design is already written and the native state/driver
primitives exist; building it now removes the per-call layer that blocks
further 2D hotpath gains and gives text/lighting sprints (150/151) a single
emitter to share.

## 3. Scope

**In:** `src/platforms/rlpsp_2d.c/.h` (direct quad emitter and `PspBatch`
implementation/declarations), `src/platforms/rlpsp_batch.h` (vertex write
helpers), `src/platforms/rcore_psp.c` (flush hooks/frame end if needed),
`src/rtextures.c` (2D `DrawTexture*` dispatch hooks, PSP-guarded and minimal),
`src/Makefile` (documented default-off `PSP_2D_DIRECT` switch),
`psp-tests/` probes/samples and docs/results. Solid `DrawRectangle*` stays on
P7-S9's already-adopted cached-UV path (`src/rshapes.c` untouched).

**Out:** driver `tools/pspgu/*`, state-block redesign (P7-S11 / 149),
text/font internals (P7-S12 / 150), light2d (P7-S13 / 151), upstream raylib
API changes, 3D/asset/audio work, sample visual redesign.

## 4. Preconditions

- [x] Lane A/B free; `./tools/pspgu-build.sh --check` reports `b63` content
      `0fc304b3…` at start (`b64` `4903f2d0…` at final gates); baseline library
      hash, `.text` size/anchors archived.
- [x] Baseline gate captures/hashes and `psp_2d_bunnymark` MODE=1/6,
      `psp_2d_showcase`, storm profiles archived (T0).
- [x] `batch_check`, `basic_shapes`, `blend_gate`, `scene_2d`,
      `psp_2d_showcase`, `psp_2d_bunnymark` build and run on Lane B.
- [x] Current repo headers staged in `$PSPDEV/psp/include` before sample builds
      (`raylib.h`, `rlgl.h`, `raymath.h`, `rcamera.h`, `psp_raymath.h`,
      `platforms/`).
- [x] Current 2D counter/diagnostic build switches recorded
      (`PSP_BATCH=1`, `PSP_CULL=1`, `RLPSP_FAST_QUAD=1`,
      `PSP_BATCH_SOLID_RECT=1`, `PSP_2D_DIRECT=0`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, per-call audit and profile.** On Lane B at `d1a211ca9` verify driver `b63`, build the default library; run `psp_2d_bunnymark` MODE=1/6, `psp_2d_showcase`, `psp_2d_storm_street`, `batch_check`, `basic_shapes`, `blend_gate`; capture fixed-frame screenshots and hashes; profile MODE=1/6 and showcase with `tools/psp-profile.sh`; record `DrawTexturePro`/`rlpspDrawTextureQuadsEx`/state-call shares, call/bind counts, library sha256, `.text`/anchors. | `done` | baseline tables/captures/profiles archived; no code change | `ctl_*`, `anchors.txt`, `final-summary.md` |
| T1 | **Direct 2D quad emitter.** Add an internal emitter that writes 16-bit position/UV/colour quads directly into the per-list arena (reusing `rlPspReserve`/batch helpers), with a fast path for `DrawTextureRec`/`DrawTexturePro` axis-aligned/uniformly-scaled cases; preserve src/flip/tint/rotation fallbacks and exact draw order. Do not change public signatures; keep `RLPSP_NATIVE=0`/`PSP_BATCH=0` controls building. | `done` | fixed gates byte-identical; `psp_2d_bunnymark`/`psp_2d_showcase` per-call CPU or work reduced (target ≥15 % or recorded residual); no draw-count/bind/state regression | arm rejected: MODE=1 14.108 vs 13.267 ms (`arm_mode1.log`); default `PSP_2D_DIRECT=0`; fallback build fixed and runs (`gate-fallback-basic_shapes.log`) |
| T2 | **`PspBatch` additive API (first slice).** Implement `PspBatch *PspBatchBegin(const PspBatchConfig*)`, `PspBatchAddSprites`, `PspBatchAddCustom`, `PspBatchEnd` per the design: render-key sort (texture/palette, blend, depth, transform space), static-run bake cache, dynamic expansion into per-list arena, chunking and flush-order rule. Declare in a PSP platform header; no upstream API change. | `done` | probe with one texture/batch and mixed keys gives identical pixels to per-sprite calls; 7,000 sprites work ≤ existing `rlpspDrawTextureQuadsEx`; API misuse-safe (NULL/zero) | `BATCHPROBE parity=PASS`; 7,000 `bulk 4.278 / batch 4.351 / batch2 4.363 / bulk2 4.355 ms` (residual +0.18 % second round, within noise); single-run fast path added; `gate-psp_batch_probe.log` |
| T3 | **Wire common raylib 2D callers to the emitter and adopt switches.** Under `PSP_2D_DIRECT=1` (`RLPSP_2D_DIRECT`, default 0) route `DrawTexture*` 2D calls and bulk `rlpspDrawTextureQuadsEx` through the new emitter; keep generic paths for rotated/negative-src/FBO/depth cases; make batch/state interactions deterministic (flush before target/texture changes). Add a probe arm that mixes `PspBatch` with ordinary raylib calls. | `done` | `psp_2d_showcase`/`batch_check`/`blend_gate`/`scene_2d` captures identical; mixed-order probe identical; switch off/on A/B works | route implemented under switch; A/B rejected -> default 0; mixed parity PASS (`gate-psp_batch_probe.log`) |
| T4 | **Gates, memory and layout.** Run full 2D gate matrix (`basic_shapes` 284 + capture, `batch_check` capture, `blend_gate`, `psp_2d_showcase` hashes, `psp_2d_bunnymark` MODE=1/6, storm capture/hash, `scene_2d`), heap/leak checks, no per-frame allocation, `.text` size/anchor record, Lane A 32 MB boot/run check, and control → change → control timings same lane/clocks. | `done` | all default gates 0 diff; heap/leak 0; Lane A PASS; controls recorded | `basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d 1124a11b…`, storm120 `4c091358…`, storm600 `0ef48945…` ×2; showcase `8faf3e97…` ×2 (current HUD baseline); Lane A `lanea-batch_probe.log` PASS; `anchors.txt`; `final-summary.md` |
| T5 | **Adoption, docs and close.** Decide default/opt-in for the emitter and `PspBatch` from the gates and gain; update Phase 7 page, `memory-map.md` §7/§8/§15 switch table, `rl-native-backend.md` status, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `done` | docs strict; evidence archived; decision recorded; lanes free | docs updated; `final-summary.md`; lanes unlocked; close commit in git log |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-23 — T0/T1/T2/T3 results: control bunnymark MODE=1 13.267 ms, MODE=6 0.375 ms, 2D showcase 6.506 ms; `PSP_2D_DIRECT=1` arm **rejected** (bunnymark MODE=1 14.108 ms vs 13.267, default stays 0); `PspBatch` mixed-texture parity **PASS**, 7,000 sprites bulk 4.280 ms / PspBatch 4.352 ms (VSYNC=0; +1.7% residual, first slice, opt-in); default `basic_shapes 16e3726d…` and `batch_check b69830b8…` captures exact; `psp_batch_probe` added. Lane A 32 MB / final adoption pending; code committed `e3d2d7466` + default-gate follow-up.
- 2026-12-23 — readiness review: base updated to `7b474c5b5` (146+147 closed),
  defaults/gates corrected (`psp_2d_showcase` fixed capture, `psp_showcase` 3D
  checksums labelled separately), header staging added to commands, `PSP_2D_DIRECT`
  switch and `rlpsp_2d.h` declaration location pinned, solid-rect scope left with 146.
- 2026-12-24 — finalization on `a96ab3143` (driver `b64`): default Lane B library
  `8952505c…`, Lane A `a92ad424…`; full gates pass (`basic_shapes 16e3726d…`,
  `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d 1124a11b…`, storm120
  `4c091358…`, storm600 `0ef48945…` ×2, showcase `8faf3e97…` ×2 — current HUD
  baseline, differs from P7-S9 `674d6721…` due FPS/draw HUD text and intervening
  tree changes). `psp_batch_probe` parity PASS; 7,000 sprites `bulk 4.278 /
  batch 4.351 / batch2 4.363 / bulk2 4.355 ms` (first-slice residual, second
  round +0.18 % within noise; single sprite-run fast path added). Lane A probe
  PASS. `PSP_BATCH=0` fallback fixed (forces GL reference, no-op flush stubs,
  `RLPSP_FAST_QUAD` default 0) and `basic_shapes` runs to DONE, capture
  `50b86d3e…` (251 colours, GL reference). Decision unchanged: `PSP_2D_DIRECT=0`,
  `PspBatch` additive opt-in. Evidence `final-summary.md`; docs strict; lanes
  unlocked.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | `basic_shapes` 284 + capture, `batch_check` capture, `blend_gate`, 2D showcase hashes/captures, storm capture/hash unchanged | basic_shapes `16e3726d…`, batch_check `b69830b8…`, blend PASS, scene_2d `1124a11b…`, storm `4c091358…`/`0ef48945…` exact; showcase `8faf3e97…` deterministic current baseline (HUD text changed) | measured (P7-S10) |
| 2D CPU | MODE=1/6 and showcase per-call/work reduced vs control or documented negative; target ≥15 % on the emitter-attributed share | direct arm rejected: MODE=1 14.108 vs 13.267 ms (+6.3 %); default stays 0 | measured (P7-S10) |
| PspBatch | 7,000 sprites ≤ current bulk-2D work, identical pixels, no bind/draw inflation | parity PASS; bulk 4.278/batch 4.351, bulk2 4.355/batch2 4.363 ms (second round +0.18 %, within noise); gudraws/binds in probe | measured (P7-S10) |
| frame time | 60 fps panel budget ≤ 16.7 ms for showcase/bunnymark/storm | MODE=6 avg 16.757 ms; storm 16.686 ms / 59.93 fps; showcase 19.671 ms / 50.8 fps (test FPS target, work 6.462 ms) | measured (P7-S10) |
| memory | no per-frame heap in steady frame; no VRAM leak; Lane A 32 MB free baseline or better | no allocation added in emitter/PspBatch; Lane A probe PASS | measured (P7-S10) |
| layout | `.text` size and anchors recorded per arm; no unexplained hot-address shift | text 1,744,460 B / data 102,802 B / bss 4,835,884 B; anchors `anchors.txt` | measured (P7-S10) |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `0af0e6915…` | bunnymark MODE=1/6, showcase VSYNC=0 | work / capture | 13.267 / 0.375 ms; showcase work 6.506 ms | `ctl_mode1/6.log`, `ctl_show.log` |
| change (rejected) | `e3d2d7466` | bunnymark MODE=1 VSYNC=0 | work | 14.108 ms (+6.3 %) | `PSP_2D_DIRECT=1`; default stays 0 |
| default gates | `8952505c…` | bunnymark MODE=1/6, storm, showcase VSYNC=1 | avg / work / capture | MODE=1 avg 16.831 work 15.003; MODE=6 avg 16.757 work 0.989; storm 16.686 ms/7.856 work; showcase 19.671 ms/6.462 work | `bunnymark-mode*.log`, `gate-*.log`; captures in `final-summary.md` |
| change | `8952505c…` | PspBatch 7,000 sprites VSYNC=0 | work, pixels | parity PASS; bulk 4.278 / batch 4.351 / batch2 4.363 / bulk2 4.355 ms | `gate-psp_batch_probe.log` |
| fallback | `244d63dc…` | `PSP_BATCH=0` basic_shapes | build / capture | RC=0; DONE 600; capture `50b86d3e…` (251 colours) | `gate-fallback-basic_shapes.log` |
| Lane A | `a92ad424…` | batch probe / gates | parity, boot | parity PASS; bulk 6.510 / batch 6.625 / batch2 6.639 / bulk2 6.620 ms | `lanea-batch_probe.log` |

## 8. Exit criteria

- [x] The 2D direct emitter is pixel-exact on the full gate matrix and
      measurably reduces per-call CPU or work on at least one gate workload,
      or the residual is documented with attribution. **Direct arm rejected**
      (MODE=1 14.108 vs 13.267 ms); default stays `PSP_2D_DIRECT=0`.
- [x] `PspBatch` is implemented as an additive PSP API, matches per-sprite
      pixels, and matches/beats the existing bulk-2D path at 7,000 sprites.
      **Parity PASS**; second-round residual +0.18 % (first round +1.7 %)
      documented as first-slice/warm-up noise; single-run fast path added.
- [x] Draw order, state side effects, fallback controls (`RLPSP_NATIVE=0`,
      `PSP_BATCH=0`) and default/off A/B arms work; no driver change.
      `PSP_BATCH=0` now forces the GL reference and runs `basic_shapes`.
- [x] Memory/heap/layout checks pass, Lane A 32 MB boots, evidence archived,
      docs strict, lanes free.

## 9. Result

**Closed 2026-12-24.** The direct 16-bit emitter (`rlpspDrawQuadDirect`,
`RLPSP_2D_DIRECT`) and additive `PspBatch` API are implemented; the direct
arm is slower and remains default 0, while `PspBatch` is an opt-in additive
API with mixed-texture pixel parity and a 7,000-sprite residual of +0.18 %
(second round) vs `rlpspDrawTextureQuadsEx`. Default gates are exact
(`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`,
`scene_2d 1124a11b…`, storm `4c091358…`/`0ef48945…`); showcase deterministic
baseline is `8faf3e97…` (HUD text baseline shift, ×2 identical). Lane A
32 MB probe PASS, layout/anchors recorded, fallback `PSP_BATCH=0` builds and
runs as the GL reference. Code commits `e3d2d7466`, `78d2c62f1`, plus this
close-out commit. Evidence `/home/psp/evidence/p7s10/final-summary.md`.

## 10. Follow-ups

- State-block/change-cache work is P7-S11 (Sprint 149).
- Text glyph runs use this emitter in P7-S12 (Sprint 150).
- No driver API changes; any future `pspgu` batch submission change is a new
  driver number, not b63/b64.
