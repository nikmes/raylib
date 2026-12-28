# Sprint JC-A7 — Experimental pixel-perfect camera zoom (L/R shoulder) on PSP, PS Vita and ROG Ally

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `3afb13b2d`; working tree after sprint-006 has `main.c` **6402 lines**, sha256 `18c46694…` (sprint-006 motion/interpolation implementation uncommitted at T0 review — preserve it; re-grep anchors at T0, owner edits frequently) |
| Targets | **PSP** (PSP-1000 222 MHz / PSP Street, 480×272), **PS Vita** (PCH-1000, 960×544; v2d 2.2.0 + v2d post RT 480×272), **ROG Ally / PlayOS** (1920×1080 full-bleed 4×, raylib 6.0 `PLATFORM_PLAYOS`, sprint-003/006 features) — same `main.c`, same directory |
| Cross-reference | Sprint 006 (`sprint-006-smooth-motion-and-refresh.md`) added the runtime camera split, physical-pixel snap, spring, `CAVE_INTERP` interpolation and `CAVE_PLAYOS_REFRESH` 60/120 Hz; this sprint makes the world camera zoom a runtime value and adds L/R zoom presets |
| Started / status | 2026-12-27 / **Implemented (2026-12-27)** on `main.c` 6510 lines, sha256 `566c69dc…` — see §12 |
| Reviewed | 2026-12-27 — `ZOOM` call sites, shoulder button mappings and per-platform camera paths verified against the 6402-line tree; readiness corrections applied (entity snap gating, render-order, test override, anchors) — §11 |
| Tasks | T0–T8 (T4 HUD indicator optional; persisted setting parked) |

## 0. Handover

**Situation.** The gameplay world camera zoom is the compile-time constant `ZOOM 2.25f`
(`main.c:229`, world px → logical px). The logical screen stays 480×272
(`VW 240 × VH 136 × S 2`); world zoom × surface scale gives physical px per world unit
(PSP 2.25, Vita direct 4.5, PlayOS 9.0). Sprint-006 made the camera a runtime **render**
camera: logic state (`camTarget/camSmooth/camVel`) advances in `updateCamera` (`3260`, called
from `updateGame`), the render snapshot (`render_prev_snapshot`/`render_prepare` `3388`/`3410`)
lerps previous→current state, and `camera_apply_render` (`3243`) snaps the camera centre to
whole surface pixels (`q = ZOOM*view_pixel_scale()`); `snap_world_px` (`3457`) snaps moving
entity origins to the same grid. That machinery is exactly what makes a runtime zoom safe for
pixel-perfect motion.

**Goal.** For experimentation, let the player zoom the **gameplay** camera in/out with the L/R
shoulder buttons on all three targets, keeping camera/entity motion on the physical-pixel grid
and keeping the art crisp at each settled zoom preset, without touching gameplay, physics,
title/menus/HUD layout, saves or the test arms.

**Answer to “can we?”** Yes: replace `ZOOM` with a runtime `viewZoom` in the gameplay camera,
culling, lights and backdrop (about a dozen call sites, §3), and use zoom presets chosen so
art texels stay integer physical px on all targets:

| Preset `k` | Art texel (Ally / Vita / PSP px) | Tile 12 world → logical px | Visible world px | L/R |
|---|---|---|---|---|
| `2/3` (0.667×) | 4 / 2 / 1 | 18 | 320 × 181 | **L** out |
| `1` (baseline) | 6 / 3 / 1.5 | 27 | 213 × 121 | default |
| `4/3` (1.333×) | 8 / 4 / 2 | 36 | 160 × 91 | R in |
| `2` (2.0×) | 12 / 6 / 3 | 54 | 107 × 60 | R in |

(Current art density: 1.5 logical px per art texel — hero 18×24 art drawn 12×16 world,
edge tiles 24×24 art drawn 16×16 world; PSP baseline is already fractional at 1.5 px.)

## 1. Objective & non-goals

**Objective.**

- Runtime gameplay camera zoom `viewZoom` (world→logical px) replacing the constant `ZOOM` in
  the gameplay camera, culling, light build and parallax; `ZOOM 2.25f` stays the baseline value
  and the title-screen constant.
- Four presets `k ∈ { 2/3, 1, 4/3, 2 }`; **R** zooms in (next preset), **L** zooms out (previous
  preset) via the raylib shoulder buttons (`GAMEPAD_BUTTON_RIGHT_TRIGGER_1` /
  `GAMEPAD_BUTTON_LEFT_TRIGGER_1`), with a short eased transition between presets.
- Pixel-perfect preserved: camera centre and moving-entity origins snapped to physical px with
  the current render zoom (`q = viewZoom*view_pixel_scale()`); texel/tile sizes integer at rest
  on all targets; 60/120 Hz pacing and `CAVE_TEST`/`TITLE_TEST` parity unchanged.
- **Entity draw snapping is enabled on all targets with the zoom feature** (not only under
  `CAVE_INTERP`): PSP/Vita `CAVE_INTERP=0` builds still `floorf` entity origins to whole world
  units, which at `k=2/3` (1.5 logical px/world on PSP) or `k=2` (4.5 px) would make entities
  step coarser than the 1-px camera; see §4.1.
- Log the zoom changes (`ZOOM k=… view=…`) and optionally show a tiny `×1.33` indicator (T4).

**Non-goals.**

- No change to gameplay logic, levels, physics, scoring, saves, audio or lifecycle.
- Title/credits/menus are **not** zoomed (screen-space, fixed 480×272 layout; `tkz = 3/ZOOM`
  `5276` stays at the base zoom) and HUD stays at the fixed logical layout except the optional
  indicator.
- No persistent setting / OPTIONS menu entry (parked); zoom resets to 1× per run/level or is
  runtime-only (decision: keep across levels in a run, reset on `startNewRun`; parked setting).
- No change to the 480×272 logical frame, the lightmap/`CAVE_POST` RTs, or the polish options.
- Zoom is disabled in `CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0` arms (zoom forced to 1×, shoulder
  input ignored) so fixed-seed logs stay byte-identical.

## 2. Single source, one directory, three builds

All changes are shared in `main.c` (`viewZoom`, zoom state, input, render integration); the
existing per-platform hooks stay as they are: `view_pixel_scale()` (`3212`), `makeCaveCam`
(`3340` region: Vita post `ZOOM` in RT, Vita direct `ZOOM*2`, PlayOS
`cave_playos_world_camera(target, ZOOM)` `3354`, PSP `ZOOM`), `cave_playos_world_camera`
(`playos_compat.c:148`, `zoom * video_scale`), `vita_screen_camera` (`vita/vita_compat.c:53`).
`ZOOM` becomes `viewZoom` only in gameplay camera/culling/lights/parallax; build options
unchanged. Optional compile gate `CAVE_ZOOM` (default ON for all three; `=0` compiles the
feature out, `make ... CAVE_ZOOM=0` / `-DCAVE_ZOOM=OFF` — plumbing only if T1 wants a clean A/B).
PSP `Makefile`, `vita/CMakeLists.txt`, root `CMakeLists.txt` unchanged unless the gate is added.
All three builds 0 warnings; PSP/Vita preprocessed sources keep 0 `CAVE_PLAYOS`/`playos_` tokens.

## 3. Baseline anchors and `ZOOM` call sites (verified on the 6402-line tree)

| Site (line) | Current use of `ZOOM` | Zoomed change |
|---|---|---|
| `229` | `#define ZOOM 2.25f` | keep as `ZOOM_BASE`/`ZOOM` baseline constant |
| `view_pixel_scale` `3212` | returns surface px per logical px (`cave_playos_video_scale()` / Vita 2 or 1 / PSP 1) | unchanged |
| `camera_apply_render` `3243` (`q = ZOOM*view_pixel_scale()` `3249`) | camera snap grid | `q = viewZoomRender*view_pixel_scale()` |
| `updateCamera` `3260` (`halfW/halfH` `3262–3263`) | view extents from `ZOOM` | `viewZoom`; margins are fractions of view (`CAM_MARGIN_*` `3205–3208`) so they scale automatically; look-ahead is in world px/s (`CAM_LOOKAHEAD_X/Y` `3256–3257`) unchanged |
| `makeCaveCam` `3333–3360` | `c.zoom = ZOOM` (PSP `3358`), `ZOOM*2.0f` (Vita direct `3350`), `ZOOM` (Vita post RT `3343`), `cave_playos_world_camera(c.target, ZOOM)` (PlayOS `3354`) | `viewZoom` (logic zoom) in all gameplay branches; draw uses the render value in `camera_apply_render`/culling |
| `snap_world_px` `3457` (`q = ZOOM*view_pixel_scale()` `3459`) | entity snap grid (currently compiled only under `#if CAVE_INTERP` in the entity draws `4127–4150`/`4197+`; PSP/Vita `CAVE_INTERP=0` still `floorf` entity origins to whole world units) | `q = viewZoomRender*view_pixel_scale()`; **entity draw path must also use it at zoomed presets on all targets** (§4.1/§11) |
| `drawBackdropLayers` def `3812`, `ox = -fmodf(cam*ZOOM, BG_TILE_W)` `3825` | game parallax speed; title passes driftScale and its own `camTX` derived with base `ZOOM` | `cam*viewZoom`; title unchanged |
| `drawWorld` def `3863`, culling `halfW/halfH` `3868–3869` | tile/decor/torch/drip culling | `viewZoomRender` (culling uses the render camera `camTX/camTY`; torches are drawn via the Camera2D matrix, no explicit zoom multiply) |
| `4005–4006` (`(th->cx-camTX)*ZOOM`) | **CAVE_TEST-only** `CAVE FIRE` debug log screen coords (not a draw site) | `viewZoomRender` (identical at 1× since tests are locked to 1×) |
| `buildFrameLights` def `4280`, `sx/sy = (l-cam)*ZOOM` `4314–4315`, `r = radius*flick*(ZOOM/3.0f)` `4316` | light screen pos + world-space radius normalisation | `viewZoomRender` in both (the `/3.0` keeps world-space light radius constant at any zoom) |
| `drawTitleScreen` def `5270`, `tkz = 3.0f/ZOOM` `5276`, title/credits/menu | screen-space title compensation | **unchanged** — title always uses base `ZOOM` |
| `CaveInput` `1865`, `readInput` `5771` (gamepad edges around `~5780–5786`), `readInputLatched` `5793` | gamepad input | add L/R shoulder fields, map and latch |
| Interpolation (sprint-006): `render_prev_snapshot` `3388`, `render_prepare` `3410`, `interpMode` `6175–6180`, render order in the loop: `camera_apply_render(alpha)` then `render_prepare(alpha,1)` | camera/entity/title render lerp | add `zoomPrev/zoomCur` → `viewZoomRender`, computed **before** `camera_apply_render` (§4.3) |
| Shoulder mapping | PSP `rcore_psp.c:783` (`PSP_CTRL_LTRIGGER`→`GAMEPAD_BUTTON_LEFT_TRIGGER_1`); PlayOS `rcore_playos.c:841–842` (`PLAYOS_BUTTON_L1/R1`→`LEFT/RIGHT_TRIGGER_1`); Vita v2d mapping to verify on target (toolchain permission-denied) | `IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1 / RIGHT_TRIGGER_1)` |

Verified: `ZOOM` appears nowhere else in gameplay math (grep list above is complete on the
6402-line tree); the title uses `ZOOM` only in `tkz`, `drawTitleScreen` is screen-space.

## 4. Design

### 4.1 Runtime `viewZoom` (pixel-perfect core)

- Add `static float viewZoom = ZOOM;` (current logic zoom, world→logical px), `viewZoomPrev`
  (previous logic tick, for interpolation) and `viewZoomRender` (this frame's draw zoom =
  `viewZoomPrev + (viewZoom - viewZoomPrev)*alpha`, or `viewZoom` when not interpolating).
  All §3 gameplay sites read `viewZoom` (logic/culling) or `viewZoomRender` (camera snap,
  entity snap, draw-time screen mapping) — prefer the render value in draw code
  (`drawWorld`, `drawBackdropLayers`, `buildFrameLights`, `makeCaveCam`) so drawing matches
  `camera_apply_render`.
- Presets: `static const float ZOOM_PRESETS[] = { 2.0f/3.0f, 1.0f, 4.0f/3.0f, 2.0f };`
  (`zoomPreset` index 1 default). `viewZoom` eases toward `ZOOM * ZOOM_PRESETS[zoomPreset]`
  with a small exponential/spring (`~0.18 s`, fixed `dt`; reuse `cam_smooth_damp` or exp like
  `ZM_EASE 12`) and snaps exactly to the preset (`< 0.001`); store `viewZoomPrev` before the
  step for render interpolation.
- Pixel grid: camera snap and `snap_world_px` use `q = viewZoomRender*view_pixel_scale()`, so
  camera translation and moving-entity origins stay on integer physical pixels at any zoom
  (1-px steps). At rest on a preset the art texel/tile sizes are integers on all targets
  (§0 table). During the brief easing texel sizes are fractional (like zooming a bitmap) and
  settle exact; if that shimmer is unwanted we can make the zoom transition instant (step only
  at the camera snap) — T2 decides with a probe.
- **Entity snap path on all targets:** the sprint-006 physical-pixel entity draws
  (`snap_world_px` + `DrawRectanglePro`, hero/bullets/fx at `4127–4150`, `4197–4210`) are
  compiled under `#if CAVE_INTERP`; PSP/Vita default `CAVE_INTERP=0` therefore draw entities at
  `floorf(world)` = integer world-unit steps (1 world unit = `viewZoom` logical px: at PSP
  k=2/3 = 1.5 px, k=2 = 4.5 px; PlayOS CAVE_INTERP=1 already uses `snap_world_px`). Compile
  the `snap_world_px` entity path whenever zoom is compiled (`CAVE_ZOOM`, default on all three)
  — or branch at runtime on `viewZoom != ZOOM` — so entity origins snap to the physical grid at
  every preset on PSP/Vita too. At 1× this changes PSP/Vita entity granularity from 2.25 px
  world-steps to 1 px physical steps (crisper/smoother, art texels unchanged; tests log float
  positions, so parity is unaffected); if PSP rejects the extra `DrawRectanglePro` calls in T5,
  the runtime branch keeps the old `floorf` path at 1× only.
- Level/camera clamps: `levelW - viewW` with `viewW = (VW*S)/viewZoom` — at k=2/3 view is
  320×181 < level 480×384, all presets clamp validly (guard the clamp upper bound with
  `fmaxf(0.0f, levelW - viewW)` for safety); dead-zone margins are view fractions
  (`CAM_MARGIN_*`) so the window scales; `camSmooth`/`camTarget` stay world coords and are not
  reset on zoom change (camera pans smoothly, clamped by `updateCamera`). Call the zoom update
  **before** `updateCamera` in the logic tick so view extents/clamps use the new zoom.
- **Camera centre and parallax with zoom:** `camTX/camTY` are the camera *centre* =
  snapped top-left + `(VW*S*0.5)/viewZoomRender`; a zoom change therefore shifts the centre
  (and `drawBackdropLayers`' `cam*viewZoom` parallax offset) by the half-view change — with the
  eased zoom the background drifts smoothly, verify no visible jump on settle at k=2/3 and k=2.
  `CAM_LOOKAHEAD_*` (world px/s) and `CAM_CATCHUP_MAX` (world px/s) are relative to a
  smaller/larger view as zoom changes (relative speed scales with k): verify feel/tune at the
  presets (e.g. scale them by `viewZoom/ZOOM` if needed).
- Lightmap stays screen-space (480×272 logical, unchanged); light radius
  `viewZoomRender/3.0` keeps world-space light falloff constant so torches look the same at
  every zoom (their on-screen radius shrinks/grows with the world, as expected).

### 4.2 Input: L/R shoulder

- `CaveInput` (`1865`) adds `zoomOutPressed`, `zoomInPressed` (edge) — or `zoomOutHeld/zoomInHeld`
  if hold-repeat is chosen. `readInput` maps
  `IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)` → `zoomOutPressed`,
  `...RIGHT_TRIGGER_1` → `zoomInPressed` (PSP/PlayOS mappings verified in §3; verify Vita).
- `readInputLatched` (sprint-006, `5793`) latches the two new edges alongside the existing four
  (the latch currently takes `jumpP/nextP/backP`; add `zoomOutP/zoomInP` or pass a small
  struct/mask) so 120 Hz render frames cannot drop a press.
- `updateGame` (or a small `updateZoom(dt, in)` called from it) applies the pressed edges:
  `zoomOutPressed` → `zoomPreset--` (clamp 0), `zoomInPressed` → `zoomPreset++` (clamp 3);
  log `ZOOM k=%.3f view=%.3f` when the target changes. Optional hold repeat (0.35 s) can be
  added behind the same fields; discrete press is the default (cleanest pixel grid).
- Title/menus ignore the new fields (`updateTitle` unchanged); `CAVE_TEST`/`TITLE_TEST` do not
  set them and `zoomPreset` is locked to 1 (baseline) when test macros/`FRAMES > 0` are
  compiled, so `CAVE_TEST` logs (`pos`, `l0` light radius at `viewZoom=ZOOM`) stay identical.
- **Test-only measurement override:** add a compile-time `CAVE_ZOOM_TEST_INDEX` (0..3, unset =
  1) that forces the initial `zoomPreset` in `CAVE_TEST`/`TITLE_TEST` builds, so PSP/Ally zoom
  presets can be measured with the scripted 600-frame arms (e.g.
  `-DCAVE_ZOOM_TEST_INDEX=0` for k=2/3, `=3` for k=2). Default/unset keeps the 1× parity arms;
  `l0=` radius scales with zoom, so compare a zoomed arm only against itself/builds with the
  same index.
- Reset: `startNewRun` sets `zoomPreset = 1` (and `viewZoom = viewZoomPrev = ZOOM`); zoom
  persists across levels within a run (`nextLevel`/`caveGenerate` keep it, camera re-inits via
  `camInit = 0`).
- **Virtual-pad caveat (Ally):** `playos-dev input button` passes a code string to devd; the
  old `0.3.49` devd names known are `SOUTH/WEST/EAST/NORTH/DPAD_*` — L1/R1 code names must be
  checked at T0 (or use the physical Ally pad, which `rcore_playos.c:841–842` maps to
  `GAMEPAD_BUTTON_LEFT/RIGHT_TRIGGER_1`).

### 4.3 Interpolation / pacing interaction (sprint-006)

- 60 Hz mode (PlayOS default) and tests: `viewZoomRender = viewZoom` (no interpolation). The
  legacy `updateCamera` tail calls `camera_apply_render` — with runtime zoom it must set
  `viewZoomRender = viewZoom` (or `camera_apply_render` takes the zoom) before snapping.
- 120 Hz mode (`interpMode`): `viewZoomPrev` snapshot in `render_prev_snapshot`, `viewZoomRender`
  in `render_prepare`. **Order in the render loop:** `render_prepare(alpha, …)` (which computes
  `viewZoomRender`) **before** `camera_apply_render(alpha)` (which must use `viewZoomRender`
  for both `q` and the centre half-view `(VW*S*0.5)/viewZoomRender`), then the draw calls
  (`drawWorld`, `drawBackdropLayers`, `buildFrameLights`, `makeCaveCam`) read the same
  `viewZoomRender`. The current loop calls `camera_apply_render(alpha)` then
  `render_prepare(alpha,1)` — swap them.
- Background/pause (`playos_bg`) and level transitions: reset `viewZoomPrev = viewZoom` to avoid
  a zoom/resnap streak; `!camInit` re-snapshot already exists. Reset `zoomPreset = 1` in
  `startNewRun` (and keep `viewZoomPrev = viewZoom = ZOOM` there).
- No new pacing/log-rate changes: `FRAME`/`STATS`/`COUNT` stay logic-60, `PRESENT` unchanged.

### 4.4 HUD / feedback / debug

- Log on change: `ZOOM k=1.333 view=3.000` (one line per preset change); optionally log the
  effective `viewZoomRender` at `FRAME` cadence? No — keep logs minimal.
- Optional (T4, park-able): tiny zoom indicator next to the HUD FPS (`×1.33`) using the existing
  hud text cache/font; if it risks layout/test parity, skip (log only).

## 5. Per-target constraints and budgets

| Target | Zoom behaviour | Constraint / budget |
|---|---|---|
| PSP-1000 222 MHz + Street | all four presets | **zoom-out increases visible tiles/fill** (~230 tiles → ~448 at 2/3×, more torches/lights/decor, backdrop covers the same screen area) — measure boot-free work and 60 fps gate at k=2/3 and k=2; if k=2/3 breaks the PSP GE gate, cap PSP zoom-out to a safe preset (`k ≥ 4/5` or min 1×) or exclude zoom-out for PSP, documented with numbers (fallback per preset) |
| PS Vita direct + `CAVE_VITA_POST` | all four presets | direct 960×544 (view_pixel_scale 2) → 1 px camera steps at all presets; `CAVE_VITA_POST` renders into 480×272 RT with `view_pixel_scale 1`, camera snap 1 RT px = 2 physical px (existing limitation); verify build (toolchain currently blocked) |
| ROG Ally / PlayOS | all four presets, 60 Hz default + 120 Hz opt-in | 60/120 fps unchanged at all presets; CPU/RSS within sprint-006 budgets; `CAVE_POST` pass unchanged; screenshots + texel probes at each preset |
| All | title/menus/HUD unchanged; tests locked to 1× | `CAVE_TEST`/`TITLE_TEST` logs byte-identical; PSP preprocessed 0 PlayOS tokens; 0 warnings |

Texel probes at rest: Ally art texel 4/6/8/12 px (and tile 72/108/144/216 px); Vita 2/3/4/6
and 36/54/72/108; PSP 1/1.5/2/3 and 18/27/36/54 (baseline 1.5 is the existing fractional case).
Camera step trace: 1 physical px per step at every preset.

## 6. Tasks (order T0 → T1 → T2 → T3 → T4 → T5 → T6 → T7 → T8)

| Task | Scope / anchors | Done when |
|---|---|---|
| T0 | Baseline on the 6402-line tree: re-grep §3 `ZOOM` sites; record `CAVE_TEST`/`TITLE_TEST` logs (desktop+Ally), 60/120 Hz perf, PSP/Vita build state; verify shoulder-button mapping on each target (`GAMEPAD_BUTTON_*_TRIGGER_1`; Vita via v2d if accessible) | baseline archived; anchors + mapping confirmed |
| T1 | **Runtime `viewZoom`**: replace `ZOOM` in camera/culling/lights/backdrop/makeCaveCam with `viewZoom`/`viewZoomRender` (incl. `4005–4006` debug log); keep `ZOOM 2.25f` as baseline + title `tkz`; enable the `snap_world_px` entity draw path on all targets for zoom (§4.1); at 1× tests parity and PSP 0 warnings | 1× build identical logs/tests; grep shows no `ZOOM` left in gameplay math except baseline constant/title; all builds 0 warnings |
| T2 | **Zoom state + presets + L/R input**: `viewZoom`, `viewZoomPrev`, `viewZoomRender`, `zoomPreset`, presets `{2/3,1,4/3,2}`, ease (~0.18 s) + exact settle; `CaveInput` L/R edges, `readInput`/`readInputLatched` mapping, `updateZoom` before `updateCamera`, log `ZOOM k=…`; reset in `startNewRun`; tests lock 1× + `CAVE_ZOOM_TEST_INDEX` override | L/R changes presets 0..3 on Ally; no effect in tests/title; 0 warnings |
| T3 | **Pixel-perfect + interpolation integration**: `viewZoomRender` computed in `render_prepare` before `camera_apply_render`; camera snap/entity snap/centre half-view/culling/lights/draw all use `viewZoomRender`; zoom in `render_prev_snapshot`/`render_prepare`; entity `snap_world_px` path on PSP/Vita too; background/level reset; verify camera/entity 1-px steps and texel sizes at each preset on Ally (+ PSP if available) | step trace 1 px at every preset; texel probes match §5 table; 120 Hz mode smooth; no streaks; parallax no jump at settle |
| T4 | **Feedback (optional)**: log on change (required); optional `×k` HUD indicator next to FPS (park-able if layout/test risk) | log present; indicator decision recorded |
| T5 | **Per-target verification**: Ally screenshots at all four presets (60/120 Hz; physical pad or verified virtual-pad L1/R1 code), 60 fps/CPU/RSS; PSP-1000 + Street GE/boot-free measurement at k=2/3 and k=2 via `CAVE_ZOOM_TEST_INDEX` builds (fallback cap if over budget; hardware required — record `blocked` if no console); Vita build if toolchain accessible (else `blocked`); verify `vita_compat` shoulder mapping | evidence archived; PSP budget met or fallback documented with numbers |
| T6 | **Parity/test/soak**: `CAVE_TEST`/`TITLE_TEST` fixed-seed logs identical desktop↔Ally (and PSP if run); 18k soak paused/ok; option arms build 0 warnings | parity unchanged; budgets met |
| T7 | **Single-source regression**: PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings + preprocessed 0 PlayOS tokens; `vita/` untouched (or only CMake option) ; PlayOS device/desktop/120/post-off arms 0 warnings | guard matrix verified |
| T8 | **Docs & evidence**: update memory-map (camera zoom runtime, presets/table, anchors, PSP cap if any), index signals/routing, this sprint result; archive screenshots/probes/logs; `mkdocs build --strict` | docs match code; strict docs build passes |

**Implementation status (2026-12-27, §12):** T0 done; T1 done; T2 done; T3 done with visual +
log/culling evidence (formal per-preset texel/step probes not instrumented — see §12.3); T4 log
done, HUD indicator skipped; T5 Ally done (screenshots at 4 presets + 60/120 Hz logs), PSP
hardware `blocked` (build-only, so the PSP zoom-out GE budget is unmeasured and no cap applied),
Vita `blocked`; T6 parity verified on desktop (1×) and Ally zoom arms (`CAVE_ZOOM_TEST_INDEX`
0/3), 18k soak not rerun; T7 done (PSP 6 arms 0 warnings and 0 PlayOS tokens; PlayOS arms 0
warnings; `vita/` only CMake option, build blocked); T8 done.

## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
ALLY=192.168.0.115
P="python3 /home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py --host $ALLY"

# PlayOS builds (60 Hz default, 120 Hz opt-in, post-off arm)
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-post0 -DCAVE_POST=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . build-playos-desktop
# interactive Ally test: launch, press R/L (virtual pad buttons: shoulder codes per playos-dev
# `input button` gamepad map or physical pad), screenshot at k=2/3,1,4/3,2, read ZOOM logs
$P games launch com.playos.sample-jungle-cave
$P logs game:com.playos.sample-jungle-cave --lines 200
$P shot --out /tmp/jc-zoom.png

# Scripted arms (unchanged; zoom locked 1x)
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-capture -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-title   -DTITLE_TEST=ON -DCAVE_FRAMES=150

# PSP builds + preprocess token check
export PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=200 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"
# psp-gcc -E ... main.c | grep -c 'CAVE_PLAYOS\|playos_\|cave_playos_' == 0

# Vita (blocked if /home/psvita permission-denied)
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR && cmake --build build-vita

mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

## 8. Risks and traps

- **Title `tkz` must stay base `ZOOM`** (`5276`): the title screen is screen-space and
  compensates its backdrop drift with `3/ZOOM`; never feed the gameplay `viewZoom` there.
- **Snap grid uses the render zoom**: `camera_apply_render` and `snap_world_px` must use
  `viewZoomRender` (interpolated in 120 Hz mode), not the logic `viewZoom`, or the 1-px grid
  drifts by a frame; entity snap and camera snap must use the same `q`.
- **Culling and lights must use the same zoom as the camera**: `drawWorld` half-extents
  (`3868–3869`), `buildFrameLights` screen positions/radius (`4314–4316`), `drawBackdropLayers`
  (`3825`), `makeCaveCam` (`3333–3360`) and the CAVE_TEST `CAVE FIRE` log (`4005–4006`) all
  switch together; a missed site causes mis-culled tiles or misplaced lights only at non-1×
  zoom. Torches themselves are drawn through the Camera2D matrix (no explicit `*ZOOM`).
- **Entity snapping at zoomed presets on PSP/Vita**: the physical-pixel entity draw path is
  `#if CAVE_INTERP` today; with `CAVE_INTERP=0` (PSP/Vita default) entities are floored to whole
  world units (`floorf`) — at k=2/3 that is 1.5 px PSP steps, at k=2 4.5 px — so zoomed entity
  motion would not be 1-px. Enable `snap_world_px` entity draws for zoom on all targets (§4.1);
  keep a runtime fallback to `floorf` at 1× only if PSP pushes back in T5.
- **Render order**: `viewZoomRender` must be set before `camera_apply_render` (the current loop
  calls `camera_apply_render` first); `camera_apply_render` uses `viewZoomRender` for `q` and
  for the centre offset half-view; `updateCamera`'s trailing snap in legacy/60 Hz mode sets
  `viewZoomRender = viewZoom` first.
- **Zoom changes the camera centre and parallax**: `camTX` includes `(VW*S*0.5)/viewZoom`, so a
  zoom change shifts the centre and `cam*viewZoom` parallax (eased → smooth); verify no jump on
  settle; `CAM_LOOKAHEAD_*`/`CAM_CATCHUP_MAX` are world px/s relative to a view that scales
  with k — tune if needed.
- **PSP GE gate at zoom-out**: more visible tiles/objects/backdrop pixels at 2/3×; measure
  boot-free work and 60 fps on PSP-1000 222 MHz + Street; cap PSP zoom-out (or drop that preset
  for PSP) if over budget — document the measured numbers.
- **Fractional texels during ease**: keep the easing short and settle exactly on the preset;
  if shimmer is visible, make zoom changes instant (snap on the next camera step) or quantise
  zoom in steps — decide in T2 with a probe.
- **Tests/parity**: zoom is locked to 1× in `CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0`; the
  `CAVE_TEST` `l0=` light radius uses `viewZoom` → verify identical at 1×; shoulder edges in
  `readInput` do not affect scripted `testInput`. Use the compile-time `CAVE_ZOOM_TEST_INDEX`
  override only for measurement builds (it scales `l0` / light radius with the preset).
- **Input testing on the Ally**: physical pad L1/R1 works through `rcore_playos.c:841–842`;
  virtual-pad `playos-dev input button` code names for L1/R1 must be confirmed on devd (old
  `0.3.49` docs only show `SOUTH/WEST/EAST/NORTH/DPAD_*`).
- **Vita `CAVE_VITA_POST`**: world camera zoom lives inside the 480×272 RT (snap 1 RT px = 2
  physical px); direct path gets 1-px steps. Vita toolchain currently blocked → record.
- **Level clamps**: at k=2/3 view is 320×181 (< 480×384) so `levelW-viewW` stays positive; keep
  the `camSmooth`/`camTarget` clamp order in `updateCamera` and re-run `camera_apply_render`.
- **Input latching at 120 Hz** (sprint-006): add the two shoulder edges to the latch or presses
  are dropped on intermediate render frames; also cover title→play reset.
- **Save/persistence**: zoom is runtime-only; do not write it to `intothecaves.sav` (the save is
  2 ints, test parity/save roundtrip; persisted setting parked).
- **Concurrent owner edits**: re-grep anchors at T0; preserve sprint-003/004/005/006 work.

## 9. Acceptance criteria

- [x] T0 baseline/anchors/shoulder mappings recorded (PSP `rcore_psp.c:783`, PlayOS
      `rcore_playos.c:841–842`, virtual-pad `TL`/`TR` names confirmed in devd; Vita mapping
      unverified — toolchain blocked).
- [x] T1 runtime `viewZoom` refactor: 1× builds identical logs/tests, 0 warnings, no stray `ZOOM`
      in gameplay math except `ZOOM 2.25f`, title `tkz` (`main.c:5355`) and title
      `drawBackdropLayers` (`zoomForLayer` keeps base `ZOOM` when `driftScale > 0`).
- [x] T2 L/R changes zoom presets `2/3, 1, 4/3, 2` in gameplay on Ally (physical pad and
      virtual-pad `TL`/`TR`); PSP build-only (hardware blocked); Vita `blocked`; tests/title
      unaffected; `ZOOM preset=%d k=%.3f view=%.3f` logs.
- [ ] T3 pixel-perfect: camera/entity snap uses `viewZoomRender` on all targets and 120 Hz zoom
      interpolation works (`PRESENT fps=120 logic=60 dropped=0`); **formal 1-px step trace and
      per-preset texel probes were not instrumented** (visual screenshots at 4 presets + `l0`
      culling scaling 103/154/308; see §12.3).
- [x] T4 log present; HUD `×k` indicator skipped (log only — decision recorded in §12.3).
- [~] T5 per-target evidence: Ally screenshots at 4 presets + 60/120 Hz logs done; PSP
      GE/boot-free numbers at 2/3× and 2× `blocked` (no console; unmeasured, no cap applied);
      Vita `blocked`.
- [~] T6 parity: desktop `CAVE_TEST` 1× identical (`l0=154/133,55`, 16.673 ms / 59.98 fps);
      Ally `CAVE_ZOOM_TEST_INDEX` 0/3 arms match expected scaling (103/308, 59.98/59.99 fps);
      18k soak not rerun; Ally 1× `CAVE_TEST` parity not re-run after zoom.
- [x] T7 single-source regression: PSP 6 arms 0 warnings/0 PlayOS tokens; `vita/` only CMake
      options (build `blocked`); PlayOS option arms 0 warnings.
- [x] T8 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / out of scope

- Persisted zoom setting / OPTIONS menu entry (touches menu layout + `TITLE_TEST` + save path).
- Continuous analog zoom (free zoom value) — presets only for a clean pixel grid.
- Zooming the title/credits/menus or the HUD layout.
- Zoom-dependent gameplay (e.g. view radius affecting scoring/AI) — purely a camera experiment.

## 11. Readiness review (2026-12-27)

Verified against the 6402-line tree (`main.c` sha256 `18c46694…`, HEAD `3afb13b2d` + sprint-006
implementation in the working tree). Corrections applied in this revision:

- **Anchors corrected/expanded:** `makeCaveCam` def `3333` (`3343` Vita post RT, `3350` Vita
  direct `ZOOM*2`, `3354` PlayOS, `3358` PSP); `snap_world_px` def `3457` / `q` `3459`;
  `drawBackdropLayers` def `3812` / `ox` `3825`; `drawWorld` def `3863` / culling `3868–3869`;
  `buildFrameLights` def `4280` / `4314–4316`; `drawTitleScreen` def `5270` / `tkz` `5276`;
  `readInput` `5771`, `readInputLatched` `5793`; `interpMode` `6175–6180`; `CaveInput` `1865`;
  `camera_apply_render` `3243` (`q` `3249`), `updateCamera` `3260` (`3262–3263`),
  `view_pixel_scale` `3212`, `render_prev_snapshot` `3388`, `render_prepare` `3410`.
- **`4005–4006` is not a draw site**: it is the `#if CAVE_TEST` `CAVE FIRE` debug log; torches
  draw through the Camera2D matrix. The `ZOOM` grep list is otherwise complete (only the
  listed gameplay sites, the title `tkz`, and comments).
- **Art density confirmed at 1.5 logical px per art texel for all art**: rock fill 18×18 art →
  12×12 world, edge 24×24 → 16×16, hero 18×24 → 12×16, chick 12×12 → 8×8, potion 9×15 → 6×10.
  The `k ∈ {2/3, 1, 4/3, 2}` preset table therefore keeps integer art texels on all targets.
- **Entity snap gap found and specified (§4.1):** sprint-006's `snap_world_px` entity draws are
  under `#if CAVE_INTERP` (PlayOS only); PSP/Vita `CAVE_INTERP=0` floor entity origins to whole
  world units, which at k=2/3 (1.5 px PSP) / k=2 (4.5 px) is coarser than the 1-px camera.
  The sprint now compiles the entity snap path whenever zoom is compiled (baseline 1× entity
  granularity becomes 1 px on PSP/Vita; runtime `floorf` fallback allowed if PSP T5 rejects).
- **Render-order correction (§4.3):** the current loop calls `camera_apply_render(alpha)` before
  `render_prepare(alpha, 1)`; with zoom the render snapshot (`viewZoomRender`) must be computed
  first, and `camera_apply_render` must use `viewZoomRender` for both the snap grid `q` and the
  centre half-view `(VW*S*0.5)/viewZoomRender`; `updateCamera`'s trailing snap sets
  `viewZoomRender = viewZoom` for the non-interpolated path.
- **Camera centre / parallax / tuning notes:** `camTX` includes the half-view, so zoom changes
  shift the centre and `cam*viewZoom` parallax (eased); `CAM_LOOKAHEAD_*` / `CAM_CATCHUP_MAX`
  are world px/s relative to a view that scales with k — verify/tune; call `updateZoom` before
  `updateCamera`; guard the level clamp upper bound with `fmaxf(0, levelW - viewW)`.
- **Measurement hook added:** compile-time `CAVE_ZOOM_TEST_INDEX` (0..3, unset = 1) to force the
  start preset in `CAVE_TEST`/`TITLE_TEST` builds for PSP/Ally budget measurement at k=2/3 and
  k=2 while the default parity arms stay at 1× (`l0=` radius scales with zoom — only compare
  same-index builds).
- **Input testing:** PSP (`rcore_psp.c:783`) and PlayOS (`rcore_playos.c:841–842`) shoulder
  maps verified; Vita `vita_compat` mapping to confirm on target (toolchain blocked); old devd
  virtual-pad L1/R1 code names unverified — use the physical Ally pad or confirm the devd names
  at T0.
- **Decisions kept:** discrete presets `{2/3, 1, 4/3, 2}` with short ease + exact settle;
  gameplay-only zoom; runtime-only (no save); tests locked to 1×; PSP zoom-out gated by T5 GE
  measurement; optional `CAVE_ZOOM` gate and HUD indicator (T4); PSP hardware measurement is
  required for T5 (record `blocked` if no console/access).

## 12. Implementation result (2026-12-27)

Implemented in the working tree on `main.c` **6510 lines**, sha256 `566c69dc…`
(`566c69dcf41b420d`), on top of `3afb13b2d`; same directory, single `main.c`, all three build
systems. Uncommitted at the time of writing (sprint-006 implementation + this sprint share the
working tree).

### 12.1 Code

- **Zoom state** (`main.c:222–246`): `CAVE_ZOOM` (default 1), `CAVE_ZOOM_TEST_INDEX` (default 1),
  `CAVE_ZOOM_NUM_PRESETS 4`, `ZOOM_PRESETS = { 2/3, 1, 4/3, 2 }`, `zoomPreset`,
  `ZOOM_EASE_RATE 12.0f`; `viewZoom` (logic, world→logical px) and `viewZoomRender` (draw zoom
  this frame) next to the baseline `ZOOM 2.25f` (`main.c:235`).
- **Input / state**: `CaveInput` adds `zoomOutPressed`, `zoomInPressed` (`1882`); `readInput`
  (`5864–5865`) maps `GAMEPAD_BUTTON_LEFT_TRIGGER_1` / `RIGHT_TRIGGER_1`; `readInputLatched`
  (`5876`, params `zoomOutP/zoomInP`) latches both edges in 120 Hz mode (`pendingZoomOut/In`
  `6278`, `6306`, `6342–6343`, `6374–6377`, guarded `CAVE_ZOOM`). `updateZoom` (`3399`, fwd-decl
  `2984`, called from `updateGame` at `3201` **before** `updateCamera`) steps `zoomPreset`
  clamped 0..3, eases with `1-expf(-12*dt)` toward `ZOOM*ZOOM_PRESETS[i]` and snaps `< 0.001`;
  logs `ZOOM preset=%d k=%.3f view=%.3f` on preset change. Under
  `(FRAMES > 0) || CAVE_TEST || TITLE_TEST` zoom is locked to `CAVE_ZOOM_TEST_INDEX`.
- **Camera / draw**: `camera_apply_render` (`3271`) uses `z = viewZoomRender` for half-view and
  snap grid `q = z*view_pixel_scale()`; `updateCamera` tail sets `viewZoomRender = viewZoom` and
  re-snaps (`3362–3363`); `makeCaveCam` (`3366`) uses `viewZoomRender` for Vita post, Vita direct
  (`*2`), PlayOS `cave_playos_world_camera` and PSP; `snap_world_px` (`3535`) uses
  `viewZoomRender` and the entity draw path is compiled under `#if CAVE_INTERP || CAVE_ZOOM`
  (player/bullets/fx/muzzle `4209`, `4226`, `4275`); `drawBackdropLayers` (`3890`) uses
  `zoomForLayer = (driftScale > 0) ? ZOOM : viewZoomRender` so the title keeps base `ZOOM`;
  `drawWorld` culling (`3947–3948`) and the `CAVE_TEST` `CAVE FIRE` log (`4084–4085`) use
  `viewZoomRender`; `buildFrameLights` (`4359`) screen pos/radius (`4393–4395`) uses
  `viewZoomRender` and `(viewZoomRender/3.0f)`; title `tkz = 3.0f/ZOOM` (`5355`) unchanged.
- **Interpolation**: `CavePrevState.viewZoom` snapshot (`3459`), `render_prepare` (`3480`)
  computes `viewZoomRender = lerpOk ? lerp(rprev.viewZoom, viewZoom, a) : viewZoom`; loop calls
  `render_prepare` before `camera_apply_render` (`6428–6441`).
- **Reset**: `startNewRun` (`2959`, zoom block `2971–2977`) resets preset to 1 (or
  `CAVE_ZOOM_TEST_INDEX`) with `viewZoom = viewZoomRender = ZOOM*preset`; zoom persists across
  levels within a run; main init clamps the test index (`6253–6257`).
- **Build options**: root `CMakeLists.txt` `option(CAVE_ZOOM … ON)` and string
  `CAVE_ZOOM_TEST_INDEX` (0..3 validated, defined only when set); `Makefile` `CAVE_ZOOM ?= 1`
  and `ZTEST` (0..3); `vita/CMakeLists.txt` `CAVE_ZOOM` ON and `CAVE_ZOOM_TEST_INDEX`.

### 12.2 Verification

All builds 0 warnings / 0 errors:

| Arm | Result |
|---|---|
| PlayOS device default (60 Hz, `CAVE_INTERP=ON`, zoom ON) | binary `d8efb34d…`; installed; `PACING target=60 vsync=1 mode=logic60`; `FRAME n fps 60` |
| PlayOS desktop default | 0 warnings |
| PlayOS `CAVE_ZOOM=OFF` | 0 warnings |
| PlayOS `CAVE_INTERP=OFF` (+ zoom) | 0 warnings; `PACING target=60 mode=logic60`; `ZOOM preset=0 k=0.667 view=1.500` |
| PlayOS `CAVE_PLAYOS_REFRESH=120` (+ zoom) | 0 warnings; `PRESENT fps=120 logic=60 dropped=0`; `ZOOM preset=3 k=2.000 view=4.500` |
| PlayOS `CAVE_TEST` 600 fixed seed | 0 warnings; desktop `score=450`, frame 599 `pos=(208.2,168.0) l0=154/133,55 score=800`, `STATS 16.673 ms / 59.98 fps`, `DONE frames 600` |
| Ally `CAVE_TEST` `CAVE_ZOOM_TEST_INDEX=0` (k=0.667) | `l0=103/133,55`, `STATS 16.673 ms / 59.98 fps`, `DONE frames 600` |
| Ally `CAVE_TEST` `CAVE_ZOOM_TEST_INDEX=3` (k=2.0) | `l0=308/133,55`, `STATS 16.670 ms / 59.99 fps`, `DONE frames 600` |
| PSP default / `CAVE_TEST` / `TITLE_TEST` / `CAVE_ZOOM=0` / `ZTEST=0` / `ZTEST=3` | 0 warnings; EBOOT.PBP built; preprocessed `main.c` 0 `playos` tokens |
| PS Vita | `blocked` (`/home/psvita` permission denied) |

- **Ally interactive**: physical pad L/R produced `ZOOM preset=0 k=0.667 view=1.500`; virtual-pad
  `TL`/`TR` (devd gamepad names) stepped presets `2 → 1 → 0` (`ZOOM preset=2 k=1.333 view=3.000`,
  `preset=1 k=1.000 view=2.250`, `preset=0 k=0.667 view=1.500`). Screenshots at all four presets
  (`z-066x.png`, `z-1x.png`, `z-133x.png`, `z-2x.png`), `CAVE_INTERP=OFF` at k=2/3
  (`z-interp0-066.png`), title (`z-final-title.png`) archived in
  `/home/nikmes/playos-evidence/jungle-cave-playos/screenshots/`; zoom visually correct at all
  presets, HUD/title unchanged, culling correct (no missing tiles at k=2/3). `l0` light radius
  scales exactly with `viewZoomRender` (`154*2/3≈103`, `154*2=308`).
- **PSP hardware measurement `blocked`** (no console connected: `client: none`), so the PSP
  zoom-out GE/60 fps budget at k=2/3 and k=2 is unmeasured and **no PSP preset cap was applied**.
  PSP `CAVE_INTERP=0` default now compiles the `snap_world_px` entity path (1 px entity steps at
  1× too, per §4.1) — verified build-only.
- **Vita `blocked`**: `vita/CMakeLists.txt` gained `CAVE_ZOOM` (ON) and `CAVE_ZOOM_TEST_INDEX`;
  `vita_compat` shoulder mapping and the direct/post zoom arms are unverified.
- Device left at title on the final default 60 Hz build (`d8efb34d…`), xpad rebound, virtual pad
  destroyed.

### 12.3 Deviations / parked

- **HUD `×k` indicator skipped** (T4): log line only; keeps HUD layout and test parity untouched.
- **Formal step/texel probes not instrumented** (T3): verification used screenshots at the four
  presets, exact `l0` scaling (`103/154/308`) and the shared sprint-006 snap math
  (`q = viewZoomRender*view_pixel_scale()`); no per-preset pixel-step or texel-size probe script
  was written. 120 Hz zoom interpolation was exercised via the `PRESENT`/`ZOOM` logs, not a
  frame-pair diff.
- **18k soak not rerun**; Ally 1× `CAVE_TEST` parity was not re-run after zoom (desktop 1× parity
  verified; Ally `CAVE_ZOOM_TEST_INDEX` 0/3 arms verified; sprint-006 device 1× baseline
  unchanged).
- **`CAVE_ZOOM_TEST_INDEX`** added as a measurement hook (not in the original plan text, added at
  readiness review §11).
- **Entity snap on PSP/Vita** now active whenever `CAVE_ZOOM` is compiled (default on), changing
  `CAVE_INTERP=0` entity origins from `floorf` world units to 1 physical px; accepted per §4.1,
  not yet measured on PSP hardware.
- **PSP zoom-out cap** not applied; deferred until hardware GE measurement.
- **Zoom persistence**: reset to baseline preset 1 on `startNewRun`; kept across levels within a
  run; no save/OPTIONS entry (parked).
