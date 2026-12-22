# Sprint 146 (P7-S9) — 2D solid-rect fast path and light composite

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-up to P7-S7/S8) |
| Sprint | P7-S9 |
| Branch / base commit | `master` @ `4452aad3e`; driver pspgu `b63` unchanged; native default `RLPSP_NATIVE=1`, `PSP_CULL=1`, `PSP_VFPU_SINCOS=1` |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild; record `libraylib.a` sha256 per lane |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Phase 7 closed with the specular/glow fallback and the opt-in
half-res 2D lightmap (`src/platforms/rlpsp_light2d.{c,h}`, driver `b63`),
but left one measured residual: the full-screen composite costs ~**3.2 ms**
fixed (`LIGHTS=0` 0.580 ms → `LIGHTS=1` 3.816 ms at 600 frames VSYNC=0;
`LIGHTS=8` 4.127, `LIGHTS=32` 5.137) against a ~1.5 ms budget at 8 lights.
Separately, the 2D storm demo (work **8.45 ms**, 59.6 fps VSYNC=1; 7.97 ms
with `TRIG_VFPU`) profiles with `DrawRectanglePro` at **53% of user samples**
after Sprint 134's culling/cache/pinned-batch fixes; its unrotated solid-rect
path still runs through the generic shape-texture/`rlpspDrawQuad` machinery.
This sprint attacks those two 2D residuals with pixel-exact gates: a
dedicated solid-rectangle fast path and a cheaper lightmap composite (target
format/target size/batching) with measured adoption only.

**Read before acting**, in this order:

1. [Sprint 133](133-phase7-2d-light-effects.md) — light2d API, driver b63
   multiply blend/RTT findings, T5 residual and follow-ups.
2. [Sprint 134](134-phase7-storm-demo-hotpaths.md) — storm demo profile, cull
   transform cache, pinned/no-copy batch, remaining `DrawRectanglePro` share.
3. [Sprint 131](131-phase10-profiling-followups.md) — profiling method and
   exact-win discipline.
4. `src/platforms/rlpsp_light2d.{c,h}`, `src/platforms/rlpsp_2d.{c,h}`,
   `src/rshapes.c` (`DrawRectanglePro` fast path), `src/platforms/rlpsp_batch.h`,
   `src/platforms/rcore_psp.c` (`rlPspBatchFlush`, pinned 2D slot path),
   `tools/pspgu/` texture/RTT calls (no driver change unless unavoidable and
   approved; b63 fixed), `psp-tests/light2d_probe/`,
   `psp-tests/samples/psp/psp_2d_lights/`, `psp-tests/samples/psp/psp_2d_storm_street/`,
   `psp-tests/samples/psp/psp_2d_bunnymark/`.
5. `docs/psp/recipes/2d-light-effects.md`, `docs/psp/memory-map.md` §7/§8/§15.

**First action.** Run T0 baseline on Lane B: rebuild/tag current archives,
run `psp_2d_storm_street` (600 frames VSYNC=1/0, capture/hash), `psp_2d_lights`
VSYNC=0/1 at 0/1/8/32 lights, `light2d_probe`, `basic_shapes`
(284 colours/capture), `batch_check` capture; profile storm and lights with
Studio/`psp-profile.sh`; archive before editing.

**Hard rules.**

- **Pixels are the contract.** `basic_shapes` 284/capture, `batch_check`
  capture, storm demo capture/hash, `light2d_probe` `LIGHT2D_GATE PASS` with
  its colour tolerances, `blend_gate PASS`, and `psp_2d_lights` deterministic
  captures must stay identical for any default-changing arm. New lightmap
  options may be opt-in if they change quantization; measure and record the
  pixel difference before proposing a default.
- **No core raylib semantics break.** `DrawRectanglePro` must keep exact
  corner/origin/rotation behavior for every path; fast path only for the
  unrotated, valid-size, current 2D state used by the existing `RLPSP_FAST_QUAD`
  path; fall back to the generic sequence for rotated/transformed cases and
  preserve batch-state side effects (`rlpsp.u/v/r/g/b/a/quads/quadN`) exactly.
- **Driver b63 fixed.** Use existing driver entries (`pspguDrawSpritesPinned`,
  RTT/multiply/filter); if a driver change is unavoidable, stop and record it
  as a follow-up rather than colliding with Phase 15 `b64`.
- **No new per-frame allocation/VRAM leaks.** Lightmap target lifecycle stays
  create/unload clean (12-cycle delta 0); stay within existing 8888/5650
  texture/VRAM budget; no alpha target assumptions (GE alpha readback is 0 —
  measured in Sprint 133).
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s9/`. Do not touch audio, 3D culling,
  asset cookers, or text/texture runtime paths (P10-S61).

**Commands.**

```sh
cd /home/psp/raylib-psp
make -C src clean && make -C src -j4 && sha256sum src/libraylib.a
make -C psp-tests/light2d_probe clean && make -C psp-tests/light2d_probe NATIVE=1
make -C psp-tests/samples/psp/psp_2d_lights clean && make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1
make -C psp-tests/samples/psp/psp_2d_storm_street clean && make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b lock --purpose "P7-S9 2D solid rect and light composite"
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** §8, with evidence in each task row.

## 1. Objective

Cut the storm-demo `DrawRectanglePro` cost with a dedicated pixel-exact solid
rectangle batch path, and reduce the fixed light2d composite cost from ~3.2 ms
toward the ~1.5 ms budget at 8 lights using a measured cheaper target/filter/
composite layout (or record the best exact option and residual). All default
gate captures/hashes stay identical, light2d probe passes, no per-frame
allocation/VRAM leak, and both demos hold 60 fps.

## 2. Why now

These are the last two measured Phase 7 residuals: 2D batch/texture/submission
work is otherwise at ceiling, and the lightmap feature is implemented but over
budget on its composite. Fixing them finishes the 2D optimisation wave and
gives 2D games with lighting a usable cost.

## 3. Scope

**In:** `src/rshapes.c` (unrotated `DrawRectanglePro` fast path),
`src/platforms/rlpsp_2d.c/.h` (solid/rect batch helpers if needed),
`src/platforms/rlpsp_batch.h` (state-preserving fast write helpers),
`src/platforms/rlpsp_light2d.{c,h}` (composite/target/batching),
`src/platforms/rcore_psp.c` only if a batch slot helper is needed,
probes/samples gating, docs/results.

**Out:** driver `tools/pspgu/` changes, new light types (spot/directional/
shadows/occlusion masks), alpha-target support, `RL_BLEND_MULTIPLIED` core
changes, text/texture runtime paths (P10-S61), 3D/asset/audio work, sample
visual redesign.

## 4. Preconditions

- [ ] Lane A/B free; baseline library/archive hashes, gate captures and
      profile logs archived.
- [ ] `light2d_probe`, `psp_2d_lights`, `psp_2d_storm_street`, `basic_shapes`,
      `batch_check`, `blend_gate` build/run on Lane B.
- [ ] Current lightmap target lifecycle/cost baseline recorded; no unresolved
      driver dependency.
- [ ] `PSP_LARGE_MEMORY=0` for sample/probe builds; default flags recorded.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and profile.** On Lane B run storm (VSYNC=1/0; work, gudraws, capture/hash), `psp_2d_lights` VSYNC=0/1 at 0/1/8/32 lights, `light2d_probe`, `blend_gate`, `basic_shapes`, `batch_check`; profile storm and lights (user symbols, light pass/composite split, draw counts/binds); record `.text` anchors/size. | `todo` | baseline tables/captures archived; composite vs light pass costs and storm `DrawRectanglePro` share recorded | `/home/psp/evidence/p7s9/t0-*` |
| T1 | **Solid-rectangle fast path.** Add a dedicated unrotated solid-rect emitter for `DrawRectanglePro` (and any `DrawRectangle` caller that benefits) that writes the two-vertex sprite/quad directly with cached shape-texture UVs, cached screen/cull transform and exact color state, bypassing generic texture-quad normalization/checks. Preserve the exact batch state side effects and fallback for rotated/transformed/zero-size/invalid cases. Keep `PSP_FAST_QUAD`/control switches for A/B. | `todo` | `basic_shapes` 284/capture, storm capture/hash, shapes/pad samples identical; storm work reduced (target ≥0.3 ms or ≥5% with control→change→control); no draw-count regression | lane reports/captures |
| T2 | **Light2D composite cost.** Profile and A/B cheaper composite layouts: target format 5650 vs 8888 lightmap, downscale options (e.g. 2/3) and target-size policy, split/partial composite or direct additive/multiply fill; batch light quads through `rlpspDrawTextureQuadsEx` inside the target FBO; avoid extra full-screen copies. Measure VSYNC=0/1 and 0/1/8/32 lights; require `light2d_probe` PASS and deterministic captures (record any colour tolerance/quantisation change and keep it opt-in if not exact). Target ≤1.5 ms at 8 lights; if unreachable, adopt the best exact/acceptable arm and document the residual. | `todo` | `light2d_probe` PASS, 12-cycle lifecycle delta 0, captures deterministic; cost table for each arm; default/opt-in decision recorded | probe logs, evidence |
| T3 | **Regression and memory checks.** Run storm/bunnymark/2D showcase, `light2d_probe`, `blend_gate`, `basic_shapes`, `batch_check`, `psp_showcase` gates; verify VRAM/heap deltas for lightmap targets and no per-frame allocation; test `PSP_2D_LIGHTS=0/1`/fallback arm and 12-cycle create/unload; check Lane A 32 MB boot/demo/probe. | `todo` | gates/captures 0 diff; VRAM/heap leak 0; fallback PASS; Lane A PASS | logs |
| T4 | **Adoption, docs and close.** Decide default/opt-in for composite changes using measured gates; update phase 7 page, memory-map §7/§8/§15, `recipes/2d-light-effects.md`, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; default decision recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| storm demo | VSYNC=1 60 fps; work reduced vs 8.45 ms default; capture unchanged | baseline 8.45 ms / 59.6 fps (7.97 TRIG_VFPU) | measured |
| light2d composite | ≤1.5 ms at 8 lights (or best exact/acceptable arm documented) | baseline 3.816 ms at 1 light / 4.127 at 8 (VSYNC=0) | measured |
| pixels | `basic_shapes` 284, `batch_check`, storm, `light2d_probe` PASS/captures unchanged | — | — |
| memory | no per-frame alloc; lightmap lifecycle 12 cycles delta 0; VRAM recorded | — | — |
| 32 MB | Lane A boots/probe/demo clean | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | storm 600 f | work/fps/gudraws/capture | | VSYNC=1/0 |
| change | | storm 600 f | work/fps/gudraws/capture | | solid rect |
| control | | `psp_2d_lights` LIGHTS=8 | work/fps/capture | | VSYNC=0/1 |
| change | | `psp_2d_lights` LIGHTS=8 | work/fps/capture | | composite arm |

## 8. Exit criteria

- [ ] Solid-rectangle path is pixel-exact and measured on storm/shapes gates.
- [ ] Light2D composite arm meets the target or records the measured best
      option and residual; probe/lifecycle/fallback pass.
- [ ] All 2D/3D gates and captures unchanged; no leak; Lane A check passes.
- [ ] Default/opt-in decisions, docs and evidence archived; lanes free.

## 9. Result

Pending — no implementation yet.

## 10. Follow-ups

- Shadows/occlusion masks, spot/directional lights and alpha targets remain
  blocked/out of scope per Sprint 133.
- Runtime text/texture residuals are P10-S61.
- If composite remains fill-bound, record the measured GE fill limit rather
  than adding more blind variants.
