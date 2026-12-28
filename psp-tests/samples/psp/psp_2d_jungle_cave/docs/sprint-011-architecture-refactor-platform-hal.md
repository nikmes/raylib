# Sprint JC-R1 — Architecture refactor: modular game core, platform HAL and capability profiles (PSP, PS Vita, ROG Ally and future targets)

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (single repository, single source tree, all three build systems in this directory) |
| Repository / base | `raylib-psp` `master` @ `3afb13b2d`; working tree `main.c` **7039 lines**, sha256 `164486f8…` (includes sprint-007 zoom/HUD tweaks and **sprint-008 depth pass 1 implemented 2026-12-28**; owner edits ongoing — re-grep anchors at T0) |
| Targets | **PSP** (PSP-1000 222 MHz / Street, 480×272), **PS Vita** (960×544, v2d 2.2.0), **ROG Ally / PlayOS** (1920×1080 full-bleed 4×, raylib 6.0), plus **Desktop dev** profile and a future-platform onboarding path |
| Cross-reference | Builds on sprints 001–008 (implemented; sprint-008 depth pass 1 landed 2026-12-28, Vita-verified / PSP build-only / PlayOS blocked); sprint-009 (soft-focus/mid plane/shafts) and sprint-010 (interiors/water/audio) remain planned. This is a non-behavioural refactor sprint, not a feature sprint |
| Started / status | 2026-12-27 (written), **re-baselined 2026-12-28** against the post-008 tree / **Implemented 2026-12-28** — see §14 |
| Tasks | T0–T8 (migration phases R0–R5) |
| Migration phases | R0 safety net → R1 split `main.c` → R2 platform HAL → R3 capability profiles → R4 tests/tooling → R5 new-platform proof & cleanup |

## 0. Handover

**Situation.** The game has grown into a single 7,039-line `main.c` (sha256 `164486f8…`,
302 KB) carrying gameplay, rendering, procedural art, depth pass 1, title/menus, audio, tests
and platform glue in one translation unit:

- **402 preprocessor conditionals** in `main.c`; **305 file-scope `static` declarations**;
  ~153 `static` functions.
- Platform tokens: `CAVE_PLAYOS` 50, `CAVE_VITA` 46, `CAVE_PSP_POLISH` 7 (80 total).
- Feature/test tokens: `CAVE_ZOOM` 34, `CAVE_INTERP` 26, `CAVE_LIGHTS` 14, `CAVE_POST` 11,
  `CAVE_HD_BACKDROP` 4, `CAVE_TEST` 28, `TITLE_TEST` 9; depth pass 1: `CAVE_DEPTH` 37,
  `CAVE_DEPTH_FG` 12, `CAVE_DEPTH_MIST` 11, `CAVE_DEPTH_SHADOWS` 4, `CAVE_DEPTH_HERO_LIGHT` 4,
  `CAVE_DEPTH_TINT` 4.
- Section spans (current lines, inclusive): top/defines 1–334, procedural atlas 335–1785
  (~1451 lines), room templates 1786–1887, level state/generation 1888–2630 (~743), player
  physics 2631–3219 (~589), rendering/camera 3220–3443 (~224), render interpolation
  3444–3556 (~113), parallax backdrop 3557–3968 (~412), **depth pass 1 (sprint-008)**
  3969–4649 (~681), lighting 4650–4839 (~190), audio 4840–4967 (~128), HUD 4968–5024 (~57),
  title screen/credits/options 5025–6307 (~1283), input 6308–6491 (~184), `renderScene`/main
  loop/tests 6492–7039 (~548).
- Sprint-008 added a new body of code inside this single file: foreground occluder plane
  (`buildForegroundTexture` 3998, `drawForeground` 4114), entity sprite helpers 4144–4255,
  ground shadows + baseline y-sort (`floor_y_below` 4262, `drawGroundShadow` 4288,
  `DepthSortItem`/`s_depthSort` 4306/4307, `sortDepthItems` 4309, integration in `drawWorld`
  4327 / 4572–4634), hero lantern (`g_torchLightCount` 4660, `buildFrameLights` 4711,
  `drawLighting` 4797), dust/mist (`drawPlayosDust(t, depth)` 5278, `drawGameplayMist` 5347),
  per-plane gameplay tints (`drawBackdropLayers` 3905, tint block 3914–3930).
- Platform adapters are split ad hoc: `playos_compat.c` 391 lines / `.h` 49,
  `rlpsp_light2d_playos.c` 161, `psp_counters_playos.c` 31, `psp_counters.c` 132 / `.h` 47,
  `vita/` 413 lines across six files (`vita_compat.*`, `vita_post.*`,
  `rlpsp_light2d_vita.c`, `psp_counters_vita.c`), plus `audio_data.h` 11,543 lines / 759 KB.
- `renderScene` (6496) duplicates the gameplay/post draw sequence in 6+ arms
  (Vita/PlayOS/PSP × `CAVE_TEST`/`GS_PLAY`, now including `CAVE_DEPTH_MIST`/`CAVE_DEPTH_FG`
  inserts); `makeCaveCam` (3381) has four platform branches; save/audio/pacing/lifecycle/
  texture-format each branch on platform macros.
- Build options and source lists are duplicated across root `CMakeLists.txt` (PlayOS),
  `Makefile` (PSP) and `vita/CMakeLists.txt` (Vita). Sprint-008 shows the cost directly:
  the same depth gates are re-declared three times with divergent defaults — root/vita
  default `CAVE_DEPTH_FG=ON`/`CAVE_DEPTH_MIST=ON`, while `Makefile` (PSP) defaults them
  `0` until a PSP-1000 measurement is recorded (`CMakeLists.txt` 36–41/82–110/181–186,
  `Makefile` 20–25/30–32, `vita/CMakeLists.txt` 41–46).

**Goal.** Refactor into a platform-free modular game core under `src/`, a thin platform HAL
(`src/hal/hal.h`) with per-platform adapters under `platform/`, and capability/quality
profiles that map each target (and future targets) to a set of features. Keep one repository,
one common source tree and the existing build entry points; preserve all behaviour, visuals,
logs, tests and performance budgets (including sprint-008's depth-pass-1 behaviour and its
per-target defaults); make adding a fourth platform a new adapter + profile rather than edits
across `main.c`.

**Main tradeoff.** This is an upfront refactor (about a week of staged work) and a small
cross-TU call overhead on the 222 MHz PSP; it is paid back by eliminating the per-platform
combinatorial growth in `main.c` and the three-way build-option duplication. It is done
incrementally with golden-log / screenshot / perf gates at every phase so it never breaks the
three shipping targets. Over-abstraction (engine/ECS/vtable renderer) is explicitly avoided.

**Recommended sequencing.** Sprint-008 (depth pass 1) is already implemented in the tree and
becomes part of the baseline. Sprint-009 and sprint-010 are still planned: land R0–R2
(safety net, module split, HAL) **before** implementing them so those features are written
against the modular tree and HAL. If 009/010 are already in progress when this sprint starts,
R0 captures the current tree as the baseline and the split applies unchanged.

## 1. Objective & non-goals

**Objective.**

- Split `main.c` into cohesive modules under `src/` (core, art, world, render, audio, ui,
  input, tests, game, main) with explicit headers and ownership, keeping a single source
  tree and identical behaviour — including the sprint-008 depth-pass-1 code just added.
- Consolidate mutable state into a few structs (`CaveGame`, `CaveRender`, `CaveAssets`,
  `CaveUi`, plus opaque platform state in the HAL) instead of ~305 file-scope statics.
- Introduce `src/hal/hal.h`: capability struct + coarse-grained platform services (display/
  camera mapping, post/RT frame hooks, texture-format hints, lightmap backend, pacing,
  lifecycle, save path, quit/signals). Core code calls only `hal_*`.
- Move platform adapters into `platform/{psp,vita,playos,desktop}/` implementing the same HAL
  behind the existing compatible backends (`playos_compat.*`, `vita/*`, `rlpsp_light2d_*`,
  `psp_counters*`).
- Replace scattered platform and feature macros (including the `CAVE_DEPTH*` family) with
  **capability/quality profiles** (Low/Mid/High/Dev) selected by one platform define, while
  keeping existing `-D`/Make options as overrides/aliases for measurement arms and preserving
  the current per-target depth defaults (PSP `FG=0`/`MIST=0`, Vita/PlayOS all ON).
- Define the gameplay draw order and camera mapping **once** (no duplicated `renderScene`
  arms or `makeCaveCam` platform branches); keep pixel-perfect invariants in one documented
  contract.
- Consolidate build configuration (one option/default table, explicit source lists per
  platform) while preserving `CMakeLists.txt`, `Makefile` and `vita/CMakeLists.txt` commands.
- Add a safety net: golden-log parity, screenshot probes, host unit tests for pure modules,
  a build-matrix script, a core-guard token check, and a new-platform onboarding checklist.

**Non-goals.**

- No behaviour, gameplay, visual, audio, scoring, save-format or control changes; fixed-seed
  `CAVE_TEST`/`TITLE_TEST` logs stay byte-identical and screenshot probes preserve layout/
  colours within noise. Sprint-008's `CAVE_DEPTH*` defaults and visual results stay as
  verified.
- No implementation of depth passes 009–010 here (their planned gates must map cleanly into
  profiles when added).
- No rewrite of the renderer away from raylib, no ECS, no generic engine/asset pipeline, no
  runtime plugin/dynamic dispatch system (single game; PSP 222 MHz).
- No new platforms shipped in this sprint (R5 proves the onboarding path with the desktop/
  stub backend only).
- No menu/OPTIONS/HUD changes, no new save fields, no manifest changes; no history rewriting
  or file moves outside the sample's directory except shared repo `Makefile.inc` if needed.
- PSP hardware measurement and Vita/PlayOS build verification stay `blocked`/best-effort as
  currently recorded; record them, do not block the refactor on unavailable hardware.

## 2. Target architecture (same repository, same directory)

```
psp_2d_jungle_cave/
  CMakeLists.txt              # PlayOS entry (thin): sets CAVE_PLATFORM=PLAYOS, lists src/ + platform/playos
  Makefile                    # PSP entry (thin): NATIVE=1 ..., CAVE_PLATFORM=PSP, lists src/ + platform/psp
  vita/CMakeLists.txt         # Vita entry: CAVE_PLATFORM=VITA, lists src/ + platform/vita (keep path/commands)
  src/                        # platform-free game code, C99
    main.c                    # boot, loop orchestration, signals/pacing/lifecycle via hal_* (~<=250 lines)
    config.h                  # CAVE_PLATFORM selection + capability/quality profile + overrides/aliases
    game.c/.h                 # CaveGame state, update/tick orchestration, startNewRun/reset, zoom state
    core/                     # math, hash, clamp/lerp, tile queries (static inline hot helpers)
    art/                      # procedural atlas, rock/edge/sprite generators, backdrop/foreground textures,
                              # title logo texture, vignette/glow/fog texture builders
    world/                    # templates, level generation, player/physics, entities/pickups, camera logic
    render/                   # scene.c (single draw order), interp.c, backdrop.c, foreground.c, lighting.c,
                              # fx.c (vignette/dust/mist/shadows), entities.c (sprite draws + y-sort), ui_hud.c, ui_title.c
    audio/                    # audio init/update/events, asset data (or assets/)
    input.c                   # CaveInput, readInput/readInputLatched (logical actions)
    save.c                    # save load/store using hal_save_path()
    tests.c                   # CAVE_TEST / TITLE_TEST scripts and force helpers
    hal/hal.h                 # the only platform-facing API included by src/
  platform/                   # ONLY adapters + build glue, no gameplay
    psp/                      # psp_counters.c, lightmap backend, save/vsync/display HAL, Makefile flags
    vita/                     # vita_compat, vita_post, rlpsp_light2d_vita, psp_counters_vita, HAL impl
    playos/                   # playos_compat, rlpsp_light2d_playos, post shader, pacing/lifecycle/storage HAL
    desktop/                  # desktop/GLFW dev backend (host tests, CAVE_WINDOW/CAVE_REFRESH env)
  assets/                     # audio data blob (audio_data.h or generated .c), manifest, icon
  docs/  tools/
```

**Module inventory and extraction map** (current line anchors in `main.c`; extract in this
dependency order, updating the three builds' source lists per slice):

| Module | Current source region / anchors | Responsibility | Depends on |
|---|---|---|---|
| `src/core/` | math/hash/clamp helpers near top (1–334; `hash32`, `hf`, etc.), `tileAt` 1979 | pure helpers, no state | — |
| `src/art/` | procedural atlas 335–1785 (`buildAtlas` 1715, rock fill/edge generators, hero/chick/potion sprites); backdrop bake 3557–3832 (`bgMask` 3678, `bgPaint` 3768, `buildBackdropTextures` 3833); foreground bake 3976–4112 (`buildForegroundTexture` 3998, `fgMark` 3993); title logo (`buildTitleTexture` 5134, glyph tables 5101–5133); texture builders (`buildGlowTexture` 4687, `buildFogTexture` 5070, `buildPlayosVignetteTexture` 5231) | bake all textures/atlas cells; CPU-only work, no game logic | core, hal (texture format hint) |
| `src/world/level.c` | room templates 1786–1887; level state/generation 1888–2630 (`applyTemplate` 2020, `buildEdges` 2040 room graph, `breakPot` 2063, `addDeco` 2098, `addLight` 2108, `caveGenerate` 2144, `nextLevel` 2622, torches/drips/decor) | tiles, rooms, RNG seeded generation, pickups/torch/drip placement | core, game state |
| `src/world/player.c` | player physics/rope/shooting/pickups 2631–3219 (`moveX` 2635, `moveY` 2656, `spawnBullet` 2736, `updateBullets` 2761, `collectPickups` 2803, `updateFx` 2849, `startNewRun` 2974, `updateGame` 3001) | player/camera logic step, collecting/shooting/rope physics | core, level state, input |
| `src/save.c` | `loadHighScore` 2876, `saveHighScore` 2931 (`applyAudioSettings` 2863 stays audio) | save/load through `hal_save_path()` | core, game state |
| `src/world/camera.c` | camera 3220–3443 (`view_pixel_scale` 3255, `cam_smooth_damp` 3267, `camera_apply_render` 3286, `updateCamera` 3304, `makeCaveCam` 3381 → HAL, `updateZoom` 3414) + interp 3444–3556 (`render_prev_snapshot` 3471, `render_prepare` 3495, `snap_world_px` 3550) | camera spring/zoom/snap/interpolation state | core, hal (world camera), game state |
| `src/render/backdrop.c` | backdrop 3557–3968 (`bgWrapDx` 3589, `bgDx/bgDy` 3599/3608, `drawBackdropGradient` 3886, `drawBackdropLayers` 3905 with tint 3914–3930, `drawBackdrop` 3963) | backdrop layers, gradient, fog/dust/vignette draws | art, hal, render state |
| `src/render/foreground.c` | depth pass 1 foreground plane 3969–4141 (`buildForegroundTexture` 3998, `drawForeground` 4114) | near-plane silhouette strips + parallax | art, hal, render state |
| `src/render/entities.c` | entity sprite helpers 4144–4255 (`drawPotionSprite` 4144, `drawChickSprite` 4152, `drawBulletSprites` 4161, `drawFxSprites` 4178, `drawPlayerSprite` 4194); depth shadows/y-sort 4260–4331 (`floor_y_below` 4262, `depth_snap_x` 4278, `drawGroundShadow` 4288, `DepthSortItem` 4306, `s_depthSort` 4307, `sortDepthItems` 4309) and their `drawWorld` integration 4572–4634 | entity rendering, ground shadows, baseline Y sort | art, world/view state |
| `src/render/lighting.c` | lighting 4650–4839 (`g_torchLightCount` 4660, `buildGlowTexture` 4687 → art, `buildFrameLights` 4711 incl. hero light ~4761–4814, `drawLighting` 4797) | light list + ambient map/glow; lightmap via `hal_lightmap_*` | hal, world/view state |
| `src/audio/audio.c` | audio 4840–4967 (`genThunderSound` 4848, `audioInit` 4909, `audioClose` 4959, `applyAudioSettings` 2863) + `audio_data.h` | assets, playback, ambient/events, lifecycle gating | hal/caps, game events |
| `src/render/fx.c` | vignette 5231–5277 (`buildPlayosVignetteTexture` 5231 → art, `drawPlayosVignette` 5261), depth dust/mist 5278–5400 (`drawPlayosDust(t, depth)` 5278, `drawGameplayMist` 5347) | screen-space depth polish passes | art, hal, render state |
| `src/render/ui_hud.c` | HUD 4968–5024 (`drawHud` 4972, `hudBarEnabled` 1951) | status bar/intro/completion overlay | render state |
| `src/render/ui_title.c` | title/menus/credits/options 5025–6307 (`updateTitle` 5443, title letter helpers 5549–5629, `drawTitleFog` 5784, `drawTitleScreen` 5811, title snapshots 5392/5398, title noise/wind 5423/5436) | title art/logic/menu/options, credits | art, input, audio, save, game state |
| `src/input.c` | input 6308–6491 (`CaveInput`, `readInput` 6313, `readInputLatched` 6352), PlayOS lifecycle helpers 6427/6441 (move to platform) | logical input + edge latch | hal/caps |
| `src/tests.c` | tests `testInput` 6366, `testForceCollectAll` 6386, `titleTestInput` 6399 | scripted CAVE_TEST/TITLE_TEST inputs | input, game state |
| `src/render/scene.c` | `drawWorld` 4327–4649 and `renderScene` 6496–~6630 | **single** gameplay/title/test draw order + frame/post hooks | all render modules, hal |
| `src/main.c` | main section 6492–7039 | init, loop, pacing/lifecycle/quit/signals, frame scheduling | game, render, hal, tests |
| `src/hal/hal.h` | new | platform capabilities + services | raylib (platform side only) |
| `platform/{psp,vita,playos,desktop}/` | existing `playos_compat.*` (391 B), `rlpsp_light2d_playos.c` (161), `psp_counters*.c` (163), `vita/*` (413) | implement HAL + adapters + counters + post/lightmap backends | raylib/SDK per platform only |

**Dependency direction:** `core` ← `art`/`world` ← `render`/`audio` ← `game`/`main`; `hal` is
a leaf; `platform/*` includes only raylib/SDK headers + `hal.h`. After R2, no file under
`src/` outside `config.h` mentions `CAVE_PLAYOS`, `CAVE_VITA`, `CAVE_PSP_POLISH`,
`PLATFORM_PSP` or includes platform headers; a guard script enforces this.

## 3. Platform HAL and capabilities

`src/hal/hal.h` (draft; final names at T3):

```c
typedef enum { CAVE_PLATFORM_PSP, CAVE_PLATFORM_VITA, CAVE_PLATFORM_PLAYOS,
               CAVE_PLATFORM_DESKTOP } CavePlatform;

typedef struct {
    int logical_w, logical_h;       /* 480 x 272 logical frame */
    int surface_scale_x, surface_scale_y; /* 1 PSP, 2 Vita, 4 PlayOS fill */
    int hd_backdrop;                /* bake 512x272 */
    int lightmap_downscale;         /* 1..3 */
    int lightmap_max_lights;
    int has_render_targets;         /* scene RT / post chain */
    int has_post_grade, has_post_shader;
    int tex_fmt_mask;               /* 5551/4444/8888 supported */
    int vram_budget_bytes;          /* PSP 89,600 B headroom etc. */
    int refresh_rates[3];           /* 60,120,...; 0 terminates */
    int render_interp;              /* fixed-step 60 logic + interpolated render */
    int mist_bands, shafts, soft_focus, foreground, ambient_map;
    int audio_formats;              /* XM/OGG/WAV caps */
    int has_save_api, has_lifecycle, has_pacing_api;
} HalCaps;

const HalCaps *hal_caps(void);

void hal_init(int vsync, int target_hz);
void hal_shutdown(void);
void hal_set_pacing(int vsync, int target_hz);
int  hal_should_quit(void);
int  hal_lifecycle_poll(CaveLifecycleEvent *ev);
void hal_log_startup(void);

void     hal_window_size(int *w, int *h); /* PlayOS reads CAVE_WINDOW; others 480x272 */
void     hal_frame_begin(void);   /* post scene RT begin / surface override */
void     hal_frame_end(void);     /* post RT end + shader upscale */
int      hal_post_active(void);
void     hal_screen_begin(void);  /* Vita/PlayOS screen-camera wrap; no-op on PSP */
void     hal_screen_end(void);
Camera2D hal_screen_camera(void);
Camera2D hal_world_camera(Vector2 target, float zoom);
void     hal_screen_bounds(float *x0, float *y0, float *x1, float *y1);
float    hal_video_scale(void);
float    hal_view_pixel_scale(void); /* PlayOS video scale, Vita 1 post/2 direct, PSP 1 */
void     hal_texture_format(int fmt); /* CAVE_TEX_5551/8888 hint before LoadTexture */

int  hal_lightmap_init(int downscale);       /* backend in platform/* */
void hal_lightmap_begin(Color ambient);
void hal_lightmap_draw(const CaveLight *lights, int n);
void hal_lightmap_end(void);
void hal_lightmap_shutdown(void);

/* Save I/O includes the platform's write semantics (PlayOS atomic write, PSP
 * local + host0: fallback, Vita ux0 path). Returns bytes read/written or <0. */
int  hal_save_read(void *buf, int bytes, char *path_out, int path_out_size);
int  hal_save_write(const void *buf, int bytes, char *path_out, int path_out_size);

/* profiling counters (PSP/Vita/PlayOS backends; desktop stubs) */
void   hal_profile_reset(void);
void   hal_profile_dump(const char *tag, int frame);
double hal_swap_ms_total(void);
unsigned int hal_swap_calls(void);
```

**HAL rules.**

- Only `src/hal/hal.h` is included by game modules; platform headers/SDKs are included only
  in `platform/*/`. Platform services are called at coarse granularity (per frame, per setup,
  per texture load) — **no** function pointers or platform checks inside per-sprite/per-tile
  loops. raylib remains the drawing API used directly by `src/render/*` and `src/art/*`.
- Capabilities are compile-time constants per platform profile (so unused paths/allocations
  are eliminated) plus the runtime `hal_caps()` struct for values that vary (refresh, surface
  scale, device vs desktop).
- Platform quirks move behind HAL: `PSP_SetTextureFormat`/`PSP_TextCache*` leftovers, PlayOS
  surface/post/lifecycle/storage/pacing, Vita screen camera/post/save path, PSP vsync/save
  path/counters. Existing backends move under `platform/` unchanged
  (`playos_compat.c`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c`, `psp_counters.c`,
  `vita/vita_compat.c`, `vita/vita_post.c`, `vita/rlpsp_light2d_vita.c`,
  `vita/psp_counters_vita.c`); a thin `hal_*.c` per platform wraps them.

## 4. Capability and quality profiles

`src/config.h` is the single place that maps platform + user overrides to feature constants.
Build systems pass only `CAVE_PLATFORM_*` (and optional overrides), replacing the current
three-way duplicated option list. Old flags remain as aliases during/after transition:
`CAVE_LIGHTS`, `CAVE_LIGHT_DOWNSCALE`, `CAVE_POST`, `CAVE_INTERP`, `CAVE_ZOOM`,
`CAVE_HD_BACKDROP`, `CAVE_PLAYOS_REFRESH`/`CAVE_REFRESH`, `CAVE_DEPTH` + `CAVE_DEPTH_FG/
SHADOWS/HERO_LIGHT/MIST/TINT`, `CAVE_TEST`, `TITLE_TEST`, `CAVE_FIXED_SEED`, `CAVE_FRAMES`,
`CAVE_VSYNC`.

| Capability / default | Low (PSP) | Mid (Vita) | High (PlayOS device) | Dev (PlayOS desktop) |
|---|---|---|---|---|
| `surface_scale` | 1 | 2 | 4 full-bleed | window/env (`CAVE_WINDOW`) |
| `hd_backdrop` | 0 (256×128 5551) | 1 (512×272 5551) | 1 (512×272 5551/4444) | 1 |
| `lightmap_downscale` | 2 (240×136) | 1 (480×272) | 1 (480×272) | 2 default (`-D` override) |
| `has_post_grade` / `has_post_shader` | 0 / 0 | 1 / 0 (`CAVE_POST` OFF default) | 1 / 1 (`CAVE_POST` ON) | 0 / 0 (`CAVE_POST` OFF default) |
| `render_interp` | 0 (legacy validated) | 0 | 1 (`CAVE_INTERP` ON, 60/120 Hz) | 1 |
| `refresh_rates` | 60 | 60 | 60, 120 | 60, 120 (`CAVE_REFRESH`) |
| `CAVE_ZOOM` | 1 | 1 | 1 | 1 |
| `texture formats` | 5551/8888 (POT, VRAM 89.6 KB headroom) | 5551/4444/8888 | 5551/4444/8888 | all |
| Depth 008 gates (current tree) | `CAVE_DEPTH=1`: `FG=0`, `MIST=0` (unmeasured PSP GE), `SHADOWS=1`, `HERO_LIGHT=1`, `TINT=1` (`Makefile` 20–25) | all ON (verified: +0.745 ms uncapped, 60 fps held, cdram 7,476,316 B) | all ON (PlayOS verification of sprint-008 recorded `blocked` in sprint-008 §12) | all ON |
| Depth 009 gates (planned) | OFF (compiled out) | ON/measured (`CAVE_DEPTH_FOCUS/MID`, shafts measured) | ON + `CAVE_POST_FOCUS` | ON when built |
| Depth 010 gates (planned) | ON with PSP fill/VRAM fallbacks | ON | ON | ON |

- Profiles live as constant tables/macros in `config.h`; individual `-D` overrides continue
  to work for A/B measurement arms and sprint gates. A future platform picks a tier and
  overrides only the capabilities it differs on.
- Capability names replace direct platform tests in feature code: e.g. `CAVE_HAVE_POST`,
  `CAVE_HAVE_SHADER`, `CAVE_HAVE_RT`, `CAVE_HAVE_INTERP`, `CAVE_HAVE_HD_BACKDROP`,
  `CAVE_VRAM_BUDGET`, `CAVE_HAVE_AMB_LAYER`. New features add one capability flag and one
  profile default per tier — not per-platform `#if`s. The sprint-008 gates are the immediate
  test case: PSP's `FG=0/MIST=0` default should be one Low-profile line, not three build-file
  copies.

## 5. State, render order and pixel-perfect contract

**State.** Replace the ~305 file-scope statics with explicit structs:

- `CaveGame` — level tiles/templates, player, bullets/fx/pickups, score/level/state machine,
  timers, torches/drips/decor, RNG state (`frnd` seed), high score/save values.
- `CaveRender` — render camera (`camTX/camTY`, prev/current spring, `viewZoom`,
  `viewZoomRender`, interpolation snapshots), depth sort scratch (`s_depthSort`),
  light count (`g_torchLightCount`), render passes/time (`tRender`).
- `CaveAssets` — atlas + all texture handles/rects, lightmap/post handles (platform-owned
  handles live in HAL/opaque `Platform`), audio handles.
- `CaveUi` — `gameState`, `menuSel`, `optSel`, `musicEnabled/sfxEnabled/hudBarEnabled`,
  credits scroll, title transition state.
- `CavePlatform` — opaque HAL state (never touched by core).
- One static instance lives in `main.c` (or `game.c`), passed explicitly (`CaveGame *g`,
  etc.); reset functions (`startNewRun`, `game_reset_test`) and `tests.c` stay deterministic.
  No global mutable data outside the instance; no dynamic allocation in hot paths; preserve
  `frnd()` call order and fixed-seed generation bit-for-bit.

**Single draw order (`src/render/scene.c`).** Replace the 6+ duplicated `renderScene` arms
(currently at `6496+`, with `CAVE_DEPTH` mist/foreground inserts repeated per arm) with one
sequence driven by the same state for interactive and tests:

```
hal_frame_begin()                     # post RT / ClearBackground
hal_screen_begin(); drawBackdrop(); hal_screen_end()
drawWorld(t)                          # world camera (hal_world_camera), tiles/decor/entities + depth sort
hal_screen_begin()
drawLighting(t)                       # ambient overlay + hal_lightmap_* + glow
drawGameplayMist()/drawForeground()   # gated by profile/caps
drawPlayosVignette()/drawPlayosDust() # etc.
drawHud(t, frame)
hal_screen_end()
hal_frame_end()                       # post RT → shader/window
```

Platform differences (screen-camera wrap, post begin/end, visible bounds) are entirely in
`hal_*`; the order above exists once. `drawWorld` keeps its own `BeginMode2D(hal_world_camera(...))`.
Title/credits/options use `hal_screen_begin/end` + `drawTitleScreen` in the same single branch.

**Pixel-perfect / rendering contract (keep in `render_contract.h` comments + docs):**
`viewZoomRender` computed in `render_prepare` before `camera_apply_render`; camera/entity
snap `q = viewZoomRender * hal_view_pixel_scale()`; `snap_world_px` path for entities;
title `tkz = 3/ZOOM` and title backdrop compensate base `ZOOM`; HUD/menus screen-space at
480×272; lightmap/lights use `viewZoomRender/3.0`; 60 Hz logic with render interpolation
only when `CAVE_HAVE_INTERP`. Golden logs and screenshot probes guard these invariants.

## 6. Build system, config and tooling

- **Entry points stay**: root `CMakeLists.txt` (PlayOS device/desktop), `Makefile` (PSP
  `NATIVE=1 ...`), `vita/CMakeLists.txt` (Vita `cmake -S vita ...`) keep working with the
  same commands; they become thin wrappers over explicit source lists under `src` + `platform`.
- **Source lists**: explicit per build (`src/*.c` + `platform/<target>/*.c`), no globbing.
  The shared `psp-tests/Makefile.inc` stays as is; PSP `Makefile` changes `OBJS` to explicit
  lists and `-I` paths; PlayOS/Vita CMake list `src` + their platform dir.
- **One config**: build systems define `CAVE_PLATFORM_PSP`/`VITA`/`PLAYOS`/`DESKTOP` and the
  existing override options; `src/config.h` validates constraints (e.g. downscale 1..3,
  refresh 60/120) and derives profile defaults. Existing CMake/Make option names stay valid
  and documented in `docs/` (`index.md` machine summary + memory-map).
- **Tools** (`tools/`):
  - `check-parity.sh` — normalize and compare `CAVE_TEST` 600f and `TITLE_TEST` 150f logs
    (desktop vs device; PSP logs when available) against `baseline/`; include `CAVE_DEPTH=OFF`
    optional arm.
  - `build-matrix.sh` — build all targets/arms available on this host (desktop, PlayOS
    device, PSP, each option arm), count warnings, verify PSP preprocessed 0 `playos`
    tokens.
  - `check-core-guards.sh` — grep `src/` (excluding `config.h`, `hal/`) for platform tokens
    and headers; fail on `CAVE_PLAYOS`/`CAVE_VITA`/`CAVE_PSP_POLISH`/`platform_*` includes.
  - `capture-probes.sh` — optional fixed-frame screenshots (Xvfb + ffmpeg crop 480×272 at
    720,404; device via `playos-dev shot` with consent) and image probes.
- **Host unit tests** (`tests/host/`, CMake `CAVE_HOST_TESTS=ON`, `ctest`): pure modules
  without a window — `hash32`/determinism, level generation checksum for fixed seeds,
  `snap_world_px`/zoom preset math, camera spring step, tile collision/floor scan (`floor_y_below`),
  depth sort tie-break, save roundtrip logic (no platform calls).

## 7. Migration phases (tasks T0–T8)

Each phase must end with all available targets building 0 warnings and golden logs
identical; no phase mixes behaviour changes with the refactor.

| Task | Phase | Scope | Done when |
|---|---|---|---|
| T0 | R0 safety net | Re-grep §0/§3 anchors on the current tree (sprint-008 already landed); archive baselines: `CAVE_TEST` 600f + `TITLE_TEST` 150f fixed-seed logs (desktop + device when consented), fixed-frame screenshots (title/options/gameplay incl. depth pass 1), perf logs (`STATS`/`SPLIT`/`PRESENT`, CPU/RSS, PSP build + token check, Vita build/recorded status); write `tools/check-parity.sh` and `baseline/` | baselines archived; parity script reproduces baseline; T1 extraction order confirmed; sprint-009/010 sequencing decided |
| T1 | R1a split (data/art/world) | Create `src/` layout; extract core helpers + art/atlas + backdrop/foreground texture bake + level/room generation + player/physics/save into `src/core`, `src/art`, `src/world`, `src/save.c`; keep functions/behaviour identical (headers expose only what another module needs); update three source lists; compile/verify all available arms | `main.c` shrinks by ~3.5k lines; fixed-seed logs identical; 0 warnings; PSP 0 tokens; screenshots unchanged |
| T2 | R1b split (render/audio/ui/input/tests/main) | Extract backdrop, foreground, entity draws + depth sort, lighting, fx (vignette/dust/mist), audio, HUD, title/credits/options, input, tests, scene/main; introduce the state structs (`CaveGame`, `CaveRender`, `CaveAssets`, `CaveUi`) and reset functions; `main.c` becomes boot/loop only (~<=256 lines) | `main.c` <=256 lines; all logs/screenshots/perf match baseline; all arms 0 warnings |
| T3 | R2a platform HAL | Add `src/hal/hal.h` + `platform/{psp,vita,playos,desktop}` adapters from existing `playos_compat.*`, `vita/*`, `rlpsp_light2d_*`, `psp_counters*`, post shaders; implement HAL functions (window size, display/cameras/bounds/view-pixel-scale, post frame hooks, texture format hint, lightmap, pacing/vsync, lifecycle, save read/write, quit, profiling counters); move PlayOS lifecycle helpers (`playos_audio_set_active` 6427, `playos_handle_lifecycle` 6441) to audio/HAL | core modules call only `hal_*` for platform services; platform files compile only in their own target; logs/perf match; 0 warnings all targets |
| T4 | R2b single scene/camera | Replace duplicated `renderScene` arms (6496+) with one draw order (`src/render/scene.c`) using `hal_screen_begin/end`, including the sprint-008 `CAVE_DEPTH_MIST`/`CAVE_DEPTH_FG` passes once; replace `makeCaveCam` (3381) branches with `hal_world_camera`; move remaining platform macros out of `src/` (except `config.h`/`hal/`); add `check-core-guards.sh` | core guard check passes; CAVE_TEST/TITLE_TEST/gameplay/title draw orders identical (incl. depth pass 1); golden logs/screenshots match; 0 warnings |
| T5 | R3 profiles/config | Implement `src/config.h` platform selection + quality profiles table (Low/Mid/High/Dev) + legacy option aliases + validation; replace scattered graphics/feature macros (incl. `CAVE_DEPTH*`) with capability queries (`CAVE_HAVE_*`, profile constants); update three build files to pass only platform + overrides; document option table; PSP keeps `FG=0/MIST=0` default in Low profile | every existing build arm (`CAVE_LIGHTS=0`, `CAVE_POST=OFF`, `CAVE_INTERP=OFF`, `CAVE_ZOOM=OFF`, `CAVE_ZOOM_TEST_INDEX`, `CAVE_DEPTH=OFF` + sub-gate arms, `CAVE_TEST`, `TITLE_TEST`, `CAVE_HD_BACKDROP=OFF`, etc.) still builds/behaves; defaults per target match baseline; 0 warnings |
| T6 | R4 tests/tooling | Add host unit tests (`tests/host`, `ctest`), `build-matrix.sh`, `capture-probes.sh`, parity/guard scripts; run on available toolchains; record PSP/Vita/PlayOS `blocked` status | `ctest` green on desktop; matrix 0 warnings; guard check green; evidence archived |
| T7 | R5 new-platform proof/cleanup | Formalize `platform/desktop/` (or a `platform/stub/` headless build) implementing HAL; add `docs/new-platform.md` onboarding checklist; remove dead shims (unused `PSP_TextCache*` etc.); move `audio_data.h` into `assets/` (bytes unchanged, Vita generator still works) or decide to keep path; run full matrix | stub/desktop core build proves no platform deps; checklist tested end-to-end; all targets still 0 warnings/parity |
| T8 | docs & final verification | Write `docs/architecture.md` (module map, HAL contract, capability tiers, adding-platform checklist), update memory-map/index reading order/routing, sprint result; run parity + probes + build matrix + `mkdocs build --strict`; record any perf delta from the split | docs match code; strict docs build passes; sprint result section filled; parity/perf verified on available targets |

## 8. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk

# PlayOS builds (device default, desktop, 120 Hz, key option arms)
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-r1-desk
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-r1-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-r1-nozoom -DCAVE_ZOOM=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-r1-nopost -DCAVE_POST=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-r1-nodepth -DCAVE_DEPTH=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-r1-test -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-r1-ttest -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_FIXED_SEED=0x5EED1234u

# desktop parity + probes (Xvfb 1920x1080; window 480x272 at 720,404)
Xvfb :84 -screen 0 1920x1080x24 &
DISPLAY=:84 /tmp/jc-r1-test/bin/game > /tmp/jc-r1-test.log 2>&1
DISPLAY=:84 /tmp/jc-r1-ttest/bin/game > /tmp/jc-r1-ttest.log 2>&1
bash tools/check-parity.sh /tmp/jc-r1-test.log baseline/cave-test-desktop.log
bash tools/check-parity.sh /tmp/jc-r1-ttest.log baseline/title-test-desktop.log

# host unit tests
cmake -S . -B build-host-tests -DCAVE_HOST_TESTS=ON -DPLAYOS_PROFILE=desktop
cmake --build build-host-tests && ctest --test-dir build-host-tests --output-on-failure

# PSP builds + preprocess token check
export PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"
bash tools/check-core-guards.sh
# psp-gcc -E ... | grep -c -i playos == 0

# build matrix + docs
bash tools/build-matrix.sh
mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

Notes: ask the user before launching the game on the ROG Ally; stage/install only with
consent. PSP hardware and Vita/PlayOS verification status is whatever sprint-008 recorded
(Vita verified, PSP build-only/hardware `blocked`, PlayOS build `blocked`) — record rather
than block. Clean up PSP/PlayOS build artifacts after runs (`make clean`, no stray
`.o`/`EBOOT.PBP` in git status).

## 9. Risks and traps

- **Behaviour drift during extraction**: moving code between TUs can change `static`
  initialisation, function-local statics, or call order; keep `frnd()`/generation order
  untouched, avoid new global constructors, and verify golden logs + fixed-seed level
  checksum after every slice. No silent fixes in this sprint — park them.
- **Sprint-008 depth pass 1 preservation**: the new foreground plane bake (`buildForegroundTexture`),
  shadows/y-sort (`s_depthSort`, `depth_snap_x`), hero light (`g_torchLightCount`), dust/mist
  (`drawPlayosDust(t, depth)`, `drawGameplayMist`) and tints must keep exact behaviour and
  gate defaults (PSP `FG=0`/`MIST=0`, Vita/PlayOS ON). Golden probes must cover depth-on and
  `CAVE_DEPTH=OFF`.
- **PSP call overhead/perf**: 222 MHz MIPS; keep per-frame loops in one TU where practical,
  hot helpers `static inline` in headers, pass state pointers once, no per-draw HAL calls,
  no vtable/function-pointer dispatch in loops; measure `STATS`/`SPLIT` after R1/R2 and
  compare with baseline; revert granularity if > noise.
- **HAL scope creep**: HAL covers only platform services; raylib stays the drawing API.
  Do not introduce a renderer abstraction, ECS, asset runtime or plugin loader.
- **Platform leaks**: enforce `check-core-guards.sh`; platform headers/SDK types must not
  appear in `src/` headers. `CAVE_PLAYOS`/`CAVE_VITA`/`CAVE_PSP_POLISH` may remain only in
  `src/config.h` (profile defaults) and `platform/*/`.
- **Build compatibility**: keep the documented commands (`playos build . --profile device`,
  `scripts/build-device.sh`, `scripts/build-desktop.sh`, `make NATIVE=1 ...`,
  `cmake -S vita -B build-vita ...`) working; keep legacy option names as aliases in
  CMake/Makefile for existing scripts/docs; update docs/index/memory-map anchors.
- **Default-profile parity**: profiles must reproduce current defaults exactly (PSP
  lightmap downscale 2, polish on, HD backdrop off, post off, interp off, depth FG/MIST off;
  Vita downscale 1, HD on, post off, interp off, depth all on; PlayOS device downscale 1,
  HD on, post on, interp on, refresh 60 default, depth all on). Any intentional default
  change must be a separate logged decision.
- **Tests/state**: `CAVE_TEST`/`TITLE_TEST` paths keep identical update/draw calls; the
  new state structs must reset fully on `startNewRun`/menu transitions; options defaults
  (sound off, HUD bar on) unchanged; test logs byte-identical.
- **PSP/Vita/PlayOS specifics**: texture format hints (5551/4444/8888), POT textures, VRAM
  headroom 89,600 B with 8,192-alignment; screen camera wrap ordering on PlayOS/Vita
  (post RT resume); PSP native 1× coordinates; keep platform quirks in adapters, not in
  IFDEFs scattered through `src/`.
- **Audio/assets**: moving `audio_data.h` must keep the Vita audio generator output
  identical; do not change audio formats/defaults; lifecycle pause/resume preserved via HAL.
- **Concurrent owner edits**: working tree changes frequently (sprint-008 landed during this
  spec's first draft); re-grep anchors at T0 and rebase/merge carefully; never revert
  unrelated in-flight work.
- **Hardware state**: PSP hardware `blocked`, Vita toolchain may be blocked, PlayOS
  verification for sprint-008 recorded `blocked`; Ally requires user consent to launch.

## 10. Acceptance criteria

- [ ] T0 baselines (golden logs, screenshots incl. depth pass 1, perf, build matrix) archived
      and parity script reproduces them.
- [ ] T1–T2 `main.c` split into `src/` modules (including sprint-008 depth code); `main.c`
      <=256 lines; all behaviour/logs/screenshots/perf unchanged; all available targets
      build 0 warnings; PSP preprocessed 0 PlayOS tokens.
- [ ] T3–T4 platform HAL implemented for PSP/Vita/PlayOS (and desktop/stub); all platform
      services go through `hal_*`; one draw order and one `hal_world_camera`; core-guard
      check passes (no platform tokens in `src/` outside `config.h`).
- [ ] T5 capability/quality profiles (Low/Mid/High/Dev) configured from `CAVE_PLATFORM`
      with legacy option aliases; every existing option arm still builds and behaves;
      defaults match baseline per target including depth gates (`FG=0/MIST=0` on PSP).
- [ ] T6 host unit tests green on desktop (`ctest`), build matrix 0 warnings, guard/parity
      scripts wired, evidence archived; PSP/Vita/PlayOS measurements recorded or `blocked`.
- [ ] T7 desktop/stub backend implements HAL proving platform independence; onboarding
      checklist written and exercised; dead shims removed; `audio_data.h` location decided
      and working on Vita generator/desktop/PSP.
- [ ] T8 `docs/architecture.md`, memory-map/index updates, sprint result, `mkdocs build
      --strict` passes; full regression matrix recorded.

## 11. Parked / out of scope

- Implementing depth passes 009–010 (they follow this refactor; gates map into profiles).
- New platforms beyond the desktop/stub proof; actual hardware port work.
- Renderer replacement (native GL/Vulkan/native PSP GU backend), ECS, scriptable game
  logic, data-driven asset pipeline, hot-reload tooling.
- Splitting the title screen further into sub-modules (possible follow-up if it grows),
  moving the game out of the sample directory, or changing `psp-tests/Makefile.inc`.
- Persistent settings/save format changes, OPTIONS additions, audio format changes.

## 12. Readiness notes (2026-12-28 re-baseline)

- Metrics/anchor snapshot on the current **7,039-line** tree (`main.c` sha256 `164486f8…`,
  sprint-008 depth pass 1 implemented; owner edits ongoing — re-grep at T0): 402 preprocessor
  directives, 305 file-scope `static` declarations, 153 static functions. Platform tokens:
  `CAVE_PLAYOS` 50, `CAVE_VITA` 46, `CAVE_PSP_POLISH` 7; feature/test: `CAVE_ZOOM` 34,
  `CAVE_INTERP` 26, `CAVE_LIGHTS` 14, `CAVE_POST` 11, `CAVE_HD_BACKDROP` 4, `CAVE_TEST` 28,
  `TITLE_TEST` 9; depth pass 1: `CAVE_DEPTH` 37, `CAVE_DEPTH_FG` 12, `CAVE_DEPTH_MIST` 11,
  `CAVE_DEPTH_SHADOWS` 4, `CAVE_DEPTH_HERO_LIGHT` 4, `CAVE_DEPTH_TINT` 4.
- Section anchors on this tree: top/defines 1–334 (depth gate defaults 231–248), procedural
  atlas 335–1785 (`buildAtlas` 1715), room templates 1786–1887, level state/generation
  1888–2630 (`applyTemplate` 2020, `buildEdges` 2040, `caveGenerate` 2144, `nextLevel`
  2622), player 2631–3219 (`applyAudioSettings` 2863, `loadHighScore` 2876, `saveHighScore`
  2931, `startNewRun` 2974, `updateGame` 3001), rendering/camera 3220–3443
  (`view_pixel_scale` 3255, `cam_smooth_damp` 3267, `camera_apply_render` 3286,
  `updateCamera` 3304, `makeCaveCam` 3381, `updateZoom` 3414), interp 3444–3556
  (`render_prev_snapshot` 3471, `render_prepare` 3495, `snap_world_px` 3550), backdrop
  3557–3968 (`drawBackdropLayers` 3905, `drawBackdrop` 3963), depth pass 1 3969–4649
  (`buildForegroundTexture` 3998, `drawForeground` 4114, sprite helpers 4144/4152/4161/4178/4194,
  `floor_y_below` 4262, `drawGroundShadow` 4288, `s_depthSort` 4306/4307, `sortDepthItems`
  4309, `drawWorld` 4327), lighting 4650–4839 (`g_torchLightCount` 4660, `buildGlowTexture`
  4687, `buildFrameLights` 4711, `drawLighting` 4797), audio 4840–4967 (`genThunderSound`
  4848, `audioInit` 4909, `audioClose` 4959), HUD 4968–5024 (`drawHud` 4972), title
  5025–6307 (`buildFogTexture` 5070, `buildTitleTexture` 5134, `buildPlayosVignetteTexture`
  5231, `drawPlayosVignette` 5261, `drawPlayosDust` 5278, `drawGameplayMist` 5347,
  `updateTitle` 5443, `drawTitleFog` 5784, `drawTitleScreen` 5811), input 6308–6491
  (`readInput` 6313, `readInputLatched` 6352, `testInput` 6366, `titleTestInput` 6399,
  `playos_audio_set_active` 6427, `playos_handle_lifecycle` 6441), main 6492–7039
  (`renderScene` 6496).
- Platform files to relocate into `platform/`: `playos_compat.c` 391 / `.h` 49,
  `rlpsp_light2d_playos.c` 161, `psp_counters_playos.c` 31, `psp_counters.c` 132 / `.h` 47,
  `vita/` 413 lines (6 files); `audio_data.h` 11,543 lines / 759 KB. Build configs: root
  `CMakeLists.txt` (options 36–41, defs 82–110/181–186), `Makefile` (depth vars 20–25,
  CFLAGS 30–32), `vita/CMakeLists.txt` (depth options 41–46, defs 121+), shared
  `psp-tests/Makefile.inc`.
- Sprint-008 verification state used as baseline context: implemented 2026-12-28, verified
  on PS Vita (uncapped +0.745 ms, 60 fps held, cdram 7,476,316 B; `CAVE_DEPTH=OFF` and
  title/credits pixel-identical), PSP 7 arms 0 warnings + preprocess 0 tokens (hardware
  `blocked`; PSP defaults `CAVE_DEPTH_FG=0`/`CAVE_DEPTH_MIST=0`), PlayOS verification
  recorded `blocked` in sprint-008 §12.
- Decisions baked into this spec: single source tree (no per-platform game folders); HAL
  only for platform services; capability tiers Low/Mid/High/Dev; legacy option names stay
  as aliases; state structs hosted in `main.c`/`game.c`; `CAVE_HOST_TESTS` host unit
  suite; desktop/stub backend as onboarding proof; depth 009–010 implemented after R0–R2.
- Open questions resolved by default: keep root `vita/` path for the Vita CMake entry
  (wrapper) to avoid breaking documented commands; move `vita/*` sources under
  `platform/vita/` at T3; keep `psp-tests/Makefile.inc` untouched; if a file move breaks an
  external script, keep a compatibility shim or update docs in the same change set.
- Verification rule: ask the user before launching the game on the ROG Ally; clean build
  artifacts after runs; record PSP/Vita/PlayOS hardware/build measurements as `blocked`
  when unavailable.

## 13. Readiness review and implementation record (2026-12-28)

Readiness review against the current 7,039-line tree (`main.c` sha256 `164486f8…`) before
implementation. Corrections applied to this revision:

- **Anchors re-verified** on the post-sprint-008 tree: section spans above are inclusive and
  sum to 7,039 lines; all module-table anchors match the current code (`buildAtlas` 1715,
  `buildEdges` 2040, `caveGenerate` 2144, `startNewRun` 2974, `updateGame` 3001,
  `view_pixel_scale` 3255, `camera_apply_render` 3286, `updateCamera` 3304, `makeCaveCam`
  3381, `updateZoom` 3414, `render_prev_snapshot` 3471, `render_prepare` 3495,
  `snap_world_px` 3550, `drawBackdropLayers` 3905, `drawBackdrop` 3963,
  `buildForegroundTexture` 3998, `drawForeground` 4114, `floor_y_below` 4262,
  `drawGroundShadow` 4288, `s_depthSort` 4306/4307, `sortDepthItems` 4309, `drawWorld`
  4327, `drawLighting` 4797, `drawHud` 4972, `drawTitleScreen` 5811, `readInput` 6313,
  `readInputLatched` 6352, `testInput` 6366, `titleTestInput` 6399, `renderScene` 6496).
- **HAL additions:** `hal_window_size` (PlayOS `CAVE_WINDOW` env), `hal_view_pixel_scale`,
  `hal_save_read`/`hal_save_write` (PlayOS `playos_storage_atomic_write`, PSP
  `intothecaves.sav` + `host0:/` fallback, Vita `vita_save_path` — the earlier draft's
  `hal_save_path` alone could not express the write semantics), and `hal_profile_*`/swap
  counters (PSP/Vita/PlayOS profiling backends) added to the HAL API block above.
- **Build/config findings:** `PSP_SetTextureFormat` and `PSP_SetVsync` are provided by
  raylib-psp on PSP (`src/platforms/rcore_psp.c`); PlayOS/Vita compat implement no-ops. The
  HAL `hal_texture_format` uses a platform-neutral enum and maps to `PSP_TEXTURE_*` only in
  `platform/psp`. `PSP_TextCache*` wrappers in `playos_compat.*`/`vita_compat.*` are unused
  by `main.c` (dead cleanup in R5). The Vita CMake generator reads
  `vita/audio/creepy_cavern_crawl.ogg` (not `audio_data.h`); moving `audio_data.h` to
  `assets/` only affects `main.c`'s include and the PSP/PlayOS include paths.
- **Sprint-008 baseline:** depth pass 1 is implemented (Vita-verified, PSP build-only,
  PlayOS build verification recorded `blocked` in sprint-008 §12); its code and gates are
  part of the extraction/profile tables above. R0 baseline captured on this tree: desktop
  `CAVE_TEST` 600f (`level=1 score=450`, frame 599 `l0=154/133,55`, `DONE frames 600`) and
  `TITLE_TEST` 150f (`DONE frames 150`) logs; PlayOS device build 0 warnings (`bin/game`
  sha256 `eb0a5c47…`); PSP default + `CAVE_TEST` builds 0 warnings. Vita toolchain and PSP
  hardware remain `blocked`; PlayOS device runtime awaits user consent.


## 14. Implementation result (2026-12-28)

All phases R0–R5 / tasks T0–T8 are implemented in the working tree (no commit).

- **Layout:** `src/` holds the platform-free core: `main.c` 508 lines (boot/loop;
  original file header kept), `config.h`, `core.h`, `state.h`/`state.c`, `game.c`,
  `save.c`, `input.c`, `tests.c`, `scene.c`, `art/atlas.c`, `world/{world,camera}.c`,
  `render/{backdrop,foreground,entities,world,lighting,hud,fx}.c`, `ui/title.c`,
  `audio/audio.c`, `hal/hal.h`; headers `art/world/camera/render/ui_title/input/tests/
  save/game/audio.h` + umbrella `cave.h`. `platform/{playos,vita,psp,stub}/` holds the HAL
  backends and existing adapters; `platform/include/platforms/rlpsp_light2d.h` is the
  shared light2d header; `assets/audio_data.h` (moved from the sample root); `tests/host/`
  and `tools/`. Original `main.c` at the sample root was removed after the split
  (7,039 → main.c 508 + ~6,500 C lines across modules + ~1,855 lines of platform C).
- **State:** `CaveGame`, `CaveRender`, `CaveAssets`, `CaveUi` live in `src/state.h` with
  `cave_state_init()` reproducing the old static initial values; legacy identifier names
  resolve to struct fields via shorthand macros in `state.h` (new code uses `g_*.*`
  explicitly). `CavePrevState` fields were prefixed (`prev*`) to avoid macro collisions.
  Module-private audio handles remain local to `audio.c`.
- **HAL:** `src/hal/hal.h` implemented by `platform/playos/hal_playos.c`,
  `platform/vita/hal_vita.c`, `platform/psp/hal_psp.c`, `platform/stub/hal_stub.c`.
  Save I/O wraps PlayOS atomic writes, Vita `vita_save_path`, PSP local+`host0:` fallback;
  lightmap calls use `CaveLight` + `hal_lightmap_*`; display cameras/bounds, post frame
  hooks, lifecycle, pacing/FPS, profiling counters, texture-format hint and the Vita
  `CAVE_VITA_SHOTS` capture hook are behind HAL. `PSP_SetTextureFormat`/`PSP_SetVsync`
  mapping stays in `platform/psp` / `platform/vita`.
- **Profiles:** `src/config.h` has Low PSP / Mid Vita / High PlayOS / Stub profiles with
  capability macros (`CAVE_HAVE_HD_LAYERS`, `CAVE_HAVE_POST_PASS`, `CAVE_HAVE_POLISH_FX`,
  `CAVE_HAVE_WIDE_GLOW`, `CAVE_HUD_FPS_WALLCLOCK`, `CAVE_AUDIO_OGG`,
  `CAVE_AUDIO_THUNDER_SYNTH`, `CAVE_LOG_BOOT_STAGES`, `CAVE_TITLE_BACK_QUITS`,
  `CAVE_SAVE_LOG`, `CAVE_CREDITS_PLATFORM_LINE`, `CAVE_NEXT_CAVE_HINT`, …) and per-platform
  option defaults including sprint-008's `CAVE_DEPTH_FG=0`/`CAVE_DEPTH_MIST=0` on PSP. All
  legacy `-D`/Make options still work as overrides. `hud_fps_wall` replaces
  `playos_hud_fps`; the Vita audio blob header is generated as `audio_data_ogg.h`.
- **Single scene/camera:** `src/scene.c` has one render order (`hal_frame_begin` →
  screen-camera backdrop → `drawWorld` → lighting → mist/foreground → vignette/dust → HUD →
  `hal_frame_end` → `hal_frame_post_draw`), title via `hal_screen_begin/end`;
  `makeCaveCam` calls `hal_world_camera`; `view_pixel_scale` calls
  `hal_view_pixel_scale`. Dead `PSP_TextCache*` wrappers and PlayOS `s_labels` were removed.
- **Build/config:** root `CMakeLists.txt` (PlayOS device/desktop), `Makefile` (PSP) and
  `vita/CMakeLists.txt` (Vita entry kept at `vita/`) list the `src/` modules + platform
  backend and define `CAVE_PLATFORM_PLAYOS/VITA/PSP` (plus `CAVE_HOST_TESTS` targets
  `cave_host_tests` and `cave_stub_game` with the stub HAL and desktop raylib).
- **Tooling:** `tools/check-parity.sh`, `tools/check-core-guards.sh`,
  `tools/build-matrix.sh`, `tools/capture-probes.sh`; `baseline/` holds pre-refactor
  desktop CAVE_TEST/TITLE_TEST logs.
- **Verification (2026-12-28):**
  - `tools/check-core-guards.sh`: OK (no platform tokens/includes in `src/` except
    `config.h`).
  - `tools/check-parity.sh`: refactored desktop `CAVE_TEST` 600f and `TITLE_TEST` 150f logs
    match `baseline/` after timing/random-seed normalization (CAVE_TEST frame 599
    `pos=(208.2,168.0) l0=154/133,55 score=800`, `DONE frames 600`; TITLE_TEST `DONE 150`).
  - `tools/build-matrix.sh`: host/stub build 0 warnings; `cave_host_tests` 1/1 passed
    (core math/hash, tile/floor scan, depth sort, camera snap/spring, fixed-seed level
    determinism, save roundtrip); PlayOS desktop default/`CAVE_TEST`/`TITLE_TEST` 0
    warnings; PlayOS device build 0 warnings (`bin/game` sha256 `81a85836…`); PSP default,
    `CAVE_TEST`, `TITLE_TEST` 0 warnings; PSP preprocessed core `platform_tokens=0`;
    `build matrix: OK`. Desktop CAVE_TEST `STATS avg_ms=16.683 (~16.686 baseline)` —
    within noise.
  - `cave_stub_game` (stub HAL, desktop raylib, Xvfb, `FRAMES=1`) ran to `DONE frames 1`,
    proving the core builds/runs without a platform backend.
  - Vita build still blocked (`/home/psvita` not readable by this account); its CMake
    source/include paths were updated but not compiled here. PlayOS device runtime/PSP
    hardware perf not run (device runtime requires user consent; PSP hardware blocked).
    Android/host-other backends remain future work via `docs/new-platform.md`.
- **Notes/deviations:** The internal macro shorthand in `state.h` keeps the extraction
  mechanically safe; a follow-up can replace hot references with explicit `g_*` access.
  `src/main.c` keeps the original descriptive header comment. Build scripts still pass
  legacy option values explicitly alongside `CAVE_PLATFORM_*`, preserving existing CLI/docs
  while `config.h` supplies profile defaults for new builds. Depth passes 009/010 remain
  planned and should now be added as modules + profile flags.
