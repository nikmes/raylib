# Sprint 151 (P7-S13) — 2D light batching and static lightmap bake

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-up to P7-S7/P7-S9) |
| Sprint | P7-S13 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`; P7-S9 (146) light-composite arm as its own default/opt-in |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | library rebuild per arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The opt-in lightmap (`src/platforms/rlpsp_light2d.{c,h}`,
driver `b63`) draws a half-res colour-only target with ambient + additive
light quads and multiplies it over the screen; Sprint 133/134 measured the
pass at **+3.55 ms at 8 lights** against a ~1.5 ms budget, with the composite
as a large fixed share. P7-S9 (Sprint 146) is already assigned the target
format/downscale/pinned-composite and per-light batching evaluation. This
sprint takes the remaining structural levers: one batched additive light run,
pass skip/fallback paths, and a baked static-lightmap API, with exact/recorded
pixel gates.

**Read before acting**, in this order:

1. [Sprint 133](133-phase7-2d-light-effects.md) §4b/§7/§9 — light2d API,
   driver `b63` multiply/RTT findings, alpha-target support, T5 residual.
2. [Sprint 134](134-phase7-storm-demo-hotpaths.md) and
   [Sprint 146 (P7-S9)](146-phase7-2d-solid-rect-and-light-composite.md) —
   storm profile, light-composite and target/format arms; **re-baseline after
   146 closes** and do not duplicate its T2 composite/5650/downscale work.
3. `src/platforms/rlpsp_light2d.{c,h}`, `rlpsp_batch.h`, `rlpsp_2d.{c,h}`,
   `psp-tests/light2d_probe/`,
   `psp-tests/samples/psp/psp_2d_lights/main.c`,
   `psp-tests/samples/psp/psp_2d_storm_street/main.c` (always uses light2d),
   `docs/psp/recipes/2d-light-effects.md`, `docs/psp/memory-map.md` §7/§8/§9/§15.

**First action.** After T0, run `light2d_probe` (default + `FALLBACK=1`),
`psp_2d_lights` VSYNC=0 `LIGHTS=0/1/8/32` and VSYNC=1 `LIGHTS=4`, storm
(`FRAMES=600 VSYNC=1/0`, fixed-frame `FRAMES=120 VSYNC=1` cache capture),
`blend_gate`, `basic_shapes`, `batch_check`; record the light-pass stage
breakdown (clear/accumulate/composite) and stage costs; archive hashes,
captures, VRAM/heap and profile logs.

**Hard rules.**

- **Pixels are the contract.** Default references: `light2d_probe` default
  `LIGHT2D_GATE PASS` + capture (`74229c0f…`), `FALLBACK=1` PASS,
  `psp_2d_lights` default `LIGHTS=4 FRAMES=600 VSYNC=1` capture
  (`4fcf7049…`), storm fixed-frame capture (Sprint 134 `storm_base.raw`),
  `blend_gate PASS`, `basic_shapes` 284/capture, `batch_check` capture,
  showcase checksum references. New baked/quantised options are opt-in until
  an explicit adoption records the pixel difference.
- **Driver b63 fixed.** Use existing RTT/multiply/filter/pinned entries; no
  `tools/pspgu/` edits. `b64` stays reserved for Phase 15 P15-S1.
- **Lifecycle/VRAM.** Target/falloff/baked-layer create/unload must be leak
  free (12-cycle delta 0), fit 32 MB, and use the existing block allocator;
  report every target format/downscale size and VRAM requested/free/largest.
- **API additive.** Keep `rlpspLoadLight2DTarget`/`Begin/Draw/End/Unload`
  compatible; `PspLight2DBake` is an additive PSP platform API under
  `#if defined(PLATFORM_PSP)`/`rlpsp_light2d.h`; no upstream raylib change.
- **Coordinate with P7-S9/P7-S10.** Do not edit the solid-rect path or 2D
  emitter internals; depend on Sprint 148/149/146 results and stage changes
  one arm at a time (control → change → control, same lane/clocks).
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s13/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s13_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

make -C psp-tests/light2d_probe clean && make -C psp-tests/light2d_probe NATIVE=1
make -C psp-tests/light2d_probe clean && make -C psp-tests/light2d_probe NATIVE=1 FALLBACK=1
for n in 0 1 8 32; do
  make -C psp-tests/samples/psp/psp_2d_lights clean
  make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 FRAMES=600 VSYNC=0 LIGHTS=$n
done
make -C psp-tests/samples/psp/psp_2d_lights clean
make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 FRAMES=600 VSYNC=1 LIGHTS=4
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=600 VSYNC=1
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=120 VSYNC=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P7-S13 light batching and bake"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), `src/rshapes.c` solid-rect
path (146), `src/rtext.c` (150), audio, asset cookers, 3D culling, public
`raylib.h` behaviour, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Bring the 2D light pass from the recorded +3.55 ms at 8 lights toward the
~1.5 ms budget by emitting all visible lights in one additive quad run with
culling and cheap skip/fallback paths, and add an opt-in baked static
lightmap that removes static-light accumulation/composite work per frame.
Default light2d gates remain exact; any quantised/baked visual change is
opt-in and measured; lifecycle leaks zero.

## 2. Why now

The lightmap feature is implemented but over its cost budget, and 2D games
with lighting are a named Phase 7 use case. P7-S9 (146) covers the fixed
composite and target-format levers; the remaining costs are per-light draw
emission, unnecessary passes, and re-computing static lighting every frame.
The direct 2D emitter (148) and native state block (149) now make a single
batched light run cheap.

## 3. Scope

**In:** `src/platforms/rlpsp_light2d.{c,h}` (light batching, skip/fallback,
bake API), `src/platforms/rlpsp_batch.h`/`rlpsp_2d.{c,h}` for the additive
light run hook, `psp-tests/light2d_probe/`, `psp_2d_lights`,
`psp_2d_storm_street` measurement switches, `src/Makefile` documented
switches, docs/results.

**Out:** driver `tools/pspgu/` changes, new light types (spots/directional/
occlusion masks), alpha-target support, `RL_BLEND_MULTIPLIED` core changes,
the 146 composite/target/downscale/5650 work, text/2D emitter internals,
asset/audio/3D work, demo visual redesign, `examples/plants/`.

## 4. Preconditions

- [ ] P7-S9 (146) closed or its T1/T2 arms measured and recorded; re-baseline
      on its adopted state before implementing. If 146 is still open, keep
      this sprint's tasks staged and coordinate the switch names.
- [ ] Lane A/B free; driver `b63` verified; baseline library hash, `.text`/
      anchors and light/storm gates/captures archived.
- [ ] `light2d_probe` (default + `FALLBACK=1`), `psp_2d_lights`, storm,
      `blend_gate`, `basic_shapes`, `batch_check` build/run on Lane B.
- [ ] P7-S10/P7-S11 emitter/state interfaces available for the batched light
      run (or a stable hook agreed); record if not landed.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and stage breakdown.** After 146, verify driver `b63`; run the light/storm gate matrix at T0; add or use timing to split target begin/clear, light accumulation and composite/restore; profile `psp_2d_lights`/storm with `tools/psp-profile.sh`; record VRAM/heap, target format/downscale, draw/bind counts, `.text`/anchors and captures. | `todo` | baseline stage-cost table/captures/profiles archived; no code change | `/home/psp/evidence/p7s13/t0-*` |
| T1 | **Batched additive light run.** Emit all visible light quads (falloff texture, additive blend) as one vertex run through the 2D emitter; bind the falloff texture once; cull lights fully outside the target/scissor, clamp the active count and preserve light order/falloff quantization. Keep per-light `rlpspDrawLight2D` path as fallback/control. | `todo` | `psp_2d_lights`/storm captures identical or quantisation diff recorded; accumulation CPU/bind/draw count falls; light-pass work reduced control→change→control | logs/captures |
| T2 | **Skip/fallback and partial-pass paths.** Skip target clear/switch/multiply when there are no dynamic lights or ambient-only; use the direct additive fallback when it is cheaper than FBO+multiply; evaluate partial composite/scissor or a cheaper final pass using existing driver entries (no driver change); ensure restore state is always exact. | `todo` | `LIGHTS=0/1/8/32` cost table; `FALLBACK=1` PASS; captures identical; no state/leak regression | logs |
| T3 | **Baked static lightmap API.** Add additive `PspLight2DBake`/render/unload helpers that build a static light layer (ambient + static lights) once into a colour-only target/tile region in VRAM; per-frame API composites the baked layer and accumulates only dynamic lights. Document ownership/invalidation on resize/reload; test static-only, static+dynamic, 0 static, invalid/unload; 12-cycle create/unload delta 0; pixel-equivalence within a recorded tolerance or exact where possible. | `todo` | bake probe modes and captures; static-only per-frame light work drops; memory/VRAM bounded; lifecycle leak 0; fallback when unsupported | probe logs, captures |
| T4 | **Gates, memory and layout.** Run `light2d_probe` default/fallback, `psp_2d_lights` (`LIGHTS=0/4/8/32` VSYNC=0/1), storm VSYNC=1/0 + fixed capture/hash, `blend_gate`, `basic_shapes` 284/capture, `batch_check` capture, showcase checksum references if affected; VRAM/heap deltas; no per-frame allocation; `.text`/anchors; Lane A 32 MB boot/run; control → change → control. | `todo` | all default gates 0 diff; fallback PASS; leak 0; Lane A PASS; controls recorded | evidence |
| T5 | **Adoption, docs and close.** Decide default/opt-in for batching/skip/bake from measurements; update Phase 7 page, `memory-map.md` §7/§8/§15, `recipes/2d-light-effects.md`, `environment.md` if switches change, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; decision recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | default light2d/probe/storm/blend/basic/batch gates identical; opt-in bake tolerance recorded | — | — |
| light pass | 8 lights extra work ≤ 1.5 ms target (after 146 + 151) or best measured residual recorded | current +3.55 ms (S133), 146 baseline re-measured | — |
| frame time | 60 fps VSYNC=1 for storm/light demo; VSYNC=0 work reduced | — | — |
| memory/lifecycle | 12-cycle target/bake create/unload delta 0; no per-frame allocation; Lane A 32 MB PASS | — | — |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | psp_2d_lights LIGHTS=0/1/8/32, storm | work/avg/fps, stage split | | VSYNC=0/1 |
| change | | psp_2d_lights, storm | work/avg/fps, stage split | | batching/skip/bake |
| control again | | psp_2d_lights, storm | work/avg/fps, stage split | | |

## 8. Exit criteria

- [ ] Light accumulation is batched/culled with zero default pixel change,
      and the light pass costs measurably less; skip/fallback paths work and
      are exact.
- [ ] Baked static lightmap API is additive, lifecycle-clean, bounded and
      verified in probe/demo arms; per-frame static work reduced.
- [ ] Full light/2D gates, Lane A 32 MB check, layouts and docs strict;
      evidence archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Combined CPU headroom and default switch adoption are P7-S14 (Sprint 155).
- Any driver-side improvement needs a new driver number; b63 is fixed.
