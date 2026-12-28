# PlayOS Jungle Cave — architecture after sprint-011 (JC-R1)

This document describes the modular structure introduced by
[`sprint-011-architecture-refactor-platform-hal.md`](sprint-011-architecture-refactor-platform-hal.md).
The game still lives in one repository and one directory (`psp-tests/samples/psp/psp_2d_jungle_cave`),
builds PSP, PS Vita and ROG Ally/PlayOS from the same sources, and keeps the existing build
entry points.

## 1. Principles

1. **Platform-free game core.** `src/` never includes platform SDK headers and never tests
   `CAVE_PLAYOS`/`CAVE_VITA`/`CAVE_PSP_POLISH`. It talks to `src/hal/hal.h` and reads
   capability macros from `src/config.h`.
2. **Thin platform HAL.** `platform/<target>/` implements the same ~30 HAL functions and
   wraps the existing per-platform backends (`playos_compat`, `vita_compat`/`vita_post`,
   `rlpsp_light2d_*`, `psp_counters*`). `platform/stub/` is a minimal reference backend.
3. **Capability profiles, not platform `#if`s.** `src/config.h` selects a profile from
   `CAVE_PLATFORM_PSP` / `VITA` / `PLAYOS` / `STUB` and provides the legacy option defaults
   (`CAVE_LIGHTS`, `CAVE_POST`, `CAVE_INTERP`, `CAVE_ZOOM`, `CAVE_DEPTH*`, …). Every old
   `-D`/Make option remains a valid override.
4. **Single source of truth for state.** Major mutable state lives in four structs in
   `src/state.h`, defined in `src/state.c`: `CaveGame`, `CaveRender`, `CaveAssets`, `CaveUi`.
   Legacy identifier names are mapped to struct fields by internal shorthand macros in
   `state.h`; new code should use `g_game.*`/`g_render.*`/`g_assets.*`/`g_ui.*` explicitly.
   Module-private scratch (e.g. audio handles) stays local to its module.
5. **One draw order.** `src/scene.c` defines the gameplay/title/test render sequence once;
   platform differences (screen camera wrap, post begin/end, visible bounds) are in HAL.
6. **No over-abstraction.** raylib remains the drawing API; HAL covers only platform
   services. No ECS, plugin loader, or per-draw function pointers.

## 2. Directory map

```
psp_2d_jungle_cave/
  CMakeLists.txt            PlayOS entry (device + desktop; also CAVE_HOST_TESTS targets)
  Makefile                  PSP entry (NATIVE=1 ...)
  vita/CMakeLists.txt       PS Vita entry (v2d toolchain; sources under src/ + platform/vita)
  src/
    main.c                  boot, main loop, lifecycle handling, pacing (~330 code lines)
    config.h                platform selection + capability/quality profiles + option defaults
    core.h                  constants, enums, shared types, inline math/hash helpers
    state.h / state.c       CaveGame/CaveRender/CaveAssets/CaveUi + shorthand aliases
    game.c                  startNewRun, updateGame (logic tick orchestration)
    save.c                  loadHighScore/saveHighScore via hal_save_*
    input.c                 readInput/readInputLatched
    tests.c                 CAVE_TEST / TITLE_TEST scripted inputs
    scene.c                 renderScene + single gameplay draw order
    art/atlas.c             procedural atlas (rock, tiles, hero, decor, sprites)
    world/world.c           templates, level generation, entities, player mechanics
    world/camera.c          camera snap/spring/zoom/interpolation state
    render/backdrop.c       parallax backdrop layers/gradient
    render/foreground.c     depth-pass-1 foreground occluder plane
    render/entities.c       entity sprite draws, ground shadows, depth y-sort
    render/world.c          drawWorld (tiles/decor/torches/drips/entities)
    render/lighting.c       light list, lightmap call via HAL, additive glow
    render/hud.c            HUD status bar + overlays
    render/fx.c             fog texture, vignette, dust, gameplay mist
    ui/title.c              title logo texture + title/menu/credits draw + updateTitle
    audio/audio.c           music/SFX/event triggers, audio lifecycle
    hal/hal.h               platform interface + HalCaps (the only platform header in src/)
  platform/
    include/platforms/rlpsp_light2d.h   shared light2d API header (PSP/PlayOS/Vita backends)
    playos/                 hal_playos.c, playos_compat.*, rlpsp_light2d_playos.c, psp_counters_playos.c
    vita/                   hal_vita.c, vita_compat.*, vita_post.*, rlpsp_light2d_vita.c, psp_counters_vita.c
    psp/                    hal_psp.c, psp_counters.c/.h
    stub/                   hal_stub.c (headless reference backend for tests/proof)
  assets/                   audio_data.h (moved from sample root), manifest.json, icon.png
  tests/host/host_main.c    host unit tests (ctest)
  tools/                    check-parity.sh, check-core-guards.sh, build-matrix.sh, capture-probes.sh
  baseline/                 golden CAVE_TEST/TITLE_TEST desktop logs
```

**Dependency direction:** `core` ← `art`/`world` ← `render`/`audio` ← `game`/`main`; `hal` is a
leaf. `platform/*` includes raylib/SDK headers + `hal.h` only.

## 3. State model

- `CaveGame` — tiles, room/level generation data (`edges`, `uf`, seeds), player physics
  state, pickups, bullets/fx, torches/decos/drips, scoring/high-score.
- `CaveRender` — render camera (`camTX/camTY`, spring, prev smooth), `viewZoom`/
  `viewZoomRender`, `zoomPreset`, interpolation snapshots (`rprev`, `rPlX/rPlY`, bullet/fx
  render positions), light count/debug values, depth-sort scratch, HUD wall-clock FPS.
- `CaveAssets` — procedural atlas image/texture, backdrop/foreground/glow/title/fog/vignette
  textures, lightmap-ready flag.
- `CaveUi` — `gameState`, menu/options selection, music/SFX/HUD-bar toggles, credits/title
  transition + interpolation values.
- `cave_state_init()` in `state.c` restores the same defaults the old file-scope statics had
  (grounded/face/levelNo/fxSeed, zoom, HUD FPS, title state, options).

## 4. Platform HAL (`src/hal/hal.h`)

Capabilities (`HalCaps`): logical size, surface scale, HD layers, screen camera, post pass/
shader, interp, lifecycle, save API, profiling, video bounds, audio formats, HUD FPS source,
title-back-quit, glow/fog/mist sizes. `hal_caps()` returns the active backend's caps.

Services grouped by purpose:

| Group | Functions |
|---|---|
| Window/lifecycle | `hal_window_size`, `hal_init`, `hal_shutdown`, `hal_finalize`, `hal_log_startup`, `hal_should_quit`, `hal_window_should_close`, `hal_lifecycle_poll`, `hal_request_quit`, `hal_poll_input`, `hal_idle_tick` |
| Pacing/fps | `hal_set_pacing`, `hal_pacing_target`, `hal_interp_mode`, `hal_sample_fps`, `hal_fps_timer_reset` |
| Framebuffer/post | `hal_frame_begin`, `hal_frame_end`, `hal_post_active`, `hal_frame_post_draw` |
| Display/camera | `hal_screen_begin`, `hal_screen_end`, `hal_screen_camera`, `hal_world_camera`, `hal_screen_bounds`, `hal_video_scale`, `hal_view_pixel_scale` |
| Resources | `hal_texture_format`, `hal_lightmap_init/ready/info/begin/draw/end/shutdown`, `hal_save_read`, `hal_save_write` |
| Profiling | `hal_profile_reset`, `hal_profile_dump`, `hal_swap_ms_total`, `hal_swap_calls` |

Platform mapping:

- **PlayOS** (`platform/playos/hal_playos.c`): wraps `playos_compat` (screen/world cameras,
  `CAVE_WINDOW`, pacing, lifecycle events, save path/atomic write, startup log, post
  shader), `rlpsp_light2d_playos` lightmap, `psp_counters_playos` profiling. Wall-clock FPS
  sampling for HUD/`FRAME` logs.
- **PS Vita** (`platform/vita/hal_vita.c`): wraps `vita_compat` (`PSP_SetVsync`, screen
  camera, save path), `vita_post` (grade pass + `CAVE_VITA_SHOTS` capture hook),
  `rlpsp_light2d_vita`, `psp_counters_vita`. `hal_request_quit` logs + `v2d_request_close`.
- **PSP** (`platform/psp/hal_psp.c`): module/thread macros, clock + `PSP_SetVsync` +
  `SetTargetFPS(0)`, `PSP_SetTextureFormat` hint, raylib light2d backend, local + `host0:`
  save fallback, `scePowerTick` idle, infinite power-off wait in `hal_finalize`,
  `psp_counters` profiling.
- **Stub** (`platform/stub/hal_stub.c`): no-op display/post/lightmap, local save file,
  used by `cave_host_tests` and `cave_stub_game` to prove the core builds/runs without any
  platform backend.

## 5. Capability profiles (`src/config.h`)

| Profile | Platform define | Key capabilities / defaults |
|---|---|---|
| Low | `CAVE_PLATFORM_PSP` | 480×272, 1-bit 5551 layers, HD layers off, post off, interp off, lightmap downscale 2, glow 64, fog 128×48, 1 mist band, polish only with `CAVE_PSP_POLISH`, depth `FG=0/MIST=0` default (shadows/hero-light/tint on), audio XM + synthesized thunder |
| Mid | `CAVE_PLATFORM_VITA` | 960×544 (scale 2), HD layers 512×272, post grade optional (default off), interp off default, downscale 1, glow 128 (outer .90/.28), fog 256×96, 2 mist bands, depth all on, OGG music, Vita boot stage logs, title back quits |
| High | `CAVE_PLATFORM_PLAYOS` | full-bleed 4× (or `CAVE_WINDOW`), HD layers, post shader (device default on), interp on, refresh 60/120, downscale 1 device / 2 desktop, glow 128 + wide third ring, fog 256×96, 2 mist bands, depth all on, lifecycle/pacing/storage, wall-clock FPS |
| Stub | `CAVE_PLATFORM_STUB` | no platform features, used for tests/proof |

Legacy options remain valid overrides (`-DCAVE_LIGHTS=0`, `-DCAVE_POST=OFF`,
`-DCAVE_INTERP=OFF`, `-DCAVE_ZOOM=OFF`, `-DCAVE_DEPTH=OFF` + sub-gates,
`-DCAVE_HD_BACKDROP=OFF`, `-DCAVE_ZOOM_TEST_INDEX=0..3`, `CAVE_TEST`, `TITLE_TEST`,
`FRAMES=…`, `CAVE_FIXED_SEED=…`, `CAVE_PLAYOS_REFRESH=60|120`). Build systems set the
platform macro (`CAVE_PLATFORM_PLAYOS/VITA/PSP`) and pass explicit options; `config.h`
supplies per-profile defaults when an option is omitted.

The `CAVE_HAVE_*` capability macros replace the old platform checks in core code:
`CAVE_HAVE_HD_LAYERS`, `CAVE_HAVE_SCREEN_CAMERA`, `CAVE_HAVE_POST_PASS`,
`CAVE_HAVE_VIDEO_BOUNDS`, `CAVE_HAVE_POLISH_FX`, `CAVE_HAVE_WIDE_GLOW`,
`CAVE_HAVE_HD_LAYERS`, `CAVE_HUD_FPS_WALLCLOCK`, `CAVE_AUDIO_OGG`,
`CAVE_AUDIO_THUNDER_SYNTH`, `CAVE_LOG_BOOT_STAGES`, `CAVE_TITLE_BACK_QUITS`,
`CAVE_SAVE_LOG`, `CAVE_CREDITS_PLATFORM_LINE`, `CAVE_NEXT_CAVE_HINT`.

## 6. Render order and invariants

`src/scene.c` defines the only gameplay/title draw sequence:

```
hal_frame_begin()
  gameplay:
    hal_screen_begin(); drawBackdrop(); hal_screen_end()
    drawWorld(t)
    hal_screen_begin()
      drawLighting(t)                    # HAL lightmap + additive glow
      drawGameplayMist(t)                # CAVE_DEPTH && CAVE_DEPTH_MIST
      drawForeground(t)                  # CAVE_DEPTH && CAVE_DEPTH_FG
      drawPlayosVignette(); drawPlayosDust(t, 1)   # CAVE_HAVE_POLISH_FX
      drawHud(t, frame)
    hal_screen_end()
  title/credits/options: hal_screen_begin(); drawTitleScreen(); hal_screen_end()
hal_frame_end()
EndDrawing()
hal_frame_post_draw(frame)               # Vita screenshot hook etc.
```

Invariants preserved from earlier sprints: `render_prepare` before `camera_apply_render`;
camera/entity snap grid `q = viewZoomRender * hal_view_pixel_scale()`; `snap_world_px` for
entities; title `tkz = 3/ZOOM` untouched; HUD/menus in 480×272 logical space; fixed 60 Hz
logic with optional render interpolation; fixed-seed levels unchanged (host test checksum +
golden CAVE_TEST logs).

## 7. Build, tests, tooling

```sh
# PlayOS
playos build . --profile device --variant es3 --build-dir build-playos-device
$PLAYOS_SDK/scripts/build-desktop.sh . /tmp/desk
# PSP
make NATIVE=1 FRAMES=600 VSYNC=1
# Vita entry stays the same path (sources under src/ + platform/vita)
cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
```

- `tools/check-core-guards.sh` — fails if platform tokens/includes leak into `src/`
  (`config.h` excluded).
- `tools/check-parity.sh <actual> <baseline>` — normalizes timing/random-seed lines and
  diffs golden logs. `baseline/` holds pre-refactor desktop CAVE_TEST/TITLE_TEST logs.
- `tools/build-matrix.sh` — host tests + stub proof, PlayOS desktop/device, PSP arms,
  warning counts, PSP preprocessed token check.
- `tools/capture-probes.sh` — fixed-frame Xvfb screenshots for desktop probes.
- Host tests: `cmake -S . -B build-host-tests -DPLAYOS_PROFILE=desktop -DCAVE_HOST_TESTS=ON`
  then `cmake --build build-host-tests --target cave_host_tests cave_stub_game` and
  `ctest --test-dir build-host-tests --output-on-failure`. Covers hash/math, tile/floor
  scan, depth sort, camera snap/spring, fixed-seed level determinism, save roundtrip.

See [`new-platform.md`](new-platform.md) for the checklist to add a target.
