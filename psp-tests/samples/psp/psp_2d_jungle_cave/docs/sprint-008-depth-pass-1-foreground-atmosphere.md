# Sprint JC-A8 — Depth pass 1: foreground occluders, contact shadows, hero lantern and layered atmosphere (PSP, PS Vita, ROG Ally)

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `e219fcc9e` + owner commits `3afb13b2d`, `23ec43983`; working tree `main.c` **6524 lines**, sha256 `8136de15767390389ec20cd1c60365cf90ca5d7f741677e6bc5458d019a812a3` (sprint-006/007 + the native stick-climb fix uncommitted; re-grep anchors at T0) |
| Targets | **PSP** (PSP-1000 222 MHz / Street, 480×272), **PS Vita** (960×544, v2d 2.2.0), **ROG Ally / PlayOS** (1920×1080 full-bleed 4×, raylib 6.0, sprint-003/006/007) — same `main.c`, same directory |
| Cross-reference | Depth pass 2 (`sprint-009-depth-pass-2-softfocus-midplane-shafts.md`, PlayOS/Vita focus) and depth pass 3 (`sprint-010-depth-pass-3-interiors-water-audio.md`) build on this pass; visual baselines in sprint-003/005, motion/zoom in sprint-006/007 |
| Started / status | 2026-12-27 / **Implemented and verified on PS Vita 2026-12-28** (PSP build-only: hardware `blocked`; PlayOS build `blocked`; see §12) |
| Reviewed | 2026-12-27 — anchors, VRAM/fill numbers, gate pattern and draw-arm structure re-verified on the 6524-line tree; readiness review + pinned choices in §11 |
| Tasks | T0–T8 (all done; PSP hardware measurement and PlayOS/Vita-blocked items recorded in §12) |
| Feature gates | `CAVE_DEPTH` (ON, master, all targets) + `CAVE_DEPTH_FG`, `CAVE_DEPTH_SHADOWS` (incl. y-sort), `CAVE_DEPTH_HERO_LIGHT`, `CAVE_DEPTH_MIST` (dust layers + gameplay mist), `CAVE_DEPTH_TINT`; PlayOS/Vita default all ON; **PSP Makefile defaults `CAVE_DEPTH_FG=0`, `CAVE_DEPTH_MIST=0`** until measured on PSP hardware (§11) |

## 0. Handover

**Situation.** The game already has a parallax backdrop (`drawBackdropLayers` `3887`, three
planes with factors `{0.10, 0.28, 0.55}` at `3891`; plane 2 is drawn as two thin strips at
`3902–3924`), a lightmap (`buildFrameLights` `4356`, `drawLighting` `4410`, constant ambient
`{78,84,108}` at `4414`, additive glow at `4420+`), 36 one-pixel additive dust motes
(`drawPlayosDust` `4884`, also called on the title at `5703`), a screen-edge vignette
(`drawPlayosVignette` `4870`), title-only mist (`drawTitleFog` `5312`, `fogTex` `4654` built by
`buildFogTexture` `4679`) and, on the Ally, a bloom/grade/vignette post pass (`CAVE_POST`,
`playos_compat.c:290`).

Gameplay currently draws: backdrop → world (tiles → decor `4010` → torches/lights `4048` →
drips `4157` → potions `4184` → chicks `4193` → bullets `4203` → fx `4217` → player `4230–4292`,
all between `BeginMode2D` `3942` and `EndMode2D` `4293`) → screen-space lighting → vignette /
dust → HUD (`renderScene` `6023`, `CAVE_TEST` arms `6036–6067`, gameplay/`GS_PLAY` arms
`6071–6102`, title arms `6106–6116`).

What is missing for depth: nothing is drawn **in front of** the playfield, entities have no
contact/ground shadows and no depth ordering, the hero carries no light, gameplay air has no
mist/depth-layered particles, and all three backdrop planes are drawn with `WHITE` tint.

**Goal.** Add five cheap, high-impact depth cues shared by all three targets, visual-only:
foreground silhouette plane, ground/contact shadows + baseline y-sort, hero lantern light,
depth-layered dust + gameplay mist, and per-plane atmospheric tints.

**Main tradeoff.** PSP GE fill and the **89,600 B VRAM headroom** (after the sprint-005 shipped
polish: 64×32 vignette + 36 dust motes; `requested=892932 free=89600 largest=56832`, shadow
630,784 B) are the binding constraints. The sprint-005 PSP-1000 (222 MHz, `CLOCK=0`) GE gate
rejected 128×128 glow (CAVE_TEST 55.42 fps / title 52.40), the 0.90r outer ring (59.17 / 53.74)
and 256×64 fog (title 54.01) — all three are reverted on PSP; the final PSP build keeps 64×64
glow, 0.74r ring and 128×48 fog. Every new full-width quad (`FG` strips, mist bands) must be
thin/sparse and individually gate-able; the new foreground texture is 32 KiB on PSP (5551). The
`Makefile` now defaults `CLOCK ?= 333` while the GE gate was measured at `CLOCK=0` (222 MHz):
state the clock in every PSP measurement and gate at `CLOCK=0`. PSP hardware is currently
unavailable (`client: none`), so T0/T5/T7 record PSP measurements `blocked` and prove the build
only (with the conservative PSP gate defaults in §2/§5/§11); Ally/desktop carry the visual and
performance evidence until PSP hardware is attached. The Vita toolchain lives under
`/home/psvita` (unreadable from a psp user account) — the psvita lane can build/run the Vita
target (`VITASDK=/home/psvita/vitasdk`, `V2D_DIR=/home/psvita/vita-work/v2d`); a PSP-only agent
records it `blocked`.

## 1. Objective & non-goals

**Objective.**

- **Foreground occluder plane**: sparse near-black stalactites/vines along the top edge and
  grass/rock/fern silhouettes along the bottom edge, drawn in front of the playfield with
  faster-than-world parallax (`~1.35×`), after lighting and before the HUD; gameplay only
  (not title/credits/options); no new full-screen opaque layer.
- **Contact / ground shadows + y-sort**: small dark shadow rects projected on the floor below
  hero, chicks and potions (shrinking/fading with height above the floor), and a baseline-Y
  draw sort for hero/chicks/potions so lower objects overlap higher ones; bullets/fx stay on
  top; static decor/torches/drips stay behind.
- **Hero lantern light**: one warm flickering point light at the hero added to
  `buildFrameLights`, plus a slightly darker ambient so torches + lantern define pools of light;
  no additive glow on the hero (fill budget).
- **Depth-layered atmosphere**: in gameplay, split dust motes into far/mid/near classes
  (size/brightness/speed/parallax) and add 1–2 thin drifting mist bands (reusing `fogTex`),
  drawn after lighting; the title keeps its legacy 36-mote dust, title fog and drift unchanged.
- **Atmospheric value separation**: cool, lower-contrast far backdrop, neutral cave frame,
  dark foreground lip in gameplay (per-layer tint in `drawBackdropLayers`); title keeps its
  current look.

**Pinned gameplay post-world order (all platforms):** lighting → `drawGameplayMist(t)` →
`drawForeground(t)` → vignette → dust → HUD (HUD always last; title/credits/options never draw
the depth passes).

**Non-goals.**

- No depth pass 2 features (soft-focus/DoF silhouettes, new mid/back-wall plane, light shafts,
  post-shader changes) — sprint 009.
- No interiors/back-wall tiles, water puddles/ripples, ambient audio, real occlusion — sprint 010.
- No gameplay, physics, level generation, pickups, scoring, saves, HUD/menu/title changes,
  no change to `CAVE_TEST`/`TITLE_TEST` log lines (visual-only pass; positions/l0 unchanged).
- No new full-screen opaque layer and no new render target; no dynamic allocation.
- No change to the 480×272 logical frame, `viewZoom`/zoom presets, 60/120 Hz pacing, or
  `CAVE_POST` shader.

## 2. Single source, one directory, three builds

All code stays in `main.c` with the existing port guards; new compile gates follow the
`CAVE_ZOOM` pattern exactly — **always defined 0/1**, tested with `#if CAVE_DEPTH` (never
`#ifdef`), with `#ifndef` defaults in the defaults block (`main.c` `207–230`), and sub-gates
ANDed with the master (`#if CAVE_DEPTH && CAVE_DEPTH_FG`, etc.):

- **PlayOS** root `CMakeLists.txt`: `option(CAVE_DEPTH … ON)` + sub-options, `_DEF` 0/1 mapping
  (mirror `66–74`) and target defines in the block `134–144`.
- **PSP** `Makefile`: `CAVE_DEPTH ?= 1`, `CAVE_DEPTH_FG ?= 0`, `CAVE_DEPTH_SHADOWS ?= 1`,
  `CAVE_DEPTH_HERO_LIGHT ?= 1`, `CAVE_DEPTH_MIST ?= 0`, `CAVE_DEPTH_TINT ?= 1` →
  `CFLAGS += -D…=$(…)` next to `CAVE_ZOOM` (`15–22`). The two `0` defaults are the
  conservative PSP gate until PSP-1000 hardware measurement (§5/§11); enable the arms with
  `make CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1`.
- **Vita** `vita/CMakeLists.txt`: options + `if(…) target_compile_definitions(… =1)` /
  `else(… =0)` (mirror `110–124`), defaults all ON.

`CAVE_DEPTH=0` must compile out every depth block on every target: preprocessed source has 0
`CAVE_DEPTH*`/`fgTex`/`drawForeground`/`drawGameplayMist` tokens and visuals/logs match the
pre-sprint build. Per-platform differences are only the foreground texture size/format and the
screen-space draw arms in `renderScene` (PlayOS/Vita inside the screen camera, PSP native 1×):

| Target | `fgTex` |
|---|---|
| PSP | `256×64` PSM1 **5551** (32,768 B), created inside a `PSP_SetTextureFormat(PSP_TEXTURE_5551)` / `PSP_TEXTURE_8888` pair like `buildBackdropTextures` (`3822`/`3855`) |
| PS Vita | `512×128` RGBA8 + v2d mips ≈ 349,524 B with `CAVE_HD_BACKDROP` (256×64 → 87,380 B); `PSP_SetTextureFormat` is a no-op |
| PlayOS | `512×128` RGBA8 with `CAVE_HD_BACKDROP` (256×64 otherwise); `PSP_SetTextureFormat` is a no-op |

PSP preprocessed source must keep 0 `playos_`/`cave_playos_`/`CAVE_PLAYOS`/`vita_`/`v2d_`/
`CAVE_VITA` tokens; all three builds 0 warnings.

## 3. Baseline anchors and call sites (verified on the 6524-line tree)

Anchors re-grepped 2026-12-27 on `main.c` 6524 lines, sha256 `8136de15…` (the pre-stick-fix
6510-line anchors shifted by +1 up to the input block and +14 after it). These are the
pre-implementation baseline anchors; the implementation (2026-12-28) grew the file to 7039
lines — post-implementation anchors are in §12.

| Site (line) | Current behaviour | Change |
|---|---|---|
| `drawBackdropLayers` `3887` (`factors` `3891`, `zoomForLayer` `3900`, layer-2 strips `3902–3924`, `DrawTexturePro` `3915`/`3926`) | 3 planes, `WHITE` tint, factors 0.10/0.28/0.55 | add per-layer gameplay tint (`CAVE_DEPTH && CAVE_DEPTH_TINT`, only when `driftScale <= 0.0f`); title keeps `WHITE` |
| `BG_W/H/S` `3553–3564`, `BG_DESIGN_W/H` `3565–3566`, `BG_TILE_W 512` `3567`, `BG_LAYERS 3` `3568`, `bgLayer` `3569`; `bgMask` `3660`, `bgPaint` `3750`, `buildBackdropTextures` `3815` (`PSP_SetTextureFormat(5551)` `3822`, restore `8888` `3855`, `BACKDROP layers` log `3856–3858`), `setBackdropFilter` `3861` | 256×128 (PSP) / 512×272 (HD) 5551 1-bit silhouettes | reuse the pattern for `fgTex` (`FG_W/H/S`, `FG_DESIGN_W 256`, `FG_DESIGN_H 64`), with its own PSP `5551`→`8888` format pair; no change to existing layers |
| `drawWorld` `3939` (`BeginMode2D` `3942`; tiles `3946+`; `// decoration` `4010`; torches `4044`/loop `4048`; drips `4154`/loop `4157`; potions loop `4184`; chicks loop `4193`; bullets loop `4203`; fx loop `4217`; player `4230–4292`; `EndMode2D` `4293`) | fixed order potions → chicks → bullets → fx → player; no shadows | insert the shadow pass after the drips loop (`4157`) and before the potions loop (`4184`); y-sort hero/chicks/potions behind `CAVE_DEPTH && CAVE_DEPTH_SHADOWS` (bullets/fx stay last); helper-extracted draws; shadows/sort use the same snapped render coords as the entity draws |
| `buildFrameLights` `4356` (torch loop `4359–4405`, `dbgLight*` `4396–4398`, return `4406`), `drawLighting` `4410` (ambient `4414`, `PspLight2D lights[TORCH_MAX]` `4415`, build call `4416`, glow loop `4420–4442`) | torch/lamp/campfire lights only; ambient `{78,84,108}` | append one hero light after the torch loop (`if (n < TORCH_MAX + 1)`), enlarge the array to `lights[TORCH_MAX + 1]`, lower ambient to `{68,74,98}` under the gate; **skip the hero light in the glow loop**; hero position from render coords (`rPlX/rPlY` under `CAVE_INTERP \|\| CAVE_ZOOM`, else `plX/plY`); `l0` stays torch 0 |
| `drawPlayosDust` `4884` (36-mote loop `4888`; block guard `4837`, shared by PlayOS/Vita/`CAVE_PSP_POLISH`), `drawPlayosVignette` `4870`, `buildPlayosVignetteTexture` `4840` (PSP 64×32 branch `4842–4846`) | 36 screen-space 1-px additive motes on title + gameplay; no camera parallax | under `CAVE_DEPTH && CAVE_DEPTH_MIST`, gameplay call sites use a depth-aware path (3 classes 40/20/10, 1/1/2 px, camera parallax); **the title call `5703` keeps the legacy 36-mote look** (add a `depth` argument or split `drawGameplayDust`) |
| `FOG_W/H` `4647–4653` (PlayOS/Vita 256×96 `4647–4649`, PSP 128×48 `4651–4652`), `fogTex` `4654`, `buildFogTexture` `4679`, `drawTitleFog` `5312` (call `5392`) | title/credits mist only (3 bands) | reuse `fogTex` for 1–2 thin gameplay mist bands (`drawGameplayMist`, `CAVE_DEPTH && CAVE_DEPTH_MIST`): two copies at `off-512`/`off` like `drawTitleFog`; PSP keeps 128×48 (mist default 0 on PSP, §11) |
| `renderScene` `6023` (`tDraw` param; `CAVE_TEST` arms `6036–6067`: Vita `6036–6046`, PlayOS `6047–6057`, PSP `6058–6067` incl. `#if CAVE_PSP_POLISH` `6062–6065`; `GS_PLAY` arms `6071–6102`: Vita `6071–6081`, PlayOS `6082–6092`, PSP `6093–6103` incl. `#if CAVE_PSP_POLISH` `6097–6100`; title arms `6106–6116`) | 6 gameplay/`CAVE_TEST` arms + 3 title arms | insert `drawGameplayMist(tDraw)` then `drawForeground(tDraw)` after `drawLighting(tDraw)` and **before** the vignette/dust lines in all 6 gameplay/`CAVE_TEST` arms; on PSP outside the `#if CAVE_PSP_POLISH` block; title arms untouched |
| `drawTitleScreen` `5338`, `drawTitleFog` `5312` (call `5392`), `updateTitle` `4971`, title vignette/dust call `5702–5703` | title/credits/options | untouched (no foreground, no gameplay mist, no tint, legacy 36-mote dust) |
| `drawHud` `4581`, `hudBarEnabled` `1933` | top-left transparent status bar (OPTIONS toggle) | drawn after foreground/mist so HUD stays on top |
| `snap_world_px` `3532–3536` (compiled only under `#if CAVE_INTERP \|\| CAVE_ZOOM`, closed `3537`), `view_pixel_scale` `3237`, `camera_apply_render` `3268`, `updateCamera` `3286`, `makeCaveCam` `3363`, `viewZoom`/`viewZoomRender` `245–246`, `ZOOM_PRESETS` `240–243` | physical-pixel grid / runtime zoom / interpolated render camera (`camTX/camTY` are render coords) | shadows and sort use the same snapped coordinates; guard `snap_world_px` use with `#if CAVE_INTERP \|\| CAVE_ZOOM` (else `floorf`); foreground/dust/mist/hero light use render `camTX/camTY`/`viewZoomRender` |
| `TILE 12` `255`, `LEVEL_W/H` `253–254`, `tileAt` `1961`, `TORCH_MAX 80` `285`, `CHICK_MAX 40` `281`, `POTION_MAX 64` `282`, `DRIP_MAX 48` `287` | level/tile limits | floor scan for ground shadows (clamped, max 16 rows); `s_depthSort` sized `CHICK_MAX + POTION_MAX + 1` = 105 |
| Options | root `CMakeLists.txt` (`CAVE_HD_BACKDROP` `28`, `CAVE_INTERP` `33`, `CAVE_ZOOM` `34`, `CAVE_ZOOM_TEST_INDEX` `35`, `_DEF` block `57–74`, defines `134–149`); `Makefile` (`CLOCK ?= 333` `4`, `LIGHTS` `10`, `LIGHT_DOWNSCALE` `11`, `POLISH` `12`, `INTERP` `14`, `CAVE_ZOOM ?= 1` `15`, `ZTEST` `16`, CFLAGS `17–26`); `vita/CMakeLists.txt` (`CAVE_INTERP` `38`, `CAVE_ZOOM` `39`, `CAVE_ZOOM_TEST_INDEX` `40`, defines `93–124`) | `CAVE_ZOOM` 0/1 gate pattern | add `CAVE_DEPTH` (master) + `CAVE_DEPTH_FG`, `CAVE_DEPTH_SHADOWS`, `CAVE_DEPTH_HERO_LIGHT`, `CAVE_DEPTH_MIST`, `CAVE_DEPTH_TINT` (0/1, `#ifndef` defaults in `main.c` `207–230`; PSP Makefile defaults `CAVE_DEPTH_FG=0`, `CAVE_DEPTH_MIST=0`) |
| Defaults | `#ifndef` block `207–230` (`CAVE_INTERP` `216–218`, `CAVE_ZOOM` `222–224`, `CAVE_ZOOM_TEST_INDEX` `225–227`) | none for depth today | add `#ifndef CAVE_DEPTH`/sub-gate defaults (all `1`) after `229` so every build system compiles without defining them |
| Tests | `testInput` `5893`, `titleTestInput` `5926`, `CAVE_TEST` / `TITLE_TEST` logs | visual-only change; logs unchanged; `CAVE_DEPTH=0` compiles out every depth block; both arms build 0 warnings |

## 4. Design

### 4.1 Foreground occluder plane (`CAVE_DEPTH_FG`)

Everything here is under `#if CAVE_DEPTH && CAVE_DEPTH_FG`.

- New baked texture `fgTex` following the backdrop pattern:
  - `FG_DESIGN_W 256`, `FG_DESIGN_H 64`, with `FG_W/H/S` = `512×128 / S=2` on
    PlayOS/Vita under `CAVE_HD_BACKDROP`, else `256×64 / S=1`.
  - Design canvas (design units map to 2 logical px each, same scale as the backdrop's
    `BG_DESIGN_W 256 → 512` wrap): top strip uses rows `0..23` (stalactite teeth and hanging
    vines, max intrusion 16 design px = 32 logical px; mostly 4–10 design px), bottom strip
    uses rows `40..63` (grass tufts, ferns, rock lumps, max 12 design px = 24 logical px);
    rows `24..39` stay transparent. Coverage ≤ 30 % of each strip; silhouettes sparse so the
    centre of the screen stays clear.
  - Format: on PSP create it inside a `PSP_SetTextureFormat(PSP_TEXTURE_5551)` /
    `PSP_TEXTURE_8888` pair (32,768 B; 1-bit alpha is exact for 0/255 masks); on PlayOS/Vita
    the call is a no-op and the texture uploads RGBA8 (+ v2d mips on Vita, ≈ 349,524 B for
    512×128). Near-black `{7,9,16,255}` with a few `{10,12,20,255}` highlights on the top
    edge; point filter (bilinear optional HD).
  - Baked deterministically in `buildForegroundTexture()` from `hash32` seeds; call it from
    init next to `buildBackdropTextures` and unload `fgTex` at shutdown; log
    `FG plane %dx%d scale=%d` under the gate (PlayOS/Vita, like `BACKDROP layers`).
- Draw helper `drawForeground(float t)`:
  - Screen-space coordinates inside the existing screen-camera mode (`renderScene`), using
    the same visible bounds as `drawPlayosVignette` (`cave_playos_screen_bounds` on PlayOS,
    `0..480 / 0..272` on Vita/PSP): top strip anchored at `y0`, bottom strip at `y1 - 48`.
  - Horizontal parallax: `ox = -fmodf(camTX*1.35f*viewZoomRender, 512.0f)` (`camTX` /
    `viewZoomRender` are the render-frame values; same formula as `drawBackdropLayers` with a
    1.35 factor); draw 3 wrapped copies (`k = -1..1`) at dest width `512` logical: top strip
    source `{0, 0, FG_W, 24*FG_S}` → dest `{px, y0, 512, 48}`, bottom strip source
    `{0, 40*FG_S, FG_W, 24*FG_S}` → dest `{px, y1 - 48, 512, 48}`. `floorf` the destination
    x/y in gameplay so the plane stays on the physical grid (`CAVE_INTERP` render frames use
    the same render `camTX`/`viewZoomRender` values).
  - Optional subtle 1-px quantised sway (`floorf(1.2f*sinf(t*0.9f + parity))`) on the top
    strip only; keep the bottom strip fixed. Tune and pin at T1.
- Draw order (all platforms, pinned): after `drawLighting` and after gameplay mist, before
  `drawPlayosVignette`/`drawPlayosDust`/`drawHud` in the `GS_PLAY` and `CAVE_TEST` arms.
  Foreground is not drawn on the title/credits/options screens.
- Culling/zoom: the strips are screen-anchored so no gaps can appear at any zoom preset; keep
  max intrusion (32/24 logical px) and tuned coverage; verify at all 4 zoom presets.
- VRAM: **PSP** 256×64 5551 = 32,768 B (`requested` 892,932 → 925,700 B, `free` 89,600 →
  56,832 B, `largest=56,832` fragmented by 8,192-aligned blocks; residency shadow 630,784 →
  663,552 B) — verify `failures=0 evictions=0`; fallback if allocation fails: single-strip
  256×32 (16 KiB) or gate `CAVE_DEPTH_FG=0` on PSP. **PlayOS/Vita** `PSP_SetTextureFormat` is
  a no-op: 512×128 RGBA8 + mips ≈ 349,524 B (256×64 with `CAVE_HD_BACKDROP=0` → 87,380 B);
  Vita CDRAM with the post pass 8.20 MB → ≈ 8.55 MB.

### 4.2 Contact/ground shadows + y-sort (`CAVE_DEPTH_SHADOWS`)

Everything here is under `#if CAVE_DEPTH && CAVE_DEPTH_SHADOWS`; with the gate off the draw
order and draw calls are the pre-sprint ones (potions → chicks → bullets → fx → player).

- `floor_y_below(float x, float y)`: scan `tileAt` from row `floorf(y/TILE)` down (max 16 rows,
  clamping column/row to `0..LEVEL_W-1` / `0..LEVEL_H-1`) for the first `T_ROCK`/`T_PLAT`
  tile; return `r*TILE` (top of the floor, world px). For grounded entities the supporting
  tile is on the starting row (`plY` / `chick.y` / `potion.y` are feet/bottom at `r*TILE`);
  airborne ones find the floor below.
- `drawGroundShadow(float cx, float cy, float w, float a0)` (world coords, inside
  `BeginMode2D`): `gy = floor_y_below(cx, cy)`; skip if none; `h = fmaxf(0, gy - cy)`;
  `s = clampf(1 - h/64, 0.5, 1)`; `a = a0*(0.45f + 0.55f*s)`. Draw two stacked dark
  horizontal rects (`Color{4,6,10,a}`), **1 world unit high** (≈ 2.25 logical px at 1×), at
  `y = floorf(gy) - 1` and `floorf(gy) - 2`, width `w*s` and `w*s - 2` world units (hero 12,
  chicks 8, potions 6; alphas 105/85/70), x centred on the entity's snapped render x.
- Snapping: hero x = `snap_world_px(rPlX)` under `CAVE_INTERP || CAVE_ZOOM`, else
  `floorf(plX)`; chicks/potions use `floorf(chicks[i].x)` / `floorf(potions[i].x)` — the same
  transform their sprite draws already use. `snap_world_px` is compiled only under
  `#if CAVE_INTERP || CAVE_ZOOM` (`3532–3537`) — guard its use. Pickups are static (no `r*`
  interpolation); the hero uses `rPlX/rPlY` under `CAVE_INTERP || CAVE_ZOOM`, else `plX/plY`.
- Draw pass after the drips loop (`4157`) and before the potions loop (`4184`), one shadow per
  hero / non-taken chick / non-taken potion.
- Y-sort: static `SortItem s_depthSort[CHICK_MAX + POTION_MAX + 1]` (105 entries: `baseY`,
  `kind` 0 potion / 1 chick / 2 hero, `idx`). Fill with the hero and all non-taken chicks and
  potions; `baseY` = feet/bottom (`plY` / `chicks[i].y` / `potions[i].y`); insertion-sort
  ascending by `baseY`, ties broken by `kind` then `idx` (equal baselines: potion < chick <
  hero, so the hero draws last/on top). Draw the sorted list in order; bullets and fx stay
  after it (in front). Decor/torches/drips remain the static background pass.
- Extract the existing potion, chick and player draw blocks into static helpers
  (`drawPotionSprite(int i, float t)`, `drawChickSprite(int i, float t)`,
  `drawPlayerSprite(float t)`) and call them from both the sorted pass and the existing loops'
  `#else` path, so the sprite code (including the `CAVE_INTERP || CAVE_ZOOM` `snap_world_px`
  branches and flip/source rects) is written once and the gate-off output is byte-for-byte the
  current rendering.
- No gameplay state or log changes; `CAVE_TEST`/device parity logs must be identical.

### 4.3 Hero lantern light (`CAVE_DEPTH_HERO_LIGHT`)

All of this is under `#if CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT` inside the existing
`#if CAVE_LIGHTS` block (`LIGHTS=0` builds unchanged).

- In `buildFrameLights` (`4356`), after the torch loop (before `return n;` at `4406`):
  - Append only when `n < TORCH_MAX + 1`: the torch loop can already fill `TORCH_MAX` entries.
    Enlarge the local array in `drawLighting` (`4415`) to `PspLight2D lights[TORCH_MAX + 1]`.
  - Hero render position: `hx = rPlX`, `hy = rPlY` under `CAVE_INTERP || CAVE_ZOOM` (the same
    interpolated render position the player sprite uses), else `plX`, `plY`; light centre
    `(hx, hy - 8.0f)`.
  - Screen pos `sx = (hx - camTX)*viewZoomRender + VW*S*0.5f`,
    `sy = ((hy - 8.0f) - camTY)*viewZoomRender + VH*S*0.5f` (same transform as torches
    `4390–4391`).
  - Radius `HERO_LIGHT_R 110.0f * flick * (viewZoomRender/3.0f)` (≈ 82 logical px at 1×, about
    half a torch), `flick = 0.94f + 0.04f*sinf(t*9.3f) + 0.02f*sinf(t*19.1f)`; optional
    1-logical-px jitter (`roundf(1.0f*sinf(t*13.1f))` on sx only) — tune and pin at T3.
  - Colour `{255, 176, 104, 255}`; cull off-screen like torches (`4399–4400`).
  - **Glow separation:** the additive glow loop in `drawLighting` (`4423`) must iterate only
    the torch lights (`i < torchCount`, where `torchCount` is the count `buildFrameLights`
    emitted before appending the hero — return it via an out parameter or store a static
    `heroLightIdx`); the hero gets **no** additive glow quads (fill budget).
- Lower the gameplay ambient at `4414` from `{78,84,108}` to `{68,74,98}` **only when the
  hero-light gate is on** (dark areas must stay readable; tune on captures at T3).
- `l0` debug: `dbgLightR/G/B` are set for torch `i == 0` (`4396–4398`) inside the torch loop,
  so appending the hero afterwards leaves `CAVE_TEST` `l0` unchanged. The `CAVE lights
  ready=… lights=%d` log prints `torchN`, unchanged.
- `drawLighting` is called only in the gameplay/`CAVE_TEST` arms; title lighting is untouched
  (separate list/ambient). No shader change; PlayOS post bloom picks up the brighter hero
  pool.

### 4.4 Depth-layered dust + gameplay mist (`CAVE_DEPTH_MIST`)

Both effects are gameplay/`CAVE_TEST` only. The title/credits/options keep the legacy
36-mote dust, title fog and drift — `drawPlayosDust` is also called from `drawTitleScreen`
(`5703`), which must not change its look.

- **Dust** (`drawPlayosDust` `4884`): add a `depth` parameter (or split into the legacy
  `drawPlayosDust(t)` and a new `drawGameplayDust(t)`); the title passes `0` and keeps the
  exact 36-mote loop; the 6 gameplay/`CAVE_TEST` calls (`6044, 6055, 6064, 6079, 6090, 6099`)
  pass `1` under `CAVE_DEPTH && CAVE_DEPTH_MIST` and get three classes (deterministic via
  `hf(i, seed)`):
  - far: 40 motes, 1×1 px, alpha 14–34, parallax 0.15, slow vertical drift;
  - mid: 20 motes, 1×1 px, alpha 26–54, parallax 0.40 (current look);
  - near: 10 motes, 2×2 px + 1×1 bright core, alpha 40–78, parallax 0.90, faster drift.
  - Positions wrap in `480` logical px (positive modulo: `fmodf` + `480` when negative) and
    subtract `fmodf(camTX*factor*viewZoomRender, 480.0f)` so camera movement pumps depth; keep
    `BLEND_ADDITIVE`; 40 + 20 + 10×(2×2 + 1×1 core) = 80 rects (70 if the near class drops
    the core — pin at T4). PSP defaults `CAVE_DEPTH_MIST=0` (legacy 36 motes).
- **Mist** (`drawGameplayMist(float t)`, new, `#if CAVE_DEPTH && CAVE_DEPTH_MIST`):
  - Reuse `fogTex` (no new texture; `FOG_W/H` `4647–4653`, PSP keeps 128×48), two thin bands:
    far band y≈196, height 40, speed 5 px/s, alpha 20, parallax 0.35; near band y≈232,
    height 30, speed 11 px/s, alpha 28, parallax 0.70; each band is drawn as two `512`-wide
    copies at `x0 = off - 512` and `x0 + 512` (same wrap pattern as `drawTitleFog` `5312`),
    `off = fmodf(t*speed + camTX*factor*viewZoomRender + phase, 512.0f)`, alpha breathing ±4
    with `sinf(t*0.3)`, colour `{170,188,214,a}`.
  - **PSP:** the Makefile defaults `CAVE_DEPTH_MIST=0` (§11; the 0.90r ring/fog measurements
    show the PSP-1000 GE sits at the vblank boundary). The `CAVE_DEPTH_MIST=1` PSP arm builds
    with **one** band (`512×28` logical, alpha 18) for the later hardware measurement;
    PlayOS/Vita use two bands. Record measured numbers or `blocked`.
- Draw order (pinned): **lighting → `drawGameplayMist(t)` → `drawForeground(t)` → vignette →
  dust → HUD** — mist is mid/far air behind the nearest foreground silhouettes; foreground
  and mist are after lighting so ambient does not darken them; HUD last. Title fog unchanged.

### 4.5 Atmospheric value separation (`CAVE_DEPTH_TINT`)

Under `#if CAVE_DEPTH && CAVE_DEPTH_TINT`, in `drawBackdropLayers` (`3887`), when
`driftScale <= 0.0f` (gameplay — `drawBackdrop` calls `drawBackdropLayers(0.0f, 0.0f)`),
tint the three planes with a static table (multiply with the 5551 texture colour):
- layer 0 far: `{132, 148, 182, 255}` (cooler, lower contrast);
- layer 1 cave frame: `{178, 182, 200, 255}` (neutral, slightly darkened);
- layer 2 near lip: `{96, 100, 124, 255}` (darkest).
Use the tint colour in both `DrawTexturePro` calls — layer-2 strips `3915` and layers 0/1
`3926` — instead of `WHITE`; the title (`driftScale > 0`, `tkz > 0`) keeps `WHITE` so title
screenshots stay unchanged. Tune the values on captures (gameplay centre and near edges); the
gameplay world stays untinted/crisp so it reads in front of the cooled backdrop.

## 5. Per-target constraints and budgets

| Target | Depth pass 1 behaviour | Budget / constraint |
|---|---|---|
| PSP-1000 (GE gate at `CLOCK=0` = 222 MHz; `Makefile` default is now `CLOCK ?= 333`) + PSP Street | `CAVE_DEPTH_TINT`, `CAVE_DEPTH_SHADOWS`, `CAVE_DEPTH_HERO_LIGHT` default ON; **`CAVE_DEPTH_FG=0`, `CAVE_DEPTH_MIST=0` default** until measured (complete arms `CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1` build for the later PSP-1000 measurement) | VRAM: current `requested=892932 free=89600 largest=56832`, shadow 630,784 B. FG adds 32,768 B (256×64 5551, own 5551→8888 format pair) → `free=56832`, shadow 663,552 B; verify `failures=0 evictions=0` (8,192-aligned fragmentation; fallback single-strip 256×32 = 16 KiB or `CAVE_DEPTH_FG=0`). GE fill: FG strips = 6 full-width quads × 512×48 logical, 1 mist band 512×28, shadows ≤ 90 tiny world rects, dust 80 rects — **unmeasured** (PSP hardware `blocked`). `CAVE_DEPTH_FG=1`/`CAVE_DEPTH_MIST=1` need a PSP-1000 `CLOCK=0` `SPLIT work`/`STATS` pass before becoming defaults; the same gate rejected the 0.90r glow ring at CAVE_TEST 59.17 fps / title 53.74 and 256×64 fog at title 54.01. Record `blocked` or measured numbers. |
| PS Vita (direct + `CAVE_POST`) | all features default ON | `PSP_SetTextureFormat` is a no-op: `fgTex` 512×128 RGBA8 + v2d mips ≈ 349,524 B (256×64 with `CAVE_HD_BACKDROP=0` → 87,380 B); CDRAM 8.20 MB (post ON) → ≈ 8.55 MB. Fill: FG 6 quads at 2× (≈ 589k physical px) + 2 mist bands (≈ 286k px) + 80 dust rects; re-measure uncapped (`CAVE_VSYNC=0 CAVE_PROFILE=ON`; sprint-004 default was 14.337 ms / 69.8 fps before sprint-006/007) and hold 60 fps vsynced; fallbacks `-DCAVE_DEPTH_FG=OFF` / `-DCAVE_DEPTH_MIST=OFF`. The psvita lane can build/run (`VITASDK=/home/psvita/vitasdk`, `V2D_DIR=/home/psvita/vita-work/v2d`); a PSP-only agent records `blocked`. |
| ROG Ally / PlayOS | all features, 60 Hz default + 120 Hz opt-in | `CAVE_POST` bloom picks up hero light + mist; 60/120 fps unchanged (*PRESENT fps=120 logic=60 dropped=0*), CPU/RSS within sprint-006/007 budgets (~8–14 %, ~40 MB); screenshots at k=1 and all 4 zoom presets; `fgTex` is RGBA8 (5551 no-op). Ask the user before launching on the ROG. |
| All | title/credits/options unchanged (legacy 36-mote dust, title fog, drift, WHITE backdrop); tests locked | `CAVE_TEST`/`TITLE_TEST` logs byte-identical (visual only); `CAVE_DEPTH=0` compiles out every depth block (0 `CAVE_DEPTH*`/`fgTex`/`drawForeground`/`drawGameplayMist` tokens) and restores current visuals/logs; 0 warnings on all arms (incl. `CAVE_LIGHTS=0`, `CAVE_PSP_POLISH=0`/`POLISH=0`, `CAVE_ZOOM=0`, `CAVE_INTERP=0`); PSP preprocess 0 `playos_`/`cave_playos_`/`CAVE_PLAYOS`/`vita_`/`v2d_`/`CAVE_VITA` tokens; no dynamic allocation. |

## 6. Tasks (order T0 → T1 → T2 → T3 → T4 → T5 → T6 → T7 → T8)

| Task | Scope / anchors | Done when |
|---|---|---|
| T0 | Baseline on the 6524-line tree (sha `8136de15…`): re-grep §3 anchors; archive desktop `CAVE_TEST` 600f + title screenshots, Ally 60/120 logs + screenshots (ask before launching on the ROG), PSP build state and `CLOCK` (`Makefile` default 333; gate at `CLOCK=0`), VRAM log, hardware state (PSP `client: none`; Vita only from the psvita lane); verify `drawPlayosVignette`/`drawPlayosDust` guards (`4837`, title call `5703`) | baseline archived; anchors confirmed |
| T1 | **Foreground plane** (`#if CAVE_DEPTH && CAVE_DEPTH_FG`): `FG_*` defines, `buildForegroundTexture` (PSP inside a `5551`→`8888` pair; init + unload + `FG plane` log), `drawForeground(t)` (3 wrapped copies, dest 512×48 top at `y0` / bottom at `y1-48`, parallax `camTX*1.35*viewZoomRender`, snapped x/y), calls in all 6 gameplay/`CAVE_TEST` arms between mist and vignette (PSP outside `#if CAVE_PSP_POLISH`); gameplay only | silhouettes visible top/bottom, gameplay centre clear, HUD on top; PlayOS/Vita/PSP builds 0 warnings; PSP `free=56832 failures=0 evictions=0` or fallback recorded |
| T2 | **Shadows + y-sort** (`#if CAVE_DEPTH && CAVE_DEPTH_SHADOWS`): `floor_y_below` (clamped, ≤16 rows, T_ROCK/T_PLAT), `drawGroundShadow` (world rects, 1 unit high, `snap_world_px` guarded by `CAVE_INTERP \|\| CAVE_ZOOM`, pickups `floorf`), shadow pass after drips `4157` before potions `4184`; `drawPotionSprite`/`drawChickSprite`/`drawPlayerSprite` helpers; static `s_depthSort[105]` insertion sort (baseY asc, tie kind then idx), sorted pass before bullets/fx; gate-off path keeps the current order | shadows track airborne height and sit on the floor; lower entities overlap higher ones; CAVE_TEST logs identical; `CAVE_INTERP=0 CAVE_ZOOM=0` arm compiles (no `snap_world_px`) |
| T3 | **Hero lantern** (`#if CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT` inside `CAVE_LIGHTS`): hero light appended in `buildFrameLights` (`n < TORCH_MAX + 1`), `lights[TORCH_MAX + 1]`, hero render pos `rPlX/rPlY` under `CAVE_INTERP \|\| CAVE_ZOOM`, ambient `{68,74,98}` under the gate, **glow loop iterates torches only** (hero gets no glow quads) | warm pool around hero, torches/lantern read in dark rooms; `l0` log unchanged; title lighting unchanged; `CAVE_LIGHTS=0` arm 0 warnings |
| T4 | **Atmosphere** (`#if CAVE_DEPTH && CAVE_DEPTH_MIST`): `drawPlayosDust` depth argument (title `0` = legacy 36 motes; gameplay 3 classes 40/20/10 with camera parallax, 80 rects or 70 if core dropped); `drawGameplayMist(t)` using `fogTex` (2 bands PlayOS/Vita, 1 band in the PSP `MIST=1` arm), two copies `off-512`/`off`; insert mist → foreground after `drawLighting` before vignette/dust/HUD in all 6 arms | moving camera shows depth parallax in dust/mist; title dust/fog unchanged; no overlap artifacts; HUD/menu on top |
| T5 | **Value tints** (`#if CAVE_DEPTH && CAVE_DEPTH_TINT`): per-layer gameplay tint table in `drawBackdropLayers` at both `DrawTexturePro` calls (`3915`/`3926`), `driftScale <= 0.0f` only; title WHITE | far plane reads cooler/receded, foreground lip darker, gameplay crisp; title screenshots unchanged |
| T6 | **Options/plumbing** (always defined 0/1, `#if CAVE_DEPTH` style): `#ifndef` defaults in `main.c` `207–230`; root `CMakeLists.txt` options + `_DEF` + defines (`134–144`); `vita/CMakeLists.txt` options + defines (`93–124`); `Makefile` vars (`CAVE_DEPTH ?= 1`, `CAVE_DEPTH_FG ?= 0`, `CAVE_DEPTH_SHADOWS ?= 1`, `CAVE_DEPTH_HERO_LIGHT ?= 1`, `CAVE_DEPTH_MIST ?= 0`, `CAVE_DEPTH_TINT ?= 1`) → CFLAGS; sub-gates AND master. Arms: `CAVE_DEPTH=0`, each sub-gate 0, `LIGHTS=0`, `POLISH=0`, `CAVE_ZOOM=0`, `CAVE_INTERP=0` | all arms compile 0 warnings; `CAVE_DEPTH=0` preprocess has 0 depth tokens and restores current visuals/logs exactly |
| T7 | **Verification**: desktop `CAVE_TEST` 600f parity logs + frame-599/early gameplay screenshots; Ally 60/120 screenshots + logs (ask user before launching on ROG); PSP `CLOCK=0` default/`CAVE_TEST`/`TITLE_TEST`/`CAVE_DEPTH=0`/arm builds 0 warnings, preprocess 0 PlayOS+Vita tokens, VRAM/GE measurement or `blocked`; Vita build+run (available in the psvita lane: default, `CAVE_POST=ON`, `CAVE_DEPTH=OFF`, capture 600f, uncapped `PROFILE` check) or `blocked` from a PSP-only account | parity unchanged; budgets met or fallback/blocked documented; evidence archived |
| T8 | **Docs & evidence**: memory-map (foreground plane, shadows, hero light, mist, tint, anchors, VRAM), index signals/routing, sprint status/result; archive screenshots/probes/logs; `mkdocs build --strict` | docs match code; strict docs build passes |

## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
P="python3 /home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py --host 192.168.0.115"

# PlayOS builds (device 60 Hz default, desktop, 120 Hz arm, option arms)
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth1-desk
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth1-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth1-off -DCAVE_DEPTH=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth1-nofg -DCAVE_DEPTH_FG=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth1-nomist -DCAVE_DEPTH_MIST=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth1-test -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u

# desktop CAVE_TEST parity + screenshots (Xvfb 1920x1080; crop the 480x272 window at 720,404)
Xvfb :81 -screen 0 1920x1080x24 &
DISPLAY=:81 /tmp/jc-depth1-test/bin/game > /tmp/jc-depth1-test.log 2>&1
grep -E "CAVE complete|CAVE TEST frame=599|STATS|DONE" /tmp/jc-depth1-test.log

# PSP builds + preprocess token checks (Makefile default CLOCK is 333; the GE gate is CLOCK=0 = 222 MHz)
export PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 CLOCK=0
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=600 VSYNC=1 CLOCK=0 DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u"
make -C "$S" clean && make -C "$S" NATIVE=1 FRAMES=150 VSYNC=1 CLOCK=0 DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u"
make -C "$S" clean && make -C "$S" CAVE_DEPTH=0
make -C "$S" clean && make -C "$S" CAVE_DEPTH=0 DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u"
make -C "$S" clean && make -C "$S" CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1          # PSP arms for the later measurement
make -C "$S" clean && make -C "$S" LIGHTS=0 POLISH=0                          # arm builds 0 warnings
FLAGS="-I. -I$PSPDEV/psp/include -I$PSPDEV/psp/sdk/include -O2 -I.. -I../.. -DPLATFORM_PSP \
  -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -D_PSP_FW_VERSION=600 -DFRAMES=600 -DVSYNC=1 \
  -I../../../profile -DCAVE_LIGHTS=1 -DCAVE_LIGHT_DOWNSCALE=2 -DPSP_TRIG_VFPU=1 \
  -DWRAP_COUNTERS -DWRAP_GU_ONLY -DCAVE_INTERP=0 -DCAVE_ZOOM=1 \
  -DCAVE_DEPTH=1 -DCAVE_DEPTH_FG=0 -DCAVE_DEPTH_SHADOWS=1 -DCAVE_DEPTH_HERO_LIGHT=1 \
  -DCAVE_DEPTH_MIST=0 -DCAVE_DEPTH_TINT=1"
psp-gcc -E $FLAGS main.c | grep -cE 'CAVE_PLAYOS|cave_playos_|playos_|CAVE_VITA|vita_|v2d_'    # expect 0
psp-gcc -E $FLAGS -DCAVE_DEPTH=0 main.c | grep -cE 'CAVE_DEPTH|fgTex|drawForeground|drawGameplayMist'  # expect 0

# Vita (psvita lane only; a psp user account gets permission-denied on /home/psvita -> record blocked)
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cmake -S "$S/vita" -B "$S/build-vita-depth" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR \
  -DCAVE_LIGHT_DOWNSCALE=1 -DCAVE_HD_BACKDROP=ON -DCAVE_POST=OFF
cmake --build "$S/build-vita-depth"
# arms: -DCAVE_DEPTH=OFF, -DCAVE_DEPTH_FG=OFF, -DCAVE_DEPTH_MIST=OFF, -DCAVE_POST=ON,
#       -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u (+ -DCAVE_VITA_SHOTS=ON)
#       uncapped work check: -DCAVE_VSYNC=0 -DCAVE_PROFILE=ON (PROF submit_ms)
BUILD_DIR="$S/build-vita-depth" $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk "$S/build-vita-depth/psp_2d_jungle_cave.vpk" --log-wait=14

mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

Notes: ROG Ally device runs/launches require asking the user first (do not start the game on
the ROG without confirmation). Stage/install only with consent; PSP hardware measurement is
`blocked` while no console is attached; `Makefile` default `CLOCK=333` is not the 222 MHz GE
gate (`CLOCK=0`) — state the clock in every PSP measurement row.

## 8. Risks and traps

- **PSP GE fill + defaults.** PSP-1000's GE sits at the vblank boundary (memory-map §3.4): the
  sprint-005 gate rejected 128×128 glow (55.42/52.40 fps), 0.90r ring (59.17/53.74) and 256×64
  fog (title 54.01). FG strips (6 full-width quads 512×48 logical) and mist bands are the
  riskiest fills and PSP hardware is unavailable here, so the PSP Makefile defaults
  `CAVE_DEPTH_FG=0` and `CAVE_DEPTH_MIST=0`; the `=1` arms build for the later PSP-1000
  `CLOCK=0` `STATS`/`SPLIT` pass (then flip defaults or record numbers). Keep strips thin and
  coverage sparse; gate per feature.
- **PSP VRAM and format.** Current free 89,600 B, `largest=56,832` (8,192-aligned
  fragmentation), shadow 630,784 B. `fgTex` 256×64 5551 = 32,768 B must be created inside its
  own `PSP_SetTextureFormat(PSP_TEXTURE_5551)` → `PSP_TEXTURE_8888` pair (like
  `buildBackdropTextures` `3822`/`3855`); confirm `requested/free/largest` and
  `failures=0 evictions=0`; fallback single-strip 256×32 (16 KiB) or `CAVE_DEPTH_FG=0`.
  `PSP_SetTextureFormat` is a no-op on PlayOS/Vita: the texture is RGBA8 there (Vita mips:
  512×128 ≈ 349,524 B, 256×64 ≈ 87,380 B — not the PSP 5551 size).
- **Gate semantics.** Follow the `CAVE_ZOOM` pattern: always define 0/1 in CMake/Make,
  `#if CAVE_DEPTH` (never `#ifdef`), `#ifndef` defaults in `main.c` `207–230`, sub-gates ANDed
  with the master. `CAVE_DEPTH=0` must compile out every depth block and restore the
  pre-sprint visuals/logs (preprocess 0 `CAVE_DEPTH*`/`fgTex`/`drawForeground`/
  `drawGameplayMist` tokens). PSP defaults: `CAVE_DEPTH_FG=0`, `CAVE_DEPTH_MIST=0`.
- **Title unchanged.** `drawPlayosDust` is also called from `drawTitleScreen` (`5703`): split or
  parameterise it so the title keeps the legacy 36-mote loop (no parallax, no 3-class set);
  no foreground, no gameplay mist, no tint on title/credits/options; title screenshots must
  match the baseline. `drawBackdropLayers` tints only when `driftScale <= 0.0f`.
- **Draw order & placement.** Pinned gameplay order: `drawLighting` → `drawGameplayMist` →
  `drawForeground` → `drawPlayosVignette` → `drawPlayosDust` → `drawHud` in all 6
  gameplay/`CAVE_TEST` arms (`6036–6067`, `6071–6102`); title arms untouched. On PSP the depth
  calls sit **outside** the `#if CAVE_PSP_POLISH` vignette/dust block (`6062–6065`,
  `6097–6100`), and `drawForeground`/`drawGameplayMist` must not depend on the vignette/dust
  guard (`4837`), so `POLISH=0` builds work.
- **Hero light vs glow loop.** Append the hero light after the torch loop with
  `if (n < TORCH_MAX + 1)` and enlarge `lights[]` to `TORCH_MAX + 1` (`4415`); the additive
  glow loop (`4423`) must skip the hero entry (iterate torches only) — otherwise the hero
  silently gets glow quads and breaks the fill budget. Use `rPlX/rPlY` under
  `CAVE_INTERP || CAVE_ZOOM` (120 Hz interpolation) for the hero position; lower ambient only
  under the hero-light gate; `CAVE_TEST` `l0` (torch 0) stays unchanged; `CAVE_LIGHTS=0` arm
  still compiles.
- **Snap grid.** `snap_world_px` exists only under `#if CAVE_INTERP || CAVE_ZOOM` (`3532–3537`)
  — guard its use (else `floorf`). Hero shadows/sort use `rPlX/rPlY` + `snap_world_px`; pickups
  are static and use `floorf(x)` exactly like their sprite draws. Foreground/mist/dust use the
  render-frame `camTX`/`camTY`/`viewZoomRender` (`camera_apply_render` `3268`).
- **Shadow units.** Shadow rects are in world coordinates (1 unit ≈ 2.25 logical px at 1×);
  `floor_y_below` must clamp to `LEVEL_W/H`, scan ≤16 rows, accept `T_ROCK`/`T_PLAT`, and be
  skipped when no floor is below. Y-sort tie-break pinned (baseY asc; kind potion < chick <
  hero; idx).
- **Foreground occlusion.** Silhouettes must not hide pickups, rope climbs or the hero for
  long; keep the centre clear, cap intrusion at 32/24 logical px, and test all four zoom
  presets (the plane uses `viewZoomRender`); on PlayOS the wrap copies cover the letterbox
  margins (`cave_playos_screen_bounds`).
- **Mist/light order.** Mist and foreground are drawn after lighting so they are not darkened
  by the ambient; if moved before `drawLighting` re-tune. HUD/menu always last.
- **Vita fill.** v2d renders at 2× physical (960×544): FG 6 quads ≈ 589k physical px and 2
  mist bands ≈ 286k px of blending on top of a 14.3 ms uncapped baseline (sprint-004). Measure
  `CAVE_VSYNC=0` + `CAVE_PROFILE=ON` spans before accepting; fallbacks `-DCAVE_DEPTH_FG=OFF` /
  `-DCAVE_DEPTH_MIST=OFF`; CDRAM +349,524 B (post ON total ≈ 8.55 MB, fine).
- **Tests/parity.** Logs assert positions/score/`l0`, not pixels; visual-only changes keep
  parity. Do not change `CAVE_TEST`/`TITLE_TEST` scripts; verify `CAVE_DEPTH=0` restores the
  exact pre-sprint rendering and logs.
- **Hardware/clock state.** PSP hardware unavailable (`client: none`) → record `blocked`;
  `Makefile` default is `CLOCK ?= 333`, while the GE gate measurements were at `CLOCK=0`
  (222 MHz) — run the gate arms at `CLOCK=0` and say which clock each row used. Vita toolchain
  is under `/home/psvita` (psvita account only; PSP-only agents record `blocked`). Ask the user
  before launching on the ROG Ally.

## 9. Acceptance criteria (completed 2026-12-28)

- [x] T0 baseline/anchors recorded on the 6524-line tree (Vita clean log + 6 screenshots,
      sim lines, `STATS`/`COUNT`/boot; `CLOCK`/hardware state).
- [x] T1 foreground plane: PlayOS/Vita code path active by default (`FG plane 512x128
      scale=2`, 512×128 RGBA8+mips 349,520 B), PSP arm builds with `CAVE_DEPTH_FG=1`
      (256×64 5551 with its own 5551→8888 pair; default 0 until measured); sparse dark
      silhouettes top/bottom, parallax 1.35×, HUD on top, gameplay only; PSP VRAM expected
      `free=56,832` (arm) / unchanged (default), unmeasured (`blocked`).
- [x] T2 contact/ground shadows (height-scaled, world units, `snap_world_px` guarded) +
      baseline y-sort via extracted helpers; gate-off path restores the original order
      byte-for-byte (pixel-identical screenshot); sim logs unchanged.
- [x] T3 hero lantern light at render position, ambient `{68,74,98}` under the gate, glow
      loop iterates torches only (`g_torchLightCount`), `lights[TORCH_MAX + 1]`; title/`l0`
      unchanged (`l0=191/150,62`, `154/123,50` at frames 0/599); `CAVE_LIGHTS=0` builds and
      runs at 60.06 fps.
- [x] T4 dust depth split (title call keeps legacy 36 motes, pixel-identical title/credits)
      + gameplay mist bands (2 PlayOS/Vita, 1 in the PSP `MIST=1` arm; PSP default 0) with
      parallax, drawn lighting → mist → FG → vignette → dust → HUD in all 6 arms; title fog
      unchanged.
- [x] T5 per-layer gameplay tints at both backdrop `DrawTexturePro` sites; title/credits
      screenshots pixel-identical.
- [x] T6 `CAVE_DEPTH` + sub-gates (0/1, `#if`, `#ifndef` defaults, sub-gates ANDed) build
      0 warnings on all tested arms: Vita `CAVE_DEPTH=OFF`, `FG=OFF`, `MIST=OFF`,
      `CAVE_LIGHTS=0`, `CAVE_INTERP=ON`, `CAVE_POST=ON`; PSP `CAVE_DEPTH=0`, FG+MIST arm,
      `LIGHTS=0 POLISH=0`, `CAVE_ZOOM=0 CAVE_INTERP=0`, `CAVE_TEST`, `TITLE_TEST`; `CAVE_DEPTH=0`
      preprocess 0 depth tokens, screenshot pixel-identical to baseline; PSP Makefile
      defaults `CAVE_DEPTH_FG=0`, `CAVE_DEPTH_MIST=0`.
- [x] T7 parity logs identical (Vita `CAVE_TEST` sim lines and `TITLE TEST` lines; desktop /
      Ally runs `blocked` — SDK inaccessible; PSP hardware `blocked`); Vita budgets met: clean
      16.658 ms / 60.03 fps, uncapped +0.745 ms (14.986 ms vs 14.241 ms), 0 warnings, 0 core
      dumps; evidence archived.
- [x] T8 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / out of scope

- Soft-focus/DoF silhouettes, 4th mid/back-wall plane, light shafts, post-shader focus — sprint 009.
- Interior back-wall tiles, water puddles/ripples, ambient audio, true occlusion — sprint 010.
- Persistent depth options and OPTIONS menu entries (depth is visual-only; no new menu rows).
- Vertical parallax overscan for backdrop planes (evaluated in sprint 009 probe).
- Title-screen depth additions (keep the title art direction unchanged).

## 11. Readiness review (2026-12-27)

Reviewed against the working tree at 2026-12-27 23:24 (`main.c` **6524 lines**, sha256
`8136de15767390389ec20cd1c60365cf90ca5d7f741677e6bc5458d019a812a3`; `HEAD` `e219fcc9e` +
owner commits `3afb13b2d`, `23ec43983`; uncommitted sprint-006/007/008–010 WIP + the stick
fix). Applied in this revision:

- **Anchors re-verified and updated** from the 6510-line tree to the 6524-line tree (all +1
  before the input block, +14 from `renderScene`/`testInput` on): §0, §3 table, §4.x and §11
  now use current lines (`drawBackdropLayers` 3887, `drawWorld` 3939/`drawBackdrop` 3933,
  `buildFrameLights` 4356, `drawLighting` 4410/ambient 4414/`lights` 4415/glow 4420–4442,
  `drawPlayosDust` 4884, `fogTex` 4654/`FOG_W/H` 4647–4653/`buildFogTexture` 4679,
  `drawTitleFog` 5312/5392, `renderScene` 6023 with arms `6036–6067` / `6071–6102` /
  `6106–6116`, `snap_world_px` 3532–3537, options lines, etc.).
- **Budget numbers corrected:** PSP VRAM headroom is **89,600 B** (`requested=892932`,
  `free=89600`, `largest=56832`, shadow 630,784 B; sprint-005 shipped only the 64×32 vignette +
  dust; it rejected 128 glow / 0.90r ring / 256×64 fog with the measured fps in §0).
  Foreground texture: PSP 256×64 5551 = 32,768 B (`free` → 56,832, shadow → 663,552);
  **PlayOS/Vita are RGBA8** (`PSP_SetTextureFormat` no-op): 512×128 + mips ≈ 349,524 B
  (256×64 ≈ 87,380 B), not 131,072 B. Vita post CDRAM ≈ 8.55 MB. PS Vita baseline uncapped
  work (sprint-004) 14.337 ms → re-measure at T0/T7; fallbacks `-DCAVE_DEPTH_FG=OFF`/
  `-DCAVE_DEPTH_MIST=OFF`.
- **PSP texture format:** added the `PSP_SetTextureFormat(PSP_TEXTURE_5551)` →
  `PSP_TEXTURE_8888` pair requirement for `buildForegroundTexture` (the draft said 5551 but
  not the switch).
- **Title-dust contradiction fixed:** the draft changed `drawPlayosDust` globally while also
  requiring unchanged title screenshots. Pinned: `drawPlayosDust(t, depth)` (or a split
  `drawGameplayDust`) — the title call `5703` keeps the legacy 36-mote loop; the 3-class
  40/20/10 set + camera parallax is gameplay/`CAVE_TEST` only.
- **Hero-light details fixed:** the append guard is `n < TORCH_MAX + 1` (not `< TORCH_MAX`)
  with `lights[TORCH_MAX + 1]`; the additive glow loop (`4423`) must skip the hero entry
  (otherwise the hero gets glow quads and breaks the fill budget); the hero position uses the
  interpolated render coords (`rPlX/rPlY` under `CAVE_INTERP || CAVE_ZOOM`); ambient lowering
  only under the gate; `l0` stays torch 0.
- **Draw order pinned:** lighting → `drawGameplayMist` → `drawForeground` → vignette → dust →
  HUD (the draft had mist and foreground in both orders); PSP depth calls placed outside the
  `#if CAVE_PSP_POLISH` block so `POLISH=0` builds; `drawForeground`/`drawGameplayMist` do not
  depend on the vignette/dust guard `4837`.
- **Mist wrap/copies pinned** (two copies at `off-512`/`off`, like `drawTitleFog`, 512 logical
  wide) and dust counts noted (80 rects with the near core, 70 without).
- **Y-sort/shadows made implementable:** helper extraction pinned
  (`drawPotionSprite`/`drawChickSprite`/`drawPlayerSprite`), the gate-off path keeps the current
  order, tie-break pinned (baseY asc; kind potion < chick < hero; idx), pickup snapping matches
  their existing `floorf` draws while `snap_world_px` is guarded by `CAVE_INTERP || CAVE_ZOOM`,
  shadow rects are 1 **world** unit high; `floor_y_below` clamped to `LEVEL_W/H`, ≤16 rows.
- **Gate pattern pinned** from `CAVE_ZOOM`: always define 0/1, `#if CAVE_DEPTH`, `#ifndef`
  defaults in `207–230`, sub-gates ANDed with the master; `CAVE_DEPTH=0` compiles out every
  depth block and restores current visuals/logs; the PSP preprocess check also covers
  `vita_`/`v2d_`/`CAVE_VITA`.
- **PSP conservative defaults (new decision):** PSP hardware is unavailable (`client: none`)
  and the PSP-1000 GE is at the vblank boundary (0.90r ring → 59.17 fps CAVE_TEST / 53.74
  title; 256×64 fog → 54.01 title). The Makefile therefore defaults `CAVE_DEPTH_FG=0` and
  `CAVE_DEPTH_MIST=0` (shadows/y-sort, hero light, tint default ON); the complete arms
  (`CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1`) build for the later PSP-1000 `CLOCK=0` measurement,
  after which the defaults flip with recorded numbers or stay off. PlayOS/Vita default all ON.
- **Clock clarified:** the `Makefile` default is now `CLOCK ?= 333`, while the sprint-005 GE
  gate was measured at `CLOCK=0` (222 MHz) — the gate arms use `CLOCK=0` and every PSP row
  states the clock.
- **Toolchain state clarified:** the Vita toolchain lives under `/home/psvita` (unreadable from
  a `psp` account): the psvita lane can build/run Vita (commands added in §7), a PSP-only agent
  records `blocked`. ROG Ally launches still require asking the user first.

**Pinned choices:** gate names/defaults in §2/§5; `fgTex` PSP 256×64 5551 (with the format
pair) / PlayOS/Vita 512×128 RGBA8; parallax 1.35× with render `camTX`/`viewZoomRender` and 3
copies at 512×48 strips; gameplay order lighting → mist → FG → vignette → dust → HUD; title
keeps the legacy dust/fog/tint-free backdrop; shadow rects 1 world unit high with hero
`rPlX/rPlY` + `snap_world_px` and pickup `floorf`; y-sort 105 entries with baseY/kind/idx
tie-break and helper extraction; hero light appended after torches (`n < TORCH_MAX + 1`),
render hero position, no glow, ambient `{68,74,98}` under the gate; dust 40/20/10 classes (80
rects with the near core), mist 2 bands PlayOS/Vita and 1 band in the PSP `MIST=1` arm; tint
table as in §4.5; `CAVE_DEPTH=0` exact pre-sprint parity.

**Open / blocked:** PSP GE/VRAM measurement (hardware `client: none`; arms build-ready),
Vita perf/visual verification (available in the psvita lane; blocked for a PSP-only agent),
Ally 60/120 runs (ask-first), T1/T3/T4 tuning constants (coverage, tint values, hero
radius/ambient, near-dust core) — all constants usable without API changes; none block T0–T6.

## 12. Result (2026-12-28, implemented)

**Status: implemented and verified on PS Vita (PCH-1000 fw 3.70, v2d 2.2.0); PSP build-only
(hardware `blocked`); PlayOS build `blocked`.** `main.c` **7039 lines**, sha256
`164486f8a7bb0c19cfab847baa33dd1771c8e4dd42d49a5e03e81cf5b42186b2`; build files modified:
root `CMakeLists.txt`, `vita/CMakeLists.txt`, `Makefile` (all six `CAVE_DEPTH*` gates).
Evidence: `/home/psvita/vita-work/cave-vita-evidence/depth1/` (`baseline/`, `final/`,
`shots_base/`, `shots_final/`, `arms/`).

**What shipped**

- **Gates** (default ON on PlayOS/Vita; PSP Makefile defaults `CAVE_DEPTH_FG=0`,
  `CAVE_DEPTH_MIST=0` per §11): `CAVE_DEPTH` master + `CAVE_DEPTH_FG`, `CAVE_DEPTH_SHADOWS`,
  `CAVE_DEPTH_HERO_LIGHT`, `CAVE_DEPTH_MIST`, `CAVE_DEPTH_TINT`; always defined 0/1, `#ifndef`
  defaults in `main.c` `231–248`, sub-gates ANDed with the master.
- **Foreground plane** (`CAVE_DEPTH && CAVE_DEPTH_FG`, `main.c` `3976–4141`): `fgTex`
  (PlayOS/Vita 512×128 RGBA8 + mips = 349,520 B; PSP 256×64 5551 inside its own
  `PSP_SetTextureFormat(5551)`→`8888` pair), `buildForegroundTexture()` `3998` (design canvas
  256×64: top stalactites + 16 vines, bottom rock lumps + 3 ferns + grass tufts, near-black
  `{7,9,16}` with top-edge highlights `{10,12,20}`, log `FG plane 512x128 scale=2`), init
  `6740`, unload `7003`; `drawForeground()` `4114`: 1.35× parallax
  `ox = -fmodf(camTX*1.35f*viewZoomRender, 512)`, copies computed from visible bounds
  (`k0..k1`), top strip at `y0 + sway` (1-px quantised sway), bottom strip at `y1 - 48`,
  512×48 logical quads; called after `drawGameplayMist` and before vignette/dust/HUD in all
  6 gameplay/`CAVE_TEST` arms.
- **Shadows + y-sort** (`CAVE_DEPTH && CAVE_DEPTH_SHADOWS`, `main.c` `4260–4331`, `4572–4634`):
  `floor_y_below` `4279` (clamped, ≤16 rows, `T_ROCK`/`T_PLAT`), `drawGroundShadow` `4288`
  (two stacked 1-world-unit rects, height-scaled `s`/`a`, hero 12/105, chick 8/85, potion
  6/70), shadow pass after the drips loop; sprite helpers `drawPotionSprite` `4144`,
  `drawChickSprite` `4152`, `drawBulletSprites` `4161`, `drawFxSprites` `4178`,
  `drawPlayerSprite` `4194`; `s_depthSort[105]` + `sortDepthItems` `4309` (baseY asc, tie
  potion < chick < hero, idx), sorted pass draws hero/pickups then bullets/fx; gate-off path
  keeps the pre-sprint order through the same helpers.
- **Hero lantern** (`CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT`, `main.c` `4761–4814`): hero light
  appended in `buildFrameLights` after the torches (`n < TORCH_MAX + 1`),
  `lights[TORCH_MAX + 1]`, `g_torchLightCount` `4660` so the glow loop (`4814`) iterates
  torches only; render hero position `rPlX/rPlY` under `CAVE_INTERP || CAVE_ZOOM`, radius
  `110*flick*(viewZoomRender/3)`, colour `{255,176,104}`, 1-logical-px jitter; ambient
  `{68,74,98}` under the gate.
- **Dust + mist** (`CAVE_DEPTH && CAVE_DEPTH_MIST`): `drawPlayosDust(t, depth)` `5278` —
  title call passes `0` (legacy 36-mote loop, pixel-identical), 6 gameplay/`CAVE_TEST` calls
  pass `1` (far 40 / mid 20 / near 10 = 70 motes, 80 rects incl. 2×2+core near, per-class
  camera parallax 0.15/0.40/0.90); `drawGameplayMist()` `5347` (fogTex, 2 bands PlayOS/Vita
  512×40/512×30 at alpha 20/28, 1 band 512×28 on PSP; two copies `off-512`/`off`; alpha
  breathing ±4).
- **Tints** (`CAVE_DEPTH && CAVE_DEPTH_TINT`, `main.c` `3914–3930`): per-layer gameplay table
  `{132,148,182}` / `{178,182,200}` / `{96,100,124}` applied at both backdrop `DrawTexturePro`
  calls when `driftScale <= 0.0f`; title keeps WHITE.
- **Draw order** in `renderScene` `6496` (all 6 arms): lighting → `drawGameplayMist` →
  `drawForeground` → vignette → dust → HUD.

**Verified**

- **Vita default (`CAVE_TEST` 600 f, fixed seed, clean)**: `FG plane 512x128 scale=2`,
  `TEXTURES: uploaded 512x128 (swizzled, 8 mips, 349520 bytes)`,
  `STATS frames=600 vsync=1 avg_ms=16.658 fps=60.03`,
  `COUNT draws=15226 verts=1189288 tex_switches=6600 tex_live=12 tex_bytes=6401116
  cdram=7476316/33554432` (baseline 14,386 draws / 6,051,596 B / 7,126,796 B), simulation
  lines identical (diff empty), `render targets: live=0`, `textures: live=0`,
  `shutdown: complete`; boot `BOOT atlas/...` 1080.2 → 1121.1 ms (+41 ms for FG bake/upload).
- **Uncapped work** (`CAVE_VSYNC=0 CAVE_PROFILE=ON`): depth ON 14.986 ms (66.73 fps),
  `PROF frame_ms=14.636 record_ms=2.214 submit_ms=12.153`; depth OFF 14.241 ms (70.22 fps) →
  **+0.745 ms** for the whole depth pass.
- **Title/credits unchanged**: `cave_title_005.png` and `cave_credits_085.png` pixel-identical
  to the pre-sprint baseline; `TITLE TEST` log lines identical; title dust stays legacy 36.
- **`CAVE_DEPTH=OFF` parity**: `cave_gp_000.png` pixel-identical to baseline, no `FG plane`
  log, sim lines identical.
- **Gameplay visuals** (`shots_final/`): cooled far backdrop + darker near lip, sparse dark
  stalactites/vines along the top and grass/rock silhouettes along the bottom (in front of the
  world, behind HUD), warm hero lantern pool, contact shadows under hero/pickups (visible at
  the feet), subtle drifting mist bands. Zoom crops in `shots_final/crop_*_final.png`.
- **Arms**: `CAVE_POST=ON` `POST scene 480x272 ready=1`, `STATS avg_ms=16.667 fps=60.00`,
  `cdram=8551516`; `CAVE_LIGHTS=0` `16.651 ms / 60.06 fps`, `cdram=6226356`, FG still built;
  `CAVE_DEPTH_FG=OFF`, `CAVE_DEPTH_MIST=OFF`, `CAVE_INTERP=ON` compile 0 warnings (those arms
  were not run on device).
- **PSP (build-only, hardware `blocked`, `client: none`)**: default/`CAVE_TEST`/`TITLE_TEST`/
  `CAVE_DEPTH=0`/`CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1`/`LIGHTS=0 POLISH=0`/`CAVE_ZOOM=0
  CAVE_INTERP=0` all 0 warnings at `CLOCK=0`; PSP preprocess 1,327,884 B with 0
  `CAVE_PLAYOS`/`cave_playos_`/`playos_`/`CAVE_VITA`/`vita_`/`v2d_` tokens;
  `-DCAVE_DEPTH=0` preprocess 1,323,839 B with 0 `CAVE_DEPTH`/`fgTex`/`drawForeground`/
  `drawGameplayMist`/`drawGroundShadow` tokens. PSP defaults keep `CAVE_DEPTH_FG=0`,
  `CAVE_DEPTH_MIST=0`; VRAM/GE numbers remain to be measured when PSP hardware returns.
- **PlayOS**: `blocked` — SDK under `/home/nikmes` is not accessible from the psvita account;
  the build-file changes (`CAVE_DEPTH*` options + `_DEF` mapping + target defines) were added
  following the `CAVE_ZOOM` pattern; a PlayOS build/60–120 Hz run remains for the PlayOS lane.
- **Device**: left running the default release build (depth ON) at the title screen.

**Deviations / notes**

- FG bake/upload adds ~41 ms to Vita boot (`BOOT atlas/...` 1080 → 1121 ms) — small vs the
  sprint-004 backdrop cost, recorded.
- Shadows sit at `floorf(gy)-1/-2` (just above the floor line, peeking around/below feet);
  hero shadow uses `depth_snap_x` (`snap_world_px` under `CAVE_INTERP || CAVE_ZOOM`, else
  `floorf`), pickups use `floorf(x)` matching their sprite draws.
- PSP `CAVE_DEPTH_FG=1`/`CAVE_DEPTH_MIST=1` arms are built but not measured on hardware;
  the defaults stay 0 until the PSP-1000 `CLOCK=0` measurement is made (§11).
- Owner WIP in the tree (sprint-006/007/008–010 docs, PlayOS files) preserved; changes here
  are uncommitted.
