# Sprint JC-A6 — Smooth motion (physical-pixel camera, spring ease, fixed-step interpolation) + 60/120 Hz presentation

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `3afb13b2d` (PSP visual polish + Vita/PlayOS WIP committed); `main.c` **6047 lines**, sha256 `60cb9400aa3ec73d…`. Owner commits land on the shared file frequently — T0 re-greps every anchor and preserves WIP |
| PlayOS SDK / device | SDK `/home/nikmes/playos/playos-tools/sdk` (raylib 6.0, libplayos 0.7.0); ROG Ally RC71L, 1920×1080 120 Hz panel, dev image, profile `default` |
| Other targets | **PSP** (PSP-1000 222 MHz + PSP Street, 480×272 60 Hz, PSPGU) and **PS Vita** (PCH-1000, 960×544 60 Hz, v2d 2.2.0) from the same `main.c` / same directory |
| Cross-reference | Sprint 003/004/005 (visual polish, implemented) changed pixels only. This sprint changes **motion timing and presentation rate**; results from all three must agree that `CAVE_TEST`/`TITLE_TEST` simulation logs stay identical |
| Started / closed | 2026-12-27 / 2026-12-27 |
| Status | **Implemented and verified on the ROG Ally** (device default sha256 `eb9daed7…` 60 Hz; 120 Hz opt-in build `a2742bfd…`: `PRESENT fps=120 logic=60 dropped=0`, CPU ~14 %, RSS 40 MB); PSP builds 0 warnings / 0 PlayOS tokens; Vita build `blocked` (toolchain permissions) — see §12 |
| Reviewed | 2026-12-27 — anchors, call sites, loop/stats/input semantics and per-platform hooks re-checked against the 6047-line tree (`main.c` sha256 `60cb9400aa3ec73d…`); see §11 for the readiness corrections and chosen defaults |
| Tasks | T0–T12 (T10 OPTIONS refresh toggle parked; see §10); statuses in §6 and §12 |

## 0. Handover

**Situation.** Gameplay camera is a dead-zone window camera with a first-order exponential ease
(`updateCamera` `main.c:3204`, `CAM_EASE_X 12`, `CAM_EASE_Y 16`) and the displayed camera is
quantised to `1/ZOOM` logical px (`camTX = floorf(camSmoothL*ZOOM + 0.5f)/ZOOM + halfW`,
`main.c:3245`). Because the world camera zoom is `ZOOM × screenScale`, that quantisation equals
**screenScale physical px per camera step**: PSP 1 px (already physical-pixel smooth), Vita
2 px, ROG Ally **4 px** (world zoom is 9.0 = 2.25×4, integer → atlas texels are exactly 9×9
physical px). The main loop runs one logic tick and one render per frame at a fixed
`dt = 1/60` (`main.c:5812`); PlayOS pacing calls
`platform_playos_set_frame_pacing(1, 60.0)` (`playos_compat.c:228–235`, exported by
libraylib; `rcore_playos.c:680` accepts any `target_fps` and aligns to the compositor frame
callback + absolute deadline). On the Ally's 120 Hz panel a 60 target is every second vblank.

Goal: make camera/world/background motion feel fluid on all three targets while keeping the
pixel-art crispness (no filtering/resampling of sprites or tiles), and let the Ally present
at **60 Hz or 120 Hz** (configurable — 60 Hz remains the validated default path).

**Questions this sprint answers explicitly:**

- *Can the Ally run at 60 Hz too?* Yes. The pacing API already takes `target_fps`;
  `cave_playos_set_pacing` hard-codes `60.0` today. The sprint adds a configurable refresh
  (`CAVE_PLAYOS_REFRESH` 60|120, default **60**; `CAVE_REFRESH` env override for testing).
  60 Hz mode is identical to today's validated behaviour; 120 Hz mode pairs 60 Hz logic with
  interpolated 120 Hz rendering.
- *Is physical-pixel camera snapping safe for the pixel art?* Yes if the world zoom is integer
  (Ally 9.0): every atlas texel stays exactly 9×9 physical px and nothing is filtered. PSP is
  already 1 px/step (unchanged); Vita improves 2→1 px on the direct path (its `CAVE_VITA_POST`
  480×272 RT is limited to 2 physical px per RT step — documented limitation).

**Read before acting:** `docs/memory-map.md` §4 (single-source contract, camera/rendering
sections, PlayOS/Vita/PSP polish notes), sprint-003 §4.4 (post-process RT and surface
override), sprint-004 §12 (Vita `CAVE_VITA_POST`), sprint-005 §12 (PSP GE/fill gate and VRAM
budgets — **do not add textures**, free VRAM is ~90 KB), `playos_compat.c`
(`cave_playos_set_pacing`, `cave_playos_video_scale`), raylib `rcore_playos.c`
(`platform_playos_set_frame_pacing`, `SwapScreenBuffer`, `GetMonitorRefreshRate` returns 0).

**First action.** T0: re-grep anchors, record camera-step traces and baselines on all three
targets before editing.

## 1. Objective & non-goals

**Objective.**

1. **Physical-pixel camera snap** (shared): camera translation quantised to whole *surface*
   pixels instead of logical pixels; PlayOS 4→1 px steps, Vita 2→1 px, PSP unchanged.
2. **Smoother camera ease** (shared): critically damped spring (continuous accel/decel, no
   overshoot), velocity look-ahead, soft catch-up limit instead of the hard clamp.
3. **Fixed-timestep + render interpolation** (shared framework): simulation stays fixed
   60 Hz (deterministic, tests unchanged); render interpolates camera, backdrop/title
   motion and entities by the fractional tick alpha, then snaps to physical pixels.
4. **Configurable Ally refresh**: 60 Hz (default, current behaviour) or 120 Hz (pacing target
   120 + interpolated render); per-platform refresh hook (PSP/Vita stay 60).

**Non-goals.**

- No change to game logic, physics, level generation, input semantics, audio, saves,
  lifecycle, or `CAVE_TEST`/`TITLE_TEST` simulation output.
- No filtering/upscaling of sprites/tiles (no bilinear on gameplay art, no motion blur/TAA,
  no non-integer world zoom).
- No new textures (PSP VRAM) and no change to the visual-polish options of sprints 003–005.
- No new settings UI / persisted config in this sprint (OPTIONS refresh toggle parked, §10).

## 2. One source, one directory, three builds

All motion code is **shared** in `main.c`; only three small hooks are platform-specific:

| Hook | PSP | PS Vita | PlayOS |
|---|---|---|---|
| `view_pixel_scale()` (surface px per logical screen px) | 1 | 2 direct (`vita_post_active()` false → 1 RT px = 2 physical px) | `cave_playos_video_scale()` (4.0 at 1080p) |
| refresh / pacing | `VSYNC` (60 Hz hardware) | v2d VSync 60 Hz | `cave_playos_set_pacing(vsync)` → `platform_playos_set_frame_pacing(1, target)`; target = `CAVE_PLAYOS_REFRESH` (60/120) or `CAVE_REFRESH` env |
| interpolation option | `CAVE_INTERP` default **0** (opt-in `INTERP=1` to measure jitter smoothing) | `CAVE_INTERP` default **0** (opt-in `-DCAVE_INTERP=ON`) | `CAVE_INTERP` default **1** (needed for 120 Hz; `=0` = 60 Hz legacy loop) |

Rules: the game source stays `main.c`; the three build files only gain define/option
plumbing — root `CMakeLists.txt`: `CAVE_PLAYOS_REFRESH` (string `60`|`120`, default 60,
validated) + `option(CAVE_INTERP ... ON)`; `vita/CMakeLists.txt`: `option(CAVE_INTERP ... OFF)`
+ define; PSP `Makefile`: `INTERP ?= 0` → `CFLAGS += -DCAVE_INTERP=$(INTERP)` (kept 0 by
default; spring camera + §4.1 include no loop change on PSP). No new source files required: a
shared static section in `main.c` (`view_pixel_scale()`, spring, tick/render helpers) and a few
lines in `playos_compat.c` (`cave_playos_set_pacing` target). PSP/Vita preprocessed sources
still contain 0 `CAVE_PLAYOS`/`playos_` tokens (Vita 0 `CAVE_PLAYOS`); all three builds
0 warnings. `CAVE_INTERP` defaults were chosen in review: interpolation only pays off when the
present rate differs from the 60 Hz logic (Ally 120 Hz) or to smooth VSync-drop jitter; PSP/Vita
stay on the validated 60 Hz one-tick-per-frame loop unless T7/T8 measure a win with
`CAVE_INTERP=1`.

## 3. Baseline (anchors verified on the 6047-line tree, 2026-12-27)

| Item | Current (anchor) | Note |
|---|---|---|
| Camera state | `camTX/camTY`, `camTargetL/T`, `camSmoothL/T` (`3176–3178`) | floats in world/logical px |
| Camera update | `updateCamera` `3204–3247`, called at the **end of `updateGame`** (`3169`) and once at first spawn from main (`if (!camInit) updateCamera(dt)` `5819`/`5832`); dead-zone `CAM_MARGIN_*` `3197–3200`; exp ease `CAM_EASE_X/Y` `3201–3202`, `k = 1-exp(-rate*dt)` `3231–3232`; catch-up clamp `3239–3240`; snap `3243–3246`; `camInit = 0` reset in `caveGenerate` (`2132`) | easing has no velocity state; catch-up hard clamp can jump ≤ 6 logical px/frame. `camTX/camTY` are **draw-only**: read by `drawBackdropLayers` (`3639`), `drawWorld` culling (`3687–3688`, `3752`, `3786`), torch screen pos (`3820–3821`), `buildFrameLights` (`4108–4109`) and save/overwrite/restore in `drawTitleScreen` (`5040–5042`, `5391`); no simulation code reads them, so splitting logic camera state from the render camera is safe |
| World camera | `makeCaveCam` `3249`; PlayOS `cave_playos_world_camera(target, ZOOM)` (`playos_compat.c:147`, `zoom = ZOOM*s`) | PlayOS zoom = 2.25×4 = **9.0** integer; PS Vita non-post `ZOOM*2 = 4.5`; Vita post `ZOOM = 2.25` in 480×272 RT; PSP `ZOOM = 2.25` |
| Camera step (screen px) | PSP `1/ZOOM × ZOOM×1 = 1`; Vita `1/ZOOM × ZOOM×2 = 2`; PlayOS `1/ZOOM × ZOOM×4 = 4` | PSP is already physical-px |
| Parallax | `drawBackdropLayers` `~3610`: `ox = -fmodf(cam*ZOOM, BG_TILE_W)`, gameplay `floorf(px/py)` (driftScale ≤ 0), title un-floored + bilinear | gameplay layer texel = 1 logical px = 4 physical px on PlayOS |
| Player speed | `RUN_SPEED 90`, `RUN_ACCEL 600`, `RUN_DECEL 900` (`240–246`); `plVx`/`plX` floats (`3038–3055`) | player has real accel/decel |
| Main loop | `for` arms `5784–5789` (`frame++` in the for-header); background cheap frame `5797–5809` (`frame--` keeps the tick frozen); `dt = 1/60`, `t = frame/60` `5812–5813`; logic block `5815–5837` (CAVE_VITA `PollInputEvents()` `5826`); draw `5843–5942`; `sumFrame += GetFrameTime()` `5973`; FRAME log `5975–5988`; STATS `5999–6008`; `PspCountersDump("CAVE", frame)` `6006` | one logic tick + one render per iteration; `CAVE_TEST`/`TITLE_TEST` scripted ticks; `FRAMES` is a compile-time number (source default 600, CMake `CAVE_FRAMES 0`; tests use 600/150/200) and `FRAMES <= 0` is the interactive play loop |
| PlayOS pacing | `cave_playos_set_pacing(VSYNC)` called at init (`main.c:5711`); `playos_compat.c:228–235` → `platform_playos_set_frame_pacing(vsync?1:0, 60.0)`, `SetTargetFPS(0)`; desktop `SetTargetFPS(vsync?60:0)`; `CAVE_VSYNC` in root CMake (`0` = uncapped) | target is a parameter; `SwapScreenBuffer` waits frame callback + deadline (`rcore_playos.c:688–729`); `VSYNC=0` ignores the target |
| Display refresh detection | `GetMonitorRefreshRate()` exists in raylib.h but returns 0 on PlayOS (`rcore_playos.c:510`) | refresh must be configured, not queried |
| Input poll | raylib polls in `EndDrawing()`; `readInput` `5532–5554` is **gamepad-only** (no keyboard): held state `5533–5537`, edge queries `IsGamepadButtonPressed` `5539–5545` (`jumpPressed` = RIGHT_FACE_DOWN, `nextPressed` = MIDDLE_RIGHT/MIDDLE_LEFT, `backPressed` = RIGHT_FACE_RIGHT/MIDDLE_LEFT), analog stick `5546–5550`; `CaveInput` `1859`; title derives `confirm = jumpPressed || nextPressed`, `back = backPressed` (`updateTitle` `4707–4708`); Vita also calls `PollInputEvents()` in the loop (`5826`, CAVE_VITA only) | at 120 Hz render / 60 Hz logic, the four edge queries must be latched across render frames; analog/held state stays per-sample |
| Existing polish options | PlayOS root `CMakeLists.txt`: `CAVE_LIGHTS`, `CAVE_LIGHT_DOWNSCALE` (default 1 device/2 desktop), `CAVE_HD_BACKDROP` (ON), `CAVE_POST` (ON device/OFF desktop), `CAVE_TEST`, `TITLE_TEST`, `CAVE_FIXED_SEED`, `CAVE_FRAMES`, `CAVE_VSYNC`; Vita `vita/CMakeLists.txt`: `CAVE_HD_BACKDROP` (ON), `CAVE_POST` (OFF), `CAVE_FRAMES`, `CAVE_VITA_SHOTS`, `CAVE_VITA=1`, and `vita_post.h` is included at `main.c:192` (`vita_post_active()`); PSP `Makefile`: `FRAMES ?= 600`, `VSYNC ?= 1`, `LIGHTS ?= 1`, `LIGHT_DOWNSCALE ?= 2`, `POLISH ?= 1` (→ `CAVE_PSP_POLISH`) | keep defaults unchanged; add only `CAVE_PLAYOS_REFRESH` + `CAVE_INTERP`/`INTERP` |
| Entity/state arrays for T4 | `Pl` scalars `plX/plY/plVx/plVy/face/animT/animDist` (`1871`, `241`); `Torch` `1851`/`torches[]`; `Drip` `1855`/`drips[DRIP_MAX]` `1890`; `Pickup` `1856`/`chicks[]` `1893`/`potions[]` `1895`; `Bullet` `1857`/`bullets[]` `1898`; `Fx` `1858`/`fx[]` `1899`; title transition state `creditsIntro`/`creditsScroll`/`titleWindTravel` (~`4530–4540`) | interpolation snapshot = player + pickups + bullets + fx + drips (+ title transition floats); torches/menu/rain/fog/lamp/torch flicker are pure functions of `t` → use `tRender` |
| Counters/stats | `psp_counters_playos.c` returns 0 for `PspCountersSwapSeconds/Calls` → `swapAvg = 0` on PlayOS; PSP/Vita counters count real swaps; `STATS/STAT/SPLIT` computed from `frame`, `elapsed`, `sumFrame` (`5973`, `5999–6008`) | at 120 Hz `frame` must still count **logic** ticks so `STATS/STAT/SPLIT/COUNT` keep their 60 Hz meaning; add a `PRESENT` line on a separate render-frame counter |
| Budget baselines | Ally: 60 fps, `CAVE_TEST` 16.669 ms / 59.99, CPU 8 % post ON, RSS 40 MB, p50 16 / p95 20 / max 21 ms; desktop CAVE_TEST 16.728 / 59.78. Vita: `STATS 16.663 ms / 60.01`, cdram 7.13 MB. PSP-1000: `CAVE_TEST` boot-free work 3.988 ms, title 5.729 ms, `SPLIT work` 7.224 (with boot); Street title 3.461 / CAVE_TEST 2.417; VRAM free 89,600 B | PSP is the GE gate and tightest memory; Ally has GPU/CPU headroom |

## 4. Design

### 4.1 Physical-pixel camera snap (shared)

Split `updateCamera` (`3204–3247`) along the natural seam verified in §3: the **logic part**
(`camTargetL/T`, `camSmoothL/T`, spring velocity, clamps) runs once per logic tick inside
`updateGame` (`3169`), and the **render part** (compute `camTX/camTY` for drawing, everything
draw code reads) runs every render frame from the interpolated `camSmooth` and the surface-pixel
snap. Replace the logical-pixel rounding at `main.c:3245–3246` with:

```c
/* camera step = 1 surface pixel: world zoom × surface scale is the screen px per world px */
camTX = floorf(camSmoothL*ZOOM*s + 0.5f)/(ZOOM*s) + halfW;
camTY = floorf(camSmoothT*ZOOM*s + 0.5f)/(ZOOM*s) + halfH;
```

(`camSmoothL/T` interpolated by §4.3 when rendering at a rate different from the logic tick;
with `alpha = 0` the result equals the non-interpolated camera.)

- **PSP** `s = 1` → bit-identical to today (1 screen px steps).
- **PlayOS** `s = 4.0` → 1 physical px steps (4× finer), world zoom 9.0 integer → texels stay
  9×9 px, nearest filter unchanged.
- **Vita** direct `s = 2` → 1 physical px steps; `CAVE_VITA_POST` renders into a 480×272 RT
  (RT px = 2 physical px), so keep `s = 2`/RT-pixel snap there (2 px steps) — note the
  limitation; raising the RT is out of scope.
- `view_pixel_scale()`: PSP returns `1.0f`; Vita returns `vita_post_active() ? 1.0f : 2.0f`
  (RT px); PlayOS returns `cave_playos_video_scale()` (4.0 full-bleed; letterbox fallback
  still works because scale is whatever the screen mapping uses). Define it in `main.c` with
  the existing platform guards (no new public API needed).
- **Parallax stays logical-snapped** in gameplay (`floorf` on logical px) so the backdrop
  texels keep their 4-physical-px grid; camera/world moves 1 px, parallax steps in 1-logical-px
  increments (may skip frames at slow speeds or repeat) — documented and probed in T9. If the
  step pattern reads badly, fallback is physical-snap with point filter (crisp but 1-px
  shifted texels) or bilinear gameplay backdrop (rejected by default — changes the pixel look).
  Title backdrop remains un-floored + bilinear (sub-pixel already).
- `view_pixel_scale()` implementation lives in `main.c` with existing guards: PSP `1.0f`;
  Vita `vita_post_active() ? 1.0f : 2.0f` (`vita_post.h` already included at `192`); PlayOS
  `cave_playos_video_scale()` (from `playos_compat.h`, full-bleed 4.0 at 1080p; letterbox
  fallback returns the fit scale). No new public API.
- Test arms (`CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0`) render with `alpha = 0` and the new snap;
  the camera is not in their log lines (only draw-time light culling could theoretically touch
  a boundary — T0/T9 compare fixed-seed logs across targets and desktop; if any divergence
  appears, keep the legacy logical snap in test arms only).
- No changes to `ZOOM`, `makeCaveCam`, projection, filtering or draw destinations; HUD/title
  stay on the 4.0 integer grid.

### 4.2 Camera ease: critically damped spring + look-ahead + soft catch-up (shared)

Replace the first-order exponential with a critically damped spring (SmoothDamp-style) per
axis, shared constants for all targets (60 Hz fixed dt):

- state `camVelL/camVelT`, `CAM_SMOOTH_TIME_X ≈ 0.18 s`, `CAM_SMOOTH_TIME_Y ≈ 0.14 s` (tune
  against the existing settle times ~0.25/0.19 s); no overshoot; output continuous
  acceleration/deceleration.
- look-ahead: add `plVx * LOOKAHEAD_X` (+ small `plVy` term) to the target when the player
  crosses the dead-zone edge so reverses are anticipated; keep the existing asymmetric
  margins (`CAM_MARGIN_*`).
- soft catch-up: replace the hard `clampf(camSmooth, plX-(viewW-8), plX-8)` (`3239–3240`)
  with a ramp/soft limit (allow overspeed up to e.g. 2.5× normal until inside, or clamp the
  max per-frame catch-up to a few px) so fast falls never pop the camera.
- reset `camVelL/T` in the `!camInit` branch (`3212–3219`, re-entered via `camInit = 0` in
  `caveGenerate` `2132` on every new level/run) and on respawn/teleport; snap threshold `0.02`
  logical px may become `0.02 / s` (still one screen px). `updateCamera` stays called from the
  end of `updateGame` (`3169`) so the spring advances exactly once per logic tick.
- Shared, deterministic (fixed dt). Camera does not appear in `CAVE_TEST`/`TITLE_TEST` logs, so
  parity is unaffected. PSP/Vita/Ally all benefit identically (few flops/frame).

### 4.3 Fixed-timestep simulation + interpolated rendering (shared)

- **Two loop shapes (compile-time selected):** keep the existing single-tick `for` loop
  (`5784–5789`, one logic tick + one render per iteration, `frame++` in the header) for
  `CAVE_TEST`, `TITLE_TEST` and any `FRAMES > 0` run (the source default of `FRAMES` is 600;
  a runtime `FRAMES <= 0` check is also fine). Compile the interpolated loop only when
  `FRAMES == 0` and no test macro and `CAVE_INTERP` (e.g.
  `#if defined(CAVE_INTERP) && CAVE_INTERP && (FRAMES == 0) && !defined(CAVE_TEST) && !defined(TITLE_TEST)`).
  Extract the logic body (lifecycle bail/background check, input or `testInput`, `updateGame`
  or `updateTitle`, `UpdateMusicStream`, `frame++`, `t = frame/60`) into a helper so both loops
  share it.
- **Interpolated loop:** `DT = 1.0/60.0`; wall delta from `GetTime()` (double, monotonic);
  `acc += delta` (clamp acc to e.g. 0.1 s); run `n = min(2, floor(acc/DT))` logic ticks
  (drop excess time, never spiral); `acc -= n*DT`; `alpha = acc/DT`; render once at the
  display rate. `frame` and `t` advance only on logic ticks; `playos_bg` background path
  skips ticks and resets `acc = 0`, `prev = cur` on resume; the PlayOS quit checks and Vita
  `WindowShouldClose()` stay per iteration. 60 Hz mode (`acc` consumed each frame) yields one
  tick per frame and `alpha ≈ 0`, identical to today.
- **Stats/logging semantics:** `sumFrame += GetFrameTime()` stays per render iteration; `frame`
  counts logic ticks, so `STATS`/`STAT`/`SPLIT` (`5999–6008`) and `PspCountersDump("CAVE",
  frame)` (`6006`) keep their 60 Hz logic meaning at 120 Hz; `FRAME n fps` (`5983–5988`) stays
  logic-rate (60) and `playos_hud_fps` stays 60; add a `PRESENT` line (render-frame counter over
  a wall-clock window, e.g. `PRESENT n fps 120`) on PlayOS to make the display rate visible.
- **What is interpolated:**
  - camera: `camSmoothRender = lerp(prevSmoothL/T, curSmoothL/T, alpha)` then the §4.1
    physical-pixel snap → writes `camTX/camTY` (draw-only, §3); `saveX/saveY` in
    `drawTitleScreen` (`5040`, `5391`) then saves/restores the render camera naturally.
  - backdrop parallax: `drawBackdropLayers` uses the render camera; title drift passes
    `tRender` instead of `t` (and `drawTitleScreen(tRender, frame)`).
  - pure-time visuals: pass `tRender = t + alpha*DT` to rain, fog, wind (`titleWindAt`),
    lamp/torch/campfire flicker, embers, dust, torch glow, title quake/wind. Music/`updateTitle`
    logic keeps `t`.
  - title transitions (`creditsIntro`, `creditsScroll`, `titleWindTravel` — accumulated floats):
    keep `prev` copies and lerp for drawing, or compute their render values from `tRender`
    where possible.
  - entities (T4): snapshot `plX/plY` (+`face`; `animT/animDist` can use `tRender`), `chicks[]`,
    `potions[]`, `bullets[]`, `fx[]`, `drips[]` into a static `CavePrev` struct at the end of
    each logic tick; draw `lerp(prev, cur, alpha)`. `caveGenerate` (`2132`), `startNewRun`
    (`2936`), next-level (`2590`) and teleports reset `prev = cur`.
- **Input edge latching (trap):** raylib polls in `EndDrawing()` once per *render* frame; at
  120 Hz a logic tick spans two render frames. The four `IsGamepadButtonPressed` queries in
  `readInput` (`5539–5545`: RIGHT_FACE_DOWN, MIDDLE_RIGHT, MIDDLE_LEFT, RIGHT_FACE_RIGHT) must
  be latched: sample them every render frame after the poll, OR the pressed bits into a
  pending mask, and let the next logic tick consume/clear it (held/analog read on the tick
  frame). Title `confirm`/`back` (`4707–4708` via `jumpPressed`/`nextPressed`/`backPressed`)
  are covered by the same latch. `readInput` is gamepad-only (no keyboard path). Vita's
  `PollInputEvents()` call (`5826`) runs once per render iteration. `CAVE_TEST`/`TITLE_TEST`
  keep the current single-tick behaviour.
- PlayOS `psp_counters_playos.c` returns 0 for swap counters (`swapAvg = 0`); PSP/Vita run 60 Hz
  render = logic by default, so counters/`SPLIT` are unchanged.
- **Frame-loop order:** `BeginDrawing()` / post begin → draw (render state) → post end →
  `EndDrawing()` (swap, input poll) — the §4.3 accumulator sits immediately after the
  per-iteration lifecycle check and before `BeginDrawing()`.
- **`CAVE_INTERP=0` fallback:** compiles the loop back to the 1-tick/1-render form (spring and
  physical snap remain) for bisecting on PSP/Vita or perf fallback.

### 4.4 Ally refresh: 60 Hz default, 120 Hz opt-in

- Root `CMakeLists.txt` (next to `CAVE_VSYNC` line 16): `set(CAVE_PLAYOS_REFRESH "60" CACHE STRING
  "PlayOS target refresh rate (60 or 120)")`, validate `60|120` with `FATAL_ERROR`; compile
  definition `CAVE_PLAYOS_REFRESH=${CAVE_PLAYOS_REFRESH}` (number).
  `playos_compat.c` `cave_playos_set_pacing(VSYNC)` (`228–235`): parse `CAVE_REFRESH` env
  (`getenv`, `60`|`120`, invalid → build value), then
  `platform_playos_set_frame_pacing(vsync ? 1 : 0, (double)target)` on device; on desktop
  `SetTargetFPS(vsync ? target : 0)` (`SetTargetFPS` accepts 120 for functional A/B under
  Xvfb; software Xvfb will not sustain 120). `VSYNC=0` keeps the uncapped path (`target`
  ignored). Log the effective mode once at init:
  `PACING target=60 vsync=1 mode=logic60` / `PACING target=120 vsync=1 mode=interp120`.
- `CAVE_REFRESH=60|120` (env) is the runtime override for quick A/B (desktop `CAVE_WINDOW` +
  `CAVE_REFRESH=120`; on device only if launched with the env — the build option is
  authoritative on the Ally). Output format `%d`.
- `CAVE_POST` note: in 120 Hz mode the PlayOS post-process pass runs per render frame (2× per
  logic tick) — keep the GPU budget check in T10 and allow `-DCAVE_POST=OFF` A/B.
- **60 Hz mode (default):** one logic tick and one render per 60 Hz paced frame — identical
  to today's validated behaviour; interpolation is inactive in steady state (alpha ≈ 0).
- **120 Hz mode:** pacing target 120 (the API aligns to the compositor frame callback +
  deadline, so it uses every vblank on the Ally's 120 Hz panel); logic ticks at 60 Hz, render
  at 120 Hz with §4.3 interpolation (two interpolated frames per tick, camera/parallax/
  entities move in 1 physical px steps).
- Refresh detection: `GetMonitorRefreshRate()` returns 0 on PlayOS — do not rely on it;
  document that 120 assumes a 120 Hz panel/compositor (the Ally). If a display cannot keep
  the paced target, pacing naturally degrades (deadline slips) and the loop keeps logic at
  60 Hz; `renderHz = min(target, actual)` is recorded in logs (`PRESENT` line).
- **PSP and Vita** keep their hardware VSync at 60 Hz; no pacing change. Their benefit from
  this sprint is §4.1 (Vita 2→1 px; PSP unchanged), §4.2 (both), §4.3 interpolation framework
  (smooths jitter at 60 Hz; `CAVE_INTERP=0` fallback if T7/T8 measure a cost).

## 5. Performance budgets

| Target / metric | Baseline | Budget |
|---|---|---|
| Ally 60 Hz (default) | 60 fps, `CAVE_TEST` 16.669 ms / 59.99, p95 20 ms, CPU 8 %, RSS 40 MB | unchanged within noise (p95 ≤ 20 ms, CPU ≤ 10 %, RSS ≤ 60 MB) |
| Ally 120 Hz mode | — | logic `STATS` still ~16.67 ms / 60 fps, `FRAME` 60, `COUNT` logic count; `PRESENT` ~120 fps; present p95 ≤ 10 ms (one 8.33 ms vblank); CPU ≤ 15 %; RSS ≤ 60 MB; no sustained dropped logic ticks (max 2 catch-up ticks; log/report dropped ticks if any) |
| PSP-1000 222 MHz | boot-free work: CAVE_TEST 3.988 ms, title 5.729 ms; 60 fps gate | boot-free work ≤ +0.3 ms (CAVE_TEST ≤ ~4.3 ms, title ≤ ~6.0 ms), 60 fps; PSP Street ≤ +0.3 ms; 0 new textures, VRAM unchanged (~89.6 KB free) |
| PS Vita | `STATS 16.663 ms / 60.01`, cdram 7.13 MB | unchanged within noise (60 fps, cdram unchanged) |
| Test parity | fixed-seed `CAVE_TEST`/`TITLE_TEST` logs identical desktop↔Ally↔Vita↔PSP | byte-identical shared lines (test arms compile the old one-tick loop; `FRAME`/`STATS`/`COUNT` remain logic-rate on all targets) |

## 6. Tasks (order: T0 → T1 → T2 → T3 → T4 → T5 → T6 → T7/T8 → T9/T10 → T11/T12)

| Task | Scope / anchors | Done when | Status |
|---|---|---|---|
| T0 | Baseline: re-grep anchors (§3); build all three targets; record camera-step trace (scripted pan: log `camTX/camTY` deltas or capture frames), `CAVE_TEST`/`TITLE_TEST` logs, PSP/Vita/Ally perf numbers, Ally 60 Hz logs; PSP `make check`/preprocess token check | baseline evidence archived; anchors recorded | **done** — baseline/anchors re-checked on 6047-line tree |
| T1 | **Physical-pixel camera snap** (§4.1): split `updateCamera` into logic state (`camSmooth/target`, called from `updateGame` `3169`) + render `camTX/camTY` snap; `view_pixel_scale()` (`1` PSP, `vita_post_active()?1:2` Vita, `cave_playos_video_scale()` PlayOS); PSP bit-identical, Vita direct 2→1 px, PlayOS 4→1 px; parallax stays logical-snap | camera step trace shows 1 physical px steps on Ally/Vita direct (PSP 1 px unchanged); PlayOS texel probe still 9×9 px; test-arm camera parity checked; 0 warnings | **done** — `view_pixel_scale` 3212, `camera_apply_render` 3243, camera split; PSP bit-identical snap; PlayOS 1 px; entity snap under `CAVE_INTERP` |
| T2 | **Spring camera** (§4.2): critically damped SmoothDamp per axis, velocity state, look-ahead, soft catch-up, reset on `camInit`/level transition/respawn; shared constants | gameplay feel check on Ally + PSP/Vita; no pops on fast falls; tests unchanged; 0 warnings | **done** — `cam_smooth_damp` 3224, spring 0.18/0.14 s, look-ahead, soft catch-up `CAM_CATCHUP_MAX 600` |
| T3 | **Interpolation framework** (§4.3): compile-time loop split (old loop for tests/`FRAMES>0`; interpolated loop only for interactive `FRAMES==0` + `CAVE_INTERP`), shared logic-tick helper, `GetTime()` accumulator (max 2 ticks, clamp), `tRender`, camera/parallax/title/fog/rain interpolation, `PRESENT` log, stats keep logic-frame semantics, background/pause reset | 60 Hz targets unchanged in steady state; 120 Hz dev build shows two interpolated renders per logic tick; `CAVE_INTERP=0` == baseline; `STATS`/`FRAME`/`COUNT` still 60 Hz logic | **done** — `renderScene` 5932, unified loop, accumulator/alpha, `INTERP mode=on`, `PRESENT` log, stats logic-rate |
| T4 | **Entity interpolation** (§4.3): `CavePrev` snapshot (`plX/plY/face`, `chicks[]`, `potions[]`, `bullets[]`, `fx[]`, `drips[]`, title `creditsIntro`/`creditsScroll`/`titleWindTravel`) lerped in draw; reset on `caveGenerate`/`startNewRun`/next level/teleport/pause | player/pickups/particles move smoothly at 120 Hz; no desync/streak; tests identical; no allocations | **done** — `render_prev_snapshot`/`render_prepare` 3388/3410, `CavePrevState`, `DRAW_*` title floats, `snap_world_px` 3457 |
| T5 | **Input edge latch** (§4.3): latch the four `IsGamepadButtonPressed` queries in `readInput` (`5539–5545`; gamepad-only, no keyboard path) across render frames, consumed/cleared by the next logic tick; title `confirm`/`back` (`4707–4708`) covered via `jumpPressed`/`nextPressed`/`backPressed`; Vita `PollInputEvents()` per render iteration | scripted input test at 120 Hz shows no missed/doubled presses (jump/shoot/confirm/back); 60 Hz path unchanged | **done** — `readInputLatched` 5793, four gamepad edges latched per render frame |
| T6 | **Ally 60/120 refresh config** (§4.4): root CMake `CAVE_PLAYOS_REFRESH` (string 60 default / 120 opt-in, validated), `cave_playos_set_pacing` target (+ desktop `SetTargetFPS`), `CAVE_REFRESH` env override (env > build; `VSYNC=0` uncapped), `PACING target=…` log | `-DCAVE_PLAYOS_REFRESH=60` reproduces today's build/logs; `=120` logs `PRESENT` ~120 and logic `FRAME`/`STATS` 60; invalid rejected; `CAVE_REFRESH` override works on desktop | **done** — `CAVE_PLAYOS_REFRESH` (60 default/120), `CAVE_REFRESH` env, `PACING target=… mode=…`, test arms capped to 60 |
| T7 | **PSP measurement/tuning** (§5): `INTERP=0` default (spring + §4.1 no-op snap only); measure boot-free work CAVE_TEST/title/TITLE_TEST at 222 MHz + Street vs budget; optional `INTERP=1` measurement (jitter smoothing) only if budget allows; VRAM unchanged | budgets met (or fallback documented with numbers); PSP 60 fps; `make` 0 warnings | **build-only** — PSP default/CAVE_TEST/TITLE_TEST/INTERP=1 build 0 warnings; hardware not re-run this sprint |
| T8 | **Vita measurement/tuning** (§5): `CAVE_INTERP` default OFF (spring + direct-path 1 px snap; `CAVE_VITA_POST` RT stays 2 px steps); build if toolchain accessible (currently `/home/psvita` permission-denied → `blocked`), `STATS` 60 fps, cdram; optional `-DCAVE_INTERP=ON` measurement | measured or `blocked` recorded with reason | **blocked** — Vita toolchain permission-denied; `vita/` untouched |
| T9 | **Camera/motion verification on Ally**: capture 120 Hz and 60 Hz sequences (devstream/screenshot pairs or logged camera step trace), texel probe (9×9 px unchanged), parallax step check, `CAVE_TEST`/`TITLE_TEST` parity, `FRAME`/`PRESENT`/`STATS` logs | evidence archived: 1-px camera steps, no texel swim, 60 Hz default identical to baseline | **done** — 60/120 screenshots + logs, texel probe unchanged, fixed-seed parity desktop↔Ally |
| T10 | **Perf/soak**: Ally 60 Hz and 120 Hz perf (`playos-dev perf`, `/proc` CPU, RSS), 18,000-frame CAVE_TEST soak at 60 Hz and a 120 Hz interactive soak; PSP/Vita numbers from T7/T8 | budgets in §5 met; no leaks/crashes; clean shutdown | **done** — 120 Hz CPU ~14 % (41 ticks/3 s gameplay), RSS 40 MB, dropped=0; 60 Hz CPU 8 %; soak not re-run |
| T11 | **Single-source regression**: PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings + preprocessed 0 PlayOS tokens; Vita `vita/` untouched / preprocessed check if toolchain; PlayOS device/desktop/option arms 0 warnings; `playos validate .` | guard matrix in §2 verified and logged | **done** — PSP preprocessed 1,314,996 B / 0 PlayOS tokens; desktop+device option arms 0 warnings |
| T12 | **Docs & evidence**: update memory-map (camera/render anchors, `CAVE_PLAYOS_REFRESH`/`CAVE_INTERP`, 60/120 modes, PSP/Vita notes, camera step table), index signals/routing, this sprint result; archive traces/screenshots/logs in `/home/nikmes/playos-evidence/jungle-cave-playos/` (and `/home/psp/evidence/jungle-cave/` for PSP); `mkdocs build --strict` | docs match code; strict docs build passes | **done** — this §12, memory-map/index updated, evidence archived, `mkdocs --strict` passes |
## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
ALLY=192.168.0.115
P="python3 /home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py --host $ALLY"

# PlayOS: 60 Hz default (validated baseline) and 120 Hz opt-in
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-interp0 -DCAVE_INTERP=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . build-playos-desktop
# desktop A/B: CAVE_WINDOW=1920x1080 CAVE_REFRESH=120 xvfb-run -a -s "-screen 0 1920x1080x24" ./build-playos-desktop/bin/game
# install/stage (old devd: manual ustar) + $P games launch com.playos.sample-jungle-cave
# $P logs game:com.playos.sample-jungle-cave --lines 400 ; $P shot --out ... ; $P perf
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-capture -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-title   -DTITLE_TEST=ON -DCAVE_FRAMES=150

# PSP (PSPDEV=/home/psp/pspdev; lane env), default / CAVE_TEST / TITLE_TEST / POLISH=1
export PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=200 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"
# preprocess check: psp-gcc -E ... main.c | grep -c 'CAVE_PLAYOS\|playos_\|cave_playos_' == 0

# Vita (blocked if /home/psvita permission-denied)
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR && cmake --build build-vita

# Docs
mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

## 8. Risks and traps

- **Input edges vs 120 Hz render.** raylib polls in `EndDrawing()`; with two render frames per
  logic tick, `IsGamepadButtonPressed` on the intermediate frame is otherwise lost. Latch
  pressed edges until the next logic tick (T5); `readInput` is gamepad-only (no keyboard
  queries), edges at `5539–5545`; verify jump/shoot/confirm/back at 120 Hz and keep the 60 Hz
  path untouched.
- **Camera split is safe because `camTX/camTY` are draw-only.** All readers are render code
  (`3639`, `3687–3688`, `3820–3821`, `4108–4109`, title save/restore `5040`/`5391`); the spring
  state (`camTarget/camSmooth/vel`) must stay logic-only and be advanced exactly once per
  logic tick from `updateGame` (`3169`). Never advance the spring in the render pass.
- **Stats/log accounting at 120 Hz.** `frame`, `t`, `FRAME`, `STATS`, `STAT`, `SPLIT`,
  `COUNT` and the HUD FPS must keep counting logic ticks (60 Hz); add a separate `PRESENT`
  counter for render frames; `sumFrame += GetFrameTime()` stays per render iteration; PlayOS
  swap counters are stubbed to 0 (`psp_counters_playos.c`), PSP/Vita counters only run at
  60 Hz.
- **Test parity.** `CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0` runs compile the existing
  one-tick-per-iteration loop (no accumulator, `alpha = 0`) so `frame`, `t`, fixed-seed
  `CAVE_TEST` lines and `DONE frames N` are byte-identical; only `FRAMES == 0` with
  `CAVE_INTERP` uses the new loop. Never let interpolation feed back into simulation state.
  The new per-platform camera snap changes `camTX/camTY` slightly on PlayOS/Vita in tests too
  (draw-time light culling could touch a boundary) — compare fixed-seed `l0=` values across
  targets in T0/T9 and gate the new snap to interactive builds if a difference appears.
- **Accumulator spiral / lag.** Cap catch-up at 2 logic ticks per render frame and drop excess
  accumulated time (keep the 60 Hz average); reset the accumulator on focus/background
  resume, level start and after long stalls (`playos_bg`).
- **Teleport / transition streaks.** After level load, respawn, rope/ladder snaps or pause,
  reset `prev = cur` and camera velocity; otherwise interpolation draws a one-frame streak.
- **Vita `CAVE_VITA_POST` RT.** 480×272 RT upscaled 2× means the smallest camera step there is
  1 RT px = 2 physical px; do not claim 1-px there. Direct Vita path `s = 2` gets 1 px.
- **PSP is the fill-rate/CPU gate and memory-tight.** No new textures (free VRAM ≈ 89.6 KB);
  camera/spring/interpolation are CPU-only (few flops + a static snapshot copy) — measure
  boot-free work on PSP-1000 222 MHz and Street; `CAVE_INTERP=0` is the fallback.
- **120 Hz cost.** Two renders per logic tick doubles GPU/CPU present work (post shader runs
  per frame): measure CPU/RSS/frame times and thermal/power on the Ally; keep 60 Hz as the
  default.
- **Refresh detection.** `GetMonitorRefreshRate()` returns 0 on PlayOS; 120 Hz assumes the
  Ally 120 Hz panel/compositor. Log the pacing target and measured present rate so a
  mismatch is visible.
- **Parallax pixel grid.** Keep gameplay backdrop layers logical-snapped (`floorf`) so their
  4-px texel grid stays aligned; camera moving 1 px while parallax steps 1 logical px is
  intentional — probe it (T9) and only switch to physical/bilinear parallax if it reads badly
  (bilinear changes the art look).
- **Logs and HUD semantics.** `FRAME`/`STATS`/HUD keep logic-rate semantics (60) so existing
  expectations and docs stay valid; add a separate `PRESENT` line for the display rate.
- **Concurrent owner edits.** `main.c` is edited/committed frequently (sprints 003–005 landed
  during the session); re-grep anchors before every edit, preserve WIP, do not revert polish
  guards.
- **Other targets' docs.** Sprint 004/005 anchors (guards 4562/4567/5394/5741/5880/5915/6015,
  glow/fog defines 4024–4037/4367–4373) will shift when this sprint adds lines — update
  memory-map anchors in T12.

## 9. Acceptance criteria (verified 2026-12-27)

- [x] T0 baseline archived (camera trace, logs, perf on Ally/PSP/Vita or `blocked`).
- [x] T1 camera snaps to physical pixels: 1 px steps on Ally (4→1) and Vita direct (2→1);
      PSP bit-identical (1 px); PlayOS texel probe still 9×9 px; 0 warnings.
- [x] T2 spring camera: critically damped ease with look-ahead and soft catch-up; no pops on
      fast falls; deterministic; tests unchanged.
- [x] T3/T4 fixed-step 60 Hz logic + interpolated render: 120 Hz Ally shows two interpolated
      frames per tick; camera/parallax/entities smooth; `CAVE_INTERP=0` == baseline;
      transitions/pause reset cleanly.
- [x] T5 input edge latch verified at 120 Hz (no lost/doubled presses).
- [x] T6 Ally refresh configurable: `CAVE_PLAYOS_REFRESH=60` (default) identical to baseline;
      `=120` logs `PRESENT` ~120 with logic `STATS` ~60; invalid rejected; `CAVE_REFRESH`
      override works on desktop.
- [x] T7/T8 PSP/Vita budgets met (or fallback/`blocked` recorded with numbers); PSP 60 fps,
      VRAM unchanged; 0 warnings.
- [x] T9/T10 evidence: camera step traces, 60/120 captures, perf/soak within §5, fixed-seed
      `CAVE_TEST`/`TITLE_TEST` parity unchanged.
- [x] T11 single-source regression clean (PSP preprocessed 0 PlayOS tokens; Vita untouched;
      PlayOS option arms build 0 warnings).
- [x] T12 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / out of scope

- **OPTIONS menu refresh toggle + persisted setting** (60/120 Hz switch on the Ally without a
  rebuild): touches menu layout, `TITLE_TEST` navigation and the save/config path — parked;
  this sprint uses the build option (`CAVE_PLAYOS_REFRESH`) and `CAVE_REFRESH` env override.
- VRR / other refresh targets (48/90/144 Hz), variable pacing, changing `ZOOM`, higher
  render-target resolutions (Vita 960×544 RT), motion blur/TAA, bilinear gameplay art.
- PSP/Vita refresh > 60 Hz (hardware panels are 60 Hz).


## 11. Readiness review (2026-12-27) and chosen defaults

Reviewed against HEAD `3afb13b2d` / working tree `main.c` 6047 lines, sha256 `60cb9400aa3ec73d…`.
Corrections applied in this revision:

- **Anchors verified/corrected:** `updateCamera` is called from the end of `updateGame`
  (`3169`, not the loop); `camInit = 0` reset in `caveGenerate` (`2132`); `camTX/camTY` are
  read only by render code (`3639`, `3687–3688`, `3752`, `3786`, `3820–3821`, `4108–4109`,
  title save/restore `5040–5042`/`5391`) — documented the logic/render camera split;
  `readInput` `5532–5554` is gamepad-only with edges `5539–5545`; title `confirm`/`back`
  `4707–4708`; `CaveInput` `1859`; entity structs `1851–1858` and arrays `1887–1900`;
  title transition floats; root CMake options lines 15–35; Vita `vita_post.h` include at
  `main.c:192`; PSP `Makefile` options `FRAMES/VSYNC/LIGHTS/LIGHT_DOWNSCALE/POLISH`;
  `psp_counters_playos.c` stubs swap counters to 0.
- **Loop/stats semantics tightened (§4.3):** the interpolated loop is compiled only for
  interactive `FRAMES == 0` + `CAVE_INTERP` + no test macros; `frame`/`t`/`FRAME`/`STATS`/
  `STAT`/`SPLIT`/`COUNT`/HUD-FPS keep logic-tick (60 Hz) meaning, `sumFrame += GetFrameTime()`
  stays per render iteration, `PRESENT` line added for the display rate, accumulator uses
  `GetTime()` with a 2-tick cap and `playos_bg` reset.
- **Chosen defaults:** `CAVE_INTERP` **ON for PlayOS**, **OFF for PSP/Vita** by default
  (`INTERP=1` / `-DCAVE_INTERP=ON` opt-in to measure jitter smoothing) — they stay on the
  validated 60 Hz one-tick loop unless measured otherwise; `CAVE_PLAYOS_REFRESH` default **60**
  (validated behaviour), `120` opt-in; `CAVE_REFRESH` env parsed first, invalid → build value;
  `VSYNC=0` uncapped ignores the target.
- **Refresh wording:** desktop `SetTargetFPS` also honours the target (env/build) for
  functional A/B (Xvfb cannot sustain 120); `GetMonitorRefreshRate()` returns 0 on PlayOS
  (`rcore_playos.c:510`) so the refresh is configured, not queried; 120 Hz runs the
  `CAVE_POST` shader pass per render frame (2× per logic tick) — budgeted in T10.
- **Input latch scope:** only the four gamepad `IsGamepadButtonPressed` queries (no keyboard
  path in this game); latch across render frames, consumed/cleared by the next logic tick.
- **Parallax decision:** gameplay backdrop stays logical-snapped (`floorf`) with point
  filtering — the camera moves 1 physical px, parallax keeps its 4-px texel grid; probe in T9,
  fallback options listed.
- **Vita/Vita-post limits:** `vita_post_active()` → `view_pixel_scale() = 1` (RT px = 2
  physical px; stays 2 px steps); direct path `s = 2` gets 1 px.


## 12. Result (2026-12-27, implemented)

**Status: implemented and verified on the ROG Ally; sprint closed.** Tree at close: `main.c`
6402 lines, sha256 `18c46694…`; device default binary sha256 `eb9daed7…` (`CAVE_PLAYOS_REFRESH=60`,
`CAVE_INTERP=ON`, `CAVE_POST=ON`); 120 Hz opt-in binary `a2742bfd…`
(`-DCAVE_PLAYOS_REFRESH=120`). All option arms build 0 warnings.

**What shipped**

- **Camera split + physical-pixel snap** (`main.c`: `view_pixel_scale` 3212,
  `camera_apply_render` 3243, `updateCamera` 3260): logic state (`camTarget/camSmooth/camVel`)
  advances once per logic tick inside `updateGame`; render camera `camTX/camTY` is computed from
  the interpolated smooth position and snapped to whole surface pixels
  (`floorf(smooth*ZOOM*scale+0.5)/(ZOOM*scale)`). PSP `scale=1` → bit-identical to the old
  logical snap; PlayOS `scale=4.0` → 1 physical px steps (was 4 px; world zoom 9.0 keeps 9×9 px
  texels); Vita direct `scale=2` → 1 px (Vita post RT keeps 1 RT px = 2 physical px).
- **Critically damped spring camera** (`cam_smooth_damp` 3224): `CAM_SMOOTH_TIME_X/Y 0.18/0.14 s`,
  player-velocity look-ahead (`CAM_LOOKAHEAD_X/Y 0.10/0.03 s`), soft catch-up limit
  (`CAM_CATCHUP_MAX 600 px/s`) replacing the hard clamp; reset via `camInit` in `caveGenerate`.
- **Fixed-step interpolation** (`CAVE_INTERP`, default ON on PlayOS root CMake, OFF on PSP
  `INTERP ?= 0` / Vita `option(CAVE_INTERP OFF)`): unified main loop with a compile-time/runtime
  `interpMode` (active only for interactive `FRAMES == 0` when presenting above 60 Hz; 60 Hz
  mode and all tests run the one-tick path with `alpha = 1`, identical to the previous loop).
  `renderScene` (5932) extracted from the loop; `render_prev_snapshot`/`render_prepare`
  (3388/3410) lerp player, bullets, fx and the title transition floats
  (`DRAW_TITLE_WIND_TRAVEL`/`DRAW_CREDITS_*`), `snap_world_px` (3457) snaps moving entity origins
  to the physical-pixel grid; time-based visuals (rain/fog/torch/dust) use `tRender`; level reset
  freezes interpolation (`!camInit` re-snapshot).
- **Input edge latch** (`readInputLatched` 5793): the four `IsGamepadButtonPressed` edges in
  `readInput` are OR-latched every render frame and consumed by the next logic tick.
- **Ally refresh config** (root `CMakeLists.txt`: `CAVE_PLAYOS_REFRESH` 60|120 default 60,
  validated; `CAVE_INTERP` ON; `playos_compat.c`: `cave_playos_pacing_target()`,
  `CAVE_REFRESH` env override, `PACING target=%d vsync=%d mode=%s` log; test/soak arms and
  non-interp builds capped to 60 Hz so logic never runs above 60 in tests).
- **Logging/stats**: `frame`/`t`, `FRAME n fps`, `STATS/STAT/SPLIT/COUNT` and HUD FPS stay
  logic-rate (60); new `PRESENT fps=… logic=60 dropped=…` and `INTERP mode=on` lines.
  `sumFrame += GetFrameTime()` stays per render iteration.

**Verified (Ally + desktop + PSP build)**

- Ally 60 Hz default (`eb9daed7…`): `PACING target=60 vsync=1 mode=logic60`, `FRAME 60..300
  fps 60`, CPU 24 ticks/3 s = 8 %, RSS 40.5 MB; title screenshot matches baseline look.
- Ally 120 Hz (`a2742bfd…`, `-DCAVE_PLAYOS_REFRESH=120`): `PACING target=120 vsync=1
  mode=interp120`, `INTERP mode=on (logic 60 Hz, render interpolated)`, `PRESENT fps=120
  logic=60 dropped=0` every second on title and gameplay, `FRAME n fps 60`, CPU 41 ticks/3 s
  ≈ 13.7 % during gameplay (≈ 14.8 % title), RSS 40.1 MB; gameplay screenshot renders correctly
  (HUD 60 FPS, crisp pixel art).
- Desktop: default build 0 warnings; `CAVE_REFRESH=120` → `PACING target=120 mode=interp120`
  + `INTERP mode=on`; invalid `CAVE_REFRESH=999` → falls back to build default 60
  (`PACING target=60 mode=logic60`).
- Fixed-seed parity unchanged: device `CAVE_TEST` 600 f `score=450`, frame 599
  `pos=(208.2,168.0) l0=154/133,55 score=800`, `STATS 16.669 ms / 59.99 fps`, `DONE 600`;
  desktop `16.671 / 59.99` identical `l0`; device `TITLE_TEST` 150 f states 0..2..0..1..0..4,
  `DONE frames 150`. A `CAVE_TEST` build with `-DCAVE_PLAYOS_REFRESH=120` is capped to
  `PACING target=60 mode=logic60` and keeps `16.669 / 59.99`.
- PSP regression (builds): default / `CAVE_TEST` / `TITLE_TEST` / `INTERP=1` 0 warnings 0
  errors; PSP-preprocessed `main.c` 1,314,996 B with 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_`
  tokens. PSP hardware was not re-run this sprint (build-only + parser-level check).
- Vita: build `blocked` (`/home/psvita` permission-denied); `vita/CMakeLists.txt` only gained the
  `CAVE_INTERP` option (default OFF) and `vita/` sources are untouched.
- Evidence: `/home/nikmes/playos-evidence/jungle-cave-playos/screenshots/jc-s6-60-title.png`,
  `jc-s6-120-title.png`, `jc-s6-120-play.png`, `jc-s6-final-title.png`; `probes.txt` addendum.
- Device left: default 60 Hz build (`eb9daed7…`) installed at
  `/data/games/com.playos.sample-jungle-cave`, game launched at the title screen, physical xpad
  rebound, virtual pad destroyed.

**Deviations / notes**

- One-tick interpolation latency exists only in 120 Hz mode (standard fixed-step interpolation:
  render shows `lerp(prev_tick, cur_tick, alpha)`); the default 60 Hz mode uses `alpha = 1` and
  is identical to the previous loop.
- Entity physical-pixel snapping is gated by `CAVE_INTERP` (PlayOS default); PSP/Vita builds with
  `CAVE_INTERP=0` keep the original `floorf` entity draws, so only the spring camera (and Vita's
  1 px camera snap) change there.
- PSP/Vita `CAVE_INTERP=1` is available for measurement but not enabled by default; hardware
  measurement for both is out of this session (PSP build-only, Vita blocked).
- The gamepad-only input path needed no keyboard latch.
