# Sprint JC-A9 — Depth pass 2: soft-focus silhouettes, mid depth plane, light shafts and PlayOS/Vita post focus (PS Vita + ROG Ally)

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `3afb13b2d`; working tree `main.c` **6510 lines**, sha256 `50fb3970…` (pre-sprint-008 anchors; re-grep at T0 after sprint 008 lands) |
| Targets | **ROG Ally / PlayOS** (1920×1080 4×, raylib 6.0, `CAVE_POST` default ON device) and **PS Vita** (960×544, v2d 2.2.0, `CAVE_POST` default OFF); **PSP is excluded from this pass** (keeps sprint-008 visuals; builds must stay 0 warnings / 0 PlayOS tokens) |
| Cross-reference | Builds on depth pass 1 (`sprint-008-depth-pass-1-foreground-atmosphere.md`); depth pass 3 (`sprint-010-depth-pass-3-interiors-water-audio.md`) is separate; visual polish baselines sprint-003/004, zoom sprint-007 |
| Started / status | 2026-12-27 / **Planned (spec only — not implemented)** |
| Tasks | T0–T8 |
| Feature gates | `CAVE_DEPTH_FOCUS` (ON PlayOS/Vita, OFF PSP), `CAVE_DEPTH_MID` (ON PlayOS/Vita, OFF PSP), `CAVE_DEPTH_SHAFTS` (ON PlayOS, default OFF Vita until measured), `CAVE_POST_FOCUS` (ON when `CAVE_POST` on device, OFF desktop), `CAVE_DEPTH_VPARALLAX` (default OFF, probe) |

## 0. Handover

**Situation.** After sprint 008 the game has a foreground silhouette plane, contact shadows,
hero lantern, layered dust/mist and tinted backdrop planes. The three background planes are
baked 5551 (1-bit alpha) silhouettes (`BG_W/H/S` `3556–3562`, `BG_LAYERS 3` `3567`,
`buildBackdropTextures` `3814`, `bgMask` `3659`, `bgPaint` `3749`, `drawBackdropLayers` `3886`
with factors `{0.10, 0.28, 0.55}` at `3890`). On PlayOS/Vita they are 512×272 (`CAVE_HD_BACKDROP`)
and the PlayOS post pass (`CAVE_POST`, `playos_compat.c:290`) applies an 8-tap bloom + gamma
+ vignette shader; the Vita post pass (`vita/vita_post.c:67–77`) only calls `v2d_grade_draw`
at line 72. `fogTex` (`4653`, 256×96 on PlayOS/Vita) and `glowTex` (128×128, `GLOW_TEX_N`
`4306`) are available; `setBackdropFilter` (`3861`) toggles point/bilinear filters (called
from the loop at `6259`). Title draws `drawBackdropLayers(t, tkz)` (`5382`), gameplay draws
`drawBackdrop()` → `drawBackdropLayers(0, 0)` (`3932–3936`).

**Goal.** Add medium-effort, PlayOS/Vita-only depth: bake soft-focus (alpha-gradient)
silhouettes for the far and near planes, add a 4th mid depth plane behind the cave frame,
draw additive light shafts tied to existing ceiling drip columns, and extend the PlayOS post
shader with a subtle tilt-shift focus band + ordered dither (plus a separate probe for
vertical parallax). PSP output and VRAM/fill must stay as they are.

**Main tradeoff.** The PlayOS GPU has ample headroom but the Vita SGX543 fill-rate and cdram
budget (7.13 MB baseline in sprint-004) and the PlayOS 120 Hz post cost are the limits. Soft
planes need alpha-gradient textures (RGBA4444/8888) instead of 5551, a 4th full-screen
background quad and additive shafts add fill on Vita, and the post shader adds per-pixel
samples on the Ally; every feature is individually gate-able with measured fallbacks. The
Vita toolchain is currently permission-blocked (`/home/psvita`) so Vita measurements record
`blocked` unless access is restored.

## 1. Objective & non-goals

**Objective.**

- **Baked soft-focus silhouettes (`CAVE_DEPTH_FOCUS`)**: far plane and near plane baked with
  blurred alpha gradients and bilinear filtering; the cave frame, playfield and HUD stay
  crisp, giving a tilt-shift "depth of field" read with zero per-frame blur cost.
- **Mid depth plane (`CAVE_DEPTH_MID`)**: a new baked 256×128-design plane (tall pillars,
  arches, roots) drawn at parallax 0.42 between the far plane and the cave frame in gameplay,
  with holes so the far plane shows through; title keeps its 3-layer look.
- **Light shafts (`CAVE_DEPTH_SHAFTS`)**: up to 3 additive soft shafts descending from
  existing ceiling-drip columns (`drips`, `DRIP_MAX 48`, drawn at `4153`), pulsing slowly;
  PlayOS default ON, Vita measured, PSP not compiled.
- **PlayOS post focus (`CAVE_POST_FOCUS`)**: extend `POST_FS` (`playos_compat.c:290`) with a
  subtle top/bottom soft-focus band, 1-LSB ordered dither and optional haze, keeping the
  centre pixel-crisp and the existing bloom/gamma/vignette.
- **Vertical parallax probe (`CAVE_DEPTH_VPARALLAX`)**: evaluate small camera-vertical
  parallax on the soft layers with overscan; implement only if the probe preserves crisp
  pixel art; otherwise record parked.

**Non-goals.**

- No PSP visual/VRAM/fill changes; no PlayOS/Vita code leaking into the PSP preprocessed
  translation unit.
- No title/credits/options redesign (title uses the existing layers; soft focus may apply to
  title planes if visually approved — see §4.1, logs unaffected).
- No gameplay, physics, movement, pickups, save, HUD or menu changes; `CAVE_TEST`/`TITLE_TEST`
  logs stay identical; no new render targets beyond the existing `CAVE_POST` scene RT.
- No depth-buffer DoF, SSAO, real shadow maps, water, interiors or audio (sprint 010 / parked).

## 2. Single source, one directory, three builds

All code lives in `main.c` plus `playos_compat.c` (PlayOS post shader) and, if a Vita grade
tune is accepted, `vita/vita_post.c`. Everything new for this pass is compiled only when
`CAVE_DEPTH_FOCUS`/`CAVE_DEPTH_MID`/`CAVE_DEPTH_SHAFTS`/`CAVE_POST_FOCUS` are enabled; root
`CMakeLists.txt` (PlayOS) and `vita/CMakeLists.txt` add the options, the PSP `Makefile` adds
matching flags defaulting OFF. PSP builds must produce 0 warnings and a preprocessed `main.c`
with 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens.

## 3. Baseline anchors and call sites (verified on the 6510-line tree; re-grep at T0)

| Site (line) | Current behaviour | Change |
|---|---|---|
| `BG_W/H/S` `3556–3562`, `BG_LAYERS 3` `3567`, `BG_TILE_W 512` `3566`, `bgMask` `3659`, `bgPaint` `3749`, `buildBackdropTextures` `3814` | 5551 1-bit silhouettes, 256×128 design; layer 0 far+mid baked, 1 cave frame, 2 near lip | add soft-alpha bake path (blurred alpha, RGBA4444/8888) for layer 0 and sprint-008 `fgTex`; add new `midTex` bake; keep PSP 5551 path untouched |
| `drawBackdropLayers` `3886` (`factors` `3890`, `drift` `3891`, layer-2 strips `3903–3923`), `drawBackdrop` `3932`, `setBackdropFilter` `3860–3865` (call `6259`) | 3 planes, point filter gameplay, bilinear title | insert mid plane at 0.42 between layer 0 and 1 in gameplay (`driftScale <= 0`); bilinear filter for soft textures; title keeps 3 layers |
| `drawTitleScreen` `5337`, `drawBackdropLayers(t, tkz)` call `5382` | title backdrop (camera factor `tkz`) | untouched layer count; if soft far plane replaces layer 0 it applies to title too (visual review, logs unaffected) |
| `fogTex` `4653`, `FOG_W/H` `4646–4651`, `buildFogTexture` `4678`, `drawTitleFog` `5311` | 256×96 PlayOS/Vita mist texture | reuse for shafts/haze if desired (no new fog needed) |
| `GLOW_TEX_N` `4306/4310`, `buildGlowTexture` `4331` | 128×128 glow on PlayOS/Vita, 64×64 PSP | reuse glow/falloff or bake 16×64 shaft gradient (2 KiB RGBA4444) |
| `drips` `drips[DRIP_MAX]` `1913` (`DRIP_MAX 48` `286`), generation ~`2581`, draw `4153–4180` in `drawWorld` `3938` | ceiling drips `{x, y0, landY, period, phase, fallT}` | candidate anchors for light shafts; no change to drip logic |
| `drawLighting` `4409`, `drawPlayosVignette` `4869`, `drawPlayosDust` `4883`, `drawHud` `4580` | post-world screen-space passes | draw shafts after lighting, before vignette/dust/mist/foreground/HUD (order matching sprint 008) |
| `renderScene` `6009` (`CAVE_TEST` `6013–6052`, `GS_PLAY` `6053–6087`, title `6088+`) | per-platform draw arms | call shaft/mid/soft paths from gameplay + `CAVE_TEST` arms |
| `playos_compat.c`: `POST_FS` `290`, `cave_playos_post_init` `319`, `begin` `342`, `resume_scene` `350`, `end` `357`, `shutdown` `377`; `cave_playos_screen_bounds` `119`, `cave_playos_video_scale` `95` | 8-tap bloom + gamma + vignette shader, `texSize` uniform | extend fragment shader (focused bands + dither + optional haze), add/keep uniforms; compile gate `CAVE_POST_FOCUS`; fallback stubs `385–390` |
| `vita/vita_post.c`: `init` `33`, `begin` `54`, `resume_scene` `61`, `end` `67`, `v2d_grade_draw` `72`, `V2dGradeParams` `71`, `shutdown` `79` | grade-only post pass (contrast/sat) | optional grade tuning only; no custom shader unless v2d exposes one (park) |
| Options | root `CMakeLists.txt` `CAVE_POST` 41, `CAVE_HD_BACKDROP` 26; `vita/CMakeLists.txt` `CAVE_POST` 32, `CAVE_HD_BACKDROP` 30; `Makefile` `CAVE_ZOOM` | add `CAVE_DEPTH_FOCUS`, `CAVE_DEPTH_MID`, `CAVE_DEPTH_SHAFTS`, `CAVE_POST_FOCUS`, `CAVE_DEPTH_VPARALLAX`; defaults per target |
| Tests | `testInput` `5879`, `titleTestInput` `5912`, `CAVE_TEST`/`TITLE_TEST` logs | visual-only; logs unchanged; all arms 0 warnings |

## 4. Design

### 4.1 Baked soft-focus silhouettes (`CAVE_DEPTH_FOCUS`)

- **Texture format.** Soft planes need alpha gradients, so replace 5551 with **RGBA4444**
  (or RGBA8888 if 4444 is unavailable on the target — check in T0) for:
  - backdrop layer 0 (far);
  - the sprint-008 foreground plane `fgTex` (near);
  - optionally backdrop layer 2 (near lip) if it remains separate from `fgTex`.
  Keep the cave frame (layer 1), the sprint-008 mid plane and all gameplay art crisp 5551/8888.
- **Bake.** After building the 0/1 mask (`bgMask`), run a separable box blur on the alpha
  radius ~2 design px (2 passes) → soft halo; `bgPaint` writes RGB as today and alpha from the
  blurred mask (`a = clamp(blur*255)`). Sizes:
  - PlayOS: 512×272 RGBA4444 = 278,528 B per soft plane (≈ 272 KiB); two planes ≈ 544 KiB —
    accepted on Ally (verify device RSS/texture budget logs).
  - Vita: 256×128 RGBA4444 = 65,536 B per soft plane (≈ 64 KiB) to protect the 7.13 MB cdram
    baseline; if cdram allows, 512×272 may be evaluated (T5).
  - PSP: unchanged 5551 1-bit path (gate OFF / compiled out).
- **Filtering.** Soft textures use `TEXTURE_FILTER_BILINEAR` (point filtering would expose
  the alpha staircase); call `setBackdropFilter`/per-texture filter at init and ensure the
  loop's `setBackdropFilter(...)` at `6259` does not overwrite soft layers back to point.
- **Title.** Layer 0 is shared with the title. Replacing it with the soft version applies
  soft focus to the title far plane too; review title screenshots — if the art direction
  regresses, gate it (`CAVE_DEPTH_FOCUS=OFF` reverts to crisp 5551). `TITLE_TEST` logs are
  unaffected (screenshots only).
- **Logs.** `BG SOFT layer=%d %dx%d fmt=4444 blur=2` (PlayOS/Vita); no per-frame logs.
- **Cost.** Zero per-frame blur; alpha blending may cost slightly more than 1-bit alpha on
  SGX/PlayOS — measure 60/120 fps and SPLIT/STATS.

### 4.2 Mid depth plane (`CAVE_DEPTH_MID`)

- New baked texture `midTex` from a new design mask (design space 256×128, HD 512×272 on
  PlayOS, 256×128 5551 on Vita to save cdram): tall rock pillars/arches/hanging roots in a
  mid-dark blue-grey (between far and cave frame values), with transparent holes showing the
  far plane. 5551 is fine (crisp silhouette) or RGBA4444 if soft focus is applied.
- Draw in `drawBackdropLayers` when `driftScale <= 0.0f` (gameplay only):
  1. layer 0 far (factor 0.10);
  2. **mid** (factor 0.42, own drift 0) — new draw call between layers;
  3. layer 1 cave frame (factor 0.28);
  4. layer 2 near lip (factor 0.55).
  Use the same `ox = -fmodf(cam*0.42f*viewZoomRender, BG_TILE_W)` + 3 wrapped copies and
  `floorf(px)` in gameplay; title keeps its existing 3-layer order/factors/drift unchanged.
- VRAM: PlayOS 512×272 5551 = 278,528 B (~272 KiB); Vita 256×128 5551 = 65,536 B (64 KiB).
  Fill: one additional full-screen background quad (mostly transparent/holes) — measure
  Ally 60/120 fps and Vita; fallback `-DCAVE_DEPTH_MID=OFF` or Vita 256×128.
- Optional tint entry for the mid plane in sprint-008's `layerTint` table; tune on captures.

### 4.3 Light shafts / god rays (`CAVE_DEPTH_SHAFTS`)

- **Texture.** Bake a small vertical shaft gradient `shaftTex` (16×64 RGBA4444 = 2 KiB):
  soft-edged vertical cone/ribbon (alpha high at top, fading toward bottom, transparent
  sides); or reuse `glowTex` stretched if 4444 not desired. 2 KiB is negligible on all but
  PSP (which does not compile this).
- **Candidates.** From `drips` (`DRIP_MAX 48`): use drips with drop height
  `d->landY - d->y0 >= 48` world units; pick up to 3 visible per frame deterministically
  (e.g., hash each drip index/phase, stable selection by index so shafts don't flicker;
  or every Nth qualifying drip sorted by x). No new gameplay state; shafts move with the
  camera/zoom via `viewZoomRender`:
  `sx = (d->x - camTX)*viewZoomRender + VW*S*0.5f`, `sy0 = (d->y0 - camTY)*viewZoomRender +
  VH*S*0.5f`, `sy1 = (d->landY - camTY)*viewZoomRender + VH*S*0.5f`.
- **Draw.** `BeginBlendMode(BLEND_ADDITIVE)`; draw `shaftTex` at x width ~14→26 logical px
  (top→bottom), y from `sy0` to `sy1`, colour `{150,184,230,a}` with
  `a = 10..24 * (0.7 + 0.3*sinf(t*0.6 + phase))`; cull off-screen; max 3 shafts.
  Draw after `drawLighting` and before vignette/dust/mist/FG/HUD so PlayOS bloom picks them
  up. No shafts on title/credits/options.
- **Defaults.** PlayOS device ON; Vita evaluated in T5 (SGX fill: ~3 × 26×120 logical at 2×
  physical ≈ 37k additive px/frame; if over 60 fps gate, default OFF or reduce to 2 shafts);
  PSP not compiled.
- **Logs.** none per frame; tests/log parity unaffected (deterministic from level seed).

### 4.4 PlayOS post focus (`CAVE_POST_FOCUS`)

- Extend `POST_FS` (`playos_compat.c:290`) while keeping the current 8-tap bloom, gamma
  `pow(c, 0.96)` and vignette:
  - **Tilt-shift soft band**: `float yb = abs(uv.y - 0.5) * 2.0;` `float band =
    smoothstep(0.55, 0.95, yb);` sample 4 additional taps at radius ~`1.2 * px` and mix with
    `c = mix(c, blurred, band * 0.45);` (top/bottom edges soften, centre stays pixel-crisp).
  - **Ordered dither**: add `((fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) *
    43758.5453) - 0.5) / 255.0)` to the final colour to hide banding in vignette/bloom
    gradients (1 LSB; does not soften pixel art).
  - Optional **haze**: a tiny cool lift in the lower/upper band controlled by a uniform or
    constant (default 0) — evaluate with probes.
- Keep `texSize` uniform setup (`cave_playos_post_init` `319–340`) and add any new uniform
  (`uFocus`/`uStrength`) via `SetShaderValue`; compile-time gate `CAVE_POST_FOCUS`
  (default ON when `CAVE_POST` ON; OFF desktop unless built with `-DCAVE_POST=ON`).
- Verify the ES3 translation on device logs (`SHADER: ... translated GLSL 330 -> GLSL ES
  3.00 (PlayOS)`), shader `ready=1`, `POST scene 480x272 shader=1 ready=1`; measure 60 Hz and
  120 Hz `PRESENT fps=120 logic=60 dropped=0`, CPU/RSS; fallback `CAVE_POST_FOCUS=OFF`
  restores the current shader.
- **Vita post**: `vita/vita_post.c:71–72` stays grade-only (`V2dGradeParams {1.02,1.05,1.10}`);
  optionally tune the three constants after screenshots; a custom Vita shader is parked unless
  v2d exposes one.

### 4.5 Vertical parallax probe (`CAVE_DEPTH_VPARALLAX`, default OFF)

- Evaluate drawing the far/mid layers with slight vertical offset tied to camera vertical
  position: `dy = clampf(-(camTY - LEVEL_H*TILE*0.5f)*factor*0.05f, -8, 8)` logical px with
  the layer stretched/anchored over 272+16 logical px (overscan) so no edge gaps appear.
- Probe screenshots at screen top/middle/bottom (player climbing/falling) on Ally/desktop;
  if pixels shimmer or the art looks smeared, leave parked; if accepted, gate it and
  document the overscan mapping. No PSP implementation.

## 5. Per-target constraints and budgets

| Target | Depth pass 2 behaviour | Budget / constraint |
|---|---|---|
| ROG Ally / PlayOS | all features ON (shafts, soft focus, mid plane, post focus) | 60/120 fps unchanged (`PRESENT fps=120 logic=60 dropped=0`), CPU/RSS within sprint-006/007 budgets; post shader extra 4 taps at edges + dither, measure interactive CPU; GPU memory +~0.55 MB soft planes + ~0.27 MB mid + 2 KiB shaft; verify `POST ... ready=1`, ES3 shader log; screenshots at 4 zoom presets. |
| PS Vita | soft focus ON (256×128 RGBA4444), mid plane ON (256×128 5551), shafts measured then ON/OFF, post grade only | cdram baseline 7.13 MB + ~0.13 MB soft + ~0.06 MB mid + 2 KiB shaft; SGX fill for soft alpha blend + mid full-screen quad + up to 3 shafts; 60 fps and `STATS` gate; boot/upload time; toolchain currently permission-blocked → record `blocked` if still blocked. |
| PSP | unchanged (sprint-008 visuals), no new textures/fill | `CAVE_DEPTH_*`/`CAVE_POST_FOCUS` compile to no-ops; default/`CAVE_TEST`/`TITLE_TEST`/`CAVE_ZOOM=0` 0 warnings; preprocessed `main.c` 0 `playos` tokens; no VRAM change (still 892,932 B + sprint-008 FG if landed). |
| All | tests/log parity unchanged; title visual review | `CAVE_TEST`/`TITLE_TEST` logs byte-identical; option-off arms restore previous visuals; 0 warnings every arm. |

## 6. Tasks (order T0 → T1 → T2 → T3 → T4 → T5 → T6 → T7 → T8)

| Task | Scope / anchors | Done when |
|---|---|---|
| T0 | Baseline on the current tree (after sprint 008): re-grep §3 anchors; check RGBA4444/8888 texture support + filtering on PlayOS and Vita; record `POST_FS` perf/CPU and screenshots; PSP build state; ask before any Ally launch | baselines archived; format/filter path confirmed |
| T1 | **Soft-focus silhouettes**: RGBA4444 alpha-blur bake for far plane + sprint-008 FG plane, bilinear filters, `setBackdropFilter` interaction; `CAVE_DEPTH_FOCUS`; title screenshot review | soft far/near silhouettes, crisp playfield/frame; logs `BG SOFT ...`; 0 warnings; title decision recorded |
| T2 | **Mid depth plane**: `midTex` bake + design mask, draw between layers at factor 0.42 in gameplay only; `CAVE_DEPTH_MID` | arches/pillars read behind cave frame; title 3 layers unchanged; VRAM/fill measured |
| T3 | **Light shafts**: `shaftTex` bake, drip candidate selection, additive draw after lighting; `CAVE_DEPTH_SHAFTS`; PlayOS ON / Vita default from measurement | ≤3 visible shafts follow drips/camera/zoom, no title shafts; deterministic; 0 warnings |
| T4 | **Post focus**: `POST_FS` tilt-shift band + ordered dither (+ optional haze), uniforms in `cave_playos_post_init`; `CAVE_POST_FOCUS`; desktop `-DCAVE_POST=ON` shader probe; vertical parallax probe (`CAVE_DEPTH_VPARALLAX`) | shader compiles/translates on device (`ready=1`), centre crisp, dither hides banding; probe result recorded |
| T5 | **Per-target verification**: Ally 60/120 Hz logs + screenshots at all 4 zoom presets; desktop CAVE_TEST/title screenshots; Vita build/measure or `blocked`; PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings + 0 PlayOS tokens; all option-off arms 0 warnings | evidence archived; budgets met or Vita fallback documented |
| T6 | **Options/plumbing**: root `CMakeLists.txt`, `Makefile`, `vita/CMakeLists.txt` gates (`CAVE_DEPTH_FOCUS`, `CAVE_DEPTH_MID`, `CAVE_DEPTH_SHAFTS`, `CAVE_POST_FOCUS`, `CAVE_DEPTH_VPARALLAX`); `#if` guards; defaults per target | every gate OFF restores previous visuals; PSP unaffected |
| T7 | **Parity/regression**: `CAVE_TEST` 600f + `TITLE_TEST` 150f logs identical (desktop/Ally), `CAVE_POST=OFF`/`CAVE_POST_FOCUS=OFF`, `CAVE_HD_BACKDROP=OFF`, `CAVE_DEPTH_*` off arms; PSP preprocess token check | parity unchanged; 0 warnings all arms |
| T8 | **Docs & evidence**: memory-map (soft-focus formats, mid plane, shafts, post shader uniforms, Vita budget, anchors), index signals/routing, sprint status/result; archive screenshots/probes/logs; `mkdocs build --strict` | docs match code; strict docs build passes |

## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk

# PlayOS arms
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth2-desk
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth2-post -DCAVE_POST=ON
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-nofocus -DCAVE_DEPTH_FOCUS=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-nomid -DCAVE_DEPTH_MID=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-noshafts -DCAVE_DEPTH_SHAFTS=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-nopostfocus -DCAVE_POST_FOCUS=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth2-hd0 -DCAVE_HD_BACKDROP=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth2-test -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u

# desktop CAVE_TEST parity (Xvfb 1920x1080; window 480x272 at 720,404) + shader log
Xvfb :82 -screen 0 1920x1080x24 &
DISPLAY=:82 /tmp/jc-depth2-test/bin/game > /tmp/jc-depth2-test.log 2>&1
grep -E "CAVE complete|CAVE TEST frame=599|STATS|DONE" /tmp/jc-depth2-test.log

# PSP guard: builds unaffected, 0 warnings, 0 PlayOS tokens
export PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"
# psp-gcc -E ... main.c | grep -c -i playos == 0

# Vita (blocked if /home/psvita permission-denied)
# cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR && cmake --build build-vita

mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

Notes: ask the user before launching the game on the ROG Ally; stage/install only with
consent. Vita measurements are `blocked` while `/home/psvita` remains permission-denied.

## 8. Risks and traps

- **Texture format support**: RGBA4444/8888 and bilinear filtering on the 5551-hardended
  backdrop path must be verified on PlayOS and Vita first; keep 5551 if 4444 alpha gradients
  band or are unsupported (fallback: RGBA8888 on PlayOS, 5551 crisp on Vita with gate off).
- **`setBackdropFilter` interaction**: the loop calls `setBackdropFilter(...)` at `6259`
  (gameplay point / title bilinear). Soft layers need bilinear; make sure this call does not
  flip them back to point or the soft halos disappear/alias.
- **VRAM/cdram**: PlayOS +~0.8 MB (fine), Vita +~0.2 MB (protect 7.13 MB baseline); do not
  add 512×272 RGBA4444 layers on Vita unless cdram is measured. PSP must not allocate any of
  these (compiled out).
- **Title parity**: soft far plane is shared with title; review title screenshots and keep
  `CAVE_DEPTH_FOCUS=OFF` as the crisp fallback. Title does not get the mid plane or shafts.
- **Mid plane draw order/parallax**: insert between layer 0 and 1 only in gameplay; do not
  change existing layer factors/order for title; use `viewZoomRender` and `floorf` at rest so
  the pixel grid at zoom presets stays clean.
- **Shafts determinism/flicker**: choose visible drips deterministically (not frame-random)
  or shafts will pop; keep ≤3 shafts and cull off-screen; respect `dripN`/camera bounds; do
  not double-draw in 120 Hz interpolation (draw path already runs per render frame; use
  `tRender`/alpha only, no state).
- **Post shader**: keep `#version 330` GLSL that translates to ES 3.00; new uniforms must be
  set in `cave_playos_post_init` before first use and must not break `CAVE_POST=OFF` stubs;
  measure 120 Hz cost and CPU; desktop llvmpipe `-DCAVE_POST=ON` must compile and run.
- **Vita post**: `v2d_grade_draw` has no shader hook; do not invent one without checking v2d;
  keep Vita post OFF default as validated.
- **PSP isolation**: all new code under `#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)` or
  option gates default OFF; verify PSP preprocessed `main.c` has 0 `playos` tokens and 0
  warnings; do not include PlayOS/Vita headers.
- **Tests/parity**: logs assert positions/score/`l0`, not pixels; keep CAVE_TEST/TITLE_TEST
  logs identical; verify every option-off arm restores previous visuals.
- **Hardware state**: Vita toolchain permission-denied; PSP hardware unavailable — record
  `blocked` for unavailable measurements; ask before launching on ROG Ally.

## 9. Acceptance criteria

- [ ] T0 baseline, format/filter support, anchors recorded.
- [ ] T1 soft-focus far/near silhouettes baked with alpha gradients; gameplay crisp; title
      decision recorded; `CAVE_DEPTH_FOCUS` gate works.
- [ ] T2 mid plane baked and drawn at 0.42 between far and frame in gameplay only; title
      unchanged; VRAM/fill measured.
- [ ] T3 ≤3 deterministic light shafts follow drip columns and zoom; no title shafts;
      `CAVE_DEPTH_SHAFTS` default per target after measurement.
- [ ] T4 post shader tilt-shift band + ordered dither works on device (`ready=1`, ES3
      translation), 60/120 fps budgets met; vertical parallax probe recorded.
- [ ] T5 evidence: Ally screenshots at 4 zoom presets (60/120 logs), desktop parity,
      Vita build/measure or `blocked`, PSP build-only 0 warnings/0 PlayOS tokens.
- [ ] T6 options/gates build every arm 0 warnings; OFF arms restore previous visuals.
- [ ] T7 parity/regression: CAVE_TEST/TITLE_TEST logs identical; PSP untouched; 0 warnings.
- [ ] T8 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / out of scope

- Depth-buffer DoF/SSAO, real shadow maps, screen-space reflections — no depth buffer exists;
  not planned.
- Vita custom post shader (v2d grade only); PlayOS heat shimmer/light-position uniforms.
- Vertical parallax if the probe shows shimmer or smearing (`CAVE_DEPTH_VPARALLAX` parked).
- Title-specific extra layers/shafts; PSP visual changes (kept on sprint-008 baseline).
- Interiors/back-wall tiles, water puddles/ripples, ambient audio (sprint 010).

## 11. Readiness notes (2026-12-27)

- Anchors verified on the 6510-line tree (`main.c` sha256 `50fb3970…`): background defines
  3556–3567, `bgMask` 3659, `bgPaint` 3749, `buildBackdropTextures` 3814, `setBackdropFilter`
  3861 (call 6259), `drawBackdropLayers` 3886 (factors 3890, strips 3903–3923), `drawBackdrop`
  3932, title call 5382; `GLOW_TEX_N` 4306/4310; `buildFrameLights` 4355, `drawLighting` 4409;
  `drawPlayosVignette` 4869, `drawPlayosDust` 4883; `fogTex` 4653, `FOG_W/H` 4646–4651,
  `buildFogTexture` 4678; `drips` 1913 / `DRIP_MAX` 286 / draw 4153; `renderScene` 6009 with
  arms 6013–6087; `playos_compat.c` `POST_FS` 290, init 319, begin 342, resume 350, end 357,
  shutdown 377, `cave_playos_screen_bounds` 119; `vita/vita_post.c` 33/54/61/67/72/79;
  `testInput` 5879, `titleTestInput` 5912.
- Prerequisite: sprint 008 should land first so the foreground plane texture exists for the
  soft-focus bake; if sprint 009 starts before 008, soft-focus applies only to backdrop layer 0
  and layer 2 (no `fgTex`), and shafts/mid can proceed independently.
- Decisions: RGBA4444 alpha-blur bake for soft planes (PlayOS 512×272, Vita 256×128); new
  `midTex` drawn at factor 0.42 gameplay-only; shafts anchored to qualifying drips (≤3);
  PlayOS post shader gets tilt-shift bands + ordered dither; Vita post grade-only; PSP fully
  excluded from new visuals.
- Verification rule: ask the user before launching on the ROG Ally; record Vita/PSP hardware
  measurements as `blocked` when unavailable.
