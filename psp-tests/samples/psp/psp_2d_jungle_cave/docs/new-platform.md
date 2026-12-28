# Adding a new platform (after sprint-011 / JC-R1)

The game core under `src/` is platform-free. A new target is a new HAL backend + a capability
profile + a build recipe; gameplay/render/audio modules stay untouched.

## 1. Pick a capability tier

Look at `src/config.h` and choose the closest existing profile (`CAVE_PLATFORM_PSP`,
`CAVE_PLATFORM_VITA`, `CAVE_PLATFORM_PLAYOS`, `CAVE_PLATFORM_STUB`). If the device resembles
one of them, reuse the profile logic and override only what differs (surface scale, HD
layers, post, interp, lightmap downscale, texture formats, audio formats, save API,
lifecycle, profiling). Add a new `CAVE_PLATFORM_<NAME>` branch only when a capability differs.

## 2. Implement the HAL backend

Copy `platform/stub/hal_stub.c` to `platform/<name>/hal_<name>.c` and implement every
function in `src/hal/hal.h`:

1. `hal_caps()` — fill `HalCaps` matching the profile.
2. Window/lifecycle: `hal_window_size`, `hal_init`, `hal_shutdown`, `hal_finalize`
   (close window or stay alive as appropriate), `hal_log_startup`.
3. Quit/events: `hal_should_quit`, `hal_window_should_close`, `hal_lifecycle_poll`,
   `hal_request_quit`, `hal_poll_input`, `hal_idle_tick`.
4. Pacing/fps: `hal_set_pacing`, `hal_pacing_target`, `hal_interp_mode`,
   `hal_sample_fps`, `hal_fps_timer_reset`.
5. Framebuffer/post: `hal_frame_begin`, `hal_frame_end`, `hal_post_active`,
   `hal_frame_post_draw`.
6. Display/cameras: `hal_screen_begin/end`, `hal_screen_camera`, `hal_world_camera`,
   `hal_screen_bounds`, `hal_video_scale`, `hal_view_pixel_scale`.
7. Resources: `hal_texture_format` (map `CAVE_TEX_5551/8888` to the platform hint or
   no-op), `hal_lightmap_*` (wrap the platform 2D lightmap backend; `CaveLight` matches
   `PspLight2D` layout), `hal_save_read/hal_save_write` (path + write semantics).
8. Profiling: `hal_profile_reset/dump`, `hal_swap_ms_total`, `hal_swap_calls` (no-ops are
   acceptable).

Rules: platform headers/SDKs stay inside `platform/<name>/`; do not put platform `#if`s in
`src/`; keep hot-path overhead low (HAL calls are per-frame/setup, not per sprite). A new
asset header (e.g. OGG blob) belongs under `assets/` and is selected via a capability in
`config.h` (see `CAVE_AUDIO_OGG`).

## 3. Wire the build

List the core modules from `CMakeLists.txt`'s `CAVE_MODULE_SOURCES` plus
`platform/<name>/hal_<name>.c` and any adapters. Include dirs: `src`, `platform/include`,
`assets`, the platform's own headers. Define `CAVE_PLATFORM_<NAME>=1` and pass any option
overrides (legacy names are documented in `docs/architecture.md`). Keep a thin entry point
in the repository (see root `CMakeLists.txt`, `Makefile`, `vita/CMakeLists.txt`) and preserve
existing build commands.

## 4. Verify

```sh
bash tools/check-core-guards.sh              # no platform tokens in src/
bash tools/build-matrix.sh                   # existing targets still build 0 warnings
# interactive/tests on the new target:
#   CAVE_TEST / TITLE_TEST fixed-seed runs, compare logs with tools/check-parity.sh
#   one full boot + gameplay smoke test, measure fps / memory / VRAM
```

- Fixed-seed `CAVE_TEST` 600f and `TITLE_TEST` 150f logs must match the shared
  `baseline/` lines (timing/random-seed lines are normalized by the parity tool).
- Check texture format hints, POT textures, VRAM/fill budgets on constrained devices.
- Run the host tests (`CAVE_HOST_TESTS=ON`) after profile changes.
- Update `docs/index.md`, `docs/memory-map.md` and the relevant sprint/architecture notes
  with the new platform's capabilities, commands and any measured budgets.

## Reference: current backends

| Target | Backend | Notes |
|---|---|---|
| PSP | `platform/psp/hal_psp.c` | 1× logical surface, 5551 1-bit layers, lightmap downscale 2, PSP counters, local+`host0:` saves |
| PS Vita | `platform/vita/hal_vita.c` | 2× surface, v2d post grade, Vita light2d, ux0 save path, OGG music |
| PlayOS | `platform/playos/hal_playos.c` | full-bleed 4×, post shader, 60/120 Hz interp, lifecycle + atomic save, XM music |
| Stub | `platform/stub/hal_stub.c` | headless proof; host unit tests + `cave_stub_game` |
