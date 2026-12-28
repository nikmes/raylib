# Sprint JC-A10 — Depth pass 3: ambient occlusion, room interiors/openings, water and ambient audio (PSP, PS Vita, ROG Ally)

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `3afb13b2d`; working tree `main.c` **6510 lines**, sha256 `50fb3970…` (pre-sprint-008 anchors; re-grep at T0 after sprint 008/009 land) |
| Targets | **PSP** (480×272, 222 MHz, 89.6 KB VRAM headroom), **PS Vita** (960×544, v2d 2.2.0), **ROG Ally / PlayOS** (1920×1080, raylib 6.0, `CAVE_POST` ON device) |
| Cross-reference | Builds on depth pass 1 (`sprint-008-depth-pass-1-foreground-atmosphere.md`) and pass 2 (`sprint-009-depth-pass-2-softfocus-midplane-shafts.md`); visual/lighting baselines sprint-003/004/005; audio baseline sprint-002 |
| Started / status | 2026-12-27 / **Planned (spec only — not implemented)** |
| Tasks | T0–T8 |
| Feature gates | `CAVE_ATLAS_AO` (ON), `CAVE_AMBIENT_MAP` (ON), `CAVE_BACKWALL` (ON), `CAVE_WATER` (ON), `CAVE_AMBIENT_AUDIO` (ON, audible only when OPTIONS → SOUND FX is ON) |

## 0. Handover

**Situation.** After sprint 008/009 the game has layered silhouettes, contact shadows, a hero
lantern, atmospheric mist and light shafts. The remaining depth gaps are structural:

- **Lighting is flat-ish**: the lightmap is `buildFrameLights` (`4355`) + `drawLighting`
  (`4409`) with constant ambient `{78,84,108}` (`4413`), radial falloff lights (no occlusion;
  `rlpspDrawLight2D` `rlpsp_light2d_playos.c:103`, Vita mirror `vita/rlpsp_light2d_vita.c:96`,
  quadratic falloff `make_falloff` `:28`/`:27`) and additive glow (`4418+`). Rock art has
  top/left highlights (`buildAtlas` `1696`, `buildEdges` `2021`) but no ambient occlusion.
- **Rooms read as backdrop**: empty tiles show the same backdrop layers everywhere; the cave
  level is a 4×4 room grid (`ROOM_W 10`, `ROOM_H 8`, `ROOMS_X/Y 4`, `TILE 12` `255`,
  `LEVEL_W/H` `253–256`, `tiles` `1884`, `caveGenerate` `2125`, Kruskal room graph via
  `buildEdges()` `2153`) with no wall/interior depth.
- **Floors are dry**: ceiling drips exist (`drips[DRIP_MAX]` `1913`, generation ~`2581`, draw
  `4153`) with landing splashes but no water/reflections.
- **Audio has no ambience**: `audioInit` (`4517`) loads jump/coin WAVs (`audio_spring_wav`
  `audio_data.h:15`, `audio_coin_wav` `:1582`), PSP/desktop-only synthesized thunder
  (`genThunderSound` `4457`), and music XM/OGG (`:4549–4551`); OPTIONS (`updateTitle` `4970`,
  `GS_OPTIONS` `5054`, draw `5809–5825`) toggles MUSIC / SOUND FX / HUD BAR, all sound off by
  default (`musicEnabled/sfxEnabled` `1931`).

**Goal.** Add the bigger structural depth cues: baked atlas/sprite ambient occlusion, a
per-level room-depth + tile-AO ambient overlay (cheap fake occlusion, all targets), room
back-wall panels with cave openings, visual-only floor puddles with light glints/ripples, and
looping/one-shot ambient audio (drip splashes + low cave drone) gated by SOUND FX.

**Main tradeoff.** These are the most invasive depth changes: atlas generation, level-time
baked data, extra fill (ambient overlay + room walls) and a second audio stream. PSP has the
toughest budget (89,600 B VRAM headroom before sprint-008's 32 KiB foreground texture; one
extra full-screen alpha overlay + room-wall fill on a 222 MHz GE). Every feature is
individually gate-able with measured fallbacks. Determinism and parity are critical: room
generation, `CAVE_TEST` fixed-seed levels and `l0` light logs must stay identical (no RNG
consumption in new passes, no light scaling). PSP hardware is currently blocked and the Vita
toolchain permission-denied, so those measurements are recorded `blocked` unless access is
available.

## 1. Objective & non-goals

**Objective.**

- **Baked ambient occlusion (`CAVE_ATLAS_AO`)**: darken rock/edge/platform atlas cells where
  surfaces meet air/floor (contact AO, underside/edge shading), optionally darken sprite
  bottoms (hero/chick/potion); zero runtime fill cost, all targets.
- **Room-depth ambient + tile-AO overlay (`CAVE_AMBIENT_MAP`)**: per-level low-res texture
  (64×64 RGBA4444 = 8 KiB) carrying (a) BFS room depth from the start room (far rooms darker/
  cooler, near rooms warmer) and (b) tile-edge ambient occlusion around solid rock; drawn as
  a darkening/cool overlay before the lightmap lights so the cave recedes into darkness
  without changing light logs (`l0`).
- **Room back-wall panels + cave openings (`CAVE_BACKWALL`)**: dark stone interior wall
  panels with brick/slab pattern, niches and occasional dark arch openings, drawn behind the
  tile layer inside visible room rects with slight internal parallax; corridors/void keep the
  backdrop planes.
- **Visual water puddles (`CAVE_WATER`)**: deterministic puddles on existing solid floor
  tiles (no collision change): dark water strip, animated 1-px shimmer, additive torch
  glints, extended ripple rings when drips land in them; optional hero reflection probe.
- **Ambient audio (`CAVE_AMBIENT_AUDIO`)**: embedded small WAV assets for a drip splash SFX
  (triggered by existing drips, pitch/volume varied, latched at logic rate) and a low cave
  drone loop; volume gated by existing SOUND FX toggle; initialized/paused/unloaded with the
  existing audio lifecycle (`audioInit` `4517`, `audioClose` `4567`, `applyAudioSettings`
  `2844`, `playos_audio_set_active` `5954`).

**Non-goals.**

- No real dynamic per-pixel shadows / shadow maps / ray-traced occlusion (parked; PSP cannot
  afford them, no stencil/depth-buffer pipeline).
- No gameplay/physics changes: puddles are visual-only on existing floor tiles; rooms/templates
  and collision stay identical; no new level RNG calls; no score/save/pickup changes.
- No HUD/menu/OPTIONS layout changes (ambient is tied to SOUND FX; a dedicated AMBIENT row is
  parked, which keeps `TITLE_TEST` opt indices intact).
- No title-screen changes (title audio/visuals except shared code untouched); no `CAVE_POST`
  shader changes (sprint 009).
- No new playback engine/positional audio; reuse raylib Sound/Music or existing patterns.

## 2. Single source, one directory, three builds

All gameplay changes stay in `main.c`; embedded assets go into `audio_data.h` (the existing
committed generated-style header); no per-platform source forks. New options are added to
root `CMakeLists.txt`, `Makefile` and `vita/CMakeLists.txt` following the existing gate
pattern (`CAVE_ATLAS_AO`, `CAVE_AMBIENT_MAP`, `CAVE_BACKWALL`, `CAVE_WATER`,
`CAVE_AMBIENT_AUDIO`, all default ON). PSP preprocessed source must remain free of
`playos`/`CAVE_PLAYOS` tokens; all three builds 0 warnings.

## 3. Baseline anchors and call sites (verified on the 6510-line tree; re-grep at T0)

| Site (line) | Current behaviour | Change |
|---|---|---|
| `TILE 12` `255`, `ROOM_W 10`/`ROOM_H 8`/`ROOMS_X/Y 4` `246–252`, `tiles` `1884`, tile enum `263` (`T_EMPTY/T_ROCK/T_PLAT/T_ROPE/T_POT/T_LADDER`), `tileAt` ~`1962` | 40×32 tile grid, 16 rooms of 10×8 | read-only room graph/tiles for ambient map, puddles and room wall panels; no RNG order changes |
| `buildAtlas` `1696`, `buildEdges` `2021` (rock/edge atlas generation; room `buildEdges()` call at `2153`) | 256×256 8888 atlas; rock edge tiles with baked shading | add AO/rim darkening in atlas generators (`CAVE_ATLAS_AO`); remember `buildEdges()` at 2021 is the room-graph helper — verify names at T0 |
| `caveGenerate` `2125`, Kruskal/loops ~`2153+`, room start logic | deterministic per-seed level; `frnd()` RNG order matters | add post-generation passes (room BFS depth, puddle list, wall/openings hash) that never call `frnd()`; CAVE_TEST fixed seed must stay identical |
| `drawWorld` `3938` (`BeginMode2D` `3941`, tiles `3955+`, decor `4009`, torches `4043`, drips `4153`, potions `4183`, chicks `4192`, bullets `4202`, fx `4216`, player `4230`, `EndMode2D` `4292`) | world camera; backdrop already drawn before | draw room back-wall panels at the top (before tile loop); puddles after tiles/decor/drips and before entities; keep sprint-008 shadow pass ordering |
| `buildFrameLights` `4355`, `drawLighting` `4409` (ambient `4413`, glow `4418+`, lights `PspLight2D lights[TORCH_MAX]`), `rlpsp_light2d_playos.c` (`make_falloff` `28`, `rlpspDrawLight2D` `103`), `vita/rlpsp_light2d_vita.c` (`27/81/96/119`) | lightmap target cleared with constant ambient + additive radial lights, multiplied over scene; additive glow after | draw ambient-depth/AO overlay BEFORE `rlpspBeginLight2D` (screen space), keep lightmap + glow unchanged; do NOT change light radius/color (`l0` parity) |
| `drawPlayosVignette` `4869`, `drawPlayosDust` `4883`, `drawHud` `4580`, `renderScene` `6009` (`CAVE_TEST` `6013–6052`, `GS_PLAY` `6053–6087`, title `6088+`) | screen-space post-world passes | ambient overlay drawn in the screen-camera path before `drawLighting`; back-walls/puddles inside `drawWorld`; title untouched |
| `drips` `1913` (`DRIP_MAX 48` `286`), generation ~`2581`, draw `4153–4180` | drips with `x, y0, landY, period, phase, fallT` and splash draw | puddle lookup for landing ripples; drip audio events latched at logic tick; visual code stays per-frame |
| `audio_data.h` (`audio_spring_wav` `15`, `audio_coin_wav` `1582`, `audio_creepy_cavern_xm` `2491`, 11543 lines) | embedded WAV/XM | append `audio_drip_wav` and `audio_drone_wav` (small WAVs; offline generated, committed like existing assets) |
| `audioInit` `4517`, `audioClose` `4567`, `applyAudioSettings` `2844`, `genThunderSound` `4457` (`!CAVE_VITA && !CAVE_PLAYOS`), `sJump/sCoin/sThunder/bgm` `1936–1939` | jump/coin WAV, PSP/desktop thunder, music stream | load `sDrip` Sound + drone Music stream (or looping Sound fallback), gate volumes by `sfxEnabled`, update/pause/resume/unload alongside `bgm` |
| `updateGame` `2982`, `startNewRun` `2955`, main loop audio update `6412`, `audioClose` `6499` | logic tick, run reset, `UpdateMusicStream(bgm)` | latch drip splash cycle here (logic rate) so 120 Hz render frames cannot double-trigger; update drone stream with `bgm` |
| `playos_audio_set_active` `5954`, `playos_handle_lifecycle` `5968` | pauses/resumes `bgm` on background/suspend | also pause/resume drone; keep SOUND FX/ambient mute on BACKGROUND/SUSPEND |
| OPTIONS `updateTitle` `4970` (`GS_OPTIONS` `5054–5075`), draw `5809–5825`, `musicEnabled/sfxEnabled` `1931`, `hudBarEnabled` `1932` | MUSIC / SOUND FX / HUD BAR / BACK; sound off default | no new row: ambient tied to `sfxEnabled`; keep TITLE_TEST script/log intact |
| Tests | `testInput` `5879`, `titleTestInput` `5912`, `CAVE_TEST`/`TITLE_TEST` logs | logs unchanged (except new init line if accepted — keep existing `CAVE audio ...` line unchanged); parity verified |
| Options | root `CMakeLists.txt` (`CAVE_LIGHTS` 18, `CAVE_ZOOM` 33), `Makefile`, `vita/CMakeLists.txt` | add `CAVE_ATLAS_AO`, `CAVE_AMBIENT_MAP`, `CAVE_BACKWALL`, `CAVE_WATER`, `CAVE_AMBIENT_AUDIO` (all ON) |

## 4. Design

### 4.1 Baked atlas/sprite ambient occlusion (`CAVE_ATLAS_AO`)

- In the atlas generators (`buildAtlas` `1696` / rock edge generation `2021`; find the exact
  rock-fill/edge/sprite generators at T0):
  - darken rock fill/edge cells toward their bottom and right sides (2–3 px gradient) and add
    a 1-px contact shadow on the underside/right of protruding cobbles (the art already has
    top/left highlights; this adds the opposite AO term);
  - add a subtle dark grime gradient on platform (`rcPlat`) underside and on floor-adjacent
    edge cells;
  - optional: darken the lowest 2 rows of the hero/chick/potion sprite cells (grounding;
    skip if it muddies the art in screenshots).
- Zero runtime cost (atlas is baked once); applies to every target; no texture format/size
  change; no VRAM change. Deterministic from existing cell geometry; no gameplay effect.
- Probe: atlas region luminance rows before/after; gameplay screenshots at frame 599/early
  gameplay; verify pickups remain readable.

### 4.2 Room-depth ambient + tile-AO overlay (`CAVE_AMBIENT_MAP`)

- **Build (once per level, in `startNewRun`/`caveGenerate` post-pass, no RNG):**
  - Compute room depth: BFS from the start room over the existing room adjacency/exits
    (built by `buildEdges()` `2153`; re-grep the room graph arrays at T0) → `roomDepth[16]`
    0..7.
  - Build `ambientMapTex` 64×64 RGBA4444 (8 KiB, POT) covering the 40×32-tile level:
    - per texel map to tile `(c, r)`; depth factor from the tile's room `roomDepth`
      (e.g., 0 at start room → ~0.55 at max depth): encode cool darkening
      `Color{2, 6, 14, a}` with `a` up to ~90;
    - tile AO: for air tiles adjacent to `T_ROCK` (above/below/left/right) add extra alpha
      (contact AO), strongest directly under ceilings/next to walls; solid tiles stay
      transparent (tiles cover them anyway).
    - Optionally smooth by sampling at 64×64 (each texel ≈ 7.5×6 world px) and bilinear
      filtering; keep it cheap and low-contrast.
  - Log `AMBIENT map 64x64 depth=%d..%d` (max room depth).
- **Draw:** in `drawLighting` (`4409`), before `rlpspBeginLight2D` (while still in the
  screen-space context of the gameplay arms): compute the visible world rect from
  `camTX/camTY`, `viewZoomRender`, `VW*S/VH*S`, map to world tiles → source rect in the
  64×64 map; `DrawTexturePro(ambientMapTex, src, screenRect, ..., BLEND_ALPHA)` (or a small
  helper `drawAmbientMap()` called just before `rlpspBeginLight2D`). The lightmap then
  multiplies over the darkened scene, torch/hero lights still pool on top, additive glow
  stays brightest.
  - On PlayOS/Vita this is inside `BeginMode2D(screen_camera)`; on PSP coordinates are native
    480×272. Use screen bounds like `drawPlayosVignette` (`4869`) for PlayOS letterbox
    margins if needed (the overlay is logical 480×272 clipped to the logical rect; gradient
    edges invisible at alpha ≤ 90).
- **Occlusion:** this is the "fake light occlusion" deliverable — room depth + tile AO
  darken light away from lamps without touching the light2d library or per-light math; do
  **not** scale light radius/color (that would change `CAVE_TEST` `l0` log values). Real
  dynamic shadow wedges/occlusion are parked (§10).
- **Budget:** one extra full-screen alpha-blended quad per frame (like the vignette, which
  held 59.9 fps on PSP-1000 in sprint-005); 8 KiB PG VRAM. Measure PSP `STATS`/`SPLIT`;
  fallback `CAVE_AMBIENT_MAP=0` or reduce to 32×32/point-filter if over gate.
- **Determinism:** BFS/hash only; never call `frnd()`; CAVE_TEST fixed-seed level unchanged.

### 4.3 Room back-wall panels + cave openings (`CAVE_BACKWALL`)

- **Texture:** `backwallTex` 64×128 5551/4444 (16 KiB PSP) tileable dark stone wall: rows
  `0..63` plain block/slab pattern with subtle cracks/moss; rows `64..127` variant with a
  dark arched opening (interior tunnel silhouette + faint cool depth gradient). Colours dark
  blue-grey (behind gameplay, e.g. `{38,44,60}`..`{52,58,78}`), 1-bit alpha for 5551.
- **Placement:** for each room intersecting the view, draw the room rect (`10×8` tiles =
  `120×96` world px at `x = roomX*ROOM_W*TILE`, `y = roomY*ROOM_H*TILE`) at the top of
  `drawWorld` before the tile loop (inside the world camera, so zoom/snap work). Only the
  interior fill area is drawn — rock tiles in the tile loop then cover solid cells; corridor
  connections/void outside room rects keep the parallax backdrop planes.
  - Optional internal parallax: tile the 64×64 wall section across the room rect (2×2 tiles),
    offsetting its texture source by a small amount from the camera relative to the room
    centre (`off = fmodf((camTX - roomCX)*0.18f*viewZoomRender, 64.0f)`) so the wall pattern
    drifts slightly behind the tiles — interior depth without moving the room rect.
  - Cave openings: deterministic per room/tile hash (no `frnd()`): 0–1 openings per room at
    an interior floor/wall location, drawn from the arch variant (24×32 world px) on top of
    the plain wall (or as a transparent cutout showing a darker inner silhouette). Keep
    openings away from pickups/doors by checking tiles at generation time.
- **Culling/ordering:** only rooms intersect the camera view; draw before tiles so tiles/
  decor/torches/entities/puddles always appear in front; title not affected (`drawWorld` is
  gameplay/`CAVE_TEST` only).
- **Budget:** replaces part of the backdrop area with opaque interior quads (extra fill
  roughly the visible interior area; measure PSP/Vita). Fallbacks: draw wall panels only for
  rooms with `roomDepth >= 1` (skips the start room) or `CAVE_BACKWALL=0` on PSP if the 60 fps
  gate fails; document numbers. Texture +16 KiB VRAM PSP; no allocation on title.

### 4.4 Visual water puddles (`CAVE_WATER`)

- **Generation (post-pass, no `frnd()`):** static `Puddle puddles[24]` + `puddleN`; scan floor
  tiles (first `T_ROCK` below an empty/non-solid tile) with hash/tile-neighbour basin logic
  (floor tile at `(c, r)` with `T_EMPTY` above and solid/rock at `(c-1, r)`/`(c+1, r)` or a
  deterministic hash chance) → store `{x = c*TILE, y = r*TILE, w = TILE (or 2 tiles), phase}`;
  cap ~24; nearest torch/light index + weight optional for glints.
- **Draw in `drawWorld`:** after the tile/decor/torch/drip passes (around `4153–4182`) and
  before potions/chicks/player (and after sprint-008 shadows or interleaved so shadows sit
  above water):
  - dark blue water strip: `DrawRectangle(x, y-2, w, 2, {18, 36, 64, 110})` plus a 1-px top
    line `{60, 96, 138, 150}`;
  - shimmer: 2–3 1-px bright dashes sliding along the top with
    `sinf(t*1.7f + phase + i*2.1f)` (pixel-quantised; deterministic);
  - torch glint: for the precomputed nearest light, draw an additive elongated
    `glowTex` ellipse stretched across the puddle (e.g., `24×6` world px, alpha ~30–60
    flickering) so nearby lamps/torches reflect in water;
  - drip ripple: in the drip splash pass (`4153`), if the landing point lies in a puddle
    (`|d->x - puddle.x| < w`, `|landY - puddle.y| < 4`), draw an extra expanding 1-px ring
    (2 rects, longer life) before the normal splash;
  - optional probe: when the hero is grounded over a puddle, draw a 2–4-px flipped/striped
    reflection of the hero's lower sprite rows with low alpha inside the water rect — accept
    only if screenshots look clean, else park.
- Visual-only: tiles/collision/positions/logs unchanged; no new textures (reuses `glowTex`);
  cost is a handful of tiny rects + optional small additive glints; measure PSP.
- Deterministic from tiles/tile hash (no RNG order change); CAVE_TEST logs identical.

### 4.5 Ambient audio (`CAVE_AMBIENT_AUDIO`)

- **Assets:** append to `audio_data.h` (committed like spring/coin):
  - `audio_drip_wav`: one short cave drip/plip (~0.12–0.20 s, mono 22.05 or 48 kHz, 16-bit
    PCM; small embedded array).
  - `audio_drone_wav`: low loopable cave wind/rumble (~2–4 s, mono, 16-bit; ~88–176 KB) —
    used as a looping stream or looping `Sound` fallback.
- **Init/close (`audioInit` `4517`, `audioClose` `4567`):**
  - load `sDrip = LoadSoundFromWave(LoadWaveFromMemory(".wav", audio_drip_wav, ...))`;
  - drone: `Music ambDrone = LoadMusicStreamFromMemory(".wav", audio_drone_wav, ...)`
    with `.looping = 1` (same pattern as `bgm` `4549–4551`); if a second Music stream is
    unsupported on PSP/Vita (T0 check), fall back to retriggering a loopable `Sound` every
    ~N seconds from a logic timer, or park the drone and keep drips;
  - add a second log line `CAVE ambient audio drip=%d drone=%d` (keep the existing
    `CAVE audio ...` line unchanged for parity);
  - unload both in `audioClose`, zero the globals.
- **Volume/gating (`applyAudioSettings` `2844`):** `sDrip` and drone volumes follow
  `sfxEnabled` (existing SOUND FX toggle; default OFF = silent, preserving the sound-off
  default and the OPTIONS/menu layout). Start/pause drone like `bgm`; `UpdateMusicStream(ambDrone)`
  in the loop next to `bgm` (`6412`) when `ambDroneOk && sfxEnabled`; pause/resume in
  `playos_audio_set_active` (`5954`) for background/suspend.
- **Drip triggers:** latch at logic rate in `updateGame` (`2982`) so 120 Hz interpolation
  does not double-play: per drip compute integer cycle
  `cyc = (int)floorf((t + d->phase)/d->period)` (use the same logic `t` as drawing), store
  `lastDripCycle[DRIP_MAX]` static; on change, if `sfxEnabled && dripOk` and the drip is
  near the view (`|d->x - camTX| < halfW + 16`), play `sDrip` with variation
  (`SetSoundPitch(sDrip, 0.82f + 0.32f*hf(i, 77u))`, `SetSoundVolume(sDrip, 0.28f +
  0.22f*hf(i, 91u))`), and cap to one drip sound per logic tick. Reset `lastDripCycle` in
  `startNewRun`.
- **Determinism/tests:** drip timings come from level seed/phase; audio output is not
  logged per event; the new init log line is identical across targets when audio devices
  initialise (desktop headless may log unavailable — record). No gameplay state changes.
- **Optional (parked):** dedicated `AMBIENT ON/OFF` OPTIONS row (would shift TITLE_TEST opt
  indices), positional panning (`SetSoundPan` if supported), torch crackle proximity loops.

## 5. Per-target constraints and budgets

| Target | Depth pass 3 behaviour | Budget / constraint |
|---|---|---|
| PSP-1000 222 MHz + Street | all features ON initially; fallbacks per gate | VRAM: ambient map 64×64 RGBA4444 8 KiB + backwall 64×128 5551 16 KiB = +24 KiB (plus sprint-008 FG 32 KiB if landed → total ~56 KiB of the 89,600 B headroom; verify `requested/free/largest`, `failures=0 evictions=0`). Fill: one full-screen alpha overlay (ambient map, like vignette which held 59.9 fps in sprint-005) + room-wall quads; measure `STATS`/`SPLIT`; gate off ambient map/backwall or restrict walls if over 60 fps. Audio: embedded WAVs in RAM (PSP audio pool 1024 KiB), drips via `Sound`, drone stream may need fallback; hardware currently `blocked` → record. |
| PS Vita (direct + `CAVE_POST`) | all features | cdram: +24 KiB textures; drone stream memory small; SGX fill for ambient overlay + room walls + puddle glints; 60 fps / `STATS`; toolchain currently `blocked` → record. |
| ROG Ally / PlayOS | all features, 60 Hz default + 120 Hz opt-in | 60/120 fps (`PRESENT fps=120 logic=60 dropped=0`), CPU/RSS within budgets; ambient overlay + walls visible under `CAVE_POST`; audio logs `drip=1 drone=1`, lifecycle pause/resume; audible/screenshot evidence with user consent. |
| All | tests/logs/parity | `CAVE_TEST`/`TITLE_TEST` logs unchanged (seed/positions/score/`l0`/`DONE`; only the added ambient init line is new and kept after the existing audio line); fixed-seed levels byte-identical; 0 warnings; PSP preprocessed 0 PlayOS tokens; no `frnd()` in new passes. |

## 6. Tasks (order T0 → T1 → T2 → T3 → T4 → T5 → T6 → T7 → T8)

| Task | Scope / anchors | Done when |
|---|---|---|
| T0 | Baseline on the post-008/009 tree: re-grep §3 anchors (atlas generators, room graph arrays, light2d API, audio paths), archive CAVE_TEST/TITLE_TEST logs, screenshots, VRAM/perf; verify second Music stream/embedded WAV behavior on PSP/Vita/PlayOS | baselines archived; anchors + audio stream path confirmed |
| T1 | **Atlas/sprite AO**: darken rock edge/fill bottom/right, platform underside, optional sprite bottoms in atlas generators; `CAVE_ATLAS_AO` | AO visible in atlas/gameplay captures; zero runtime cost; all builds 0 warnings |
| T2 | **Ambient depth + AO map**: room BFS depth (no `frnd()`), 64×64 RGBA4444 `ambientMapTex`, tile AO, draw before `rlpspBeginLight2D` in screen space; `CAVE_AMBIENT_MAP`; log line | deeper rooms read darker/cooler, tile edges AO, torch/hero lights still pool; `l0`/logs unchanged; VRAM 8 KiB; 0 warnings |
| T3 | **Room back-walls + openings**: `backwallTex` 64×128, draw visible room interiors at top of `drawWorld` before tile loop with internal parallax, deterministic openings; `CAVE_BACKWALL` | rooms read as interiors, corridors keep backdrop, tiles/pickups in front; fill measured; fallback documented |
| T4 | **Water puddles**: deterministic puddle post-pass (no `frnd()`), floor water strip/shimmer, torch glints via `glowTex`, drip ripple extension, optional hero reflection probe; `CAVE_WATER` | puddles visible on floors, ripples on drip landings, no collision/log changes; 0 warnings |
| T5 | **Ambient audio**: add `audio_drip_wav`/`audio_drone_wav` to `audio_data.h`, load/unload in `audioInit`/`audioClose`, volumes in `applyAudioSettings`, drone update/pause/resume, drip cycle latch in `updateGame`, init log line; `CAVE_AMBIENT_AUDIO` | `CAVE ambient audio drip=1 drone=1` (or fallback recorded); sound-off default silent; no double-trigger at 120 Hz; clean shutdown |
| T6 | **Options/plumbing**: gates in root `CMakeLists.txt`, `Makefile`, `vita/CMakeLists.txt`; `#if` guards; build arms each gate OFF | every gate OFF restores previous visuals/audio; all arms 0 warnings |
| T7 | **Verification/parity**: desktop + Ally `CAVE_TEST` 600f/`TITLE_TEST` 150f logs identical (fixed-seed levels same; `l0` same); screenshots (Ally 60/120, desktop); PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings + 0 PlayOS tokens + GE/VRAM measurement or `blocked`; Vita build or `blocked`; audio logs + manual audible check on Ally (ask before launching) | parity/regression verified; evidence archived; fallbacks documented |
| T8 | **Docs & evidence**: memory-map (AO, ambient map, back-wall/water, ambient audio, anchors, VRAM/fill), index signals/routing, sprint status/result; archive screenshots/probes/logs; `mkdocs build --strict` | docs match code; strict docs build passes |

## 7. Verification commands

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"; export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk

# PlayOS arms
"$PLAYOS_SDK/bin/playos" build . --profile device --variant es3 --build-dir build-playos-device
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth3-desk
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-120 -DCAVE_PLAYOS_REFRESH=120
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-noao -DCAVE_ATLAS_AO=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-noamb -DCAVE_AMBIENT_MAP=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-nowall -DCAVE_BACKWALL=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-nowater -DCAVE_WATER=OFF
"$PLAYOS_SDK/scripts/build-device.sh" . /tmp/jc-depth3-noaudio -DCAVE_AMBIENT_AUDIO=OFF
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth3-test -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-desktop.sh" . /tmp/jc-depth3-ttest -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_FIXED_SEED=0x5EED1234u

# desktop parity + screenshots (Xvfb 1920x1080; window 480x272 at 720,404)
Xvfb :83 -screen 0 1920x1080x24 &
DISPLAY=:83 /tmp/jc-depth3-test/bin/game > /tmp/jc-depth3-test.log 2>&1
DISPLAY=:83 /tmp/jc-depth3-ttest/bin/game > /tmp/jc-depth3-ttest.log 2>&1
grep -E "CAVE complete|CAVE TEST frame=599|STATS|DONE|CAVE ambient" /tmp/jc-depth3-test.log
grep -E "TITLE TEST|DONE" /tmp/jc-depth3-ttest.log | tail -6

# PSP guard + preprocess token check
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
consent. Vita/PSP hardware measurements are `blocked` while the toolchain/hardware is
unavailable.

## 8. Risks and traps

- **RNG determinism**: new post-passes (room BFS, puddles, openings) must never call `frnd()`
  or reorder existing RNG consumption; fixed-seed `CAVE_TEST` levels and logs must be
  byte-identical. Use tile/room hashes and BFS only.
- **`l0` light log parity**: do not scale light radius/color for room depth — `CAVE_TEST`
  logs `l0=154/133,55` from the first torch debug (`buildFrameLights`); ambient darkening
  must come from the overlay, not from modifying lights.
- **Ambient overlay ordering**: draw before `rlpspBeginLight2D` (screen-space context) so the
  lightmap multiplies over it and additive glow stays on top; on PlayOS/Vita it must be inside
  the screen camera, on PSP native logical coordinates; do not affect title lighting.
- **PSP fill/VRAM**: one full-screen alpha overlay + room-wall quads are the expensive parts;
  the 89,600 B VRAM headroom is already reduced by sprint-008's 32 KiB foreground texture
  (ambient 8 KiB + backwall 16 KiB ≈ 24 KiB more; verify `failures=0 evictions=0`); gate
  `CAVE_AMBIENT_MAP`/`CAVE_BACKWALL` off or restrict walls to deep rooms if the 60 fps GE gate
  fails; record measured numbers or `blocked`.
- **Back-wall panels**: draw only room rects intersecting the view, before tiles; rock tiles
  cover solid cells; check openings never hide pickups/doors and never overlap room exits
  incorrectly; title has no walls (drawWorld is gameplay/`CAVE_TEST` only).
- **Water**: visual-only on existing solid floor tiles; no tile/collision changes; puddle
  lookup for drips must match `landY` tolerances; no `frnd()`; do not draw puddles over
  ladders/ropes/pots (check tile type at generation).
- **Audio lifecycle/determinism**: drip sounds must be latched at the logic tick (not per
  render frame) so 120 Hz interpolation cannot double-play; respect `sfxEnabled=0` default
  (silent until OPTIONS → SOUND FX ON); pause/resume drone with `bgm` on PlayOS
  BACKGROUND/SUSPEND; unload both in `audioClose`; PSP libmeaudio/v2d may not support a
  second Music stream — verify at T0 and use the Sound-retrigger fallback or park the drone;
  keep existing `CAVE audio ...` log line unchanged (add a separate ambient line).
- **Title parity**: title screen visuals/logs unchanged; no ambient audio on title unless
  explicitly accepted (drone/drips are gameplay only).
- **Tests/parity**: CAVE_TEST/TITLE_TEST scripts untouched; logs identical apart from the new
  ambient init line; verify every gate-off arm restores previous visuals/audio.
- **Hardware state**: PSP hardware unavailable (`client: none`), Vita toolchain
  permission-denied — record `blocked`; ask before launching on the ROG Ally.

## 9. Acceptance criteria

- [ ] T0 baseline, anchors, audio stream path confirmed.
- [ ] T1 baked atlas/sprite AO visible; zero runtime cost; 0 warnings.
- [ ] T2 room-depth ambient + tile-AO overlay works, lights still pool, logs/`l0` unchanged,
      8 KiB VRAM; fallback numbers if PSP over budget.
- [ ] T3 room back-wall panels + deterministic openings drawn behind tiles; corridors keep
      backdrop; fill measured; fallback documented.
- [ ] T4 puddles with shimmer, torch glints, drip ripples; visual-only; no log changes.
- [ ] T5 ambient drip SFX + drone load/update/pause/unload; silent with SOUND FX OFF;
      `CAVE ambient audio ...` log; no 120 Hz double-trigger.
- [ ] T6 gates build 0 warnings; OFF arms restore previous behaviour.
- [ ] T7 parity logs identical (CAVE_TEST/TITLE_TEST, fixed-seed levels, `l0`); Ally 60/120
      budgets; PSP build-only 0 warnings/0 PlayOS tokens + measurement or `blocked`; Vita build
      or `blocked`; evidence archived.
- [ ] T8 docs + evidence updated; `mkdocs build --strict` passes.

## 10. Parked / out of scope

- Real dynamic light occlusion / shadow maps / per-pixel shadow wedges (no depth/stencil
  budget on PSP; PlayOS-only would be a separate post-shader experiment).
- Water physics/collision, swimming, moving water tiles; true reflections (only glints/ripples
  and an optional 2–4 px hero strip probe).
- Dedicated `AMBIENT ON/OFF` OPTIONS row (tied to SOUND FX here; adding a row shifts
  TITLE_TEST opt indices), positional audio panning, torch crackle proximity loops.
- Title-screen interior back-walls or ambient audio; `CAVE_POST` shader additions (sprint 009).
- Room layout/template changes or new gameplay in interiors.

## 11. Readiness notes (2026-12-27)

- Anchors verified on the 6510-line tree (`main.c` sha256 `50fb3970…`): `TILE`/room defines
  `246–255`, tile enum `263`, `tiles` `1884`, `buildAtlas` `1696`, `buildEdges` `2021` (room
  graph call `2153`), `caveGenerate` `2125`, `drawWorld` `3938` (decor 4009, torches 4043,
  drips 4153, entities 4183–4292), `buildFrameLights` `4355`, `drawLighting` `4409` (ambient
  4413), `rlpsp_light2d_playos.c` `28/103`, `vita/rlpsp_light2d_vita.c` `27/81/96/119`,
  `drawPlayosVignette` `4869`, `drawPlayosDust` `4883`, `drawHud` `4580`, `renderScene` `6009`
  (arms 6013–6087); `drips` `1913` (DRIP_MAX 286, generation ~2581, draw 4153);
  `audio_data.h` spring `15`, coin `1582`, XM `2491`; `audioInit` `4517`, `audioClose` `4567`,
  `applyAudioSettings` `2844`, `genThunderSound` `4457`, `sJump/sCoin/sThunder/bgm` `1936–1939`,
  `updateGame` `2982`, `startNewRun` `2955`, loop music update `6412`, `audioClose` call
  `6499`, `playos_audio_set_active` `5954`; `updateTitle` `4970`, `GS_OPTIONS` `5054–5075`,
  draw options `5809–5825`; `testInput` `5879`, `titleTestInput` `5912`.
- Prerequisite: sprint 008 (and ideally 009) should land first so foreground/lighting layers
  are stable; this sprint's anchors on `drawWorld`/`drawLighting` need a re-grep at T0.
- Decisions: ambient is a low-res overlay drawn before the lightmap (no light2d library
  changes, no light scaling → `l0` parity); puddles are visual-only on existing floor tiles;
  ambient audio is tied to the existing SOUND FX toggle (no OPTIONS row change) and latched at
  logic rate; all features gate-able for PSP/Vita budgets.
- Verification rule: ask the user before launching the game on the ROG Ally; record
  PSP/Vita hardware measurements as `blocked` when unavailable.
