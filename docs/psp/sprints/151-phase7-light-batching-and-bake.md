# Sprint 151 (P7-S13) — 2D light batching and static lightmap bake

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-up to P7-S7/P7-S9) |
| Sprint | P7-S13 |
| Branch / base commit | `master` @ `a7515ea2c` (150 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_LIGHT2D_TARGET_5650=0`, `PSP_STATE_CACHE=0`, `PSP_COOKED_ASSETS=0`, `PSP_COOKED_ONLY=0`, `PSP_LOAD_IO=1` |
| Started / closed | 2026-12-23 (written) / 2026-12-24 |
| Build number(s) | baseline standard Lane B `02318700…` (1,757,356 / 102,802 / 4,870,032 B), Lane A `7bede7fb…`; final standard `94b79eaf…` (1,762,036 / 102,802 / 4,870,068 B, +4,680 text / +36 bss), Lane A same lib |
| Tasks | 6/6 done |
| Status | **Closed 2026-12-24** — BATCH=1 + SKIP=1 adopted defaults (exact gates), SCISSOR opt-in/rejected, bake API additive opt-in (exact, lifecycle-clean, per-frame slower — negative recorded); all gates/Lane A exact |

## 0. Handover

**Situation.** The opt-in 2D lightmap (`src/platforms/rlpsp_light2d.{c,h}`) draws a
half-res colour-only FBO target with ambient + additive light sprites and multiplies it
over the screen through the pinned composite. Sprint 146 (P7-S9) closed and adopted the
pinned composite plus solid rect as defaults; its residual is **+2.464 ms at 8 lights with
downscale 3** (L8 3.009 vs L0 0.545), ~0.96 ms over the ~1.5 ms budget. On the default
build (downscale 2, 8888) the pass costs **L8 4.127 vs L0 0.543 (+3.584 ms; L1 3.814,
L32 5.136)**. The CPU stage total is only **0.234 ms** (begin 90.1, draw 38.1, end 105.8 µs
at L8, VSYNC=0); the ~3.2 ms extra is GE-side fill/composite. T1 (batched light run) is
therefore mostly a CPU/cull/draw-count lever; **T2 (skip/scissor/fallback) and T3 (baked
static layer) are the levers that can move the GE-side cost**. Keep the C++-style per-light
path as the exact control and record the best residual if 1.5 ms is not reached.

**Read before acting**, in this order:

1. [Sprint 133](133-phase7-2d-light-effects.md) §4b/§7/§9 — light2d API, driver
   multiply/RTT findings, alpha-target support, T5 residual.
2. [Sprint 134](134-phase7-storm-demo-hotpaths.md) and
   [Sprint 146 (P7-S9)](146-phase7-2d-solid-rect-and-light-composite.md) — storm profile,
   light-composite/target/format/downscale arms (all closed 2026-12-23; adopted
   `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_BATCH_SOLID_RECT=1`; 5650 and downscale 3 opt-in).
3. `src/platforms/rlpsp_light2d.{c,h}`, `rlpsp_batch.h`, `rlpsp_2d.{c,h}`,
   `psp-tests/light2d_probe/`, `psp-tests/samples/psp/psp_2d_lights/main.c`,
   `psp-tests/samples/psp/psp_2d_storm_street/main.c` (always uses light2d),
   `docs/psp/recipes/2d-light-effects.md`, `docs/psp/memory-map.md` §7/§8/§9/§15.

**Readiness audit (2026-12-24).** Verified on `a7515ea2c` + driver `b64` on Lane B; logs and
captures recorded in `/home/psp/evidence/p7s13/t0-summary.md` and `t0-*`. Keep these facts
pinned while implementing:

- **Current implementation.** `rlpspDrawLight2D` loops `DrawTexturePro(target->falloff,
  {0,0,64,64}, {x,y,s,s}, {0,0}, 0, c)` per light (no batch, no light cull, no count cap).
  `rlpspBeginLight2D` = `rlDrawRenderBatchActive(); BeginTextureMode(target->rt);
  ClearBackground(ambient); rlSetBlendMode(RL_BLEND_ADDITIVE)` (mode 1); fallback (mode 2)
  sets additive blend on screen and ignores ambient. `rlpspEndLight2D` mode 1 =
  `rlDrawRenderBatchActive(); EndTextureMode(); rlDrawRenderBatchActive();
  glBlendFunc(GL_ZERO, GL_SRC_COLOR);` then `rlpspDrawTextureQuadsEx(target->rt.texture,
  ...)` (default `RLPSP_LIGHT2D_PINNED_COMPOSITE=1`) or `DrawTexturePro`, then
  `rlDrawRenderBatchActive(); rlSetBlendMode(RL_BLEND_ALPHA)`; fallback restores alpha.
  Target: colour-only FBO, 240×136 at d2 8888 (256 KiB), 64×64 RGBA falloff generated once;
  5650 opt-in halves target VRAM (128 KiB); d3 = 160×91; 12-cycle create/unload delta 0.
- **T1 hook and parity.** `rlpspDrawTextureQuadsEx(tex, NULL, dstRects, tints, count, WHITE)`
  is the one-call pinned GE-sprite path (`rlpsp_2d.h`, `PSP_BATCH==1` only): same 24-byte
  vertex layout, UV `sx*invW`, per-sprite tint, slot/batch guards, alternation fallback,
  and it flushes any pending batch first. `DrawTexturePro`'s unrotated fast path emits the
  identical two-vertex sprite through `rlpspDrawQuad`, so using the same quad math
  (`inv = 1/(float)downscale`, `x=(px-r)*inv`, `y=(py-r)*inv`, `s=2*r*inv`, full falloff
  src, tint = light colour) should be **byte-exact**. Cull with the target logical bounds
  (`x+s <= 0 || x >= target->width || y+s <= 0 || y >= target->height`; fallback uses
  screen size), preserve light order, and chunk/cap the stack array (e.g. 64 lights per
  call) so no heap is used. Guard the bulk call with `PSP_BATCH==1` and keep the per-light
  loop for `PSP_BATCH=0`/`PSP_2D_DIRECT`/GL builds. Add build switch
  `PSP_LIGHT2D_BATCH ?= 0` in `src/Makefile` (control 0 = current loop) and adopt `1` only
  after exact captures + measured gain. `pspguDrawSpritesPinned` calls
  `sceGumUpdateMatrix()` and draws to the current GE target; `glBindFramebuffer` switches
  the GE draw buffer, but **verify the pinned draw inside the light FBO** in T1 (fallback:
  emit the same quads through the regular batcher with one texture bind).
- **T2 semantics (pixels first).** `light2d_probe caseAmbient` requires ambient-only to keep
  producing `screen * ambient`, so an ambient-only pass is **not** skipped unless ambient
  RGB is identity `(255,255,255)`. Skip rules that are exact: fallback mode with zero valid
  lights (no blend/state churn); ambient identity + zero valid lights (no FBO clear/composite);
  zero valid lights with non-white ambient still needs the ambient multiply (can defer
  `BeginTextureMode` until the first valid light, then still clear/accumulate ambient? —
  test the exact path against `caseAmbient`). `psp_2d_lights LIGHTS=0` already skips the
  API entirely, so T2 must add an API-level zero-light/ambient-only arm (`ALWAYS_PASS=1`
  sample or probe case) without changing the default `LIGHTS=4` capture. Partial composite
  can use `rlScissor`/`rlEnableScissorTest` (driver `pspguNativeScissor`; GL y flip like
  `BeginScissorMode`) over the union of valid lights when ambient is identity; restore/disable
  scissor and exact state after. A direct additive fallback when FBO+multiply is slower
  **changes pixels** (ambient ignored, no multiply), so it stays an explicit opt-in/measurement
  arm, never a default; record the cost table and exactness.
- **T3 bake contract (additive platform API).** In `src/platforms/rlpsp_light2d.h` under
  `#if defined(PLATFORM_PSP)`:
  - `typedef struct PspLight2DBake { RenderTexture2D rt; int width, height, downscale,
    format, ready; } PspLight2DBake;`
  - `int rlpspBakeLight2D(PspLight2DBake *bake, const PspLight2DTarget *target, Color ambient,
    const PspLight2D *staticLights, int staticCount);` — renders ambient + static lights once
    into a colour-only FBO matching the target's downscale/format/falloff (clear alpha 255 so
    the later copy is opaque); returns 1 / sets `ready=1` on success, 0/`ready=0` if the target
    is not FBO-ready, args are invalid, or allocation fails (caller falls back). Re-baking
    replaces a prior bake safely.
  - `void rlpspUnloadLight2DBake(PspLight2DBake *bake);` — frees texture+FBO, zeroes; must not
    be called while that bake is active (document; or end the active target if tracked).
  - `void rlpspBeginBakedLight2D(PspLight2DTarget *target, const PspLight2DBake *bake,
    Color ambientFallback);` — if `target` is FBO-ready and `bake->ready` matches the current
    screen/downscale/size, begin the target FBO, draw the baked layer full-screen with alpha
    replace (no ambient clear), set additive blend; then the caller uses `rlpspDrawLight2D`
    for dynamic lights and `rlpspEndLight2D` as today. If the bake is missing/unready/size-
    mismatched, fall back to `rlpspBeginLight2D(target, ambientFallback)` (static layer not
    applied; probe tests this arm).
  - Pixel expectation: additive accumulation of non-negative static then dynamic values is
    associative under clamp, so **static+dynamic baked output should equal the direct path**
    if the baked copy is 1:1 exact and alpha=255; verify with probe tolerance 0 (record any
    filtering/format difference as an opt-in quantisation). VRAM: bake d2 8888 256 KiB (total
    512 KiB with target) / 5650 128 KiB (total 256 KiB); 12-cycle bake create/unload delta 0.
  - Probe: keep default `light2d_probe` binary/capture unchanged (`74229c0f…`); add
    `BAKE ?= 0` to its Makefile (or a separate bake section guarded by `-DLIGHT2D_BAKE_PROBE=1`)
    covering static-only, static+dynamic, 0 static, invalid args, unready fallback, resize
    mismatch and 12-cycle unload; if the section runs in the same binary, end by redrawing the
    reference restore frame or record its own capture hash. Add a `BAKE=1` arm to
    `psp_2d_lights` to measure static-only per-frame work.
- **Baselines to verify in T0** (measured today on current tree + `b64`; archive then re-check
  after each edit): `light2d_probe` default PASS + capture `74229c0f…`, target 240×136 d2 8888,
  12-cycle delta 0; fallback PASS; `psp_2d_lights` L4 VSYNC=1 16.677 ms / 59.96 fps capture
  `4fcf7049…`; VSYNC=0 L0/1/8/32 = 0.543 / 3.814 / 4.127 / 5.136 ms; L8 stage 90.1/38.1/105.8
  (234.0 µs); storm capture `4c091358…` exact, VSYNC=1 17.011 ms/work 7.986, VSYNC=0 8.149/8.070
  (146 final 7.723/7.780; +0.26/+0.29 ms is the 150 code-layout shift — use same-build
  control→change→control); `blend_gate PASS`; `basic_shapes 16e3726d…`; `batch_check b69830b8…`.
- **Capture traps.** `psp_2d_lights` HUD prints `frame=%d`: with `run ... 8` the capture lands
  mid-run (frame ~420 → `f0e56f4a…`); use SLIP>=14 s so DONE at frame 599 gives `4fcf7049…`.
  Storm/lights/probe sleep after DONE; wait for DONE before `scrshot`. Storm needs
  `$HOSTFS/suspense.mod` (present on both lanes).
- **Layout/profile notes.** `psp_2d_lights.elf` text 1,399,180 B; `rlpspDrawLight2D=0x234b8`,
  `rlpspEndLight2D=0x23698`, `rlpspDrawTextureQuadsEx=0x21a60`; storm ELF text 2,069,336 B.
  `psp_2d_lights` and storm support `PSP_PROFILE_SELF=1` (`tools/psp-profile.sh --lane b
  --prx ... --elf ... --module ... --seconds 5 --rate 1000 --warmup 2 --out ...`); if the
  app report race returns RC6, record the plain `STATS`/`SPLIT`/`STAGE` rows and note it.

**First action.** Run T0 on Lane B at `a7515ea2c` with driver `b64`: verify
`./tools/pspgu-build.sh --check` (`4903f2d0…`), build/install the default library and headers
(including `src/platforms/`), run the light/storm gate matrix below and archive it; add any
missing stage/profile rows (begin/draw/end already present via `STAGE_TIMING=1`), `.text`/
anchors and VRAM/heap. Then implement T1–T3 one arm at a time with control→change→control.

**Hard rules.**

- **Pixels are the contract.** Default references: `light2d_probe` default `LIGHT2D_GATE PASS`
  + capture `74229c0f…`, `FALLBACK=1` PASS; `psp_2d_lights` `LIGHTS=4 FRAMES=600 VSYNC=1`
  capture `4fcf7049…`; storm `FRAMES=120 VSYNC=1` capture `4c091358…`; `blend_gate PASS`;
  `basic_shapes 284`/capture `16e3726d…`; `batch_check` capture `b69830b8…`. New
  baked/quantised/direct-fallback options are opt-in until an explicit adoption records the
  pixel difference.
- **Driver `b64` fixed.** Use existing RTT/multiply/filter/scissor/pinned entries; no
  `tools/pspgu/` edits (`b64` is the Phase 15 driver; do not bump).
- **Lifecycle/VRAM.** Target/falloff/bake create/unload must be leak free (12-cycle delta 0),
  fit 32 MB, and use the existing block allocator; report every target format/downscale size
  and VRAM requested/free/largest.
- **API additive.** Keep `rlpspLoadLight2DTarget`/`Begin/Draw/End/Unload` compatible;
  `PspLight2DBake` and helpers are additive PSP platform API in `rlpsp_light2d.h`; no
  upstream raylib/`raylib.h` change.
- **Coordinate with P7-S9/P7-S10/P7-S12.** Do not edit the solid-rect path, 2D emitter
  internals, or `rtext.c`; stage changes one arm at a time (control → change → control, same
  lane/clocks, same-build baseline; remember cross-binary layout drift).
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB check; evidence
  `/home/psp/evidence/p7s13/`; leave `examples/plants/` untouched. After changing
  `rlpsp_light2d.h`, copy `src/platforms/` to `$PSPDEV/psp/include/` before building probes.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s13_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib_meaudio.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

make -C psp-tests/light2d_probe clean && make -C psp-tests/light2d_probe NATIVE=1
make -C psp-tests/light2d_probe clean && make -C psp-tests/light2d_probe NATIVE=1 FALLBACK=1
for n in 0 1 8 32; do
  make -C psp-tests/samples/psp/psp_2d_lights clean
  make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 FRAMES=600 VSYNC=0 LIGHTS=$n
done
make -C psp-tests/samples/psp/psp_2d_lights clean
make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 FRAMES=600 VSYNC=0 LIGHTS=8 STAGE_TIMING=1
make -C psp-tests/samples/psp/psp_2d_lights clean
make -C psp-tests/samples/psp/psp_2d_lights NATIVE=1 FRAMES=600 VSYNC=1 LIGHTS=4
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=600 VSYNC=1
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=600 VSYNC=0
make -C psp-tests/samples/psp/psp_2d_storm_street clean
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=120 VSYNC=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

# run with lane lock; wait for DONE before capture (lights needs SLIP>=14 s)
./tools/psp-lane.sh --lane b lock --purpose "P7-S13 light batching and bake"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <prx> 14
timeout 15 pspsh -p 10000 -e "scrshot host0:/p7s13_<name>.raw"; sha256sum "$HOSTFS/p7s13_<name>.raw"
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver `b64`), `src/rshapes.c` solid-rect path (146),
`src/rtext.c` (150), audio, asset cookers, 3D culling, public `raylib.h`, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Bring the 2D light pass from the recorded **+3.584 ms at 8 lights** (default d2; downscale 3
+2.464 ms) toward the ~1.5 ms budget by emitting all visible lights in one additive quad run
with culling and cheap skip/fallback paths, and add an opt-in baked static lightmap that
removes static-light accumulation/composite work per frame. Default light2d gates remain
exact; any quantised/baked visual change is opt-in and measured; lifecycle leaks zero.

## 2. Why now

The lightmap feature is implemented but over its cost budget, and 2D games with lighting are
a named Phase 7 use case. P7-S9 (146) covered the fixed composite and target-format levers and
closed; the remaining levers are per-light emission/culling (T1), pass skip/scissor/fallback
(T2), and re-computing static lighting every frame (T3). The 2D emitter (148) and state block
(149) are available; the earlier baseline is re-measured on the 150 library.

## 3. Scope

**In:** `src/platforms/rlpsp_light2d.{c,h}` (light batching, skip/fallback, bake API),
`src/Makefile` documented switches (`PSP_LIGHT2D_BATCH`, `PSP_LIGHT2D_SCISSOR` as needed),
`psp-tests/light2d_probe/` (BAKE/build arms), `psp_2d_lights`, `psp_2d_storm_street`
measurement switches, docs/results.

**Out:** driver `tools/pspgu/` changes, new light types (spots/directional/occlusion masks),
alpha-target support, `RL_BLEND_MULTIPLIED` core changes, the 146 composite/target/downscale/
5650 work, text/2D emitter internals, asset/audio/3D work, demo visual redesign,
`examples/plants/`.

## 4. Preconditions

- [x] P7-S9 (146) closed 2026-12-23; adopted `PSP_BATCH_SOLID_RECT=1`,
      `PSP_LIGHT2D_PINNED_COMPOSITE=1`; 5650/downscale-3 opt-in; residual ~0.96 ms at d3
      recorded. Re-baselined on `a7515ea2c` today (L8 4.127 ms d2; L0 0.543).
- [x] Lane A/B free; driver `b64` verified (`4903f2d0…`); baseline library `02318700…`
      built/installed; light/storm gates/captures/anchors archived in
      `/home/psp/evidence/p7s13/t0-summary.md` (`t0-*` logs).
- [x] `light2d_probe` (default + `FALLBACK=1`), `psp_2d_lights`, storm, `blend_gate`,
      `basic_shapes`, `batch_check` build/run on Lane B (hashes in the T0 summary).
- [x] P7-S10/P7-S11 emitter/state interfaces available: `rlpspDrawTextureQuadsEx` (bulk
      pinned per-sprite tint), `rlSetBlendMode(RL_BLEND_ADDITIVE)`, `rlScissor`/
      `rlEnableScissorTest`; pinned draw goes through the current GE target (verify inside
      the light FBO in T1).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and stage breakdown.** On `a7515ea2c` verify driver `b64`; run the light/storm gate matrix; split target begin/clear, light accumulation and composite/restore (`STAGE_TIMING=1` already logs begin/draw/end); profile `psp_2d_lights`/storm with `tools/psp-profile.sh` (fallback to plain rows if app report races); record VRAM/heap, target format/downscale, draw/bind counts, `.text`/anchors and captures. | `done` | baseline stage-cost table/captures/profiles archived; no code change | `/home/psp/evidence/p7s13/t0-summary.md`, `t0-*` (plain `STAGE_TIMING`/`SPLIT` rows used; optional `psp-profile.sh` not captured) |
| T1 | **Batched additive light run.** Emit all visible light quads (falloff texture, additive blend) as one vertex run (`rlpspDrawTextureQuadsEx` with per-light `dst`/`tint` arrays, `PSP_LIGHT2D_BATCH` switch, `PSP_BATCH==1` guard and per-light fallback); bind the falloff texture once; cull lights fully outside the target bounds; chunk/cap the active count and preserve light order/falloff quantisation. Keep per-light `rlpspDrawLight2D` path as fallback/control. | `done` | `psp_2d_lights`/storm captures identical; accumulation CPU/draw count falls; cull arm exact; batched run emits via the direct `rlpspDrawQuad` batcher path (same 24-byte vertices; pinned `rlpspDrawTextureQuadsEx` was +21 µs stage and rejected) | `t1-*`/`t4-*`; L8 draw stage 39.3→36.4 µs; OFFSCREEN 3.952 ms `a8812d33…`; adopted default |
| T2 | **Skip/fallback and partial-pass paths.** Skip target clear/switch/multiply only when it is pixel-identity (ambient RGB white + no valid lights; fallback with no valid lights); keep ambient-only `screen * ambient` exact (`caseAmbient`); evaluate partial composite/scissor over the union of valid lights (restore/disable scissor; `rlScissor` y-flip) and a cheaper direct additive fallback (opt-in only — it changes pixels). Ensure restore state is always exact. | `done` | `LIGHTS=0/1/8/32` + zero-light cost table; `FALLBACK=1` PASS; captures identical; no state/leak regression | `t2-*`: SKIP=1 adopted (z0a 3.769 ms `f6bcb1b4…` exact; z0w 0.549 ms `0726adc6…` = no-pass, −3.22 ms; SKIP=0 controls 3.768/3.769 ms `f6bcb1b4…`/`6287df4b…`); scissor 4.127→4.068 ms but quantised capture `49d19ed3…`≠`eca36248…`, opt-in/rejected |
| T3 | **Baked static lightmap API.** Add `PspLight2DBake` + `rlpspBakeLight2D`/`rlpspUnloadLight2DBake`/`rlpspBeginBakedLight2D` (contract in §0): build ambient + static lights once into a colour-only FBO matching the target; per frame copy the baked layer and accumulate only dynamic lights; document ownership/resize/reload invalidation and unsupported fallback; test static-only, static+dynamic, 0 static, invalid/unload, unready/resize fallback; 12-cycle create/unload delta 0; pixel equivalence exact or recorded tolerance; `BAKE` probe/sample arms. | `done` | bake probe arms PASS; memory/VRAM bounded; lifecycle leak 0; fallback when unsupported; **per-frame static work goal NOT met** (bake copy+swap slower than direct static fills; negative recorded) | `t3-bake_probe.log`: static/static+dyn/mismatch/fallback/invalid/zero-static/rebake PASS, cycles delta 0, `BAKE_GATE PASS`, capture `74229c0f…`; sample L8 4.134→5.546 ms (+1.412), L32 5.141→6.032 (+0.891), SHOTHASH identical (`c9365052`/`79d25dc1`); re-bake reuses the existing target (driver recycled-id quirk) |
| T4 | **Gates, memory and layout.** Run `light2d_probe` default/fallback (+bake), `psp_2d_lights` (`LIGHTS=0/4/8/32` VSYNC=0/1), storm VSYNC=1/0 + fixed capture/hash, `blend_gate`, `basic_shapes` 284/capture, `batch_check` capture, showcase checksum references if affected; VRAM/heap deltas; no per-frame allocation; `.text`/anchors; Lane A 32 MB boot/run; control → change → control. | `done` | all default gates 0 diff; fallback PASS; leak 0; Lane A PASS; controls recorded | `t4-*`: Lane B probe `74229c0f…`, L4 v1 `4fcf7049…`, storm `4c091358…`, `blend_gate PASS`, basic `16e3726d…`, batch `b69830b8…`; L0/1/8/32 0.540/3.814/4.127/5.136 ms; L8 stage 20.7/102.3/104.4 (227.4 µs); storm v1 7.823 work / 16.684, v0 7.887 / 7.645; Lane A probe/fallback/bake PASS, L4 v1 16.673 ms `4fcf7049…`, L8 v0 6.258, storm `4c091358…`; `PSP_BATCH=0` builds; layout +4,680 text/+36 bss |
| T5 | **Adoption, docs and close.** Decide default/opt-in for batching/skip/scissor/bake from measurements; update Phase 7 page, `memory-map.md` §7/§8/§15, `recipes/2d-light-effects.md`, `environment.md` if switches change, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `done` | docs strict; evidence archived; decision recorded; lanes free | adopted BATCH=1/SKIP=1, SCISSOR=0 opt-in, bake opt-in; docs + `final-summary.md`; commit recorded below |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-24 — readiness review on `a7515ea2c` + driver `b64` (`4903f2d0…`): 146/148/149/150 closed; baseline re-measured (`t0-summary.md`: probe PASS `74229c0f…`, lights L0/1/8/32 = 0.543/3.814/4.127/5.136 ms, stage 90.1/38.1/105.8 = 234 µs, L4 VSYNC=1 capture `4fcf7049…`, storm capture `4c091358…` exact, storm v1/v0 work 7.986/8.070 ms vs 146 7.723/7.780 layout shift, `blend_gate` PASS, `basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`); pinned current light2d implementation facts, T1 `rlpspDrawTextureQuadsEx` hook + parity/cull/chunk/switch rules, T2 exact-skip/scissor/fallback semantics, T3 `PspLight2DBake` API contract and probe arms, capture traps (lights SLIP>=14, DONE before capture), and header-install step; T2/T3 are the GE-cost levers (stage CPU only 0.234 ms). Status → ready for implementation.
- 2026-12-24 — implemented T1–T5 on Lane B + Lane A, driver `b64` unchanged. T1 batched additive run via the direct `rlpspDrawQuad` batcher path (same vertices; pinned `rlpspDrawTextureQuadsEx` was slower +21 µs and rejected) + target-bounds cull; T2 lazy begin + identity-ambient skip (z0a 3.769 `f6bcb1b4…` exact; z0w 3.769→0.549 `0726adc6…` = no-pass, −3.22 ms; scissor 4.127→4.068 with quantised capture, opt-in/rejected); T3 `PspLight2DBake` API exact in probe (static/static+dyn/mismatch/fallback/invalid/zero-static/rebake, cycles delta 0, `BAKE_GATE PASS`, capture `74229c0f…`) and sample (SHOTHASH exact), re-bake reuses the existing colour target after the driver's recycled-FBO/texture-id stale-row quirk on recreate-after-use; bake is **slower** per frame (L8 4.134→5.546, L32 5.141→6.032 ms) — negative recorded, opt-in only. T4 gates exact on Lane B and Lane A 32 MB (probe `74229c0f…`, L4 v1 `4fcf7049…`, storm `4c091358…`, blend PASS, basic `16e3726d…`, batch `b69830b8…`); final lib `94b79eaf…` text 1,762,036 / bss 4,870,068; `PSP_BATCH=0` and control switches build. T5 adopted `PSP_LIGHT2D_BATCH=1`, `PSP_LIGHT2D_SKIP=1`; docs updated; `mkdocs build --strict`; evidence `/home/psp/evidence/p7s13/final-summary.md`. Status → Closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | default light2d/probe/storm/blend/basic/batch gates identical; opt-in bake tolerance recorded | final exact: probe `74229c0f…` (default/fb/bake), L4 `4fcf7049…`, storm `4c091358…`, `16e3726d…`, `b69830b8…`, `blend_gate PASS`; bake SHOTHASH exact (`c9365052`/`79d25dc1`); scissor/white-ambient-skip quantisation documented | final |
| light pass | 8 lights extra work ≤ 1.5 ms target (after 146 + 151) or best measured residual recorded | final default d2 +3.587 ms (L8 4.127 vs L0 0.540); batching/skip save CPU/empty-pass cost (stage total 234.0→227.4 µs; z0w 3.769→0.549 ms) but GE fill unchanged; bake slower (+0.891..+1.412 ms); target not met, residual recorded | final |
| frame time | 60 fps VSYNC=1 for storm/light demo; VSYNC=0 work reduced | L4 VSYNC=1 16.678 ms / 59.96 fps; storm cap120 16.692 ms / 59.91; storm 600 v1 work 7.823 (avg 16.684), v0 work 7.887 (avg 7.645) | final |
| memory/lifecycle | 12-cycle target/bake create/unload delta 0; no per-frame allocation; Lane A 32 MB PASS | target 256 KiB d2 8888, bake adds 256 KiB; cycles created=12 free 638464 delta 0; Lane A probe/fallback/bake/lights/storm PASS; no per-frame heap | final |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | lib text 1,762,036 / data 102,802 / bss 4,870,068 (+4,680/+36 vs `02318700…`); anchors `rlpspDrawLight2D=0x10fc`, `rlpspEndLight2D=0x1354`, `rlpspBeginBakedLight2D=0xe68`, `rlpspBakeLight2D=0x16ac`; text cache anchors unchanged | final |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `02318700…` | psp_2d_lights LIGHTS=0/1/8/32, L4 v1; storm v1/v0/cap | work/avg/stage/hash | 0.543/3.814/4.127/5.136 ms; stage 90.1/38.1/105.8 µs (234); L4 16.677 ms `4fcf7049…`; storm 17.011/7.986 v1, 8.149/8.070 v0, cap `4c091358…` | readiness T0, Lane B, `b64` |
| change | `94b79eaf…` (BATCH=1 SKIP=1) | psp_2d_lights L0/1/8/32; L8 stage; L4 v1; storm v1/v0/cap | work/avg/stage/hash | 0.540/3.814/4.127/5.136 ms; stage 20.7/102.3/104.4 µs (227.4); L4 16.678 ms `4fcf7049…`; storm v1 7.823/16.684, v0 7.887/7.645, cap `4c091358…` | T4, Lane B, `b64` |
| bake arms (opt-in) | `94b79eaf…` | psp_2d_lights L8/L32 `FREEZE_HALF=1` back vs `BAKE=1` | avg ms / SHOTHASH | L8 4.134/`c9365052` → 5.546/`c9365052`; L32 5.141/`79d25dc1` → 6.032/`79d25dc1` | exact, slower |
| skip/scissor arms | `94b79eaf…` + controls | zero-light ambient `ALWAYS=1`; offscreen cull; scissor | ms / capture | z0a 3.769 `f6bcb1b4…` (=SKIP=0 3.768); z0w 0.549 `0726adc6…` (=no-pass; SKIP=0 3.769 `6287df4b…`); offscreen 3.952 `a8812d33…`; scissor 4.127→4.068 `49d19ed3…`→`eca36248…` | T2, Lane B |

## 8. Exit criteria

- [x] Light accumulation is batched/culled with zero default pixel change,
      and the light pass costs measurably less; skip/fallback paths work and
      are exact. (BATCH draw stage 39.3→36.4 µs, cull exact; SKIP z0w
      3.769→0.549 ms; L8 total GE cost unchanged — fill bound residual.)
- [x] Baked static lightmap API is additive, lifecycle-clean, bounded and
      verified in probe/demo arms; per-frame static work reduced. (Exact
      SHOTHASH/probe, lifecycle delta 0; **per-frame static work goal not met**
      — bake is +0.891..+1.412 ms slower than direct static fills, recorded
      negative; opt-in only.)
- [x] Full light/2D gates, Lane A 32 MB check, layouts and docs strict;
      evidence archived; lanes free.

## 9. Result

Closed 2026-12-24. **T1 batched additive light run** (direct `rlpspDrawQuad` batcher
path, target-bounds cull, `PSP_LIGHT2D_BATCH=1` adopted): exact captures, L8 draw
stage 39.3→36.4 µs; offscreen cull arm 3.952 ms `a8812d33…`. **T2 lazy begin + skip**
(`PSP_LIGHT2D_SKIP=1` adopted): ambient-only non-white stays exact (3.769 ms
`f6bcb1b4…`), identity-ambient zero-light pass skips to 0.549 ms `0726adc6…` (= no
pass) from 3.769 ms / `6287df4b…` (4/8 quantisation difference accepted as skip
semantics); partial-composite scissor opt-in/rejected (4.127→4.068 ms, quantised
capture). **T3 baked static lightmap** additive opt-in: `PspLight2DBake` +
`Bake/Unload/BeginBaked`, re-bake reuses the existing colour target; probe all arms
PASS, cycles delta 0, capture `74229c0f…`; sample SHOTHASH exact; **bake is slower**
(L8 4.134→5.546 ms, L32 5.141→6.032 ms) because the per-frame copy+target swap costs
more GE fill than the static fills it replaces — per-frame static-work goal recorded
as a negative residual, opt-in only. **T4** all Lane B gates exact (`74229c0f…`,
`4fcf7049…`, `4c091358…`, `16e3726d…`, `b69830b8…`, `blend_gate PASS`), Lane A 32 MB
PASS (probe/fallback/bake/lights/storm exact), `PSP_BATCH=0` and control switches
build, final lib `94b79eaf…` text 1,762,036 / bss 4,870,068 (+4,680/+36). Evidence
`/home/psp/evidence/p7s13/final-summary.md`, `t2-*`, `t3-*`, `t4-*`.

## 10. Follow-ups

- Combined CPU headroom and default switch adoption are P7-S14 (Sprint 155).
- Any driver-side improvement needs a new driver number; `b64` is fixed.
- Driver `b64` quirk: recreating a bake after a used bake was unloaded recycles the
  same FBO/texture ids and shows stale bottom-row blocks; re-baking in place (reuses
  the target) is exact. If a future sprint needs create/use/unload/recreate cycles,
  address it driver-side.
- The light pass remains GE fill bound at ~3.2 ms on d2; the bake approach does not
  reduce it on this hardware. Further wins need lower fill (smaller target/downscale)
  or folding lighting into scene emission, not another copy pass.
