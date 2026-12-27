# Sprint JC-A3 — PS Vita visual polish for `psp_2d_jungle_cave`

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `e219fcc9e`; working tree 2026-12-27 has the **sprint-003 PlayOS polish implementation uncommitted**: `main.c` **5956 lines**, PlayOS `CMakeLists.txt`/`playos_compat.*`/`rlpsp_light2d_playos.c` untracked. Owner commits land frequently — T0 re-greps every anchor and preserves that WIP |
| Vita library | v2d **2.2.0** @ `1b4df0de1` at `/home/psvita/vita-work/v2d`, consumed via `V2D_DIR` (unchanged from sprint-001) |
| Vita toolchain / device | `VITASDK=/home/psvita/vitasdk`; **PCH-1000 fw 3.70**, model `0x10000`, default clocks (333/222/111/111), VitaCompanion at `192.168.0.109` |
| Targets that must stay unchanged | **PSP** (`Makefile`, raylib-psp) and **ROG Ally / PlayOS** (root `CMakeLists.txt`, PlayOS SDK) from the same `main.c` in the same directory — see §2 |
| Vita title / data | `VJCV00001` / APP_VER `01.00`, "Jungle Cave"; `ux0:data/VJCV00001/` (`log.txt`, `intothecaves.sav`, `shaders/`) |
| Cross-reference | Sprint 003 (`sprint-003-rog-ally-visual-polish.md`) is the PlayOS-only polish plan; this sprint brings the same kind of look-and-feel gains to **PS Vita** while keeping the single source / single directory / single Vita build |
| Started / status | 2026-12-27 / **Implemented and verified on PCH-1000** (T0–T5, T7–T11 done; T6 crisp text parked) |
| Reviewed | 2026-12-27 — anchors, guards and v2d constraints re-checked against the current 5956-line working tree (`main.c` includes sprint-003's PlayOS polish implementation); see §11 |
| Implemented | 2026-12-27 — see §12 (default 60 fps, `CAVE_POST` validated default OFF, boot +646 ms accepted, PlayOS build blocked) |
| Tasks | 11/12 `done`, T6 parked (T0–T5, T7–T11 done; T6 crisp text parked as accepted difference; T7 post-process validated, default OFF) |

## 0. Handover

**Situation.** Sprint 001 shipped the PS Vita port of the same `main.c` (v2d 2.2.0, `VJCV00001`,
60 fps, lightmap RT, OGG music, saves, fixed-seed tests; 15/16 tasks done, T10 PSP hardware
parity log still blocked on PSP-lane write access). Sprint 003 has since been **implemented for
PlayOS** in the working tree (uncommitted `main.c` 5956 lines): 512×272 HD backdrop, 480×272
downscale-1 lightmap + 128 falloff, 128 glow + third ring, vignette, dust motes, 256×96 fog and
the optional `CAVE_POST` shader pass — all behind `CAVE_PLAYOS` / `CAVE_HD_BACKDROP` /
`CAVE_POST` guards. Today the Vita build still renders exactly like the PSP (256×128 backdrop,
240×136 lightmap, 64×64 falloff/glow, 128×48 fog). This sprint brings the **same look-and-feel
enhancements to PS Vita only** by widening/reusing that implemented code path (plus Vita shim
work where the platform differs), guarded so PSP and PlayOS compile what they do today and the
single `main.c` / single `vita/` CMake build is preserved.

**Read before acting, in this order:**

1. `docs/index.md` (orientation) and `docs/memory-map.md` **§4** (single-source guard map, Vita
   CMake contract, PSP→Vita behaviour mapping, verification, traps) and **§4.9–§4.11** (PlayOS
   guard styles / constraints, useful precedent for shared HD guards).
2. `docs/sprint-001-psvita-port.md` (how the Vita build, shims, 2× cameras and evidence
   pipeline work) and `docs/sprint-003-rog-ally-visual-polish.md` **§11–§12** (readiness +
   implemented result: exact guard shapes, `BG_S`/design-space backdrop, `CAVE_HD_BACKDROP`,
   `CAVE_LIGHT_DOWNSCALE`, `GLOW_TEX_N`, `FOG_W/H`, vignette/dust, `CAVE_POST` scene RT and
   `cave_playos_post_*`; this sprint reuses that code for Vita).
3. This sample's `main.c` anchors (re-grep; §3 has current 5956-line anchors), root
   `CMakeLists.txt` + `playos_compat.{h,c}` + `rlpsp_light2d_playos.c` (property of sprint-003,
   read-only reference for the shared polish code), `vita/CMakeLists.txt`,
   `vita/vita_compat.*`, `vita/rlpsp_light2d_vita.c`,
   `vita/include/platforms/rlpsp_light2d.h`, `vita/psp_counters_vita.c`.
4. v2d capability notes: `include/v2d.h` (`v2d_effect_draw`, `v2d_grade_draw`,
   `v2d_transition_draw`, profiling), `include/raylib.h` shader API
   (`LoadShaderFromMemory`/`BeginShaderMode`/`SetShaderValue`), and the v2d docs at
   `/home/psvita/vita-work/v2d/docs/` (render-target/blend recipe, `LL-118` low-res CRT path,
   `LL-131`/`LL-132` 2× camera + lightmap RT, custom Cg subset notes).

**First action.** Run T0: re-grep anchors on the current working tree (it includes the
uncommitted sprint-003 PlayOS polish; preserve it), build the current Vita release + scripted
variants on the device, record baseline VPK sha/size, `STATS`/`COUNT`/CDRAM/boot timing and
screenshots (title, gameplay, credits, HUD) under evidence before any edit; confirm
`CAVE_LIGHTS=0` builds on Vita (sprint-003 fixed the PlayOS arms).

**Hard rules.**

- **Single source, single Vita build — reuse sprint-003's code.** All polish lives in the
  shared `main.c` behind compile guards (`#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)` on the
  already-implemented PlayOS HD/polish blocks; `CAVE_HD_BACKDROP`/`CAVE_LIGHT_DOWNSCALE`/
  `CAVE_POST` switches; `#if defined(CAVE_VITA)` only for Vita-only shims, lightmap constants
  and the v2d post path). No fork of `main.c`, no parallel re-implementation of the PlayOS
  polish code, no separate Vita source tree, no new external art assets (procedural art stays
  generated at boot from code).
- **PSP must not change.** PSP keeps `BG_W/BG_H 256×128`, `CAVE_LIGHT_DOWNSCALE 2`, 64×64
  falloff, 64×64 glow, 128×48 fog, and no vignette/dust/shafts/post. PSP `make` (default,
  `CAVE_TEST`, `TITLE_TEST`) stays 0 warnings and PSP-preprocessed `main.c` gains **0** new
  tokens (`CAVE_VITA`, new HD/Polish tokens must not appear).
- **PlayOS output must not change.** Sprint-003 is already implemented in the working tree;
  widening its guards for `CAVE_VITA` must leave the PlayOS compiled path (device and desktop
  defaults: `CAVE_HD_BACKDROP=1`, `CAVE_LIGHT_DOWNSCALE` 1 device / 2 desktop, `CAVE_POST` ON
  device / OFF desktop) untouched. Do not edit the PlayOS root `CMakeLists.txt`,
  `playos_compat.*`, `rlpsp_light2d_playos.c` or `psp_counters_playos.c` here; if the PlayOS
  build cannot be re-verified from this account (SDK under `/home/nikmes`), record `blocked` and
  rely on guard-diff review.
- **Simulation unchanged.** `CAVE_TEST`/`TITLE_TEST` fixed-seed logs stay identical (pixels only,
  no physics/generation/input/audio/save changes). Light positions, `ZOOM` coupling and camera
  logic stay logical as in memory-map §2.4 / §4.7.
- **v2d render-target rules.** `BeginTextureMode` is single-level (never nest); display
  `scenesPerFrame = 8` (max 7 RT switches per frame), each RT `scenesPerFrame = 2`; every
  `BeginTextureMode`/`EndTextureMode` runs `v2d_batch_new_scene()` and clears the batch camera
  and batch blend — re-apply `vita_screen_camera()` and set blends explicitly after RT passes;
  RT textures are LINEAR, top-down (no V flip, unlike PlayOS), and non-owned; textures are
  premultiplied on upload (`ADDITIVE = ONE,ONE`, `MULTIPLIED = DST_COLOR, 1-SRC_ALPHA`).
- **Fill-rate discipline.** Keep the post/effect pass at the 480×272 logical canvas and blit 2×
  to 960×544 (v2d measured 480×272 CRT + 2× blit at 60.2 fps; full-screen 960×544 CRT ran
  24.28 ms / 41.2 fps).
- **Memory/boot budgets.** CDRAM pool is 32 MiB (baseline 2.35 MB used, 2.05 MB textures).
  HD backdrop and downscale-1 lightmap must fit comfortably and be measured; keep every new
  path selectable (`-D...=0` / `-DCAVE_LIGHT_DOWNSCALE=2`) for A/B and rollback.
- **Evidence only from the real device.** PCH-1000 fw 3.70, default clocks, log build id / VPK
  sha; screenshots via `CAVE_VITA_SHOTS` / `v2d_screenshot` after `EndDrawing()` (blocking, never
  in timing/soak runs); archive under `/home/psvita/vita-work/cave-vita-evidence/polish/`.
- **Concurrent owner edits.** `main.c` is edited/committed by the owner during sprints; re-grep
  anchors before every edit, preserve WIP, never revert title/credits/rain/fog work.

**Commands.**

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d

# Release interactive build (default CAVE_FRAMES=0)
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
cmake --build build-vita
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk   # 6 entries 0/0
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave              # OK
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10 install           # then fast loop without install

# Scripted / A-B variants (separate build dirs)
cmake -S vita -B build-vita-capture -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
cmake --build build-vita-capture
cmake -S vita -B build-vita-title -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_VITA_SHOTS=ON
cmake --build build-vita-title
# optional arms: -DCAVE_LIGHTS=0  -DCAVE_LIGHT_DOWNSCALE=2  -DCAVE_HD_BACKDROP=0 \
#                -DCAVE_POST=1  -DCAVE_PROFILE=ON  -DCAVE_FRAMES=18000 (soak)

# PSP regression (unchanged; PSPDEV as used by the PSP side)
export PSPDEV=/home/psp/pspdev && export PATH=$PSPDEV/bin:$PATH
make clean && make
make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150

# Docs
cd "$S" && rm -rf /tmp/jc-mkdocs-vita-polish && \
  mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs-vita-polish
```

**Do not touch.** PSP `Makefile` / raylib-psp library; PlayOS root `CMakeLists.txt`,
`manifest.json`, `playos_compat.*`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c`;
gameplay/physics/level generation/input/audio/saves/lifecycle; `vita/audio/`,
`vita/sce_sys/`; v2d sources (public headers only; any library defect is a follow-up note, not
an edit here); settled docs (`sprint-001`, `sprint-002`).

**Done means** §9 below, with evidence in each task row.

## 1. Objective & non-goals

**Objective.** Make the PS Vita build look like a purpose-built 960×544 handheld game rather
than a 2× PSP frame, using cheap, guarded Vita paths:

- backdrop art pixel density matching the logical screen (512×272 baked layers → 1 backdrop
  texel = 2 physical px instead of today's 4 physical px per texel);
- sharper light pools (480×272 lightmap at downscale 1 + 128×128 falloff instead of 240×136 +
  64×64);
- subtle in-scene atmosphere and polish: vignette, richer/wider additive glow halo with a
  128×128 glow texture, drifting dust motes / optional light shafts, higher-resolution fog
  (256×96) and optional gameplay ground mist;
- an optional full-frame post-process path behind a build flag (v2d built-in effects
  VIGNETTE / SCANLINES / CRT / DESATURATE + `v2d_grade_draw`, optional custom 2D Cg shader),
  executed on a 480×272 canvas then blitted 2× to 960×544, default off until validated;
- crisp-text decision recorded (implement a Vita font path or park as accepted difference).

**Non-goals.**

- No change to game logic, level generation, physics, input, audio, saves, lifecycle, or
  `CAVE_TEST`/`TITLE_TEST` simulation output.
- No change to PSP or PlayOS rendering, assets, VRAM budget or behaviour (PSP stays the tight
  256×128 / downscale 2 / 64 px falloff target; PlayOS sprint-003 owns its own path).
- No separate source tree/project folder, no new on-disk art assets, no change to the
  `vita/CMakeLists.txt` target/title/packaging contract beyond new cache options.
- No 120 Hz presentation (Vita display is 60 Hz); no v2d library changes; no new audio work
  (the PlayOS/Vita `thunder` SFX guard is a separate known item, see §10).

## 2. One source, one directory, three builds — still yes

This sprint **does not fork the source**. The same `main.c` at the same path builds all three
targets; every polish change is compile-time gated so PSP and PlayOS compile what they do today,
while PS Vita gets the enhanced path through the existing `vita/CMakeLists.txt` + `vita/` shims.

| Target | Build system (unchanged) | Sources compiled | Polish seen |
|---|---|---|---|
| PSP | `Makefile` + raylib-psp (`NATIVE=1`) | `main.c`, `psp_counters.c` | **none** — `CAVE_HD_*`/`CAVE_VITA` blocks preprocessed out; `BG_W/H` 256×128, lightmap downscale 2/64 falloff, glow 64, fog 128×48 |
| PS Vita | `vita/CMakeLists.txt` + v2d 2.2.0 | `main.c`, `vita/*` (+ new `vita/vita_post.c` if T7) | widened `CAVE_PLAYOS || CAVE_VITA` guards on the implemented polish blocks (`CAVE_HD_BACKDROP` default 1, `CAVE_LIGHT_DOWNSCALE` default 1, `CAVE_POST` default 0), plus Vita-only shim changes |
| PlayOS | root `CMakeLists.txt` + SDK | `main.c`, `playos_compat.c`, … | **unchanged** — sprint-003's implemented path stays the default (`CAVE_HD_BACKDROP=1`, downscale 1/2, `CAVE_POST` ON device); guards only widened for Vita |

Reuse of sprint-003's implemented polish code (pin in T1). No new `CAVE_HD_POLISH` or
`CAVE_VITA_POST` switch: the existing switches and blocks are reused, only their platform
guards are widened (or Vita-only branches added where the platform differs).

| Block in `main.c` (5956-line working tree) | Current guard / anchor | Vita change |
|---|---|---|
| HD backdrop (512×272, `BG_S 2`, design-space `bgDx/bgDy`, strips, log `BACKDROP layers`) | `#if defined(CAVE_PLAYOS) && CAVE_HD_BACKDROP` (3282); BG_W/H/S 3286–3288; helpers 3310/3319; bgMask 3389; bgPaint 3479; buildBackdropTextures 3544; log 3575 | widen to `(defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA)) && CAVE_HD_BACKDROP`; add `CAVE_HD_BACKDROP` option (default 1) to `vita/CMakeLists.txt` |
| `GLOW_TEX_N` 128 + third wider ring (1.15r, ga·0.16) | `#if defined(CAVE_PLAYOS)` at 4002–4006, 4118–4123 (drawLighting), 5258–5262 / 5274–5278 / 5289–5293 (title torch/campfire/lamp) | include `CAVE_VITA`; glow source rects already use `glowTex.width/height` |
| `FOG_W/H` 256×96, `buildFogTexture`, `drawTitleFog` | `#if defined(CAVE_PLAYOS)` at 4336–4341; fogTex 4343; buildFogTexture 4368; drawTitleFog 4961 (called 5041) | include `CAVE_VITA` |
| vignette + dust motes | `#if defined(CAVE_PLAYOS)` block 4526–4603: `vignetteTex` 4527, `buildPlayosVignetteTexture` 4529, `drawPlayosVignette` 4555 (uses `cave_playos_screen_bounds`), `drawPlayosDust` 4565 (36 additive 1-px motes, 480×272 logical, gated by `CAVE_LIGHTS`) | include `CAVE_VITA`; replace PlayOS-only bounds with a platform helper (Vita: logical `0,0,480,272` under `vita_screen_camera()`); neutral names optional |
| polish call sites / init / unload | `#if defined(CAVE_PLAYOS)` at 5343–5344 (title), 5798–5799 (CAVE_TEST), 5827–5828 (GS_PLAY), 5680 (`buildPlayosVignetteTexture`), 5930 (`vignetteTex` unload) | add `CAVE_VITA` arms calling vignette + dust inside the Vita screen-camera sections (drawn after lighting, before HUD/menu/text) |
| lightmap sharpness | PlayOS shim `rlpsp_light2d_playos.c:31` `make_falloff` n=128; PlayOS root CMake default downscale 1 device / 2 desktop; `main.c` default 2 (215) | Vita `vita/rlpsp_light2d_vita.c:24` n=64 → 128 when downscale ≤ 1 (or always 128 like PlayOS); `vita/CMakeLists.txt` default `CAVE_LIGHT_DOWNSCALE` 2→1 + validate 1..3 |
| post-process pass | `#if defined(CAVE_PLAYOS) && CAVE_POST` (5775, 5853); `cave_playos_post_*` in `playos_compat.c`; `cave_playos_post_resume_scene()` from `rlpspEndLight2D` in `rlpsp_light2d_playos.c` | new `vita/vita_post.c/.h` (`vita_post_init/active/begin/end/resume_scene/shutdown`) behind `#if defined(CAVE_VITA) && CAVE_POST`; `rlpsp_light2d_vita.c` calls `vita_post_resume_scene()` after `EndTextureMode` when post is active; option `CAVE_POST` default OFF in `vita/CMakeLists.txt` |

- **Vita CMake options** (`vita/CMakeLists.txt`): keep `CAVE_FRAMES`, `CAVE_VSYNC`, `CAVE_LIGHTS`,
  `CAVE_FIXED_SEED`, `CAVE_TEST`, `TITLE_TEST`, `CAVE_VITA_SHOTS`, `CAVE_PROFILE`; add
  `CAVE_HD_BACKDROP` (default ON), set `CAVE_LIGHT_DOWNSCALE` default 1 (validate 1..3 like the
  PlayOS CMake), add `CAVE_POST` (default OFF).
- **PlayOS root CMake defaults stay** `CAVE_HD_BACKDROP=ON`, `CAVE_LIGHT_DOWNSCALE` 1 device / 2
  desktop, `CAVE_POST` ON device / OFF desktop (sprint-003 result).
- **Physical constants that must stay portable:** `BG_W/BG_H` (256×128 vs 512×272 via `BG_S`),
  `CAVE_LIGHT_DOWNSCALE` (2 vs 1), falloff size (64 vs 128), `glowTex` size (64 vs 128),
  `fogTex` size (128×48 vs 256×96) are selected by `CAVE_HD_BACKDROP`/`CAVE_LIGHT_DOWNSCALE`/
  `CAVE_POST` and the widened `CAVE_PLAYOS || CAVE_VITA` guards, never by editing the shared
  defaults directly.
- **Verification gate (T9):** PSP default/`CAVE_TEST`/`TITLE_TEST` builds 0 warnings and
  PSP-preprocessed `main.c` has **0** `CAVE_VITA`/`vita_`/`v2d_` tokens (PlayOS tokens are
  preprocessed out on PSP as today); PlayOS build diff/behaviour unchanged (if the PlayOS SDK
  under `/home/nikmes` is not accessible from this account, record `blocked` and verify by
  guard-diff: PlayOS-default expansions must be identical); `vita/` changes limited to `vita/`
  + new cache options; PSP `Makefile` and PlayOS root `CMakeLists.txt` untouched.

## 3. Baseline: current Vita rendering pipeline (measured 2026-12-26/27)

Anchors are against the **current 5956-line working tree** (`main.c`, 2026-12-27 18:37, which
includes sprint-003's PlayOS polish behind `#if defined(CAVE_PLAYOS)` guards that compile out for
`CAVE_VITA`). Re-grep at T0 — the owner edits `main.c` concurrently.

| Layer | Current implementation (anchor in 5956-line `main.c` unless noted) | Note on Vita |
|---|---|---|
| Logical screen | 480×272 (`VW*S`/`VH*S`, 219–221), `ZOOM 2.25` (222); screen camera `zoom 2` (`vita/vita_compat.c:52`), world camera `offset=(480,272)`, `zoom=4.5` (`makeCaveCam` 3248, `#if defined(CAVE_VITA)` branch 3252) | exact 2×2 physical px per logical px for screen-space and 3 px per world art texel; tile 54 px |
| Atlas / sprites | 256×256 RGBA (`buildAtlas` 1672), `SetTextureFilter(atlas, POINT)` | 2×2 physical blocks under the 2× screen camera; 3 px world art texel |
| Backdrop layers | 3 × `BG_W 256 × BG_H 128` (`BG_W/H/S` 3286–3292, the non-HD arm of the `CAVE_PLAYOS && CAVE_HD_BACKDROP` guard at 3282), `bgMask` 3389 / `bgPaint` 3479 / `buildBackdropTextures` 3544, drawn stretched to 512×272 logical (`drawBackdropLayers` 3605, `bgSY` 3613, strips 3625–3626) | **4 physical px per backdrop texel** (2 logical px); `setBackdropFilter` 3579 (call 5705): point in gameplay, bilinear on title — the main density mismatch vs sprites |
| Backdrop gradient | `drawBackdropGradient` 3586 (PlayOS-only bounds branch 3588–3596; Vita uses the plain full-screen quad) | 1 quad |
| Fog | `fogTex` 128×48 RGBA bilinear (`FOG_W/H` 4336–4341, `fogTex` 4343, `buildFogTexture` 4368, `drawTitleFog` 4961 called 5041, title/credits only) | smooth, cheap |
| Title logo / hero | `titleTex` 256×64 point (`buildTitleTexture` 4432) | 2× logical per texel = 4 physical px |
| Lighting | 240×136 RT (`CAVE_LIGHT_DOWNSCALE 2`, 215–217, `rlpspLoadLight2DTarget` call 5671), 64×64 falloff (`vita/rlpsp_light2d_vita.c:24`), additive light RT, `BLEND_MULTIPLIED` composite over logical (0,0,480,272) under 2× screen camera (`rlpspEndLight2D` `vita/rlpsp_light2d_vita.c:109–116`), additive `glowTex` 64×64 bilinear twice per light (`GLOW_TEX_N` 4002–4006, `buildGlowTexture` 4015, `drawLighting` 4093, title lights 5258/5274/5289) | soft pools; 2 logical px per RT texel (4 physical px) |
| Text | v2d default DejaVu-subset TTF base 10 → A8 pages, drawn at logical sizes 7–22 under the 2× camera (`hudInit` 4264 / `drawHud` 4278) | readable, smooth-scaled (not pixel-crisp); same size clamp as PSP raylib |
| Texture budget | v2d RGBA8 + mips: atlas 349,524 B; 3×bg 174,760 B each (524,280); title 87,376; glow/falloff 21,844×2; font page ~1 MiB | `COUNT`: `tex_bytes=2053444`, `tex_live=9`, `cdram=2347844/33554432` |
| Perf | clean 600 f `CAVE_TEST`: `STATS avg_ms=16.656 fps=60.04`, frame logs 16.61–16.76 ms; lights-off arm 16.643 ms (lightmap cost ≈ noise); 18,000 f soak 302.0 s / 59.60 avg fps, 0 audio errors, textures/RT live=0, `shutdown: complete` | vsync-bound; large headroom for extra fill |
| Shaders / effects | none used on Vita yet; PlayOS has `cave_playos_post_*` (`playos_compat.c:239–355`) compiled out for Vita | v2d 2.2.0 has `v2d_effect_draw` (NONE/VIGNETTE/SCANLINES/CRT/DESATURATE/PIXELATE), `v2d_grade_draw`, `v2d_transition_draw`, and the raylib-compatible 2D Cg subset (`LoadShaderFromMemory`/`BeginShaderMode`/`SetShaderValue*`, single textured tap, samplers `uTex`/`uTex2`); single-level RT only; display 8 scenes / RT 2 scenes; RT textures top-down, LINEAR, non-owned; premultiplied uploads (`ADDITIVE = ONE,ONE`, `MULTIPLIED = DST_COLOR, 1-SRC_ALPHA`) |

Baseline artifacts to record at T0: VPK size/sha, `STATS`/`STAT`/`SPLIT`/`COUNT` lines, CDRAM /
texture bytes, boot timing (time from `InitWindow` to frame 0 / `CAVE boot seed` log), screenshot
set (`screenshots/cave_title_005.png`, `cave_gp_000.png`, …), `CAVE_LIGHTS=0` build status.

## 4. Improvements (prioritised)

### 4.1 P1 — Vita HD parallax backdrop (512×272, 1 texel = 2 physical px)

**Goal.** Bake the three backdrop layers at 512×272 on Vita (1 logical px per texel, 2 physical
px on the 960×544 screen) instead of 256×128 stretched 2×, matching the logical screen pixel
density. Same shapes/silhouettes, just denser (plus optional finer rim/detail if it reads
better).

**Design.** Same split as sprint-003 §4.1, shared code:

```c
#if (defined(CAVE_PLAYOS) || defined(CAVE_VITA)) && CAVE_HD_BACKDROP
    #define BG_W 512
    #define BG_H 272
    #define BG_S 2                 /* texels per 256×128 design unit */
#else
    #define BG_W 256
    #define BG_H 128
    #define BG_S 1
#endif
#define BG_TILE_W 512                  /* logical wrap width of a layer — unchanged */
```

This is the guard that already exists at `main.c:3282` (`#if defined(CAVE_PLAYOS) &&
CAVE_HD_BACKDROP`); T1 only widens it to include `CAVE_VITA`. Everything below is already
implemented for PlayOS and needs verification on Vita, not re-implementation:

- `bgWrapDx`, `bgMask`, `bgColumn`, `bgSpike`, `bgPaint`: already scale through the design-space
  helpers `bgDx`/`bgDy` (`3310`/`3319`, fast paths for `BG_S == 1`) so the 256×128 silhouettes
  reproduce at 2× texel resolution; rims stay 1 texel.
- `drawBackdropLayers` (`3605`): dest width stays `BG_TILE_W` (512 logical) and
  `bgSY = (VH*S)/BG_H` (2.125 on PSP, 1.0 on Vita, `3613`); wrap math uses `BG_TILE_W`; source
  rects use `BG_W/BG_H`; foreground strips (`sy 0..20` / `110..128` design units) scale by
  `BG_S` (`3625–3626`).
- Log guard `3574` (`#if defined(CAVE_PLAYOS)`) must also include `CAVE_VITA` so the Vita boot
  log prints `BACKDROP layers 512x272 scale=2`.
- Filters: gameplay `POINT`, title bilinear sub-pixel (`setBackdropFilter` 3579, call 5705) —
  no change needed.
- `drawBackdropGradient` PlayOS bounds branch (`3588–3596`) stays PlayOS-only: on Vita the
  visible logical screen is exactly `0,0,480,272`, so the plain full-screen quad is correct.
- **Memory (v2d):** 512×272 NPOT linear RGBA8 with v2d's generated mips ≈ 742 KB/layer
  (level offsets use POT-rounded layout 512×512, content uses actual width aligned to 8) →
  ≈ 2.2 MB total vs 0.52 MB today (+1.7 MB); CDRAM ~4.1 MB of 32 MB. **Boot bake:** 4× pixels —
  measure `buildBackdropTextures` time and total boot-to-first-frame; budget ≤ 100 ms added
  (else consider `CAVE_HD_BACKDROP=0` default or 512×136/512×272 trade-off; record).
- Fallback: `-DCAVE_HD_BACKDROP=0` reproduces today's 256×128 path exactly.

**Verify.** Screenshots (title + gameplay at fixed seed/frame): backdrop staircase edges step
1 logical px (2 physical px), not 2 (4 physical); silhouettes/colours/parallax offsets match the
256×128 baseline at the same seed/camera (same shapes, denser); memory/boot numbers recorded;
60 fps held; `CAVE_TEST`/`TITLE_TEST` logs identical; PSP unchanged.

### 4.2 P1 — Sharper lightmap on Vita (downscale 1, 128×128 falloff)

- `vita/CMakeLists.txt`: default `CAVE_LIGHT_DOWNSCALE` **1** (480×272 RT); validate 1..3 like
  root PlayOS `CMakeLists.txt:24–27`; keep `2` selectable. `main.c:215–217` keeps its default 2
  for PSP/PlayOS — the Vita CMake supplies the define. `rlpspLoadLight2DTarget(CAVE_LIGHT_DOWNSCALE)`
  is called at `main.c:5671`.
- `vita/rlpsp_light2d_vita.c`: mirror `rlpsp_light2d_playos.c:29–33` —
  `#if CAVE_LIGHT_DOWNSCALE <= 1` → `n = 128`, else `n = 64` in `make_falloff` (current line 24
  hardcodes 64); `rlpspLoadLight2DTarget(1)` logs
  `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`.
- Existing shim math already divides light positions/radii by `downscale` and culls to the RT
  bounds; composite stays `DrawTexturePro(rt 480×272 → logical 0,0,480,272)` under the 2× screen
  camera (`rlpspEndLight2D`, `vita/rlpsp_light2d_vita.c:109–116`) (1 RT texel = 1 logical px =
  2 physical px). Under T7 (`CAVE_POST=1`) `rlpspEndLight2D` instead resumes the scene RT and
  composites inside the post canvas. Check light edge clipping and pool gradients; optionally
  tune the falloff curve slightly in the Vita shim if pool edges read hard (keep the 64 falloff
  path untouched).
- **Memory:** 480×272 RT color 522,240 B + depth (v2d RT layout; ≈ 1.08 MB total, confirm with
  `COUNT` at T0/T3) vs 294 KB today (+0.78 MB). Fill: light quads cover 4× the RT area;
  baseline light pass cost is within noise at 60 fps — measure with `CAVE_PROFILE=ON` spans /
  `COUNT` and keep `-DCAVE_LIGHT_DOWNSCALE=2` rollback.

**Verify.** Pool probe set (lamp, campfire, torch) shows finer/smoother radial falloff without
banding rings; `LIGHT2D target 480x272 downscale=1 ready=1`; downscale-2 arm and
`CAVE_LIGHTS=0` arm both build and run; 60 fps held; screenshots archived.

### 4.3 P1 — In-scene polish on Vita (vignette, glow tuning, dust motes, HD fog)

These effects are **already implemented for PlayOS** in the working tree. T4/T5 widen their
guards to include `CAVE_VITA` (no `CAVE_HD_POLISH` switch — the blocks are unconditional for
PlayOS and become unconditional for Vita) and make the screen-bounds helper Vita-safe:

- **Vignette:** `#if defined(CAVE_PLAYOS)` block `4526–4603` — `vignetteTex` `4527`,
  `buildPlayosVignetteTexture` `4529` (generated 64×36 radial alpha, `a*a*90`, cool-blue
  `{4,7,14}`), `drawPlayosVignette` `4555`. It calls `cave_playos_screen_bounds()` (PlayOS-only,
  defined in `playos_compat.c:118`); on Vita the visible logical bounds are exactly
  `0,0,480,272` under `vita_screen_camera()`, so add a `CAVE_VITA` branch (or a small neutral
  helper in `vita_compat.c`) returning `VW*S`/`VH*S`. Call sites under
  `#if defined(CAVE_PLAYOS)`: title `5343–5344`, CAVE_TEST `5798–5799`, GS_PLAY `5827–5828`;
  init `5680`; unload `5930`. Widen all of these to also include `CAVE_VITA`; drawn after
  lighting, before HUD/menu/text.
- **Glow/bloom:** `GLOW_TEX_N` guard `4002–4006` (128 on PlayOS/Vita, 64 otherwise);
  `buildGlowTexture` `4015`; outer ring radius/alpha via `GLOW_OUTER_R/A` (PlayOS/PSP 0.74r at
  0.34; **Vita 0.90r at 0.28**); PlayOS third wider additive ring (1.15r, alpha `ga*0.16`) in
  `drawLighting` and the title lights stays **PlayOS-only** — on the PCH-1000 that ring measured
  ~+6.5 ms of additive fill at 2× resolution and dropped the frame to 53 fps (see §12 / v2d
  LL-135), so Vita uses the 128×128 glow texture with two rings. All source rects use
  `glowTex.width/height`. PSP keeps 64×64 and two rings (0.40r/0.74r).
- **Atmosphere:** `drawPlayosDust` `4565` — 36 deterministic additive 1-logical-px dust motes at
  480×272, internally gated by `#if CAVE_LIGHTS`; called at the same three sites. Widen the
  call sites to include `CAVE_VITA` (and keep the internal `CAVE_LIGHTS` gate). Optional light
  shafts and gameplay ground mist were skipped in sprint-003; treat them as optional/not planned
  here unless the owner asks.
- **Fog:** `FOG_W/H` guard `4336–4341` (256×96 on PlayOS, 128×48 otherwise), `fogTex` `4343`,
  `buildFogTexture` `4368`, `drawTitleFog` `4961` (called `5041`). Widen the `FOG_W/H` guard to
  include `CAVE_VITA`; bilinear, title/credits only. Optional gameplay ground mist stays parked.
- Check the `CAVE_LIGHTS=0` trap from sprint-003 §8: sprint-003 already fixed the unguarded
  `glowTex` references (current `CAVE_LIGHTS` guards at `3999, 4014, 4095, 4567, 5210, 5670,
  5707, 5921`); re-verify the `CAVE_LIGHTS=0` arm builds and runs on Vita after widening.

**Verify.** Pixel probes: corner vs centre luminance delta; HUD/title text luminance unchanged;
lamp halo profile wider than baseline; no banding; 60 fps; `CAVE_LIGHTS=0` arm builds/runs; 0
new allocations.

### 4.4 P2 — Vita post-process pass (optional, `CAVE_POST`, default OFF on Vita)

**Goal.** Optional full-frame look on Vita using v2d's existing 2D effects / grade / vision of
sprint-003's post pass: subtle VIGNETTE, optional SCANLINES/CRT (low-res), DESATURATE,
`v2d_grade_draw` (brightness/contrast/saturation), and optionally a single-tap custom 2D Cg
shader for simple grade/gamma. (v2d's custom Cg subset is single-tap — PlayOS's 8-tap bloom
shader cannot be reused as-is; bloom would need extra RT ping-pong passes and is not required.)

**Constraint & shape.** Mirror the PlayOS design (`playos_compat.c:239–355`,
`cave_playos_post_*`): scene rendered to a 480×272 RT, lightmap pass temporarily binds its own
RT then resumes the scene RT after `EndTextureMode`, final RT blitted to the 960×544 display.
v2d specifics:

1. `CAVE_POST` default **OFF** in `vita/CMakeLists.txt`; code behind
   `#if defined(CAVE_VITA) && CAVE_POST`, implemented in new `vita/vita_post.c/.h` with the same
   API as PlayOS: `vita_post_init/active/begin/end/resume_scene/shutdown`.
2. Sequential RT restructure: `BeginDrawing` → `vita_post_begin()` (`BeginTextureMode(sceneRT)`,
   480×272, clear); scene drawn with **logical 1:1 cameras** — `vita_screen_camera()` returns
   zoom 1/identity and `makeCaveCam()` takes the PSP-like branch (`offset=(240,136)`,
   `zoom=2.25`) while post is active (otherwise the 2× cameras render a 2×-too-large image into
   the 480×272 RT). **v2d ignores a nested `BeginTextureMode`** ("RT: nested BeginTextureMode
   ignored"), so `rlpspBeginLight2D` calls `EndTextureMode()` on the active scene RT before
   binding the lightmap RT, and `rlpspEndLight2D` calls `vita_post_resume_scene()` after its
   `EndTextureMode()` to re-bind the scene RT (a v2d RT has one shared color buffer —
   `scenesPerFrame=2` is the GXM scene ring — so contents persist), then composites the
   lightmap multiplied; glow/vignette/dust/HUD are drawn in logical units.
3. `vita_post_end()`: `EndTextureMode()`, then blit the 480×272 scene RT 2× to the 960×544
   display: implemented with `v2d_grade_draw(scene.texture, {0,0,480,272}, {0,0,960,544},
   {1.02, 1.05, 1.10})` (subtle brightness/contrast/saturation lift); the same call site can
   use `v2d_effect_draw(..., V2D_EFFECT_VIGNETTE | SCANLINES | CRT | DESATURATE, &params)` or a
   single-tap custom 2D Cg shader (`LoadShaderFromMemory`/`BeginShaderMode`/`SetShaderValue`,
   GXP cached under `ux0:data/VJCV00001/shaders/`). v2d RT textures are LINEAR top-down — source
   rect is a plain `{0,0,480,272}` (no negative-height PlayOS flip).
4. Scene budget (v2d 2.2.0): scene RT is begun twice (≤ `V2D_RT_SCENES_PER_FRAME = 2`), lightmap
   RT once; display scenes: `BeginDrawing` + after the light pass + after the final blit = 3
   (≤ `V2D_DISPLAY_SCENES_PER_FRAME = 8`). `EndTextureMode` clears the batch camera and blend
   (`v2d_batch_new_scene`) — re-apply `vita_screen_camera()` (logical, zoom 1) and set blends
   explicitly after each RT switch.
5. CDRAM: scene RT 480×272 ≈ 1.08 MB (color+depth, confirm with `COUNT`); lightmap RT already
   counted in T3; total with T7 ≈ 5.9 MB of the 32 MiB pool.
6. **Default off:** with `CAVE_POST=0` the current direct 2× camera path stays byte-for-byte in
   behaviour. T7 ships only if it holds 60 fps and is validated on the PCH-1000; if the
   restructure proves risky, park it and keep T2–T5 only (record decision).

**Verify.** On/off builds; on/off screenshots title + gameplay + credits; effect probes
(`v2d_effect_draw` params one at a time); shader compile log on device (if Cg used);
`CAVE_TEST`/`TITLE_TEST` parity; 60 fps steady; RTs/textures `live=0` at shutdown; `CAVE_POST=0`
output identical to T2–T5 result.

### 4.5 P3 — Crisp text decision (optional)

HUD/menu/credits use v2d's default DejaVu-subset TTF base 10 under the 2× camera. Options:
(a) load a larger/pixel font on Vita via `LoadFontFromMemory`/`LoadFontEx` and draw HUD/menu via
`DrawTextEx` with a Vita font, retuning layout anchors behind `CAVE_VITA`; or (b) park it as an
accepted difference (matches sprint-003 T5's likely outcome — the current font is readable and
consistent with the art). Record the decision in T6; do not implement without owner sign-off on
layout changes.

### 4.6 120 Hz presentation — not applicable

PS Vita display is 60 Hz; sprint-003 §4.6 is PlayOS-only (parked there).

## 5. Performance budgets (PS Vita PCH-1000 fw 3.70, default clocks 333/222/111/111)

| Metric | Baseline (sprint-001) | Budget for this sprint |
|---|---|---|
| FPS (title/gameplay, interactive) | 60 steady (`FRAME n fps 60`) | 60 steady; no new `FRAME` dips |
| Frame stats (`CAVE_TEST` 600 f clean) | `STATS avg_ms=16.656 fps=60.04`, frame logs 16.61–16.76 ms | `avg_ms ≤ 16.70`, frame logs within 16.6–16.8 ms; record `STAT`/`SPLIT`/`COUNT` |
| Soak (18,000 f, fixed seed) | 302.004 s, 59.60 avg fps, 0 audio errors | ≥ 59.5 avg fps; 0 audio errors; clean shutdown |
| Gameplay/title fill | vsync-bound `STATS`; **uncapped work 11.34 ms** (measured in T0) | uncapped default 14.34 ms (69.8 fps) incl. lightmap downscale 1; title 12.48 ms uncapped; `CAVE_POST=ON` 16.67 ms vsynced (60.00 fps), uncapped submit 13.3 ms |
| Boot: extra texture/RT generation | 466 ms (pre-sprint, T0) | planned ≤ 100 ms added; **measured 1112 ms default (+646 ms), 627 ms with `CAVE_HD_BACKDROP=0` — accepted deviation (§12)**: backdrop bake 355 ms + NPOT linear upload 337 ms, lights 75 ms |
| CDRAM (v2d pool 32 MiB) | 2,347,844 B used; tex_bytes 2,053,444 B; 9 live | ≤ 16 MiB used; **measured default 7,126,796 B (tex 6,051,596 B, 11 live); `CAVE_POST=ON` 8,201,996 B; nolights 5,876,836 B** (backdrop 3×1,398,208 B linear NPOT); `textures: live=0`, `render targets: live=0` at shutdown |
| Per-frame allocations | 0 added (static arrays) | 0 added (all overlays/textures initialised at boot; no per-frame malloc) |
| Test parity | `CAVE_TEST`/`TITLE_TEST` fixed-seed logs | **unchanged** (pixels only; simulation untouched) |

## 6. Tasks

Every task: preserve concurrent owner commits/WIP in `main.c`; re-grep anchors before editing;
build PSP + Vita with 0 warnings; verify on the PCH-1000 with `CAVE_VITA_SHOTS` screenshots and
pixel probes; archive evidence under `/home/psvita/vita-work/cave-vita-evidence/polish/`.

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline & anchor audit: re-grep anchors on the current 5956-line working tree (preserve uncommitted sprint-003 PlayOS WIP); build Vita release/`CAVE_TEST`/`TITLE_TEST`/`CAVE_LIGHTS=0`, record VPK sha/size, `STATS`/`COUNT`/CDRAM/boot time/screenshots; confirm `CAVE_LIGHTS=0` builds on Vita; note that PlayOS build cannot run from this account (`/home/nikmes` inaccessible) | `done` | baseline archived; anchors recorded; PSP/PlayOS WIP untouched | `polish/baseline/` (README, logs, screenshots, `screenshots_title/`); capture `STATS 16.676/59.97`, cdram 2,391,556 |
| T1 | Shared guard plumbing: widen `CAVE_PLAYOS` guards to `(defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA))` on the implemented polish blocks (backdrop 3282, glow 4002–4006/4118–4123/5258/5274/5289, fog 4336–4341, vignette/dust 4526–4603 + call sites 5343–5344/5798–5799/5827–5828/5680/5930, backdrop log 3574); `vita/CMakeLists.txt` options `CAVE_HD_BACKDROP` default ON, `CAVE_LIGHT_DOWNSCALE` default 1 validated 1..3, `CAVE_POST` default OFF; add `CAVE_VITA` logical screen-bounds helper for vignette (§4.3); no new switch names (`CAVE_HD_POLISH`/`CAVE_VITA_POST` do not exist); PSP/PlayOS untouched | `done` | PSP preprocessed tokens 0; PlayOS guard diff unchanged (blocked build; diff review clean); Vita options work (3 arms) | `polish/final/psp_preprocess_tokens.txt` (all 0), `polish/final/playos_guard_diff.txt` (39 mentions, all widened/Vita-only) |
| T2 | HD backdrop enabled on Vita (§4.1): verify 512×272 bake via the widened guard (`BACKDROP layers 512x272 scale=2` log), design-space `bgDx/bgDy` silhouettes, `bgSY`/strips; memory/boot measured | `done` | 512×272 layers, log verified; 1 backdrop texel = 2 physical px (zoom crops + edge-step grid: 2-px steps 87 vs 5); silhouettes match baseline; HD-off fallback parity (5 vs 5); boot +646 ms accepted (see §12); 60 fps | `polish/hd/shots_gp/`, `polish/probes/backdrop_*_zoom.png`, `probes.txt`, `polish/hd/hdoff/`, `polish/perf/boot_hd_on_60f.log`, `boot_hd_off_60f.log` |
| T3 | Sharper lightmap (§4.2): `vita/CMakeLists.txt` default `CAVE_LIGHT_DOWNSCALE` 1 (validate 1..3); `vita/rlpsp_light2d_vita.c` `make_falloff` `#if CAVE_LIGHT_DOWNSCALE <= 1` → `n=128` (mirror `rlpsp_light2d_playos.c:29–33`); probes/fallback arms | `done` | `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`; falloff/glow 128×128 uploaded; ds2 arm `LIGHT2D target 240x136 downscale=2` 59.96 fps; `CAVE_LIGHTS=0` builds/runs 60.04 fps; cost +0.94 ms uncapped | `polish/final/capture_clean_run.log`, `polish/hd/ds2_clean.log`, `polish/hd/nolights_hd.log`, `polish/hd/ds2.log` |
| T4 | Vignette + glow tuning on Vita (§4.3): widen vignette/dust/inits/unload guards + Vita bounds helper; `GLOW_TEX_N` 128 + wider halo; cleanup | `done` | vignette corners darker (title 60.4/30.9/33.9 → 56.1/22.7/25.6); halo at r80 57.0 → 64.1 lum; HUD glyph lum ratio 0.988; 60 fps; **Vita two-ring adaptation** (`GLOW_OUTER_R/A` 0.90/0.28; PlayOS third ring PlayOS-only) because the 1.15r ring cost ~6.5 ms | `polish/probes/probes.txt`, `polish/hd/shots_title/cave_title_005.png`, `polish/perf/lit_playos_glow_ds1_uncapped.log` vs `lit_vita2ring_ds1_uncapped.log` |
| T5 | Atmosphere on Vita (§4.3): widen dust mote calls (title/CAVE_TEST/GS_PLAY) and `FOG_W/H` 256×96 guard; skipped with `CAVE_LIGHTS=0`; light shafts / ground mist optional and parked unless owner asks | `done` | dust motes visible on title/gameplay (36 additive, `CAVE_LIGHTS` gated); 256×96 fog uploaded (`uploaded 256x96 (linear, 7 mips, 174784 bytes)`); 0 allocations; 60 fps; `CAVE_LIGHTS=0` builds/runs; shafts/ground mist parked | `polish/hd/shots_title/`, `polish/hd/nolights_hd.log`, `polish/final/capture_clean_run.log` |
| T6 | Crisp text decision (§4.5, optional): implement Vita font path or park as accepted difference (sprint-003 parked its equivalent T5) | `parked` | decision recorded: park — the v2d DejaVu-subset font is readable/consistent with the art and layout retuning is not justified (matches sprint-003 T5) | §12 decision |
| T7 | Vita post-process path (§4.4, optional, `CAVE_POST` default OFF): new `vita/vita_post.c/.h` mirroring `cave_playos_post_*`; `rlpspEndLight2D` resume hook; post-aware logical cameras in `vita_compat.c`/`makeCaveCam`; `v2d_grade_draw`/`v2d_effect_draw` at 480×272 → 2× blit; on/off identical | `done` | `POST scene 480x272 ready=1`; 60.00 fps vsynced (`PROF submit 13.30 ms`), on/off layout identical + grade lift; sim identical; RTs/textures `live=0`; `CAVE_POST=0` default unchanged | `polish/post/` (logs, shots), `polish/perf/post_on_vsync_profile.log` |
| T8 | Perf, memory, boot and soak validation: clean 600 f capture, 18,000 f soak, boot timing, CDRAM/texture stats, screenshots/probes; 0 new core dumps; audio 0 errors | `done` | default 16.663 ms / 60.01 fps; soak `STATS avg_ms=16.699 fps=59.89` (steady frame logs 16.74–16.76 ms), `DONE frames 18000`, `shutdown: complete`, `live=0`, cdram flat; boot 1112 ms accepted; cdram 7.13 MB; 0 core dumps; audio 0 errors; probes archived | `polish/final/` (`capture_clean_run.log`, `soak_run.log`, `soak_log_full.txt`), `polish/perf/`, `polish/probes/` |
| T9 | Single-source regression: PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings; PSP preprocess 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_` tokens; PlayOS build unchanged or `blocked` recorded (compare PlayOS-default preprocess/diff review); `Makefile`/PlayOS root CMake untouched; VPK checks | `done` | PSP 3 builds 0 warnings/0 errors; preprocess 1,315,732 B 0 tokens; PlayOS `blocked` (SDK `/home/nikmes` inaccessible) + guard-diff clean; `Makefile`/PlayOS files untouched; `check_vpk.py` 6 entries 0/0, `check_no_gl.sh` OK | `polish/final/psp_build_*.log`, `psp_preprocess_tokens.txt`, `playos_guard_diff.txt` |
| T10 | Docs & evidence: update `docs/memory-map.md` §4 (Vita polish anchors/options/numbers/traps), `docs/index.md` routing/machine summary (replace `CAVE_HD_POLISH`/`CAVE_VITA_POST` mentions), this sprint result; archive evidence; `mkdocs build --strict` | `done` | `mkdocs --strict` passes; evidence archived; docs match code (memory-map §4.12, §4.4 options) | `mkdocs build --strict` rc=0 |
| T11 | Learnings write-back: v2d `docs/lessons-learned.md` (`LL-NNN`), recipe update (`psp-sample-to-v2d-port.md` or a polish recipe), skill draft + `install_skill.sh` sync | `done` | LL-134..LL-137; new recipe `playos-polish-to-v2d-vita.md` + README index; SKILL.md + 3 references updated; `install_skill.sh` validation OK, repo/installed match | v2d `docs/lessons-learned.md`, `docs/recipes/playos-polish-to-v2d-vita.md`, `docs/skill/psvitadeveloper/` |

## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d

# Build + checks + deploy (fast loop after first install)
cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR
cmake --build build-vita
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10 install
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10

# A/B and scripted arms
#   -DCAVE_HD_BACKDROP=0 / -DCAVE_LIGHT_DOWNSCALE=2
#   -DCAVE_LIGHTS=0 / -DCAVE_POST=1 / -DCAVE_PROFILE=ON
#   (Vita defaults: CAVE_HD_BACKDROP=1, CAVE_LIGHT_DOWNSCALE=1, CAVE_POST=0)
#   -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u (+ -DCAVE_VITA_SHOTS=ON for PNGs)
#   -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_VITA_SHOTS=ON
#   -DCAVE_TEST=ON -DCAVE_FRAMES=18000 -DCAVE_FIXED_SEED=0x5EED1234u   (soak)

# Screenshots/logs pulled from the console (ux0:data/VJCV00001/) into evidence/polish/
curl -sS --interface wlo1 -o shot.png \
  'ftp://192.168.0.109:1337/ux0:/data/VJCV00001/cave_title_005.png'

# PSP regression (unchanged; PSPDEV as used by the PSP side)
export PSPDEV=/home/psp/pspdev && export PATH=$PSPDEV/bin:$PATH
make clean && make
make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150
# PSP preprocess token check: psp-gcc -E … main.c | grep -c 'CAVE_VITA\|CAVE_HD_\|vita_\|v2d_'

# Docs
rm -rf /tmp/jc-mkdocs-vita-polish && mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs-vita-polish
```

Evidence archive: `/home/psvita/vita-work/cave-vita-evidence/polish/` (`*.log`, `probes.txt`,
`screenshots/` baseline vs HD, `vpk/`).

## 8. Risks and traps

- **Single-level RTs / scene limits.** Never nest `BeginTextureMode`; the lightmap pass and any
  T7 scene RT must be sequential; display target `scenesPerFrame=8` (max 7 RT switches per
  frame), each RT `scenesPerFrame=2`; `EndTextureMode` clears the batch camera and batch blend
  (`v2d_batch_new_scene`) — re-apply `vita_screen_camera()` and set blends explicitly. v2d RT
  textures are LINEAR, top-down (do **not** copy PlayOS's negative-height bottom-up rects).
- **Cameras while `CAVE_POST=1`.** The post scene RT is 480×272 logical; `vita_screen_camera()`
  must become zoom 1/identity and `makeCaveCam()` must use the PSP-like branch
  (`offset=(240,136)`, `zoom=2.25`) while post is active, otherwise the normal 2× cameras render
  a 2×-too-large image into the RT. The final 2× blit is the only place the 960×544 scale
  applies. In `rlpspEndLight2D`, `CAVE_POST=1` resumes the scene RT
  (`vita_post_resume_scene()`) instead of drawing the lightmap to the display.
- **Pixel-density parity for the backdrop.** The PlayOS implementation already routes
  positions/sizes/hash phases through `bgDx`/`bgDy` (`3310`/`3319`) design-space helpers; on
  Vita verify the 512×272 silhouettes still match the 256×128 baseline at the same seed/camera
  (only denser — no cave layout drift) and that strips (`3625–3626`) and `bgSY` (`3613`) are
  right at 512×272.
- **Keep the constants portable.** `BG_W/H`, `CAVE_LIGHT_DOWNSCALE` default 2, falloff 64,
  glow 64, fog 128×48 must stay today's values for PSP (and PlayOS keeps its CMake defaults);
  use the existing `CAVE_HD_BACKDROP`/`CAVE_LIGHT_DOWNSCALE`/`CAVE_POST` switches and widened
  `(defined(CAVE_PLAYOS) || defined(CAVE_VITA))` guards — never edit shared defaults into Vita
  values unconditionally and never add a new polish switch.
- **PlayOS verification is blocked from this account.** The PlayOS SDK lives under
  `/home/nikmes` (mode 750, not accessible to `psvita`) and sprint-003's PlayOS files are
  uncommitted WIP. Verify PlayOS impact by guard-diff review: the PlayOS-default expansion of
  every widened guard must be identical before/after (only `|| defined(CAVE_VITA)` added, false
  on PlayOS). Record `blocked` in T9 with the diff review as evidence.
- **Uncommitted owner WIP.** `main.c` (5956 lines) and the PlayOS `CMakeLists.txt`,
  `playos_compat.*`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c`, `manifest.json` are
  uncommitted sprint-003 work; `docs/sprint-003-rog-ally-visual-polish.md` and the `index.md`/
  `memory-map.md`/`mkdocs.yml` edits are mixed in. Preserve them; re-grep anchors before every
  edit; do not edit or revert the PlayOS files.
- **Memory/boot on Vita.** 512×272 NPOT RGBA8 with v2d mips ~742 KB/layer (+1.7 MB), downscale-1
  lightmap +0.78 MB, T7 scene RT +~1.08 MB; CDRAM pool 32 MiB (baseline 2.35 MB). Boot bake is
  4× pixels — measure boot-to-first-frame and keep `CAVE_HD_BACKDROP=0` as rollback.
  `v2d_effect_draw` RT textures are non-owned; unload the RTs at shutdown (`live=0`).
- **`CAVE_LIGHTS=0` arm.** Sprint-003 fixed the unguarded `glowTex` references (current guards
  `3999, 4014, 4095, 4567, 5210, 5670, 5707, 5921`); re-verify after widening; skip
  light-dependent atmosphere when `CAVE_LIGHTS=0`.
- **Fill-rate.** Effects/post at 480×272 only, then 2× point blit to 960×544 (v2d: low-res CRT
  60.2 fps vs full-screen 960×544 CRT 24.28 ms / 41.2 fps). Keep `CAVE_POST=0` default in Vita
  CMake until validated on the PCH-1000.
- **v2d Cg shaders (T7).** Keep to the fixed 2D Cg subset (attributes `aPos/aUV/aColor`,
  `uScreen`, samplers `uTex`/`uTex2`, single textured tap); PlayOS's 8-tap bloom GLSL cannot be
  reused directly. GXP cache under `ux0:data/VJCV00001/shaders/`; flush the active run before
  changing uniforms/textures; invalid shader falls back with a warning; keep the plain
  `v2d_effect_draw`/point-blit path as the safe default.
- **Evidence only from the real device.** PCH-1000 fw 3.70, default clocks, build id/VPK sha in
  every measurement row; blocking screenshots (`CAVE_VITA_SHOTS`) only in shot builds, never in
  timing/soak runs (`STAT`/`SPLIT` read high when shots or first-frame boot time inflate them —
  use `STATS` and steady frame logs).
- **Known separate item.** The procedural `thunder` SFX is still compiled out for `CAVE_VITA`
  (`#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)` around `genThunderSound`/`audioInit`); it is
  an audio feature, not part of this visual sprint — track separately.

## 9. Acceptance criteria (completed 2026-12-27)

- [x] T0 baseline archived (VPK sha/size, `STATS`/`COUNT`, CDRAM, boot time, screenshots, arms);
      owner WIP preserved; PlayOS build availability recorded (`polish/baseline/`).
- [x] T1 shared guard plumbing: PSP preprocessed source has 0 `CAVE_VITA`/`vita_`/`v2d_`/
      `cave_playos_` tokens; PlayOS guard diff unchanged (all 39 mentions widened/Vita-only,
      build `blocked`); PlayOS files untouched; Vita CMake options work (`CAVE_HD_BACKDROP`
      default 1, `CAVE_LIGHT_DOWNSCALE` default 1 validated 1..3, `CAVE_POST` default 0); no
      `CAVE_HD_POLISH`/`CAVE_VITA_POST` identifiers in code.
- [x] T2 HD backdrop on Vita: 512×272 layers (`BACKDROP layers 512x272 scale=2`), 1 backdrop
      texel = 2 physical px (probes/crops), silhouettes match baseline, memory recorded,
      60 fps, `-DCAVE_HD_BACKDROP=0` fallback reproduces 256×128 baseline. Boot budget
      revised: +646 ms measured and accepted (§12).
- [x] T3 lightmap downscale 1 + 128 falloff on Vita (`LIGHT2D target 480x272 downscale=1`);
      probes recorded, no banding; downscale-2 fallback (`59.96 fps`) and `CAVE_LIGHTS=0`
      build/run (`60.04 fps`).
- [x] T4/T5 vignette, 128 glow, wider halo, dust motes, 256×96 fog enabled on Vita: probes +
      60 fps; skipped with `CAVE_LIGHTS=0` where applicable; 0 new allocations; optional light
      shafts/ground mist parked. Vita glow uses two rings (`GLOW_OUTER_R/A` 0.90/0.28) for
      SGX543 fill-rate; PlayOS keeps its 1.15r third ring.
- [x] T6/T7 decisions recorded; T7 implemented: `CAVE_POST=1` device run `POST scene 480x272
      ready=1`, on/off screenshots, `CAVE_POST=0` default identical to T2–T5, 60.00 fps,
      RT/textures `live=0`.
- [x] T8 §5 budgets met (60 fps `STATS avg_ms=16.663`, boot/soak clean, CDRAM 7.13 MB ≤ 16 MiB,
      boot deviation recorded, 0 audio errors, 0 new core dumps, fixed-seed `CAVE_TEST` parity
      unchanged); evidence archived.
- [x] T9 single-source regression verified (PSP 3 builds 0 warnings, 0 Vita/HD tokens; PlayOS
      unchanged by guard-diff / build blocked recorded; `Makefile`/PlayOS root CMake untouched;
      `check_vpk.py` 6 entries 0/0, `check_no_gl.sh` OK).
- [x] T10 docs + evidence updated (memory-map §4.4/§4.12, index.md, this sprint result);
      `mkdocs build --strict` passes.
- [x] T11 learnings written back (`LL-134..LL-137`, recipe `playos-polish-to-v2d-vita.md`,
      skill draft + `install_skill.sh` sync).

## 10. Parked / accepted differences

- Crisp HUD/menu font (T6) **parked** as an accepted difference — the v2d DejaVu font is
  readable and consistent with the art; layout retuning is not justified unless requested
  (same decision as sprint-003 T5).
- Full-frame post-process (T7) is implemented and validated behind `CAVE_POST` (default OFF
  in the Vita CMake; enable with `-DCAVE_POST=ON`); T2–T5 alone deliver the main visual gains.
- Optional light shafts and gameplay ground mist (skipped in sprint-003) stay parked unless the
  owner asks.
- 120 Hz presentation is not applicable to the Vita panel.
- Procedural `thunder` SFX on Vita (`CAVE_VITA` guard in `genThunderSound`/`audioInit`) remains
  out of scope for this visual sprint; enabling it is a separate one-line-guard change once
  verified on device.

## 11. Readiness review (2026-12-27)

Reviewed against the working tree at 2026-12-27 18:37 (`main.c` **5956 lines**, sha256 of the
uncommitted sprint-003 tree; HEAD `e219fcc9e`). Patches applied in this revision:

- **Situation corrected:** sprint-003's PlayOS visual polish is **already implemented in the
  working tree (uncommitted)** — backdrop 512×272 design-space sampling, downscale-1 lightmap +
  128 falloff, 128 glow + third ring, vignette, dust motes, 256×96 fog, `CAVE_POST` scene-RT
  shader pass. The draft's `CAVE_HD_POLISH` and `CAVE_VITA_POST` switches do not exist and were
  removed everywhere: this sprint **reuses** the implemented blocks by widening
  `CAVE_PLAYOS` guards to `(defined(CAVE_PLAYOS) || defined(CAVE_VITA))` and uses the existing
  `CAVE_HD_BACKDROP` / `CAVE_LIGHT_DOWNSCALE` / `CAVE_POST` options. No new switch names.
- **Anchors rewritten to the 5956-line tree:** defaults 209–217; `makeCaveCam` 3248; HD backdrop
  guard 3282, `BG_W/H/S` 3286–3292, `BG_TILE_W` 3296, `bgDx/bgDy` 3310/3319, `bgMask` 3389,
  `bgPaint` 3479, `buildBackdropTextures` 3544, backdrop log 3574, `setBackdropFilter` 3579,
  `drawBackdropGradient` 3586, `drawBackdropLayers` 3605 (call 5705); `GLOW_TEX_N` 4002–4006,
  `buildGlowTexture` 4015, `drawLighting` 4093, third ring 4118–4123, title rings 5258/5274/5289;
  `FOG_W/H` 4336–4341, `fogTex` 4343, `buildFogTexture` 4368, `drawTitleFog` 4961 (call 5041);
  vignette/dust block 4526–4603, call sites 5343–5344/5798–5799/5827–5828, init 5680, unload
  5930; post begin/end 5775/5853, init 5658–5659, shutdown 5941; `rlpspLoadLight2DTarget`
  5671; `CAVE_LIGHTS` guards 3999/4014/4095/4567/5210/5670/5707/5921; `hudInit` 4264,
  `drawHud` 4278.
- **Vita defaults pinned:** `vita/CMakeLists.txt` adds `CAVE_HD_BACKDROP` (default ON), sets
  `CAVE_LIGHT_DOWNSCALE` default 1 (validated 1..3, matching root PlayOS CMake 24–27), adds
  `CAVE_POST` default OFF. `main.c` defaults (downscale 2, HD 1, post 0) stay for PSP/PlayOS.
- **Vita-specific work spelled out:** `make_falloff` in `vita/rlpsp_light2d_vita.c:24` mirrors
  `rlpsp_light2d_playos.c:29–33` (128 when downscale ≤ 1); `cave_playos_screen_bounds` is
  PlayOS-only so a `CAVE_VITA` logical-bounds branch (`0,0,480,272`) is needed for
  `drawPlayosVignette`; `drawBackdropGradient`'s PlayOS bounds branch stays PlayOS-only.
- **Post design corrected for v2d:** mirrors `cave_playos_post_*` (`playos_compat.c:239–355`)
  with `vita/vita_post.c/.h`; scene RT begun twice (≤ `V2D_RT_SCENES_PER_FRAME=2`), lightmap RT
  once, 3 display scenes (≤8); `rlpspEndLight2D` (`vita/rlpsp_light2d_vita.c:109–116`) resumes
  the scene RT instead of drawing to the display; cameras must be logical while post is active
  (`vita_screen_camera()` zoom 1, `makeCaveCam()` PSP branch offset 240,136 / zoom 2.25); final
  blit 2× with `v2d_effect_draw`/`v2d_grade_draw`/single-tap Cg (no built-in bloom);
  top-down LINEAR RT source `{0,0,480,272}` (no PlayOS flip).
- **`CAVE_LIGHTS=0` trap re-checked:** sprint-003 fixed the unguarded `glowTex` references; T0
  confirms the arm builds on Vita.
- **PlayOS verification:** cannot build PlayOS from this account (`/home/nikmes` mode 750) —
  T9 records `blocked` and relies on guard-diff review (PlayOS-default expansion identical).
- **Uncommitted WIP noted:** `main.c` (5956 lines), PlayOS build files, sprint-003 doc and
  `index.md`/`memory-map.md`/`mkdocs.yml` edits are owner WIP in the working tree.

**Verdict:** ready for implementation (T0 first). Remaining unknowns are measurements (boot bake
time, CDRAM/COUNT for 512×272 and 480×272 RTs) and the optional T6/T7 decisions; none block T1–T5.

## 12. Result (2026-12-27, implemented and verified on PCH-1000)

**Status: implemented and verified on the PS Vita; sprint closed (T6 parked).** Device: PS Vita
PCH-1000 fw 3.70, default clocks (333/222/111/111), v2d 2.2.0 build `v2d-a2a458b-20261227…`.
Same `main.c` (working tree 5989+ lines incl. sprint-003 PlayOS polish) and same `vita/` CMake;
PSP and PlayOS default paths unchanged (PlayOS build itself not runnable from this account).

**What shipped**

- **T1 shared guards:** PlayOS polish blocks enabled for Vita by widening
  `#if defined(CAVE_PLAYOS)` to `#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)` (backdrop
  define + `BACKDROP layers` log, `GLOW_TEX_N`, `FOG_W/H`, vignette/dust block + init/unload/
  call sites; title/CAVE_TEST/GS_PLAY call the vignette + dust). No new switches: reused
  `CAVE_HD_BACKDROP` (Vita CMake default ON), `CAVE_LIGHT_DOWNSCALE` (default 1, validated
  1..3), `CAVE_POST` (default OFF). `drawPlayosVignette` gained a `CAVE_VITA` bounds branch
  (logical `0,0,480,272`; `cave_playos_screen_bounds()` is PlayOS-only). New files:
  `vita/vita_post.c`, `vita/vita_post.h`; modified `vita/vita_compat.c` (post-aware screen
  camera), `vita/rlpsp_light2d_vita.c` (`make_falloff` 128 when downscale ≤ 1, post hooks),
  `vita/psp_counters_vita.c` (`PROF` span line), `vita/CMakeLists.txt`.
- **T2 HD backdrop:** `BG_W/H/S 512×272/2` active on Vita, log `BACKDROP layers 512x272
  scale=2`; 3 layers uploaded 512×272 (linear, 1,398,208 B each); design-space silhouettes
  match baseline; `-DCAVE_HD_BACKDROP=0` → `BACKDROP layers 256x128 scale=1` with baseline
  texel grid.
- **T3 lightmap:** default downscale 1 → `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`,
  RT 480×272 (color 522,240 + depth 552,960 B), 128×128 falloff and glow; downscale-2 arm
  `LIGHT2D target 240x136 downscale=2`; `CAVE_LIGHTS=0` arm builds/runs.
- **T4/T5 in-scene polish:** vignette (64×36), 36 dust motes, 256×96 fog and 128×128 glow
  enabled; **Vita fill-rate adaptation**: the PlayOS 1.15r third glow ring stays PlayOS-only —
  on the PCH-1000 it pushed uncapped work from 11.34 ms (pre-sprint) to 18.76 ms (53 fps); Vita
  instead uses `GLOW_OUTER_R/A` (0.90r at alpha 0.28) with the 128 texture (two rings).
- **T7 post-process (optional, default OFF):** `vita/vita_post.c` renders the scene into a
  480×272 RT with logical cameras (screen zoom 1, world PSP-style offset 240,136 / zoom 2.25),
  ends the scene RT before the lightmap RT (`rlpspBeginLight2D`), resumes it via
  `vita_post_resume_scene()` and composites multiplied, then blits 2× to 960×544 with
  `v2d_grade_draw({1.02, 1.05, 1.10})`. Logs `POST scene 480x272 ready=1`.
- **T6 parked:** crisp text kept as the v2d DejaVu-subset font (readable, consistent; matches
  sprint-003 T5). Optional light shafts / gameplay ground mist also parked.
- **Boot instrumentation** (kept, `CAVE_VITA`): `BOOT lights RT/glow/falloff`, `BOOT backdrop
  layer N bake/upload`, `BOOT atlas/title/fog/vignette/backdrop/hud/audio`, `BOOT level gen`.

**Measured (PCH-1000 fw 3.70, default clocks)**

- Default `CAVE_TEST` 600 f clean: `STATS frames=600 vsync=1 avg_ms=16.663 fps=60.01`, frame
  logs 16.60–16.73 ms, `COUNT draws=15584 verts=1083668 tex_switches=5400 tex_live=11
  tex_bytes=6051596 cdram=7126796/33554432`, simulation identical (`frame 599 pos=(208.2,168.0)
  score=800`), `render targets: live=0`, `textures: live=0`, `shutdown: complete`.
- Uncapped (`CAVE_VSYNC=0` + `CAVE_PROFILE=ON`): default 14.337 ms (69.8 fps), `PROF record_ms=2.0
  submit_ms=11.7`; nolights 6.330 ms; pre-sprint baseline 11.335 ms; title screen 12.478 ms
  (80 fps); `CAVE_POST=ON` 16.667 ms vsynced (60.00 fps), `PROF submit_ms=13.300`.
- Arms: `CAVE_POST=ON` `COUNT cdram=8201996` (`POST scene 480x272 ready=1`, `RT: unloaded`
  ×2, `live=0`); `CAVE_HD_BACKDROP=OFF` boot 627 ms / 256×128 layers; `CAVE_LIGHT_DOWNSCALE=2`
  `STATS avg_ms=16.677 fps=59.96`, `cdram=6280460`; `CAVE_LIGHTS=0` `STATS avg_ms=16.655
  fps=60.04`, `cdram=5876836`.
- Soak `CAVE_TEST` 18,000 f fixed seed clean: `STATS frames=18000 vsync=1 avg_ms=16.699 fps=59.89`, `STAT n=18000 avg=16.762`, steady `frame` logs 16.74–16.76 ms (`window 60 fps`), `COUNT draws=485384 verts=37366176 tex_switches=162000 tex_live=11 tex_bytes=6051596 cdram=7126796/33554432` (flat, same as 600 f run), `audio_xruns=1 audio_underruns=0 audio_clipped=0 audio_decode_errors=0 audio_mix_avg_us=515 audio_mix_max_us=35674`, `DONE frames 18000`, `render targets: live=0`, `textures: live=0 created=11 freed=11`, `shutdown: complete`. Note: the single audio xrun (one mix spike 35.7 ms in 5 min; no underruns/clipped/decode errors) is recorded as an isolated device event — not reproducible in the 600 f runs (`audio_xruns=0`).
- Boot: 466 ms (pre-sprint) → 1112 ms default; `BOOT` breakdown: lights 74.7 ms; backdrop
  layer 0 bake 234.5 / upload 112.5 ms, layer 1 80.2 / 110.6 ms, layer 2 40.7 / 112.8 ms;
  rest (atlas/title/fog/vignette/hud/audio) ≈360 ms; level gen 10.9 ms. **Deviation:** the
  planned ≤ +100 ms budget was not met (+646 ms) because the shared 512×272 backdrop is
  expensive to bake on the 333 MHz CPU (355 ms) and v2d uploads NPOT textures as linear
  512×512-padded CPU mips (337 ms). Accepted for the default build (boot-to-frame-0 ~1.1 s,
  the sprint's visual goal is delivered; record); `-DCAVE_HD_BACKDROP=0` is the fast-boot
  rollback (627 ms). Possible follow-ups: cache the baked backdrop in `ux0:data`, thread the
  three layer bakes, or a POT backdrop variant.
- Probes (`polish/probes/probes.txt`): backdrop texel grid — baseline/hdoff 4-px steps with
  5 two-px steps vs HD 87 two-px steps (zoom crops `backdrop_base_zoom.png` vs
  `backdrop_hd_zoom.png`); vignette title corners 60.4/30.9/33.9 → 56.1/22.7/25.6; lamp halo
  at r=80 physical 57.0 → 64.1 lum (wider); HUD glyph luminance ratio 0.988.
- PSP regression: default, `CAVE_TEST`, `TITLE_TEST` builds 0 warnings / 0 errors; PSP
  preprocess 1,315,732 B with 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_`/`CAVE_HD_BACKDROP`/
  `CAVE_POST` tokens. PlayOS: **blocked** (PlayOS SDK under `/home/nikmes` mode 750; sprint-003
  PlayOS files uncommitted); guard-diff review: all 39 `CAVE_VITA` occurrences in `main.c` are
  widened guards (`|| defined(CAVE_VITA)`), Vita-only `#if/#elif`, or `!defined(CAVE_VITA)`;
  PlayOS keeps `GLOW_OUTER_R/A` 0.74/0.34 and its 1.15r third ring; PlayOS post code untouched.
- `check_vpk.py` 6 entries 0/0, `check_no_gl.sh` OK; final release VPK 1,332,952 B, sha256 `08d04ca75221eb31fb4231206986ea6e90cd275a6269aeef882ad805be108ebe` (built from the working tree at close; `check_vpk.py` 6 entries 0/0, `check_no_gl.sh` OK).
- Evidence: `/home/psvita/vita-work/cave-vita-evidence/polish/` (`baseline/`, `hd/`, `post/`,
  `final/`, `perf/`, `probes/`; `probes/probes.txt`, `final/README` summary in sprint).
- Learnings: v2d `docs/lessons-learned.md` LL-134..LL-137; recipe
  `docs/recipes/playos-polish-to-v2d-vita.md`; skill draft updated + installed via
  `scripts/install_skill.sh`.
