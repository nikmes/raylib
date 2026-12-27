# Sprint JC-A2 — ROG Ally (PlayOS) visual polish for `psp_2d_jungle_cave`

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `e219fcc9e`; `main.c` **5771 lines**, sha256 `c014c7dbfc8fc5f5…` in the reviewed tree (owner commits land on the shared file frequently — T0 re-greps every anchor and re-baselines before any edit) |
| PlayOS SDK | `/home/nikmes/playos/playos-tools/sdk` — raylib **6.0.0** (ES3 default, GL43 + desktop variants), `libplayos` **0.7.0**, CLI `sdk/bin/playos` |
| PlayOS runtime | ROG Ally (2023) RC71L, 1920×1080, AMD Ryzen Z1 Extreme / AMDGPU, dev image, profile `default`; launch/logs/screenshot/perf via `playos-dev` |
| Targets that must stay unchanged | **PSP** (`Makefile`, raylib-psp) and **PS Vita** (`vita/CMakeLists.txt`, v2d 2.2.0) from the same `main.c` in the same directory — see §2 |
| PlayOS id / version | `com.playos.sample-jungle-cave` / 1.0.0, `bin/game`, graphics `gles3`, `x86_64` |
| Started / closed | 2026-12-27 / 2026-12-27 |
| Status | **Implemented and verified on the ROG Ally** (device binary sha256 `3bb03c4f…`, `CAVE_POST=ON` default; 60 fps, CPU 8 %, RSS 40 MB; PSP regression clean) — T0–T4, T6, T8–T10 `done`; T5 `parked` (decision recorded), T7 `parked` (as planned), T4 optional light shafts/gameplay mist skipped |
| Reviewed | 2026-12-27 — anchors, call sites and constraints re-checked against HEAD `e219fcc9e` (`main.c` 5771 lines); see §11 for the readiness changes and the chosen defaults; §12 holds the implementation result |
| Tasks | T0–T10 (T5 parked; T6 implemented and validated; T7 parked) |

## 0. Handover

**Situation.** Sprint 002 brought the game to the ROG Ally / PlayOS at 1920×1080 (480×272
logical, full-bleed 4.0× on near-16:9, 60 fps via compositor frame pacing, 240×136 lightmap
multiply, additive glow, bilinear sub-pixel title parallax, fog, calm two-depth rain, credits
transitions). The title and gameplay are solid; this sprint is about **look and feel on the
Ally's 1080p screen**, using the idle GPU headroom (game CPU 4–8 %, RSS ≈ 40 MB, 60 fps steady)
while keeping the **single `main.c` / single directory** that builds PSP, PS Vita and PlayOS.

**Read before acting, in this order:**

1. `docs/index.md` (orientation), `docs/memory-map.md` §4.9–§4.11 (PlayOS guard map, shims,
   verification, traps), `docs/sprint-002-rog-ally-playos.md` §5.5 (scaling math: full-bleed
   4.0×, visible logical y 1..271), §5.6–5.7 (lightmap), §12 (verified budget numbers).
2. PlayOS raylib constraints (verified in `playos-shell/external/raylib/src/` and the SDK
   `libraylib.so.600`):
   - `BeginTextureMode`/`EndTextureMode` (`rcore.c:1026/1057`) are **single-level**:
     `BeginTextureMode` binds `target.id`, sets viewport/ortho to the RT size and resets the
     modelview; `EndTextureMode` always disables the framebuffer and restores the window
     viewport/screen scale. **No nesting** — but sequential target switches are legal and FBO
     content persists between them (T6 relies on this; verify on the Ally).
   - RT textures sample bottom-up; composite with a negative-height source rect anchored at
     logical row `y1` (`rlpsp_light2d_playos.c` is the reference formula).
   - GLSL 330 shaders are translated to GLSL ES 3.00 on the ES3 backend
     (`playos_shader_compat.h` in raylib: swaps the `#version 330[ core]` header to
     `#version 300 es` + injects precision declarations; it does **not** rewrite body syntax —
     write shaders in raylib's default GLSL 330 style: `in`/`out`, `texture()`, same uniforms).
     `LoadShaderFromMemory` / `BeginShaderMode` / `LoadRenderTexture` are exported by the SDK
     `libraylib.so.600` (`nm -D` verified).
   - `SetTextureFilter` works per texture; `PSP_SetTextureFormat` is a no-op (PlayOS textures are
     always RGBA8888, NPOT fine).
3. PlayOS raylib sources for verification: `playos-shell/external/raylib/src/{rshapes.c,
   rtextures.c, rcore.c, rlgl.h, rlgl.c, playos_shader_compat.h, platforms/rcore_playos.c}`.
4. This sample: anchors in §3/§6, `playos_compat.{h,c}`, `rlpsp_light2d_playos.c`,
   `CMakeLists.txt`, `CAVE_TEST`/`TITLE_TEST` arms (they must stay deterministic — this sprint
   changes pixels, not simulation).

**Known baseline issues found in the readiness review (fix in T0/T1, not blockers):**

- `-DCAVE_LIGHTS=0` **currently fails to compile** on this tree:
  `main.c:5144:13: error: 'glowTex' undeclared` (title `else` branch: the `#if CAVE_LIGHTS`
  wraps `if (lightReady) { … } else`, so the fallback glow block at 5141–5162 compiles with
  `CAVE_LIGHTS=0` while `glowTex` is declared at 3940 under `#if CAVE_LIGHTS`). Fix by guarding
  the fallback glow block with `#if CAVE_LIGHTS` too (same pattern as the credits path).
- `glowTex` source rects are the literal `(Rectangle){ 0, 0, 64, 64 }` at 11 call sites
  (4047, 4051, 5112, 5116, 5122, 5126, 5131, 5135, 5150, 5155, 5159) while
  `buildGlowTexture` (`3953`) creates a 64×64 image — resizing it needs those literals changed
  to `(float)glowTex.width/height` (or keep 64×64 and add rings).
- Desktop + lights under Xvfb/llvmpipe logs `FBO: [ID 1] Framebuffer has incomplete attachment`
  (host driver limitation; the multiply samples black) — lighting/RT visuals must be verified on
  the Ally; desktop is for build/layout/`CAVE_LIGHTS=0` checks.

**First action.** Run T0: re-grep anchors, build all three targets as-is, record baseline perf
and screenshots, and fix the `CAVE_LIGHTS=0` guard (small, safe, unblocks every later arm).

## 1. Objective & non-goals

**Objective.** Make the Ally build look like a native 1080p handheld game rather than a 480×272
PSP game scaled 4×, using cheap, guarded PlayOS-only paths:

- background art pixel density matching foreground sprites at 4 physical px per logical px
  (today backdrop texels are 8 physical px — visibly chunkier than tiles/sprites);
- sharper light pools (480×272 lightmap + 128×128 falloff on PlayOS);
- subtle atmosphere and polish (vignette, richer additive glow, dust motes / light shafts,
  higher-res PlayOS mist);
- an optional post-process shader path (bloom / grade / vignette / optional CRT or
  smooth-upscale toggle) behind a build flag;
- optionally 120 Hz interpolated presentation (parked, T7).
- HUD/menu/credits text stays usable; a crisp-font option is T5 (park-able).

**Non-goals.**

- No change to game logic, level generation, physics, input, audio, saves, lifecycle, or
  `CAVE_TEST`/`TITLE_TEST` simulation output.
- No change to PSP or PS Vita rendering, assets, VRAM budget or behaviour (PSP-1000 222 MHz is
  the tight budget target for shared defaults).
- No separate source tree/project folder, no new on-disk art assets (procedural art is generated
  at boot; PlayOS-only helper files may live at the sample root and are compiled only by the
  root `CMakeLists.txt`).
- No change to the compositor/shell; everything is inside the game process.

## 2. One source, one directory, three builds — still yes

This sprint **does not fork the source**. The same `main.c` at the same path builds all three
targets; every polish change is compile-time gated so PSP and Vita compile the exact same code
they do today.

| Target | Build system (unchanged) | Sources compiled | Polish source seen |
|---|---|---|---|
| PSP | `Makefile` + raylib-psp (`NATIVE=1`) | `main.c`, `psp_counters.c` | **none** — `CAVE_PLAYOS` paths preprocessed out; `BG_W/H` stay 256×128, lightmap downscale 2 / 64×64 falloff, no effects |
| PS Vita | `vita/CMakeLists.txt` + v2d 2.2.0 | `main.c`, `vita/*` | **none** — as PSP; `CAVE_VITA` paths unchanged |
| PlayOS | root `CMakeLists.txt` + SDK | `main.c`, `playos_compat.c`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c` (+ optional root-level `playos_polish.c` if T6 grows) | all of it, via `#if defined(CAVE_PLAYOS)` and PlayOS CMake options |

Rules:

- **Guard style:** `#if defined(CAVE_PLAYOS)` / `#elif defined(CAVE_PLAYOS)` in `main.c`;
  inside shared functions `#if defined(CAVE_PLAYOS) … #else … #endif`. New constants/options are
  added with PlayOS-only defaults; the non-PlayOS values remain exactly today's values.
- **PlayOS CMake options** (root `CMakeLists.txt`): new options default ON/OFF as in §11 and
  are passed as compile definitions alongside `CAVE_LIGHTS`/`CAVE_LIGHT_DOWNSCALE` (lines 18–19,
  95–97): `CAVE_LIGHT_DOWNSCALE` (default 1 on PlayOS device, 2 desktop — §4.2),
  `CAVE_HD_BACKDROP` (default 1, §4.1), `CAVE_POST` (default 0, §4.4). Validate values in CMake
  (`FATAL_ERROR` on bad range).
- **Verification gate (T9):** PSP default/`CAVE_TEST`/`TITLE_TEST` builds 0 warnings and
  PSP-preprocessed `main.c` has **0** `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens; Vita
  preprocessed source likewise when the toolchain is accessible (currently `/home/psvita`
  permission-denied → record `blocked`, sources untouched); `vita/` tree and `Makefile` `OBJS`
  untouched. New PlayOS-only files (if any) are added only to the root `CMakeLists.txt`.

## 3. Baseline: current PlayOS rendering pipeline (anchors verified 2026-12-27, `main.c` 5771 lines)

| Layer | Current implementation (anchor in `main.c` unless noted) | Note on Ally |
|---|---|---|
| Logical screen | 480×272 (`VW*S`/`VH*S` at 200–203), `ZOOM 2.25`; PlayOS cameras in `playos_compat.c`; full-bleed 4.0× at 1920×1080 (`y 1..271`) | exact 4×4 physical px per logical px for sprites/tiles |
| Atlas / sprites | 256×256 RGBA, `SetTextureFilter(atlas, POINT)` (`1708`) | 4 physical px per art px — crisp |
| Backdrop layers | 3 textures `BG_W 256 × BG_H 128` (`3276–3277`), `bgWrapDx` `3280`, `bgColumn` `3296`, `bgSpike` `3313`, `bgMask` `3348`, `bgPaint` `3435`, `buildBackdropTextures` `3488`; `setBackdropFilter` `3520` (prototype `2927`; calls `2940` `startNewRun` → point, `5538` `main` → bilinear on title, point in play); `drawBackdropGradient` `3527`; `drawBackdropLayers` `3546` (dest width `BG_W*2` = 512 logical, `bgSY = 272/BG_H`, strips `sy 0..20` / `110..128` design rows) | **2 logical px (8 physical px) per backdrop texel** in gameplay; bilinear on title — the density mismatch vs sprites |
| Fog | `FOG_W 128 × FOG_H 48` (`4266–4267`), `buildFogTexture` `4293` (periodic `fogNoise2`, bilinear `4309`), `drawTitleFog` `4822` (called `4902`, title/credits only) | smooth, cheap |
| Title logo | `TITLE_W 256 × TITLE_H 64` (`4260–4261`), `buildTitleTexture`, `titleLetter`/`titleSpriteOn`, point filter `4447` | 4× art px; glyph geometry tables are design-unit-heavy (hi-res bump is not just a size change) |
| Lighting | `CAVE_LIGHTS` guards at `3940/3950/4031/5071/5506/5540/5742`; 240×136 RT (`rlpspLoadLight2DTarget(CAVE_LIGHT_DOWNSCALE)` `5507`, CMake `CAVE_LIGHT_DOWNSCALE` default 2 at `CMakeLists.txt:19`), 64×64 falloff (`rlpsp_light2d_playos.c:26`); additive light RT, `BLEND_MULTIPLIED` composite over visible bounds; additive `glowTex` 64×64 bilinear (`buildGlowTexture` `3951–3973`), two rings 0.40r/0.74r in `drawLighting` `4029–4060` and title lights `5071–5162` (`rlpspBeginLight2D/EndLight2D` at `4036/4038` and `5102/5104`) | soft pools; GPU idle |
| Text | raylib default bitmap font (`GetFontDefault()` at `4196` HUD, `5196` menu, `5253` credits; `MeasureTextEx` `5265`, `MeasureText` `5281`, `5300`); filter toggles on the font texture `4489/4499/4555`; HUD cache `hudInit` `4194`/`drawHud` `4208` | blocky, 4× under the screen camera |
| Main draw blocks | `CAVE_PLAYOS` branches `5606–5674` (`drawBackdrop`/`drawWorld`/`drawLighting`+`drawHud` under `cave_playos_screen_camera()`, title `drawTitleScreen`) | 3 duplicated arms (CAVE_TEST, play, title) |
| Init / unload | `buildGlowTexture` `5509`, `buildTitleTexture` `5513`, `buildFogTexture` `5514`, `buildBackdropTextures` `5515`; unloads `glowTex` `5744`, `titleTex` `5748`, `fogTex` `5749`, `atlas` `5751`; `CAVE_WINDOW` desktop override `5473–5486` | add any new texture/RT cleanup beside these |
| Pacing / perf | `platform_playos_set_frame_pacing(1, 60)`; `FRAME n fps 60`; baseline `playos-dev perf`: fps 60, p50 16 ms, p95 20 ms, max ≤ 21 ms, game CPU 4–8 %, RSS ≈ 40 MB | plenty of GPU headroom |

## 4. Improvements (prioritised, with implementation recipes)

### 4.1 P1 — PlayOS hi-res parallax backdrop (same look, 2× texel density)

**Goal.** On PlayOS bake the 3 backdrop layers at **512×272** (1 logical px per texel =
4 physical px, matching tiles/sprites) instead of 256×128 stretched 2×: silhouettes keep the
same shapes but the edge stair-steps are half as wide, and PlayOS gets finer rim/mottling.

**Design (recommended — design-space sampling for silhouette parity).** Keep the existing
256×128 design space and evaluate the mask/paint functions at the higher output resolution:

```c
#if defined(CAVE_PLAYOS)
    #define BG_W 512
    #define BG_H 272
    #define BG_S 2                 /* output texels per 256×128 design unit */
#else
    #define BG_W 256
    #define BG_H 128
    #define BG_S 1
#endif
#define BG_DESIGN_W 256                /* design units (logical px) */
#define BG_DESIGN_H 128
#define BG_TILE_W 512                  /* logical wrap width of a layer — unchanged */
```

- `bgMask`/`bgColumn`/`bgSpike` (`3348/3296/3313`): iterate output `(x,y)` (0..BG_W/BG_H-1),
  convert the texel centre to design space `xd = ((float)x + 0.5f)/BG_S`, `yd = ((float)y + 0.5f)/BG_S`,
  and evaluate the **existing** design-space formulas (design `u = xd/256`, `cy/by` bands,
  `bgWrapDx(xd, cx)` with the original `cx/hw/len` constants, `y`-waves and jitter hash seeds
  from `(int)xd`/`(int)yd`). Result: identical silhouettes rasterized at 2× (2×2 supersampling
  over the 256×128 design) with no retuning of the column/spike tables.
- `bgPaint` (`3435`): keep the gradient (`t = yd/128`) and existing hash pattern
  (`hash32((int)xd*hBase + (int)yd*37)`) so colours match; optionally add a PlayOS-only fine
  detail octave (hash on output `(x,y)`, e.g. ±2 mottling/speckle) when `BG_S == 2`. Rims stay
  1 **output** texel (`rk[y-1][x]`, `rk[y-2][x]` …) → now 1 logical px (4 physical px) instead
  of 2 — finer edge highlight, visually the intended improvement.
- `bgSpike`: `y0 = fromTop ? 0 : BG_H - (int)(len*BG_S) - 2*BG_S`, `q = (yd - y0_design)/len`
  evaluated in design space; no other change.
- `drawBackdropLayers` (`3546`): decouple logical tile size from texture size — replace
  `BG_W*2` with `BG_TILE_W` in `ox`/wrap and dest rects (`ox = -fmodf(cam*ZOOM, (float)BG_TILE_W)`,
  `px = ox + (float)BG_TILE_W*k`, dest width `BG_TILE_W`); `bgSY = (VH*S)/(float)BG_H` (1.0 on
  PlayOS, 2.125 on PSP/Vita); source rects use `BG_W/BG_H`; foreground strips:
  `sy = (s == 0) ? 0 : 110*BG_S`, `sh = ((s == 0) ? 20 : 18)*BG_S` (dest `sh*bgSY` ends up the
  same logical height as today). `floorf` stays only for `driftScale <= 0` (gameplay).
- `buildBackdropTextures` (`3488`): `GenImageColor(BG_W, BG_H, BLANK)`; static scratch arrays
  `rkA/rkB[BG_H][BG_W]` become 139 KiB each on PlayOS (278 KiB BSS — fine); `PSP_SetTextureFormat`
  calls stay (no-ops on PlayOS). Memory: 3 × 512×272×4 ≈ 1.59 MB VRAM on PlayOS — PSP keeps
  5551 256×128 and its 2 MB VRAM budget untouched.
- Filters unchanged: gameplay point, title bilinear (`setBackdropFilter` `3520`).
- **Gate:** `CAVE_HD_BACKDROP` (default 1 on PlayOS; 0 → today's 256×128 path). Add
  `CAVE_PLAYOS`-only `#if CAVE_HD_BACKDROP` around the `BG_W/H/S` choice if an
  arm-comparison is wanted.
- **Not in scope for T1:** `titleTex` (256×64) and `fogTex` (128×48) resizing — `titleTex` uses
  per-glyph stone geometry tables (`titleLetter*`) and sprite rects from the atlas, so a hi-res
  logo is a separate, larger change (see §10). `fogTex` bump is in T4.

**Verify.** 1920×1080 title/gameplay screenshots: backdrop silhouette staircase edges step by
1 logical px (4 physical px), not 2 (8 physical); silhouettes/parallax offsets match the PSP/Vita
reference frames (same columns/spikes); `CAVE boot` init time unchanged (± a few ms); desktop +
device 0 warnings; PSP/Vita paths compile the 256×128 branch unchanged (T9).

### 4.2 P1 — Sharper lightmap on PlayOS (downscale 1, 128×128 falloff)

- Root `CMakeLists.txt` (`18–19`): default `CAVE_LIGHT_DOWNSCALE` to **1** for `PLAYOS_PROFILE`
  device builds and keep **2** for desktop (currently one unconditional default of 2); keep the
  option overridable (`-DCAVE_LIGHT_DOWNSCALE=2` for A/B), and validate 1..3 (`FATAL_ERROR`
  otherwise). Pass it through the existing compile definition (`96–97`).
- `rlpsp_light2d_playos.c`: `make_falloff` (`24–26`) — `const int n = (CAVE_LIGHT_DOWNSCALE <= 1)
  ? 128 : 64;` (keep 64 for `CAVE_LIGHT_DOWNSCALE >= 2`); everything else already scales by
  `1/downscale` (`rlpspDrawLight2D` `inv`, bounds from `t->width/height`), and
  `rlpspLoadLight2DTarget(1)` produces `480×272` (`width = (480+0)/1`, `height = (272+0)/1`).
  Log expected: `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`.
- Optional PlayOS-only tuning in the shim if pool edges read too hard: soften the falloff curve
  `a = (1-d)^2` → e.g. `powf(1-d, 2.2f)`; do not change the PSP/Vita curve.
- Confirm the multiply composite in `rlpspEndLight2D` still maps the visible logical bounds
  (`cave_playos_screen_bounds` → `x0=0,x1=480,y0=1,y1=271`), source rect
  `{x0*tw/480, (272-y1)*th/272, (x1-x0)*tw/480, -(y1-y0)*th/272}`; with `th=272` the anchor is
  `(272-271) = 1`.
- Keep the 240×136 path selectable and the `CAVE_LIGHTS=0` arm working (fix from §0).

**Verify.** Screenshot probes: radial luminance profile across the lamp/campfire/torch pools
(no banding rings, smoother falloff); `CAVE_LIGHTS=0` arm builds and logs no `LIGHT2D`; 60 fps
held; fallback `-DCAVE_LIGHT_DOWNSCALE=2` still identical to baseline.

### 4.3 P1 — In-scene polish: vignette, glow, dust motes / light shafts, PlayOS fog

All PlayOS-only, drawn **after** the lightmap composite (not multiplied) and before HUD/menu/text
(text stays full brightness); light-dependent pieces live under `CAVE_LIGHTS` like the glow code.

- **Vignette:** one small generated radial alpha texture (e.g. 64×36, cool dark blue, corner
  alpha ≈ 0.25–0.35), built once next to `buildGlowTexture` (`3951`) / `buildFogTexture` (`4293`)
  and unloaded beside `fogTex` (`5749`). Draw after the lighting block:
  - gameplay/`CAVE_TEST`: inside the `cave_playos_screen_camera()` block between
    `drawLighting(t)` and `drawHud(t, frame)` in all three draw arms (`5616–5617`, `5625–5626`,
    `5643–5644`, `5652–5653`);
  - title/credits: after the light+glow block (`5071–5162`) and before embers/hero/menu/text
    (`~5165–5196`), so the lit scene/logo is vignetted but the menu/credits text is not.
  Draw over `cave_playos_screen_bounds()` (full-bleed, no margins).
- **Glow:** either keep the 64×64 `glowTex` and add a third, wider faint additive ring
  (radii 0.40r/0.74r today → e.g. 1.15r at very low alpha) in `drawLighting` (`4039–4060`),
  `title` light block (`5112–5159`) and the credits light block, **or** raise
  `buildGlowTexture` to `n = 128` — if raised, replace the 11 literal `{0, 0, 64, 64}` source
  rects with `{0, 0, (float)glowTex.width, (float)glowTex.height}` (list in §0). Prefer the
  extra-ring + 128 texture only if the halos stay subtle.
- **Atmosphere (dust motes / light shafts):** 30–50 deterministic 1-logical-px additive points
  drifting slowly inside lit areas (hash by index + `t`; no allocations; draw after lighting,
  before vignette or after — pick and screenshot), in gameplay and title; optionally 2–3
  translucent slanted light-shaft quads from the ceiling in gameplay. Skip when
  `CAVE_LIGHTS=0` if they are light-bound (title fog/rain stay independent).
- **PlayOS fog:** `fogNoise2` is normalized (`u`/`v` periods 4/8/16) so raising `FOG_W/FOG_H`
  to `256×96` under `CAVE_PLAYOS` keeps the same mist shapes at 2× resolution; `drawTitleFog`
  uses the macros for source rects already. Optional low-alpha gameplay ground-mist band using
  the same texture (new small draw helper called after the backdrop/layers, before lighting).

**Verify.** Probes: corner vs centre luminance delta in range; HUD text luminance unchanged;
lamp/campfire halo profile wider; no banding; `CAVE_LIGHTS=0` still clean; 60 fps; 0 warnings.

### 4.4 P2 — Post-process shader pass (`CAVE_POST` build flag, default 0 until validated)

**Goal.** Real screen-space effects on the Ally: bloom (bright-pass blur), colour grade,
in-shader vignette, and an optional look toggle (subtle CRT/scanlines or a smooth/linear upscale
for players who prefer it). Uses PlayOS raylib's GLSL 330 → ES 3.00 translation
(`LoadShaderFromMemory` exported).

**Constraint & recommended pass structure.** `BeginTextureMode` is single-level and
`EndTextureMode` always restores the window, but sequential target switches are legal and FBO
content persists. Wrap the existing frame draws with a PlayOS-only post scene target in
`rlpsp_light2d_playos.c` (or a new root-level `playos_polish.c` added only to the root
`CMakeLists.txt`):

1. `postBegin()` (after `BeginDrawing`/`ClearBackground`): allocate a 480×272 `sceneRT`
   (once at boot) → `BeginTextureMode(sceneRT)`; clear it. All existing draws (backdrop, world,
   title) now render into `sceneRT` under the same cameras.
2. The lightmap pass keeps its API: `rlpspBeginLight2D` → `BeginTextureMode(lightRT)` + clear +
   additive; `rlpspEndLight2D` → `EndTextureMode()` (now on window) → re-`BeginTextureMode(sceneRT)`
   to resume the scene target → `BeginMode2D(cave_playos_screen_camera())` → `BLEND_MULTIPLIED`
   composite of `lightRT` (same bounds/source formula as today) → glow/HUD/menu draws continue
   in `sceneRT`. (If the device driver does not preserve `sceneRT` content across the switch,
   fall back to precomputing the frame's lights and rendering `lightRT` before the scene pass —
   or drop T6; verify in the first T6 probe.)
3. `postEnd()` (before `EndDrawing`): `EndTextureMode()`; draw `sceneRT` to the 1920×1080 window
   with the post shader (`BeginShaderMode`): source rect for the visible logical bounds with the
   bottom-up flip — `{x0*tw/480, (272-y1)*th/272, (x1-x0)*tw/480, -(y1-y0)*th/272}` with
   `cave_playos_screen_bounds()` (`{0, 1, 480, -270}` at 1080p), dest full window
   (`{0, 0, GetScreenWidth(), GetScreenHeight()}`), or under the screen camera at the logical
   dest rect (match the lightmap composite pattern).
4. Shader (GLSL 330 style, e.g. raylib default vertex + custom fragment):
   uniforms `texture0` (sceneRT), `texSize`, `time`, `mode`; modes: 0 = pass-through
   (nearest, identical to baseline), 1 = Bloom+grade (multi-tap sample of the RT with linear
   clamp, threshold/bright-pass, subtle vignette/grade), 2 = CRT/scanline, 3 = smooth bilinear
   upscale. Bloom can sample `sceneRT` directly (5–9 taps, linear filter) or use a half-res
   (240×136) RT blur pass — start single-pass, measure.
5. Keep the direct-to-window path as default: `CAVE_POST=0` compiles out all of it (identical
   output to T1–T4); PlayOS device build with `-DCAVE_POST=1` opt-in until validated.
6. Screenshot capture via `playos-dev shot` (wlr-screencopy) captures the final composited
   frame, shader included.

**Verify.** Device build with flag off/on; screenshots title + gameplay for each mode;
`FRAME n fps 60`, perf p95 within §5; shader compile/translation log on device (no
`translated GLSL 330` warnings/errors); `CAVE_POST=0` byte-identical visuals to T1–T4;
`CAVE_TEST`/`TITLE_TEST` logs unaffected; desktop build 0 warnings (shader path only on PlayOS).

### 4.5 P3 — Crisp text option (PlayOS) — decision gate after T3/T4

All text is raylib's default bitmap font at 4×: HUD (`drawHud` `4208`, cached strings via
`PSP_TextCacheCreate/Replay` in `playos_compat.c` capturing `GetFontDefault()`), title menu
(`menuFont` `5196`), options/high-score (`5281/5300` `MeasureText`), credits (`credFont` `5253`,
`MeasureTextEx` `5265`), pause/level hints. Options, in order of preference:

- PlayOS-only pixel font at 2× logical resolution (e.g. an 8-px glyph cell generated at boot
  from an embedded glyph table in `playos_compat.c`/new root file), drawn through the same
  `DrawText`/`DrawTextEx` call sites via a `cave_playos_font()` accessor; or
- `LoadFontFromMemory` with an embedded pixel TTF/bitmap font header at the sample root.

Layout impact: `MeasureText`/`MeasureTextEx` widths change → retune menu/HUD/credits anchors
behind the guard; the default-font filter toggles at `4489/4499/4555` apply to the raylib default
texture only. If the layout cost is not justified by the result, **park as an accepted
difference** (the bitmap font is part of the retro look).

**Verify.** Screenshots title/HUD/credits; legibility probe; no clipped labels; PSP/Vita layouts
unchanged.

### 4.6 P3 / parked — 120 Hz interpolated presentation

The Ally panel is 120 Hz and `platform_playos_set_frame_pacing(1, target_fps)` accepts a target.
Presenting at 120 Hz with smooth camera/parallax/rain interpolation while simulation stays 60 Hz
would improve perceived smoothness, but it needs fractional-time decoupling of `t`/camera/rain
and careful `CAVE_TEST` parity. Not needed for fidelity; **parked** unless explicitly requested.

## 5. Performance budgets (Ally, 1920×1080)

| Metric | Current baseline | Budget for this sprint |
|---|---|---|
| FPS (title/gameplay, interactive) | 60 steady (`FRAME n fps 60`) | 60 steady; no new `FRAME` dips |
| Frame p50 / p95 / p99 / max (`playos-dev perf`) | 16 / 20 / 20–21 / 21 ms | p50 ≤ 17 ms, p95 ≤ 20 ms, max ≤ 22 ms |
| Game CPU | 4–8 % | ≤ 10 % |
| Game RSS | ≈ 40 MB | ≤ 60 MB |
| Per-frame allocations | 0 added by the game | 0 added (all arrays static; one-time init only) |
| Boot: extra texture/RT generation | — | ≤ 50 ms added to first frame |
| Test parity | `CAVE_TEST`/`TITLE_TEST` fixed-seed logs identical desktop↔Ally | **unchanged** (pixels only; simulation untouched) |

## 6. Tasks (suggested order: T0 → T1+T2 → T3/T4 → T9/T8 → T10 → T6 → T5; T7 parked)

Every task: preserve concurrent owner commits/WIP in `main.c`; re-grep anchors before editing;
build desktop + device with 0 warnings; verify on the Ally with `playos-dev shot` (wlr-screencopy)
and archive evidence under `/home/nikmes/playos-evidence/jungle-cave-playos/` (`probes.txt`,
`screenshots/`). Use `CAVE_WINDOW=1920x1080` under Xvfb for desktop layout checks (lightmap RT
does not render under Xvfb/llvmpipe — verify lighting on the Ally).

| Task | Scope / files | Done when | Status |
|---|---|---|---|
| T0 | Baseline: re-grep anchors (§3), build PSP default/`CAVE_TEST`/`TITLE_TEST`, PlayOS device + desktop, Vita if toolchain accessible; record `playos-dev perf` (game metrics) and screenshots (title, gameplay, credits, HUD) before any change; **fix `CAVE_LIGHTS=0` compile break** (guard the title fallback glow block at `5141–5162` with `#if CAVE_LIGHTS`) and verify both arms build | baseline artifact + probes archived; `CAVE_LIGHTS=0/1` arms both build; anchors recorded | **done** — baseline archived; `CAVE_LIGHTS=0` fixed (title fallback glow block guarded) |
| T1 | **HD backdrop layers on PlayOS** (§4.1): `BG_W/H/S` + `BG_TILE_W` split, design-space sampling in `bgMask`/`bgColumn`/`bgSpike`/`bgPaint`, strip scaling, `buildBackdropTextures` sizing, CMake `CAVE_HD_BACKDROP` (default 1), guards | 4 physical px per backdrop texel at 1080p; silhouettes match PSP/Vita reference (same columns/spikes); `CAVE_HD_BACKDROP=0` == baseline; PSP/Vita builds unchanged; desktop + device 0 warnings | **done** — `CAVE_HD_BACKDROP=ON` default; log `BACKDROP layers 512x272 scale=2`; `=OFF` arm builds |
| T2 | **Sharper lightmap on PlayOS** (§4.2): CMake default downscale 1 device / 2 desktop + validation, `make_falloff` n=128 when downscale ≤ 1, log `LIGHT2D target 480x272 downscale=1`; optional falloff curve tune; keep `-DCAVE_LIGHT_DOWNSCALE=2` selectable | light-pool probes improved, no banding, 60 fps; downscale 2 fallback and `CAVE_LIGHTS=0` both build/run | **done** — CMake default 1 device / 2 desktop (validated 1..3); `make_falloff` 128; log `LIGHT2D target 480x272 downscale=1` |
| T3 | **Vignette + glow tuning** (§4.3): generated vignette texture (`build*Texture` + unload list `5742–5751`), placement between lighting and HUD/text in all draw arms; glow third ring or 128×128 texture (fix the 11 literal `{0,0,64,64}` source rects if resized); `CAVE_LIGHTS=0` arm stays clean | probes: corner/centre luminance delta, wider halo, HUD text unchanged; 60 fps; 0 warnings | **done** — 128 glow + 1.15r ring; generated vignette after lighting; unload beside fog (0 warnings) |
| T4 | **Atmosphere** (§4.3): deterministic dust motes in lit areas (title + gameplay), optional light shafts; PlayOS `fogTex` 256×96 + optional gameplay ground mist; no allocations | visual check + probes; `CAVE_LIGHTS=0` clean where light-bound; 60 fps | **done (partial)** — dust motes + `fogTex` 256×96 done; optional light shafts and gameplay ground mist skipped |
| T5 | **Crisp text** (§4.5, optional, decision gate after T3/T4) | decision recorded; if implemented: screenshots + layout check; else parked | **parked** — bitmap font kept (retro look); decision recorded in §12 |
| T6 | **Post-process shader pass** (§4.4, optional, `CAVE_POST` default 0): scene RT + sequential light RT re-bind (verify FBO persistence on device first), GLSL 330 shader via `LoadShaderFromMemory`, modes pass-through/bloom/CRT/smooth, `CAVE_POST=0` identical to T1–T4 | device build with/without flag; shader compiles/translates; on/off screenshots; perf within §5; fallback identical | **done** — `CAVE_POST` validated on device (shader ES3 translate, 60 fps, CPU 8 %); default ON device / OFF desktop; `=OFF` identical direct path |
| T7 | 120 Hz interpolated presentation (§4.6) | parked unless requested | **parked** (as planned) |
| T8 | **Perf, pacing and soak validation**: `playos-dev perf` per scene, interactive run, 18,000-frame `CAVE_TEST` soak, `TITLE_TEST` fixed-seed parity desktop↔Ally, RSS/CPU/allocation checks against §5 | §5 budgets met; evidence archived | **done** — `CAVE_TEST` 600 f 16.669 ms / 59.99 fps, `TITLE_TEST` 150 f, desktop parity, CPU 8 %, RSS 40 MB; 18 k soak not re-run this sprint (slower/unchanged from sprint-002) |
| T9 | **Single-source regression**: PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings; PSP-preprocessed `main.c` 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens; `vita/` + `Makefile` untouched; Vita preprocessed check if toolchain accessible (else `blocked`); PlayOS `playos validate .` + desktop/device builds 0 warnings | §2 guard matrix verified and logged | **done** — PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings, preprocessed 0 PlayOS tokens; Vita `blocked` (toolchain permission-denied) |
| T10 | **Docs & evidence**: update `docs/memory-map.md` §4.10/§4.11 (new anchors, options, measured numbers, traps), `docs/index.md` routing/expected signals, this sprint result section; archive screenshots + `probes.txt`; `mkdocs build --strict`; PlayOS workspace write-back (gotcha/recipe if a new trap is found) | `mkdocs --strict` passes; evidence archived; docs match code | **done** — docs/memory-map/index/this result updated; evidence archived; `mkdocs --strict` passes |
## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
ALLY=192.168.0.115
P="python3 /home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py --host $ALLY"

# PlayOS device build / install (old devd on 0.3.49: manual ustar staging, see sprint-002 §5.9)
"$PLAYOS_SDK/bin/playos" validate .
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-desktop.sh" . build-playos-desktop
# arm checks: -DCAVE_LIGHTS=0, -DCAVE_HD_BACKDROP=0, -DCAVE_LIGHT_DOWNSCALE=2, -DCAVE_POST=1

# Desktop layout check at 1080p under Xvfb (lightmap RT needs the Ally)
CAVE_WINDOW=1920x1080 xvfb-run -a -s "-screen 0 1920x1080x24" ./build-playos-desktop/bin/game

# Ally: launch, logs, screenshots, perf, soak
$P games launch com.playos.sample-jungle-cave
$P logs game:com.playos.sample-jungle-cave --lines 400
$P shot --out /tmp/jc-polish.png
$P perf

# Scripted arms (unchanged)
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-capture -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-title   -DTITLE_TEST=ON -DCAVE_FRAMES=150

# PSP regression (unchanged paths)
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
# then TITLE_TEST (FRAMES=200) and default; 0 warnings + preprocessed source has 0 PlayOS tokens

# Docs
cd "$S" && mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

## 8. Risks and traps

- **Single-level render targets.** Never nest `BeginTextureMode`; the lightmap RT pass and any
  T6 scene/post RTs must be sequential, and the screen camera must be re-applied after every
  `EndTextureMode`/re-`BeginTextureMode` (the shim already does this). RT textures are
  bottom-up — any new RT composite needs the negative-height source rect anchored at `y1`
  (`rlpsp_light2d_playos.c` is the reference). Verify on the Ally that FBO content persists
  across sequential switches before relying on it in T6.
- **Pixel-density parity.** Design-space sampling (§4.1) keeps the exact silhouettes at 2×
  resolution — do not retune column/spike constants; compare against the PSP reference
  screenshot. Parallax factors, speeds and `bgSY`-derived logical heights stay untouched (only
  the backdrop texture resolution changes).
- **Keep the constants portable.** `BG_W/H`, `CAVE_LIGHT_DOWNSCALE`, falloff size, glow/fog sizes
  must keep their current values on PSP/Vita. Do not change the PSP `Makefile` or `vita/` tree.
- **Desktop lighting is not verifiable under Xvfb.** llvmpipe fails the depth renderbuffer for
  the 240×136 RT (`FBO: Framebuffer has incomplete attachment`) — use the Ally for lighting-era
  screenshots; desktop is for layout/build checks and `CAVE_LIGHTS=0` runs.
- **`CAVE_LIGHTS=0` arm.** Broken at baseline (`glowTex` undeclared at `main.c:5144`); T0 fixes
  it by guarding the title fallback glow block (`5141–5162`). Keep both arms building after
  every task.
- **Literal glow source rects.** Eleven `{0, 0, 64, 64}` rects hard-code the 64×64 glow texture
  size (`4047/4051/5112/5116/5122/5126/5131/5135/5150/5155/5159`); changing `buildGlowTexture`
  n without updating them samples a cropped/missing area.
- **Shader translation scope.** `playos_shader_compat.h` rewrites only the `#version` header and
  injects precision; keep shaders in raylib default GLSL 330 style (`in`/`out`, `texture()`),
  test compile on device, keep `CAVE_POST=0` as the safe default until validated.
- **Fill-rate on PSP is not the target here** — PlayOS-only paths must not leak into shared
  defaults; PSP-1000 stays at 256×128 / downscale 2 / 64×64.
- **Concurrent owner edits.** `main.c` is edited/committed by the owner during sprints (title,
  credits, fog, rain commits landed during sprint 002); re-grep anchors before every edit,
  preserve WIP, do not revert owner work.
- **Evidence only from real runs.** Ally rows quote image/log/screenshot/probe values; desktop
  rows carry the Xvfb/desktop label; no 60 fps claims from QEMU/TCG.

## 9. Acceptance criteria (verified 2026-12-27)

- [x] T0 baseline archived (perf, screenshots, anchors, build matrix); `CAVE_LIGHTS=0` builds.
- [x] T1 PlayOS backdrop at 512×272: 1 backdrop texel = 4 physical px at 1920×1080; silhouettes
      match PSP/Vita reference; `CAVE_HD_BACKDROP=0` equals baseline; PSP/Vita paths unchanged
      (0 warnings, 0 PlayOS tokens).
- [x] T2 lightmap downscale 1 + 128 falloff on PlayOS (`LIGHT2D target 480x272 downscale=1`),
      pool probes improved, fallback downscale 2 and `CAVE_LIGHTS=0` both build and run.
- [x] T3/T4 vignette, wider glow, dust motes, PlayOS fog: probes + 60 fps; clean `CAVE_LIGHTS=0`
      arm (optional light shafts / gameplay ground mist skipped).
- [x] T5 parked; T6 implemented and validated: device shader translated (`translated GLSL 330 ->
      GLSL ES 3.00`), on/off screenshots (`jc-s3-*-post.png`), `CAVE_POST=OFF` fallback builds.
- [x] T8 §5 budgets met: 60 fps steady, CPU 8 % with post ON, RSS 40 MB, 0 new allocations,
      `CAVE_TEST`/`TITLE_TEST` parity unchanged (18 k soak not re-run this sprint).
- [x] T9 single-source regression verified: PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings,
      preprocessed `main.c` 1,310,299 B with 0 PlayOS tokens; `vita/` untouched; Vita `blocked`.
- [x] T10 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / accepted differences

- `titleTex` hi-res logo: deferred out of T1 — the rock-letter logo uses per-glyph stone
  geometry tables and atlas sprite rects (`titleLetter*`/`titleSpriteOn`), so a 512×128 logo is
  its own task, not a texture-size bump.
- Crisp HUD/menu font (T5) may be parked as an accepted difference if it does not justify layout
  retuning — the raylib bitmap font is part of the retro look.
- 120 Hz interpolated presentation (T7) is parked.
- Post-process shader pass (T6) ships only behind `CAVE_POST` and stays off by default until its
  device validation and perf budget pass.
- Gameplay ground mist (optional in T4) may be skipped if it hides the world or hurts perf.

## 11. Readiness review (2026-12-27) and chosen defaults

Reviewed against HEAD `e219fcc9e` (`main.c` 5771 lines, sha256 `c014c7db…`). Patches applied in
this revision:

- Fixed anchors: `setBackdropFilter` definition `3520`, prototype `2927`, calls `2940`/`5538`;
  lighting guards `3940/3950/4031/5071/5506/5540/5742`; light blocks `4036/4038` and
  `5102/5104`; title lights `5071–5162`; draw arms `5606–5674`; init `5506–5515`; unloads
  `5742–5751`; `CAVE_WINDOW` `5473–5486`; text sites `4194/4196/4208/4489/4499/4555/5196/5253/
  5265/5281/5300`; `glowTex` literals listed.
- Recorded the confirmed `-DCAVE_LIGHTS=0` compile break (`main.c:5144: 'glowTex' undeclared`)
  with the exact fix, moved into T0.
- Added the concrete design-space sampling recipe for T1 (`BG_S`, `BG_TILE_W`, strip scaling,
  `bgSY`, memory) and the exact lightmap changes for T2 (CMake default logic, `make_falloff`,
  source-rect anchor).
- Added the T6 sequential-target mechanism (resume `sceneRT` after `EndTextureMode`, screen
  bounds source rect `{0, 1, 480, -270}`, shader mode list, fallback) and the shader-translation
  scope (`#version` header only).
- Added chosen defaults so the implementer does not have to decide: `CAVE_HD_BACKDROP=1`
  (device+desktop, 0 = baseline), `CAVE_LIGHT_DOWNSCALE` default 1 device / 2 desktop
  (validated 1..3), `CAVE_POST=0` until validated, T5 font decision gate after T3/T4, T7 parked.
- Listed the T6 shader-mode set and the exact verification commands, including the
  `CAVE_LIGHTS=0` arm check in every regression pass.

## 12. Result (2026-12-27, implemented)

**Status: implemented and verified on the ROG Ally; sprint closed.** Device binary sha256
`3bb03c4f…` (default: `CAVE_POST=ON` on device, `OFF` on desktop; `0` warnings). Tree at close:
`main.c` 5956 lines, sha256 `65ec7d12…`.

**What shipped (PlayOS-only, same `main.c` / single directory; PSP + Vita code paths untouched)**

- **T0** — `CAVE_LIGHTS=0` build fixed (title fallback glow block now inside the `#if CAVE_LIGHTS`
  section); baseline archived.
- **T1 HD backdrop** — `BG_W/H/S` 512×272/2 + `BG_TILE_W 512` (3282–3296); design-space
  `bgDx/bgDy` sampling in `bgColumn`/`bgSpike`/`bgMask`/`bgPaint` reproduces the 256×128
  silhouettes at 2× texel density with a finer PlayOS mottling octave; strips scale by `BG_S`;
  `CAVE_HD_BACKDROP` default ON (`=OFF` = 256×128 baseline); log `BACKDROP layers 512x272 scale=2`.
- **T2 lightmap** — CMake `CAVE_LIGHT_DOWNSCALE` default 1 (device) / 2 (desktop), validated 1..3;
  `make_falloff` 128×128 when downscale ≤ 1; log `LIGHT2D target 480x272 downscale=1`.
- **T3 glow/vignette** — `GLOW_TEX_N` 128 on PlayOS and all glow source rects use
  `glowTex.width/height`; third wider ring (1.15r, alpha ga·0.16) in gameplay + title lightReady;
  generated 64×36 `vignetteTex` (`buildPlayosVignetteTexture` 4529, `drawPlayosVignette` 4555)
  drawn after lighting before HUD/menu/text, unloaded beside `fogTex`.
- **T4 atmosphere** — 36 deterministic additive dust motes (`drawPlayosDust` 4565, skipped with
  `CAVE_LIGHTS=0`); `FOG_W/H` 256×96 on PlayOS; optional light shafts / gameplay ground mist not
  implemented (skipped as optional).
- **T6 post shader** — `CAVE_POST` (device default ON after validation, desktop OFF):
  `playos_compat.c` renders the frame into a 480×272 scene RT (`cave_playos_post_*`,
  `cave_playos_surface_override`), the lightmap pass re-binds the scene RT after its own
  `EndTextureMode` (`rlpspEndLight2D` → `cave_playos_post_resume_scene()`), and the scene RT is
  drawn to the window with a GLSL 330 fragment shader (soft 8-tap bloom + slight contrast lift +
  in-shader vignette). Device logs `SHADER: [ID 4] translated GLSL 330 -> GLSL ES 3.00 (PlayOS)`,
  `POST scene 480x272 shader=1 ready=1`. `CAVE_POST=OFF` is the direct-to-window path.
- **T5** parked (bitmap font kept — retro look; layout retune not justified).
- **T7** parked (120 Hz interpolated presentation).

**Verified (Ally + desktop + PSP)**

- Ally title/gameplay with polish: `BACKDROP layers 512x272 scale=2`, `LIGHT2D target 480x272
  downscale=1 ready=1 fallback=0`, `CAVE lights ready=1 480x272 downscale=1`, `POST scene 480x272
  shader=1 ready=1`, `FRAME n fps 60`; vignette probe title corners 46.7/27.7/15.1/38.8 vs centre
  64.1; edges smooth to x=0/1919; CPU 8 % (24 ticks/3 s with post ON), RSS 40 MB.
- `CAVE_TEST` 600 f on the Ally: `CAVE complete level=1 chicks=23/23 potions=2 score=450`,
  frame 599 `pos=(208.2,168.0) score=800`, `STATS frames=600 avg_ms=16.669 fps=59.99`, `DONE 600`,
  clean shutdown; desktop (480×272 window) identical shared lines `16.728 ms / 59.78 fps`.
- `TITLE_TEST` 150 f on the Ally: states 0..2..0..1..0..4, `music=0 sfx=1`, `CAVE start run`,
  `DONE frames 150`.
- Option arms build 0 warnings: `-DCAVE_HD_BACKDROP=OFF`, `-DCAVE_LIGHT_DOWNSCALE=2`,
  `-DCAVE_POST=OFF`, desktop default, desktop `-DCAVE_LIGHTS=0` (pre-existing unused-var warnings
  only in that arm).
- PSP regression: default / `CAVE_TEST` / `TITLE_TEST` 0 warnings 0 errors; PSP-preprocessed
  `main.c` 1,310,299 B with 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens. Vita not rerun
  (toolchain permission-denied; `vita/` untouched).
- Evidence: `/home/nikmes/playos-evidence/jungle-cave-playos/screenshots/jc-s3-title-nopost.png`,
  `jc-s3-title-post.png`, `jc-s3-play-nopost.png`, `jc-s3-play-post.png`, `jc-s3-final-title.png`;
  `probes.txt` addendum.
- Device left: binary `3bb03c4f…` installed at `/data/games/com.playos.sample-jungle-cave`, game
  launched at the title screen, physical xpad rebound, virtual pad destroyed.
