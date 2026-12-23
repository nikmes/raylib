# Sprint 146 (P7-S9) — 2D solid-rect fast path and light composite

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-up to P7-S7/S8) |
| Sprint | P7-S9 |
| Branch / base commit | `master` @ `d1a211ca9` (merge sync `raysan5/raylib` master 20 commits; PSP fast paths unchanged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`, `PSP_BATCH_FAST_QUAD` unset → `RLPSP_FAST_QUAD=1`, `PSP_VFPU_SINCOS=1` |
| Started / closed | 2026-12-20 (written) / 2026-12-23 |
| Build number(s) | library rebuild per arm; Lane B final default `3d7b9397…`; Lane A `55291ab7…` |
| Tasks | 5/5 done |
| Status | **Closed** — solid-rect + pinned composite adopted defaults; 5650/downscale-3 opt-in; light-pass ≤1.5 ms residual recorded |

## 0. Handover

**Situation.** Phase 7 closed with the specular/glow fallback and the opt-in
half-res 2D lightmap (`src/platforms/rlpsp_light2d.{c,h}`, driver `b63`),
leaving two measured residuals (Sprint 133/134, historical libraries; T0
re-baselines on `d1a211ca9`):

- Full-screen lightmap composite costs ~**3.2 ms** fixed: `LIGHTS=0` 0.580 ms →
  `LIGHTS=1` 3.816 ms at 600 frames VSYNC=0; `LIGHTS=8` 4.127, `LIGHTS=32`
  5.137 ms; +3.547 ms at 8 lights against a ~1.5 ms light-pass budget.
- The 2D storm demo (work **8.45 ms**, VSYNC=1 16.79 ms / 59.6 fps; 7.97 ms with
  `TRIG_VFPU=1`) profiles with `DrawRectanglePro` at **53 % of user samples**.
  **Correction (2026-12-23):** `DrawRectanglePro` already has an unrotated
  solid-rect fast path under `RLPSP_FAST_QUAD==1` (`src/rshapes.c`, calling
  `rlpspDrawQuad` with `texShapes`/`texShapesRec`); the sprint shrinks the
  remaining per-rectangle work (UV/state/cull/call overhead), it does not add
  the first fast path.

**Critical coupling.** `psp_2d_storm_street/main.c` always creates a light2d
target (`rlpspLoadLight2DTarget(2)`, around line 1745) and runs
`rlpspBeginLight2D`/`DrawLight2D`/`EndLight2D` every frame (around lines
1921-1923). **T2 composite/target changes therefore affect storm pixels, hash,
and work as well as `psp_2d_lights`; T0/T2 gates include storm, and T1/T2
effects on storm work must be attributed separately (stage T1 with T2 fixed and
vice versa; do not double-count the same ms).**

**Current fast-path facts (read before editing).**

- `src/rshapes.c` `DrawRectanglePro` (after the 2026-12-23 merge, cull block
  ~625, fast path ~674): the `PSP_CULL==1` block culls unrotated rects using
  `rlpspNativeGetCull2D` (already cached per matrix; `pspCullW/H` cached once)
  and skips culling while `rlpspActiveFbo != 0`. The `RLPSP_FAST_QUAD==1` path
  then calls `rlpspDrawQuad(texShapes.id, texShapesRec..., ...)` and mirrors the
  generic state side effects (`rlpsp.u/v/r/g/b/a/quads/quadN`). The generic
  four-corner path remains for rotated/invalid cases.
- `texShapes`/`texShapesRec` are set by `InitWindow` (default font white glyph,
  not necessarily UV 0..1) and by `SetShapesTexture()`; any cached UVs must be
  invalidated there. `rlpspDrawQuad` lives in `src/platforms/rlpsp_batch.h` and
  already has an inline common case plus `rlpspDrawQuadSlow` (batch-full /
  alternation / `RLPSP_GL_TRIANGLES` fallback).
- Real A/B switches today: `PSP_CULL=0/1` (`src/Makefile`), `PSP_BATCH_FAST_QUAD`
  (Makefile command-line only → `RLPSP_FAST_QUAD`, default 1 in header), and
  `PSP_BATCH=0/1`. There is **no `PSP_FAST_QUAD`** switch. A new solid-rect arm
  needs its own documented switch (default off until adopted).
- Light2D composite (`src/platforms/rlpsp_light2d.c` `rlpspEndLight2D`):
  `rlDrawRenderBatchActive` → `EndTextureMode` → `rlDrawRenderBatchActive` →
  `glBlendFunc(GL_ZERO, GL_SRC_COLOR)` → `DrawTexturePro(target.rt.texture,
  full target → screen, WHITE)` → `rlDrawRenderBatchActive` → `rlSetBlendMode
  (RL_BLEND_ALPHA)`. Target is colour-only 8888, downscale 2 → 240×136 logical,
  padded 256×256 (256 KiB); 12 create/unload cycles delta 0.
- **5650 target trap:** `rlLoadTexture(NULL, w, h, RL_PIXELFORMAT_UNCOMPRESSED_
  R5G6B5, 1)` reaches `glTexImage2D` with `GL_RGB` + `GL_UNSIGNED_SHORT_5_6_5`
  and `pixels == NULL`; `tools/pspgu/gl_texture.c` `chooseFormat()` only runs
  the 5650 heuristic when `pixels != NULL`, so the target still allocates 8888.
  To request 5650 without a driver change, save/restore
  `PSP_SetTextureFormat(PSP_TEXTURE_5650)` around target creation (the explicit
  format wins in `chooseFormat`), then verify the target log says 5650 and VRAM
  drops 256→128 KiB. `PSP_SetTextureFormat` is global: restore it immediately
  after the target texture is created (the falloff texture should stay 8888).
- `psp_2d_lights` reports `STATS frames=... avg_ms=... fps=...` (not `SPLIT`);
  `LIGHTS`, `FRAMES`, `VSYNC` are compile-time Makefile variables. `LIGHTS=0`
  skips the light pass entirely (the control arm). `light2d_probe` currently
  hardcodes downscale 2 and has no `COST` arm (despite the Sprint 133 T4 note);
  adding arms/parameterisation must keep the default gate capture unchanged.

**Implemented A/B arms (2026-12-23, defaults unchanged).**

- `PSP_BATCH_SOLID_RECT ?= 0` (`RLPSP_SOLID_FAST`): `src/platforms/rlpsp_batch.h`
  `rlpspDrawSolidQuad` cached-UV emitter; `rshapes.c` caches `texShapes` UVs and
  refreshes them in `SetShapesTexture`.
- `PSP_LIGHT2D_TARGET_5650 ?= 0` (`RLPSP_LIGHT2D_TARGET_5650`): target creation
  wraps `PSP_SetTextureFormat(PSP_TEXTURE_5650)` / restore around
  `rlLoadTexture(NULL, …, R5G6B5)`; `PspLight2DTarget.format` records the choice.
- `PSP_LIGHT2D_PINNED_COMPOSITE ?= 0` (`RLPSP_LIGHT2D_PINNED_COMPOSITE`):
  composite uses `rlpspDrawTextureQuadsEx` instead of `DrawTexturePro`.
- `light2d_probe`, `psp_2d_lights`, `psp_2d_storm_street` accept `DOWNSCALE=2/3`
  (compile-time; default 2). Local builds pass for default, solid, 5650 and
  pinned arms; device timing/gates remain T1–T4.
- `psp_2d_lights` accepts `STAGE_TIMING=1` (`LIGHT2D_STAGE_TIMING`): per-frame
  averages around `rlpspBeginLight2D` (begin/clear), `rlpspDrawLight2D`
  (accumulate) and `rlpspEndLight2D` (composite) are logged as
  `STAGE frames=... begin_us=... draw_us=... end_us=... total_us=...`;
  target logs include `format=8888|5650`. `psp_2d_storm_street` target log
  also reports `format=`.

**Read before acting**, in this order:

1. [Sprint 133](133-phase7-2d-light-effects.md) §4b/§7/§9 — light2d API, driver
   b63 multiply/RTT findings, T5 residual, follow-ups.
2. [Sprint 134](134-phase7-storm-demo-hotpaths.md) §7/§9 — storm profile, cull
   transform cache, pinned/no-copy batch, remaining `DrawRectanglePro` share.
3. [Sprint 131](131-phase10-profiling-followups.md) — profiling method and
   exact-win discipline.
4. `src/platforms/rlpsp_light2d.{c,h}`, `src/platforms/rlpsp_2d.{c,h}`,
   `src/rshapes.c` (`DrawRectanglePro`), `src/platforms/rlpsp_batch.h`,
   `src/platforms/rcore_psp.c` (`rlPspBatchFlush`, pinned 2D slot path),
   `src/platforms/rl_native_math.c` (`rlpspNativeGetCull2D`),
   `tools/pspgu/` texture/RTT calls (read-only; b63 fixed),
   `psp-tests/light2d_probe/`, `psp-tests/samples/psp/psp_2d_lights/`,
   `psp-tests/samples/psp/psp_2d_storm_street/`,
   `psp-tests/samples/psp/psp_2d_bunnymark/`, `psp-tests/samples/psp/psp_2d_showcase/`.
5. `docs/psp/recipes/2d-light-effects.md`, `docs/psp/memory-map.md` §7/§8/§9/§15
   (render-target traps, guard/band notes, build switches).

**First action.** Run T0 baseline on Lane B on `d1a211ca9`: verify driver
`b63` (`./tools/pspgu-build.sh --check`), rebuild/tag the library, run storm
(`FRAMES=600 VSYNC=1/0`, fixed-frame `FRAMES=120 VSYNC=1` raw capture),
`psp_2d_lights` VSYNC=0 at `LIGHTS=0/1/8/32` and VSYNC=1 at `LIGHTS=4`,
`light2d_probe` default + `FALLBACK=1`, `blend_gate`, `basic_shapes`,
`batch_check`; archive hashes, `.text`/anchors and profile logs before editing.

**Hard rules.**

- **Pixels are the contract.** Default references: `basic_shapes` 284 + capture,
  `batch_check` capture, storm fixed-frame raw capture (Sprint 134
  `storm_base.raw`), `psp_2d_lights` default `LIGHTS=4 FRAMES=600 VSYNC=1`
  capture (`4fcf7049…` in Sprint 133), `light2d_probe` default
  `LIGHT2D_GATE PASS` + capture (`74229c0f…`), `blend_gate PASS`, and the
  showcase checksum references (`c548ce27/2e7b0b17/ba894810`,
  `2d3f1de2/4e498809/e46549f6`, `d4aab169/baf36316/7c095832`). New lightmap or
  rect options may be opt-in if they change quantisation/pixels; measure and
  record the pixel difference before proposing a default.
- **No core raylib semantics break.** `DrawRectanglePro` keeps exact
  corner/origin/rotation/colour behavior for every path; the new solid arm is
  only for `rotation == 0`, valid positive width/height, and must preserve the
  existing `rlpsp` state side effects (`u/v/r/g/b/a/quads/quadN`, `pendTex`/`tex`)
  and batch-full/alternation/extras fallback. Cache shape UVs only via
  `SetShapesTexture`/InitWindow invalidation; do not hardcode UV 0..1.
  `PSP_CULL=0` and `PSP_BATCH_FAST_QUAD=0` builds must still compile/behave as
  controls. Keep `rshapes.c` changes PSP-guarded and minimal.
- **Driver b63 fixed.** Use existing driver entries (`pspguDrawSpritesPinned`,
  RTT/multiply/filter); no `tools/pspgu/` changes. If a driver change is
  unavoidable, stop and record a follow-up rather than colliding with Phase 15
  `b64`.
- **No new per-frame allocation/VRAM leaks.** Lightmap lifecycle stays
  create/unload clean (12-cycle delta 0); record VRAM requested/free/largest for
  every target format/downscale; stay within 32 MB; no target-alpha assumptions
  (GE alpha readback 0 on 8888/4444/5551).
- **Attribution rule.** Storm consumes light2d, so T1 and T2 both move storm
  work. Stage one change at a time (T1 with T2 baseline, or T2 on a fixed T1
  arm); attribute by profile symbol share (`DrawRectanglePro`, `EndLight2D`/
  `DrawTexturePro`) and report the other arm's state. Never add T1 and T2 deltas
  to claim one number.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s9/`. Do not touch audio, 3D culling,
  asset cookers, text/texture runtime paths (P10-S61), driver or
  `RL_BLEND_MULTIPLIED` core changes. Touch the console only with user approval;
  state console/port/commands first.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check          # driver b63 content hash 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s9_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
# Headers are staged from the repo, not the stale toolchain copies: P7-S9 adds
# PspLight2DTarget.format (rlpsp_light2d.h) and the solid-quad helper (rlpsp_batch.h).
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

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
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1
make -C psp-tests/samples/psp/psp_2d_bunnymark clean
make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 FRAMES=200 VSYNC=1 COUNT=7000 MODE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1

# S146 arms once implemented (all default off; mix only one arm at a time):
#   make -C src clean && make -C src PLATFORM=PLATFORM_PSP -j8 PSP_BATCH_SOLID_RECT=1
#   make -C src clean && make -C src PLATFORM=PLATFORM_PSP -j8 PSP_LIGHT2D_TARGET_5650=1
#   make -C src clean && make -C src PLATFORM=PLATFORM_PSP -j8 PSP_LIGHT2D_PINNED_COMPOSITE=1
#   make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 DOWNSCALE=3 FRAMES=600 VSYNC=0 LIGHTS=8
#   make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 STAGE_TIMING=1 FRAMES=600 VSYNC=0 LIGHTS=8
#   make -C psp-tests/light2d_probe NATIVE=1 DOWNSCALE=3

# copy each .prx to $HOSTFS (/home/psp/psp-lanes/street/<name>.prx), then:
./tools/psp-lane.sh --lane b lock --purpose "P7-S9 2D solid rect and light composite"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 18
# after DONE, while the app sleeps:
timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p7s9_<name>.raw"
sha256sum "$HOSTFS/p7s9_<name>.raw"; python3 tools/scrshot2png.py "$HOSTFS/p7s9_<name>.raw" /tmp/p7s9.png
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Reduce the storm-demo `DrawRectanglePro` cost by shrinking the existing
unrotated solid-rectangle batch path (cached shape-texture UVs, direct
two-vertex emission, preserved state/batch fallbacks), and reduce the fixed
light2d composite cost from ~3.2 ms toward the ~1.5 ms light-pass budget at 8
lights using a measured cheaper target/composite layout (5650 target via the
supported format switch, downscale/target-size policy, composite/batching
path), or record the best exact/acceptable option and residual. All default
gate captures/hashes stay identical, light2d probe passes, no per-frame
allocation/VRAM leak, and both demos hold 60 fps.

## 2. Why now

These are the last two measured Phase 7 residuals: 2D batch/texture/submission
work is otherwise at ceiling, and the lightmap feature is implemented but over
budget on its composite. Fixing them finishes the 2D optimisation wave and
gives 2D games with lighting a usable cost.

## 3. Scope

**In:** `src/rshapes.c` (unrotated `DrawRectanglePro` path),
`src/platforms/rlpsp_2d.c/.h` (solid/rect batch helpers if needed),
`src/platforms/rlpsp_batch.h` (state-preserving fast write helpers/UV cache),
`src/platforms/rlpsp_light2d.{c,h}` (composite/target/batching, format switch),
`src/platforms/rl_native_math.c/.h` only if the cull transform exposure needs
an addition, `psp-tests/light2d_probe/` and sample measurement switches,
`src/Makefile` for new documented switches, probes/samples gating, docs/results.

**Out:** driver `tools/pspgu/` changes, new light types (spot/directional/
shadows/occlusion masks), alpha-target support, `RL_BLEND_MULTIPLIED` core
changes, text/texture runtime paths (P10-S61), 3D/asset/audio work, sample
visual redesign, `examples/plants/` (untracked external assets).

## 4. Preconditions

- [x] Lane A/B free; `./tools/pspgu-build.sh --check` shows `b63` content
      `0fc304b3…`; current `d1a211ca9` baseline library hash, `.text` size and
      anchors recorded; baseline gate captures and profile logs archived.
- [x] `light2d_probe` (default + `FALLBACK=1`), `psp_2d_lights`,
      `psp_2d_storm_street`, `psp_2d_showcase`, `psp_2d_bunnymark`,
      `basic_shapes`, `batch_check`, `blend_gate` build/run on Lane B.
- [x] Current repo headers staged in `$PSPDEV/psp/include` before sample
      builds (`raylib.h`, `rlgl.h`, `raymath.h`, `rcamera.h`, `psp_raymath.h`,
      and `platforms/` — the toolchain copy predates `PspLight2DTarget.format`).
- [x] Current lightmap target lifecycle/cost baseline and storm target
      (`STORM target ready=1`) recorded; no unresolved driver dependency.
- [x] `PSP_LARGE_MEMORY=0` for sample/probe builds; default flags recorded
      (`RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`, `RLPSP_FAST_QUAD=1`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and profile.** On Lane B at `d1a211ca9` run storm (`FRAMES=600 VSYNC=1/0`; `SPLIT work`, `COUNT STORM gudraws`, fixed-frame `FRAMES=120 VSYNC=1` raw capture), `psp_2d_lights` `FRAMES=600 VSYNC=0` at `LIGHTS=0/1/8/32` and `VSYNC=1 LIGHTS=4` (parse `STATS`), `light2d_probe` default + `FALLBACK=1`, `blend_gate`, `basic_shapes`, `batch_check`; profile storm and light demo with `tools/psp-profile.sh` (user symbols, `DrawRectanglePro` share, light pass/`EndLight2D`/composite split, draw counts/binds); record library sha256, `.text`/anchors/size. | `done` | baseline tables/captures archived; composite vs light-pass costs and storm `DrawRectanglePro` share recorded; historical Sprint 133/134 values re-verified or deltas explained | `/home/psp/evidence/p7s9/t0-summary.md`, `t0_*.log/.raw`, `t0_profile_*` |
| T1 | **Solid-rectangle fast path on the existing emitter.** Shrink the existing `RLPSP_FAST_QUAD==1` unrotated path in `src/rshapes.c` (do not add a second first-time path): add a dedicated solid-rect emitter under a new documented compile switch (default off until adopted) that caches shape-texture UVs/dims (`texShapes`/`texShapesRec`, invalidated in `SetShapesTexture`/InitWindow; default is the font white glyph, not UV 0..1), writes the two-vertex sprite directly through `rlPspReserve`/mode/alternation handling, and shares the existing `rlpspDrawQuadSlow` fallback. Preserve exact `rlpsp` state side effects (`u/v/r/g/b/a/quads/quadN`, `pendTex`/`tex`), cull policy (`PSP_CULL`, FBO skip), and fallback for rotated/zero-size/invalid cases. Keep `PSP_BATCH_FAST_QUAD=0/1` (`RLPSP_FAST_QUAD`) and `PSP_CULL=0` controls. | `done` | `basic_shapes` 284/capture, storm fixed-frame raw capture, `psp_2d_lights` capture, shapes/pad samples identical; storm `SPLIT` work reduced (target ≥0.3 ms or ≥5 % with T2 arm held fixed, control→change→control); `DrawRectanglePro` profile share falls; no draw-count/bind regression; pixel diff 0 | Lane B: storm work 8.539→7.749 ms (−9.3 %), profile 53.2→47.7 %; captures `16e3726d`/`b69830b8`/`4fcf7049`/`4c091358` exact; gudraws/binds unchanged; adopted default 1 |
| T2 | **Light2D composite cost.** First add a stage breakdown (begin/clear, light accumulation, end/composite) via probe/demo timing or compile-time instrumentation so the ~3.2 ms is attributed before variants. Then A/B: (a) 5650 target requested with `PSP_SetTextureFormat(PSP_TEXTURE_5650)` save/restore around target creation (log must say 5650; VRAM 256→128 KiB; restore global format), (b) downscale 3 (160×91 → padded 256×128; 8888 128 KiB or 5650 64 KiB) and target-size policy, (c) composite path variants (current `DrawTexturePro` vs pinned/`rlpspDrawTextureQuadsEx` path, fewer redundant flushes/state changes if safe), (d) batch light quads through the pinned 2D path inside the target FBO if accumulation CPU is material. Measure VSYNC=0/1 at `LIGHTS=0/1/8/32` and storm (storm uses light2d: capture/hash + work); require `light2d_probe` PASS + fallback + 12-cycle lifecycle delta 0 and deterministic captures; record quantisation/tolerance and keep default-visible changes opt-in unless captures are byte-identical. Target extra work ≤1.5 ms at 8 lights; otherwise adopt the best exact/acceptable arm and document the residual. | `done` | `light2d_probe` PASS/capture, `psp_2d_lights` `STATS` cost table, storm capture/hash + work, capture determinism, VRAM/heap delta; default/opt-in decision recorded | `STAGE_TIMING=1`: begin/draw/end 85.2/32.5/100.9 µs; pinned exact default 1; 5650 opt-in (VRAM 256→128 KiB, captures differ); downscale 3 opt-in L8 4.126→3.009 ms (residual ~0.96 ms over 1.5 budget); combined PASS/probe free 835072; evidence `t2*`, `final-summary.md` |
| T3 | **Regression and memory checks.** Run storm (VSYNC=1/0 + fixed capture), `psp_2d_lights` (`LIGHTS=0/4/8`, VSYNC=0/1), `light2d_probe` default + `FALLBACK=1`, `psp_2d_bunnymark` (`FRAMES=200 VSYNC=1 COUNT=7000 MODE=1`), `psp_2d_showcase` (`FRAMES=300 VSYNC=1`), `blend_gate`, `basic_shapes`, `batch_check`, `psp_showcase CHECKSUM=1` 400/700/800; verify VRAM/heap deltas, no per-frame allocation, 12-cycle create/unload delta 0, `PSP_CULL=0` and `PSP_BATCH_FAST_QUAD=0` builds; check Lane A 32 MB probe/demo boot (needs lane A approval). | `done` | gates/captures 0 diff; VRAM/heap leak 0; fallback PASS; Lane A PASS | Lane B all gates exact (checksums `c548ce27/2e7b0b17/ba894810`, `2d3f1de2/4e498809/e46549f6`, `d4aab169/baf36316/7c095832`); fallbacks `PSP_CULL=0`/`PSP_BATCH_SOLID_RECT=0+FAST_QUAD=0` build + capture exact; Lane A probe PASS/RAM free 782336, lights 60.11 fps; `fin_*`, `fallback_*`, `la_*` |
| T4 | **Adoption, docs and close.** Decide default/opt-in for solid-rect and composite changes from measured gates; update Phase 7 page, `memory-map.md` §7/§8/§15 and decision log, `recipes/2d-light-effects.md`, `environment.md` if switches change, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes/down bridge; leave unrelated files (`examples/plants/`) untouched; commit only sprint scope if requested. | `done` | docs strict; evidence archived; default decision recorded; lanes free | defaults `PSP_BATCH_SOLID_RECT=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_LIGHT2D_TARGET_5650=0`; evidence `final-summary.md`; commit after close |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.
- 2026-12-23 — reviewed for implementation: base commit updated to `d1a211ca9`
  (upstream merge); documented the already-existing `RLPSP_FAST_QUAD==1`
  solid-rect emitter, storm's light2d coupling, `PSP_BATCH_FAST_QUAD` vs
  `PSP_FAST_QUAD` switch correction, compile-time `LIGHTS`/`VSYNC`/`FRAMES`
  sample switches, `STATS` vs `SPLIT` reporting, the 5650 target
  `chooseFormat`/`PSP_SetTextureFormat` trap, absence of a probe `COST` arm,
  and T1/T2 attribution rule; commands/gates expanded.

- 2026-12-23 — T1/T2 code implemented locally: `PSP_BATCH_SOLID_RECT` cached-UV
  solid emitter, `PSP_LIGHT2D_TARGET_5650` target format switch,
  `PSP_LIGHT2D_PINNED_COMPOSITE` composite arm and `DOWNSCALE` sample/probe
  switches; default/solid/5650/pinned libraries and probes build locally.
  Device gates, stage timing and adoption decisions remain.
- 2026-12-23 — T2 stage timing added (`STAGE_TIMING=1` in `psp_2d_lights`):
  per-frame `STAGE frames=... begin_us=... draw_us=... end_us=... total_us=...`
  around begin/clear, light accumulate and end/composite; target logs report
  `format=8888|5650` (lights + storm). All three arms compile together
  locally. T0 baseline/device runs remain pending.
- 2026-12-23 — T0 `done` on Lane B: library `223bdb32…`, driver b63; captures
  match references (`basic_shapes 16e3726d…`, `batch_check b69830b8…`,
  `light2d_probe 74229c0f…`, lights `4fcf7049…`, storm `4c091358…`);
  lights sweep 0/1/8/32 = 0.579/3.814/4.126/5.135 ms (historical match);
  stage CPU begin/draw/end = 85.2/32.5/100.9 µs; storm VSYNC=1 work 8.539 ms
  (59.88 fps), VSYNC=0 8.574 ms; storm profile `DrawRectanglePro` 53.2%;
  lights VSYNC=0 profile user top `DrawRectanglePro` 23.4%/`memset` 10.3%/
  `DrawTextEx` 7.8%. Evidence `t0-summary.md`, `t0_*`, `t0_profile_*`.
- 2026-12-23 — T1 `done` (Lane B): lib `1d874da9…`; storm work 7.749/7.804 ms
  vs 8.539/8.574 (−9.3 %/−9.0 %), profile `DrawRectanglePro` 47.7 % vs 53.2 %,
  captures exact, gudraws/binds unchanged.
- 2026-12-23 — T2 `done`: pinned composite exact and adopted default;
  5650 opt-in (PASS probe, target 128 KiB, captures differ); downscale 3
  opt-in (probe PASS, L8 3.009 ms vs 4.126, residual +2.464 ms vs L0 > 1.5
  target); combined arm PASS (L8 3.032, 64 KiB target). T2 budget not met;
  residual recorded.
- 2026-12-23 — T3 `done`: final default gates/checksums exact, fallback builds
  pass, Lane A 32 MB probe/lights pass (RAM free 782336). T4 `done`: switch
  defaults and docs updated; Lane B/A unlocked/down; evidence archived.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| storm demo | VSYNC=1 60 fps; work reduced vs T0 baseline; capture unchanged | 7.723 ms / 59.94 fps VSYNC=1, 7.780 ms VSYNC=0; capture `4c091358…`; −9.3 % vs T0 | measured (P7-S9) |
| light2d composite | extra work (lights vs `LIGHTS=0`) ≤ ~1.5 ms at 8 lights, or best exact/acceptable arm documented | default +3.583 ms (L8); downscale 3 +2.464 ms best exact/acceptable (residual ~0.96 ms); 5650/3 opt-in | measured (P7-S9) |
| pixels | `basic_shapes` 284, `batch_check`, storm, `psp_2d_lights`, `light2d_probe` PASS/captures unchanged | all default captures exact; 5650/d3 opt-in quantisation recorded | measured (P7-S9) |
| memory | no per-frame alloc; lightmap lifecycle 12 cycles delta 0; VRAM recorded per format/downscale | 256 KiB d2 8888; 128 KiB 5650 d2 or 8888 d3; 64 KiB 5650 d3; delta 0 | measured (P7-S9) |
| 32 MB | Lane A boots/probe/demo clean | probe PASS, lights 60.11 fps, RAM free 782,336 | measured (P7-S9) |

## 7. Measurements

Protocol: Lane B PSP Street 333/166 MHz, driver `b63` (`0fc304b3…`), lane
locked, reset between sessions, control → change → control, captures only after
`DONE` (raw via `pspsh -p "$PSP_PORT" -e "scrshot host0:/…raw"`). Record the
other arm's state for storm/T1/T2 attribution.

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control T0 | `223bdb32…` | storm 600 f VSYNC=1/0 | work / capture | 8.539 / 8.574 ms; `4c091358…` | T0 |
| change T1 only | `1d874da9…` | storm 600 f VSYNC=1/0 | work / profile / capture | 7.749 / 7.804 ms; `DrawRectanglePro` 47.7 %; exact | solid rect; T2 fixed |
| control T0 | `223bdb32…` | storm 120 f fixed | raw sha256 | `4c091358…` | capture gate |
| control T0 | `223bdb32…` | `psp_2d_lights` 600 f VSYNC=0 LIGHTS=0/1/8/32 | `STATS avg_ms` | 0.579/3.814/4.126/5.135 | compile-time rebuilds |
| change T2 | `27f773fa…` / `c4d36f93…` | `psp_2d_lights` + storm | `STATS`/`SPLIT` / captures / VRAM | pinned 7.724/7.775 ms exact; 5650 7.697/7.764 ms diff; d3 3.009 L8 | composite arms; T1 fixed |
| control T0 | `223bdb32…` | `light2d_probe` default + FALLBACK | `LIGHT2D_GATE` / capture / cycles | PASS, `74229c0f…`, delta 0 | lifecycle delta 0 |
| final default | `3d7b9397…` | full T3 matrix | gates/checksums/Lane A | all exact; Lane A PASS | T3 |

## 8. Exit criteria

- [x] Solid-rectangle emitter is pixel-exact on storm/shapes/lights gates,
      preserves state/fallback semantics, and has a measured storm work or
      profile-share win with T1/T2 attribution separated.
- [x] Light2D composite arm meets the ≤1.5 ms extra-work target at 8 lights or
      records the measured best exact/acceptable option and residual; stage
      breakdown, target format/downscale/VRAM, probe/fallback/lifecycle and
      deterministic capture evidence recorded. (Best downscale-3 residual
      +2.464 ms at 8 lights recorded; target not met.)
- [x] All 2D/3D gates and captures unchanged (or opt-in with recorded pixel
      diff); no leak; `PSP_CULL=0`/`PSP_BATCH_FAST_QUAD=0` controls build; Lane A
      32 MB check passes.
- [x] Default/opt-in decisions, docs (phase page, memory-map, recipe, switches)
      and evidence archived; strict docs pass; lanes free; unrelated files
      untouched.

## 9. Result

Closed 2026-12-23. **T1 solid-rect** adopted default (exact captures; storm work
8.539→7.749 ms, profile `DrawRectanglePro` 53.2→47.7 %, no draw/bind change).
**T2**: pinned composite adopted default (byte-identical, storm 7.724/7.775 ms);
5650 target opt-in (probe PASS, VRAM 256→128 KiB, quantised captures);
downscale 3 opt-in (160×91 target, probe PASS, L8 4.126→3.009 ms / L32
5.135→3.797 ms, storm 7.780 ms; best light extra +2.464 ms at 8 lights — still
~0.96 ms over the ~1.5 ms budget, residual). Stage CPU begin/draw/end
85.2/32.5/100.9 µs; cost is GE fill. **T3** all Lane B gates/checksums exact,
fallback controls exact, Lane A 32 MB PASS. Evidence `/home/psp/evidence/p7s9/`
(`t0-summary.md`, `final-summary.md`).

## 10. Follow-ups

- Shadows/occlusion masks, spot/directional lights and alpha targets remain
  blocked/out of scope per Sprint 133.
- Runtime text/texture residuals are P10-S61.
- If composite remains fill-bound, record the measured GE fill limit rather
  than adding more blind variants (5650 target, downscale 3, split full-screen
  fill were named in Sprint 133; storm also consumes light2d, so any adopted
  composite change must gate storm too).
- If the pinned/bulk 2D path does not work inside a colour-only FBO, record it
  as a driver/platform follow-up rather than changing `tools/pspgu/`.
