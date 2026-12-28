# Design & architecture memory map

Line anchors in §1–§3 are from commit `a1728af23` (`main.c` = 4712 lines, the pre-Vita-port
baseline). The current working tree adds the PS Vita port guards, the hero-sprite art
redesign/sound-off default and the PlayOS (ROG Ally) port guards (§4.9–§4.11), so `main.c` is
**5478 lines** and every anchor shifts; §4.3 carries Vita anchors and §4.10 PlayOS anchors for
the current tree. **Always re-check with `grep -n "<symbol>" main.c` before editing.**

- **Build systems and the single-source PSP / PS Vita / PlayOS contract: §4** (one `main.c` →
  PSP `Makefile`, `vita/` CMake → v2d, root `CMakeLists.txt` → PlayOS SDK; guard maps, shims,
  options, verification, evidence; PlayOS in §4.9–§4.11).

## 0. One-paragraph mental model

`main.c` is a single-file, procedural 2D platformer for PSP. At boot it generates an RGBA atlas
(all art), three parallax textures and a rock title texture purely from code, then runs a fixed
timestep (1/60 s) loop: read input (D-pad + analog nub) → `updateGame` or `updateTitle` → stream
music → `BeginDrawing` → title screen (`drawTitleScreen`) or gameplay
(`drawBackdrop`, `drawWorld`, `drawLighting`, `drawHud`) → `EndDrawing`. Gameplay is a 4×4-room
cave (tile grid 40×32, tile = 12 logical px) generated from 8 ASCII room templates via a Kruskal
spanning tree; the player runs with acceleration, jumps, climbs ropes/ladders, shoots pots and
collects every chick to advance to a new cave. Camera is a smooth dead-zone `Camera2D` at
`zoom 2.25` (visible ~213×121 logical px = 17.8×10.1 tiles). Lighting is a 240×136 lightmap
multiplied over the scene plus additive radial glow. The same `main.c` also builds for PS Vita
through `CAVE_VITA` guards and `vita/` shims (§4).

## 1. Source file map (reading order for agents)

| Lines | Area | Key symbols |
|---|---|---|
| 1–149 | Header comment, features, controls, build switches | — |
| 150–207 | Compile-time config & constants | `FRAMES`, `VSYNC`, `VW 240`, `VH 136`, `S 2`, `ZOOM 2.25`, `TILE 12`, physics consts, `ATLW/ATLH 256` |
| 208–232 | Small math helpers | `clampf`, `hash32`, `hf`, `mixc` |
| 236–292 | Atlas pixel helpers | `atlasImg`, `apx`, `arect`, `aellipse`, `aOutline` |
| 295–568 | Procedural sprites | `genPlayerFrame` 295, `genIdleFrame` 413 |
| 559–830 | Cave-rock art | rock palettes 559, `rockCobble*` 570–604, `rockFillGen` 605, `rockEdgeGen` 654 |
| 831–1131 | Tile/sprites atlas pass | `genTiles` 831 (`rcPlat/rcRope/rcPot/rcLadder/rcWallTorch/rcLamp/rcCamp`) |
| 1132–1528 | Decor atlas pass | `aleaf` 1132, `genDecor` 1144 (vines, plants, moss, skeletons, chests, chicks, potion, campfires) |
| 1529–1592 | Atlas build + source rects | `buildAtlas` 1529, `rcRockFill` 1570, `rcRockEdge` 1572, `rc*` 1578–1592 |
| 1598–1698 | Room templates + validation | 8 ASCII templates `T0..T7`, `validateTemplates` 1685 |
| 1700–1770 | World state structs & enums | `Edge`, `Torch`/light enum 1701, `Deco` 1703, `Drip`, `Pickup`, `Bullet`, `Fx`, `CaveInput` 1709, `GS_*` 1761 |
| 1771–1948 | RNG, tile access, entities, level helpers | `rnd32` 1771, `tileAt` 1784, `spawnChick` 1798, `spawnPotion*` 1807, `applyTemplate` 1825, `buildEdges` 1845, `breakPot` 1868, `addDeco` 1903, `addLight` 1913 |
| 1949–2426 | Level generation | `caveGenerate` 1949 |
| 2427–2439 | Next cave | `nextLevel` 2427 |
| 2440–2557 | Physics & climb | `moveX` 2440, `moveY` 2461, `findRopeOverlap` 2512, `spawnBullet` 2541 |
| 2566–2667 | Bullets, pots, pickups, fx | `updateBullets` 2566, `breakPotsTouchingPlayer` 2597, `collectPickups` 2608, `updateFx` 2654 |
| 2668–2726 | Settings, save/load, new run | `applyAudioSettings` 2668, `loadHighScore` 2675, `saveHighScore` 2695, `startNewRun` 2712 |
| 2729–2950 | Gameplay update | `updateGame` 2729 |
| 2951–3023 | Camera state + update | `camTX/camTY`, `camTargetL/T`, `camSmoothL/T`, `updateCamera` 2979 |
| 3024–3291 | Camera2D, parallax masks/bake | `makeCaveCam` 3024, `bg*` 3053–3259, `buildBackdropTextures` 3260 |
| 3292–3342 | Backdrop drawing | `drawBackdropGradient` 3292, `drawBackdropLayers` 3299, `drawBackdrop` 3337 |
| 3343–3669 | World rendering | `drawWorld` 3343 (tiles, decorations, pickups, player, bullets, fx) |
| 3676–3790 | Lighting | `buildGlowTexture` 3676, `buildFrameLights` 3700, `drawLighting` 3754 |
| 3791–3910 | Audio + HUD | `audioInit` 3791, `audioClose` 3828, `hudInit` 3840, `drawHud` 3854 |
| 3913–4155 | Title layout & menu update | `titleGlyph` 3913, `buildTitleTexture` 3943, `updateTitle` 4041, `titleLetter*` 4094–4155 |
| 4156–4487 | Title drawing | `drawTitleScreen` 4156 |
| 4488–4569 | Input + test scripts | `readInput` 4489, `testInput` 4512, `testForceCollectAll` 4532, `titleTestInput` 4545 |
| 4570–4712 | Entry point & loop | `main` 4570 (init, frame loop, stats, teardown) |

Supporting files: `psp_counters.c`/`psp_counters.h` wrap
`sceGuDrawArray`/`eglSwapBuffers` (via `--wrap`, see `Makefile`) to measure work /
swap time; `audio_data.h` embeds `audio_jump_wav`, `audio_coin_wav` and
`audio_creepy_cavern_xm` (180,963 B). On PS Vita the same file is built with `CAVE_VITA`
guards plus shims under `vita/` (`vita_compat`, `rlpsp_light2d_vita`, `psp_counters_vita`,
embedded OGG); see §4.

## 2. Runtime architecture

### 2.1 Frame loop (`main` 4570, loop 4618)

```
dt = 1/60 fixed; t = frame/60
[CAVE_TEST]   in = testInput(frame); if frame==340 testForceCollectAll();
              updateGame(dt,&in); if(!camInit) updateCamera(dt);
[else]        in = readInput() or titleTestInput(frame)   (TITLE_TEST)
              if GS_PLAY: updateGame(dt,&in) else updateTitle(dt,&in,t)
              if GS_PLAY && !camInit: updateCamera(dt)    (level-transition init)
if musicOk && musicEnabled: UpdateMusicStream(bgm)
BeginDrawing(); ClearBackground((5,7,12));
  GS_PLAY:  drawBackdrop(); drawWorld(t); drawLighting(t); drawHud(t, frame);
  else:     drawTitleScreen(t, frame);
EndDrawing();
[CAVE_TEST] log CAVE TEST every 60f; [FRAMES<=0] log FRAME n fps every 60f; scePowerTick
```

Exit runs `PspCountersDump`, unloads textures, `saveHighScore` (non-test), `audioClose`, logs
`STATS`/`SPLIT`/`DONE`, then parks in a `sceKernelDelayThread` loop.

### 2.2 Game state machine

`enum { GS_TITLE=0, GS_HIGHSCORE, GS_CREDITS, GS_OPTIONS, GS_PLAY }` (line 1761).
`updateTitle` 4041 handles menus with edge-detected D-pad up/down/left/right (static prev flags):

- **GS_TITLE**: 4 items `menuSel` 0 START GAME, 1 OPTIONS, 2 CREDITS, 3 HIGH SCORE; confirm =
  `jumpPressed || nextPressed`; Start Game calls `startNewRun` (2712) → `GS_PLAY`.
- **GS_OPTIONS**: 3 rows `optSel` 0 music, 1 sound FX, 2 back; toggles `musicEnabled`, `sfxEnabled`
  and re-applies via `applyAudioSettings` (2668).
- **GS_CREDITS**: `creditsScroll += dt`; confirm/back returns to `GS_TITLE`; text scrolls at 16 px/s.
  The title backdrop stays behind the credits text, and the rock floor ledge, campfire (+light/
  glow/embers), top-left ceiling ledge + hanging oil lamp and idle explorer hero remain visible.
- **GS_HIGHSCORE**: shows best score / best cave; confirm/back returns.
- **GS_PLAY**: `updateGame`; level complete overlay → X/START or 4 s → `nextLevel`.

`updateTitle` ignores analog nub; menus are D-pad only. Input mapping is in `readInput` 4489.

### 2.3 Player physics (`updateGame` 2729, `moveX` 2440, `moveY` 2461)

Constants (185–195): `PHW 4.0` half-width, `PH 14.0` height, `RUN_SPEED 90` px/s,
`RUN_ACCEL 600`, `RUN_DECEL 900` (also when reversing), `STICK_DEADZONE 0.30`,
`ROPE_SPEED 60`, `ROPE_DOWN_SPEED 1.25`, `GRAV 620`, `JUMP_V 255`, `MAX_FALL 360`.
Jump-cut: on release above −120 px/s clamps to −120. One-way platforms (`T_PLAT`) land only from
above; `T_ROCK` blocks X and Y. Feet-centred 8×14 box.

- Rope/ladder (`T_ROPE`/`T_LADDER`): `findRopeOverlap` checks box overlap, snaps `plX` to column
  centre; up 60 px/s, down 75 px/s (`ROPE_DOWN_SPEED`); climb animation driven by distance
  climbed (`ropeAnim`) and only toggles while actually moving (`ropeClimb`). Jump off applies
  0.9× jump + 12-frame re-grab lock; horizontal input detaches (10-frame lock). Ladder top ending
  under a `T_PLAT` dismounts onto the platform; pressing down while standing above a ladder
  grabs it. Holding down at rope bottom steps off.
- Pistol: `shootCooldown 0.22 s`, `BULLET_MAX 8`, speed 230 px/s, life 0.75 s; dies on rock,
  breaks pots.
- Pickups: box overlap via `collectPickups` (2610); potion +50, chick +100, cave clear +250
  (score totals visible in HUD/logs).
- Dust: running spawns a dust puff every 10 logical px while grounded and `|plVx| > 1`;
  landing with impact > 70 px/s spawns 3–6 particles. Idle breathing uses `animT` 3.2 s cycle.

### 2.4 Camera (`updateCamera` 2979, `makeCaveCam` 3024)

- `ZOOM 2.25` (line 166). Visible logical px: `viewW = 480/ZOOM = 213.33`,
  `viewH = 272/ZOOM = 120.89` (= 17.78 × 10.07 tiles of 12 px).
- Dead-zone margins as **fractions of the view**: `CAM_MARGIN_L/R/T/B_FRAC = 0.344/0.550/0.176/0.838`
  (horizontal 34.4–55 %, vertical 17.6–83.8 %; vertical window ≈80 px > 52 px jump height).
- `camTargetL/T` is the window target (pushed when player exits window, clamped to level
  480×384 minus view). `camSmoothL/T` eases exponentially (`1-exp(-12*dt)` X, `1-exp(-16*dt)` Y,
  snap when < 0.02 px). Display is clamped so the player stays inside the view (slack 8 px
  horizontal, 6 px bottom / 20 px top), clamped to level, then **snapped to whole screen pixels**
  (`floor(camSmooth*ZOOM+0.5)/ZOOM`) into `camTX/camTY`.

### 2.5 Level generation (`caveGenerate` 1949)

- Grid: 40×32 tiles (480×384 logical px), 16 rooms (4×4 of 10×8 tiles). `tiles[r][c]` holds
  `T_EMPTY=0, T_ROCK=1, T_PLAT=2, T_ROPE=3, T_POT=4, T_LADDER=5`; `usedCells` reserves occupied
  cells. `tileAt` treats out-of-bounds as rock.
- Edges: `EDGE_N 24` grid edges between 16 rooms; `buildEdges` 1845 runs a randomized Kruskal
  spanning tree (15 edges) and adds ~22 % of remaining edges as loops; exit bits `EX_L/R/U/D`
  (1/2/4/8) are stored per room.
- Templates `T0..T7` (lines 1598–1684): `#` rock, `.` empty, `=` one-way platform, `R` rope,
  `P` pot, `H` ladder. Start room uses T0 (`#===..R==#`, ladder `H` col 2 rows 4–5, rope col 6
  rows 3–5, pot col 7 row 5, spawn col 1 row 5) and always exits right.
- Doorways: horizontal exits carve 2-tile-high openings at rows 4–5; vertical exits carve a
  2-wide shaft (cols 4–5) with a continuous rope spanning the room boundary. Ladders can end in
  the middle of a platform (T0/T1/T5/T7).
- Reachability: BFS over rooms asserts all 16 connected (`conn=16` in `CAVE level=...` log).
- Population: start room fixed chick/potion/tutorial pot; other rooms 1 + 50 % chance second
  chick, 50 % extra pot, template pots, 3–5 free potions on unused supported floor cells; pot
  break checks `hash32(levelSeed, col, row) % 100 < 70` for potion drop (`breakPot` 1868).
- Lighting/decor placement: wall torches adjacent to rock walls, oil lamps under rock ceilings,
  campfires on free supported floor cells (55 % per room, fixed one in start room), vines under
  rock, floor plants, moss, skeletons, chests, drips. All reserve `usedCells` so pickups do not
  overlap decoration.
- Next level: `nextLevel` 2427 seeds `hash32(prevSeed ^ levelNo ...)`; HUD shows CAVE number,
  CHICKS, POTIONS, SCORE, FPS.

### 2.6 Rendering (`drawWorld` 3343, `drawLighting` 3754, `drawTitleScreen` 4156)

World draw order inside `BeginMode2D(makeCaveCam())`:
1. Visible tile loop (`c0..c1`, `r0..r1` from camera ± TILE). Rock cells: compute 4-bit exposure
   mask (N=1,E=2,S=4,W=8); **mask != 0** → `rcRockEdge(mask, (n>>8)%3)` drawn as a 16×16 logical
   quad at `(x-2, y-2)` (24×24 art with 2-px transparent pad → cobbles protrude/notch), tint
   `236+(n&15)`; **mask == 0** → `rcRockFill[(n>>8)&3]` at 12×12. No fill under edge tiles.
   `T_PLAT`, `T_ROPE`, `T_LADDER`, `T_POT` draw their 12×12 atlas sprites.
2. Decorations (`decos[]`): vines, plants, skeletons, chests (culled to view).
3. Pickups: chicks, potions (with bob), then potion-glass glint etc. (see code).
4. Lights/torches/lamps/campfires (sprites, chain, flame/smoke particles, embers).
5. Player sprite, bullets, fx particles, drips, level intro label.
6. `drawLighting` runs outside `BeginMode2D`: `rlpspLoadLight2DTarget(downscale=2)` →
   `rlpspBeginLight2D(ambient=(78,84,108))`, `buildFrameLights` maps world light positions to
   screen coords (`(lx-camTX)*ZOOM + 240`), radius `th->radius*flick*(ZOOM/3)`, draws via
   `rlpspDrawLight2D`, then additive `glowTex` (64×64 bilinear) twice per light (0.40 r, 0.74 r).
7. `drawHud` (screen-space): horizontal transparent status bar top-left (`CAVE`, `CHICKS`,
   `POTIONS`, `SCORE`, `FPS` drawn left-to-right with `MeasureText` spacing, no plate/outline;
   guarded by `hudBarEnabled`, OPTIONS → HUD BAR ON/OFF, default ON; the old `hudInit` cached
   title/subtitle labels were removed), intro label, completion overlay.

Backdrop (`drawBackdrop` 3337): gradient + three 256×128 5551 textures (`bgLayer[3]`) drawn at
512×272 (horizontal wrap 3 copies, `bgSY = 272/128 = 2.125`, anchored y=0 so the full screen is
covered). Parallax factors `{0.10, 0.28, 0.55}` (far+mid, cave frame, foreground strips). Gameplay
drift 0 (moves only with camera); title drift `{2,4,7}` px/s compensated by `tkz=3/ZOOM` so it
matches the old ZOOM-3 speed. Foreground layer draws only source rows 0–19 and 110–127 (two
strips).

Title (`drawTitleScreen` 4156) is screen-space: gradient → 140 rain streaks → backdrop layers →
lightning bolt → rock logo (256×64 5551 texture, two lines "CREEPY CAVERN" / "CRAWL", per-letter
hash tilt/offset, rounded pebble stones, anchored decorations) → trembling torch + glow/embers →
lightmap (same 240×136 target, ambient + fill + torch + campfire) → additive glow (torch +
campfire) → torch/campfire embers → hero (`drawTitleHero`, mirrored idle frames at atlas y=98,
drawn 3× = 54×72; lantern-and-shovel explorer after /tmp/explorer.png) → menu glow/tremble
(no BEST label or bottom hint text, menu items left-aligned at x=24 column y=166..236). Logo
shifted down 16 px (line 0 top ~44, line 1 top ~108; decorations/torch follow) to leave room
for a top-left ceiling rock ledge (`drawTitleCeilingTiles`: 3 2×-scale rock edge tiles 48×48
px, cell top y=-24, masks S|W/S/S|E) carrying a swinging hanging oil lamp
(`drawTitleLamp`: anchor (48,12), `TITLE_LAMP_CHAIN` 22 px, angle
0.30 sin(2.6t+0.7) + 0.09 sin(5.6t+1.2), 30×30 `rcLamp` rotated with the chain, drawn crisp
after the lightmap over the title letters; fourth title light radius 175·flicker colour
(255,150·k,62·k) + additive glow). A rock floor ledge sits under the campfire and hero
(`drawTitleFloor`: five 2×-scale rock edge tiles at 48×48 px, 18-art cell = 36 px, top surface
y=252, left tile mask N|W = 9, rest mask N = 1; drawn before the lightmap so campfire light
warms it) with a campsite campfire on it (x 357..387, ground y 252, 30×30 two-frame `rcCamp`
sprite, 5 smoke puffs, 6 flame licks, 4 embers, warm trembling light radius 178·flicker +
additive glow; helpers `drawTitleCampfireScene` / `drawTitleCampfireEmbers`, constants
`TITLE_CF_GX/GY/PHASE`, `TITLE_FLOOR_Y`, `TITLE_LAMP_*`). During GS_CREDITS the logo, torch
and menu are skipped but the backdrop, floor ledge, campfire (scene + light/glow + embers),
top-left ceiling ledge + hanging oil lamp and hero stay under the scrolling credit text. Title camera is faked by
`camTX = (100+70 sin(0.10 t))*tkz`, `camTY = 65`.

### 2.7 Art generation & atlas memory map

`buildAtlas` 1529 creates a 256×256 RGBA image (`ATLW/ATLH 256`, blank), runs `genTiles`,
`genDecor`, player frames, idle hero frames, then `LoadTextureFromImage` + `TEXTURE_FILTER_POINT`.

| Atlas area (px) | Content |
|---|---|
| `(18..89, 18)` | 4 rock fill variants, 18×18 each (`rcRockFill`) |
| `(0..17, 18)` and rows y=0..17 | legacy rim slots, now blank/unused |
| `(90,18)` / `(108,18)` / `(126,18)` | platform / rope / pot (18×18) |
| `(144,162,180,198, 18)` | wall torch frames (left/right mount × 2 flame frames) |
| `(216,18)` | hanging oil-lamp body |
| `x=f*20, y=36` (+ mirrored `x=(6+f)*20`) | gameplay hero frames 0–5 (run 0–3 free-arm swing, jump 4 arms out, rope grip 5; no shovel; lantern on the pack), 20×26 slots, 18×24 content |
| `(180,62)`, `(200,62)`, `(220,62)` | gameplay-only hero slots: standing idle exhale / inhale (no shovel) and alternate hand-over-hand rope/ladder climb frame; mirrored at draw time via negative source width |
| `(0,62)/(18,62)` | vines; `(36/54/72,62)` grass/fern/mushroom; `(90/108,62)` moss 18×6 |
| `(126/144,62)` campfires; `(162,62)` ladder | 18×18 |
| `(90/108,68)` chests 18×15; `(0/24,80)` skeletons 24×15; `(48/60,80)` chicks 12×12; `(72,80)` potion 9×15 | sprites |
| `x=f*20, y=98` (+ mirrored `x=(6+f)*20`) | title hero idle postures 0–5, 20×26 |
| `y >= 128` | **45 rock edge tiles**, 24×24, 10 per row: `idx=(mask-1)*3+variant`, `x=(idx%10)*24`, `y=128+(idx/10)*24` |

Rock edge tiles (`rockEdgeGen` 654): exposure mask bits N=1,E=2,S=4,W=8; 3 variants per mask;
face cobbles (4 per exposed face, rx/ry 2–3), corner cobbles NW/NE/SW/SE, interior pebbles,
transparent pixels cut on the outer exposed row/col where no cobble covers it (notches), 1-px
outline `(20,22,34)` only on the air side. `genTiles` 831 fills the 4 interior variants with
`rockFillGen` 605 (dark slate 44–66 base + wrapped pebble ovals + specks).

### 2.8 VRAM / texture memory map

From PSP boot log (`VRAM [assets]`, T0 baseline 2026-12-27; ids in parentheses are the sprint-005
`POLISH=1` build where the vignette becomes id 8 and shifts the backdrop/font ids by one):

| Texture | Size / format | Bytes | Purpose |
|---|---|---|---|
| id 5 | 256×256 PSM3 (8888) | 262,144 | main atlas |
| id 3 | 240×136→256×256 PSM3 (8888) | 262,144 | 2D lightmap render target (downscale 2) |
| id 2, id 4 | 64×64 PSM3 (8888) | 16,384 ×2 | light2d falloff / glow (PSP keeps 64×64; 128×128 breaks 60 fps) |
| id 6 | 256×64 PSM1 (5551) | 32,768 | rock title logo |
| id 7 | 128×48→128×64 PSM3 (8888) | 32,768 | title/credits fog (PSP keeps 128×48; 256×64 drops title to 54 fps) |
| id 8 (POLISH=1 only) | 64×32 PSM3 (8888) | 8,192 | screen-edge vignette (64×32 POT; 64×36 would pad to 16,384) |
| id 9–11 (baseline 8–10) | 256×128 PSM1 (5551) | 65,536 ×3 | parallax backdrop layers |
| id 12 (baseline 11) | 128×128 PSM3 (8888) | 65,536 | raylib default font atlas |

Totals — **T0 baseline** (10 resident textures):
`reserved=1114112 requested=884740 used=1999360 free=97792 largest=56832 internal=508 allocs=16 frees=1 failures=0`
(0 evictions / 0 reloads / 0 allocation failures; `RESIDENCY [assets] shadow=622592`).
**With PSP polish (sprint-005, vignette + 36 dust motes, `POLISH=1` default)** (12 resident
textures): `requested=892932 used=2007552 free=89600 largest=56832 internal=508 allocs=17
frees=1 failures=0`, `shadow=630784`, 0 evictions/reloads/failures — the vignette costs **8,192 B
VRAM** and 8,192 B shadow. The older `requested=851972 free=130560` line predates the title fog
texture (32,768 B); do not use it for planning. Texture format is switched to
`PSP_TEXTURE_5551` around backdrop/title creation and restored to `PSP_TEXTURE_8888` afterward;
soft-alpha textures (glow/fog/vignette) are created while 8888 is active. Dominant RAM consumer
besides the executable is the audio pool (`AUDIO: libmeaudio pool=1024 KiB`).
PS Vita uses RGBA8 textures with v2d-generated mips instead of 5551: peak texture bytes
2,053,444 B and CDRAM 2,347,844 B / 33,554,432 B (9 textures incl. 1 MiB font page; see §4.6).
Sprint-008 adds `fgTex` (`CAVE_DEPTH_FG`): PSP 256×64 5551 = 32,768 B only in the
`CAVE_DEPTH_FG=1` arm (default PSP `CAVE_DEPTH_FG=0` → VRAM unchanged at `free=89600`; arm
`requested=925700 free=56832`, shadow 663,552 B, unmeasured); PS Vita RGBA8 512×128 + mips
349,520 B (cdram 7,476,316 default / 8,551,516 with `CAVE_POST=ON`).

### 2.9 Audio, save, input

- `audioInit` 3791: loads `audio_jump_wav` and `audio_coin_wav` (`LoadWaveFromMemory`) and
  `LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, sizeof(...))`; ME sequencer path
  logged as `AUDIO: music fmt=xm path=me_seq`. **Sound is off by default**
  (`musicEnabled = sfxEnabled = 0`): `audioInit` only calls `PlayMusicStream` when music is
  enabled, `applyAudioSettings` (2707) mutes SFX volumes and starts/stops the music stream
  (`PlayMusicStream`/`StopMusicStream`), all `PlaySound` calls are guarded by `sfxEnabled`,
  and the frame loop calls `UpdateMusicStream` only when `musicOk && musicEnabled`; `audioClose`
  3828. OPTIONS toggles MUSIC / SOUND FX ON (music restarts from the top). With sound off the
  ME log shows `backend=0 blocks=0 underruns=0`.
- Save: `loadHighScore` 2675 / `saveHighScore` 2695 use `intothecaves.sav` then
  `host0:/intothecaves.sav`; stores 2 ints (`highScore`, `highCave`); compiled out under
  `CAVE_TEST` (`TITLE_TEST` keeps saves enabled). Vita writes
  `v2d_user_dir()/intothecaves.sav` = `ux0:data/VJCV00001/intothecaves.sav` (§4.5).
- Input: `readInput` 4489 reads `GAMEPAD_BUTTON_LEFT_FACE_{LEFT,RIGHT,UP,DOWN}` (D-pad),
  `RIGHT_FACE_DOWN` (X jump, pressed/held), `RIGHT_FACE_LEFT` (Square shoot), `MIDDLE_RIGHT`
  (START) and `RIGHT_FACE_RIGHT`/`MIDDLE_LEFT` (Circle/Select back). Analog:
  `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)` → 0.30 deadzone, rescaled to ±1 (`analogX`).
  D-pad overrides analog in `updateGame`; `moveAxis` drives acceleration/face and rope detach.

## 3. Tests & verification

### 3.1 CAVE_TEST (`DEBUG_FLAGS="-DCAVE_TEST"`, `testInput` 4512, 600 frames)

| Frames | Input / event |
|---|---|
| 5–8 | shoot (breaks tutorial pot at col 7 row 5) |
| 20–70 | right (chick + potion + pot drop) |
| 75–84 | left back to rope column |
| 88–135 | up (attach + climb rope) |
| 140–151 | jump + right (off rope onto ledge) |
| 165–185 | right to wall on ledge |
| 195–198 | shoot (bullet dies on rock) |
| 210–227 | left (walk off ledge, fall) |
| 255–300 | up (re-attach + climb) |
| 305–308 | shoot left |
| 315 | jump off rope |
| 340 | `testForceCollectAll()` (programmatic) |
| 365 | jump (next cave) |
| 400–540 | right (walk through cave 2 doorway; camera pans) |

Expected: level 1 completes at score 450 (`chicks=all`), level 2 generated, final frame 599
`pos=(227.2,72.0)` (given unchanged physics), camera target 109.92 px, `STATS fps≈59.9x`,
meaudio `underruns=0 clips=0`. Physics/camera changes require retuning this script and the docs
that quote its positions.

### 3.2 TITLE_TEST (`DEBUG_FLAGS="-DTITLE_TEST"`, `titleTestInput` 4545)

Frames 10→130: DOWN to OPTIONS, confirm, DOWN to SOUND FX, toggle, BACK, CREDITS, back, HIGH
SCORE, back, DOWN to START GAME, confirm → `CAVE start run seed=...`, ends in `state=4`
(`GS_PLAY`). Logs `TITLE TEST frame=… state=… menu=… opt=… music=… sfx=… level=… score=…` every
10 frames. Defaults at boot are `music=0 sfx=0` (sound off); frame 40 flips SOUND FX to
`sfx=1`. 200-frame build expected ~60 fps.

### 3.3 Fixed-seed cross-device runs (both builds)

`#if defined(CAVE_FIXED_SEED)` replaces the time/address boot seed with
`(unsigned int)(CAVE_FIXED_SEED)` (works for PSP `DEBUG_FLAGS="-DCAVE_FIXED_SEED=0x5EED1234u"`
and Vita `-DCAVE_FIXED_SEED=0x5EED1234u`); `seed == 0` still becomes 1. Use the same seed to
diff `CAVE level=1 seed=…`, `CAVE TEST`, `CAVE complete`, `CAVE next level` and `TITLE TEST`
lines across PSP and Vita (gameplay/light state is shared simulation; time-derived stats
differ). PSP/Vita results in §4.6; the Vita runner commands are in §4.4.

### 3.4 Perf budget (measured, latest T0 baseline + sprint-005 final)

`SPLIT work` includes boot in frame 0 (`boot_ms = (STAT_avg − STATS_avg) × frames`); **boot-free
work** = `STATS avg_ms − swap`. T0 baseline (2026-12-27, 6022-line tree, `POLISH` absent / equals
`POLISH=0`) vs final `POLISH=1` (sprint-005: 64×32 vignette + 36 dust motes, glow/fog unchanged):

| Arm | PSP-1000 T0 | PSP-1000 final | PSP Street T0 | PSP Street final |
|---|---|---|---|---|
| title 600f | 16.694 ms / 59.90 fps, boot-free 5.729 | **16.681 / 59.95**, 6.037 | 16.684 / 59.94, 3.461 | **16.687 / 59.93**, 3.639 |
| CAVE_TEST 600f | 16.691 / 59.91, 3.988 | **16.698 / 59.89**, 4.578 | 16.677 / 59.96, 2.417 | **16.671 / 59.99**, 2.744 |
| TITLE_TEST 150f | 16.738 / 59.74, 4.834 | **16.675 / 59.97**, 5.391 | 16.634 / 60.12, 2.965 | **16.683 / 59.94**, 3.365 |
| LIGHTS=0 title 600f | 16.675 / 59.97, 4.961 | **16.678 / 59.96**, 4.915 | 16.670 / 59.99, 3.065 | **16.674 / 59.97**, 3.078 |

- Boot-free deltas ≤ +0.59 ms (budget +1.0 ms); total `avg_ms` within ±0.007 ms; fps 59.89–59.99
  on PSP-1000 and 59.93–59.99 on Street. Boot metric is noisy ±100 ms across identical repeats
  (PSP-1000 1817–2031 ms, Street 1155–1296 ms).
- Rejected on PSP-1000 GE-fill gate: 128×128 glow (55.42 fps CAVE_TEST / 52.40 title), 0.90r
  outer ring (59.17 / 53.74), 256×64 fog (title 54.01). Street held 60 fps with all three.
- VRAM final `requested=892932 free=89600 largest=56832 failures=0 evictions=0`, shadow
  630,784 B (`LIGHTS=0 POLISH=1` free 384,512 B).
- Play build (`FRAMES=0`): `FRAME 60..840 fps 60` on both lanes; ME audio `backend=0 blocks=0
  underruns=0 clips=0` with sound off by default.
- PRX (final): title 1,470,082 B (`94f85f2c…`), CAVE_TEST 1,395,890 B (`18d9a113…`),
  TITLE_TEST 1,468,114 B (`f1427de6…`), LIGHTS=0 1,441,618 B (`888828ab…`); `POLISH=0`
  title/cave/ttest PRXs bit-identical to T0.
- Sprint-008 depth pass 1: PSP build-only (hardware unavailable); the PSP default keeps
  `CAVE_DEPTH_FG=0` and `CAVE_DEPTH_MIST=0` (shadows/y-sort, hero light, tint on) until a
  PSP-1000 `CLOCK=0` measurement is recorded; full arms build with `CAVE_DEPTH_FG=1
  CAVE_DEPTH_MIST=1`.
- New features must not break 60 fps on PSP-1000; watch `STATS avg_ms`/`fps` (the GE sits at
  the vblank boundary), `SPLIT work` and VRAM `largest`. Full evidence:
  `docs/sprint-005-psp-visual-polish.md` §12 and `/home/psp/evidence/jungle-cave/sprint-005/`.


## 4. Build system — one source for PSP, PS Vita and PlayOS (ROG Ally)

### 4.1 Mental model

One checkout, one game source (`main.c` + `audio_data.h` + `psp_counters.{c,h}`), three build
systems in the sample directory (the PlayOS build keeps everything in the same directory — no
separate source base or project folder):

| Platform | Entry point | Toolchain / libraries | Output |
|---|---|---|---|
| PSP | `Makefile` (+ `../../Makefile.inc`, PSPSDK `build.mak`) | `PSPDEV=/home/psp/pspdev` (`psp-gcc`, raylib-psp `libraylib.a`) | `psp_2d_jungle_cave.prx` → `EBOOT.PBP` (480×272 native PSPGU) |
| PS Vita | `vita/CMakeLists.txt` (+ `vita/CMakePresets.json`) | `VITASDK=/home/psvita/vitasdk` + external v2d 2.2.0 checkout (`V2D_DIR`) | `build-vita/psp_2d_jungle_cave.vpk` (title `VJCV00001`, 960×544 SceGxm) |
| ROG Ally / PlayOS | `CMakeLists.txt` (sample root) + `manifest.json` | `PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk` (raylib 6.0.0 `PLATFORM_PLAYOS`, libplayos 0.7.0, musl cross toolchain) | `build-playos-device/bin/game` (musl) + `manifest.json`/`assets/icon.png` → `/data/games/com.playos.sample-jungle-cave/` (1920×1080 Wayland/EGL/GLES3) |

- **PSP build is untouched by the ports**: same `Makefile`, same flags; `PLATFORM_PSP` is defined
  by the shared CFLAGS and `CAVE_VITA`/`CAVE_PLAYOS` are never defined, so every `#if defined(CAVE_VITA)`
  and `#if defined(CAVE_PLAYOS)` block preprocesses out. Verified: `psp-gcc -E` output has 0
  `CAVE_VITA`/`vita_`/`v2d_`/`CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens; default + scripted
  builds compile with 0 warnings (default `EBOOT.PBP` was byte-stable `efa63504…` on the
  guard-only tree before the hero-sprite redesign).
- **Vita build** compiles the same `main.c` target-scoped with `CAVE_VITA=1`; all PSP-only
  symbols are satisfied by `vita/` shims (4.5), and v2d provides the raylib 6.2 2D surface,
  audio, input, render targets and stats (§4.4–§4.5).
- **PlayOS build** compiles the same `main.c` target-scoped with `CAVE_PLAYOS=1`; PSP-only
  symbols are satisfied by `playos_compat.*` and the PlayOS lightmap/counters shims at the sample
  root; raylib 6.0 `PLATFORM_PLAYOS` + libplayos provide the 2D surface, audio, controller,
  lifecycle and storage (§4.9–§4.11; sprint-002).
- **Single-source rule:** game logic, art generation, layout and draw coordinates stay in
  480×272 logical units; platform differences live only in guarded blocks, the `vita/` shims,
  the PlayOS root shims and the camera projections (§4.5, §4.10). New features go into the
  shared paths; if a platform needs different behaviour it is a small `#if defined(CAVE_VITA)` /
  `#if defined(CAVE_PLAYOS)` branch, never a forked `main.c`.

### 4.2 Directory and artifact map

| Path (relative to the sample dir) | Role | Built by |
|---|---|---|
| `main.c` | shared game (5391 lines in the current tree; `CAVE_VITA`/`CAVE_PLAYOS` guards + hero anim frames) | PSP `make`, Vita `cmake`, PlayOS `cmake` (root) |
| `CMakeLists.txt` | PlayOS SDK CMake project at the sample root (sources `main.c` + PlayOS shims; options `CAVE_*`, `PLAYOS_PROFILE`, `PLAYOS_RAYLIB_VARIANT`) | PlayOS device/desktop/emulator |
| `manifest.json` | PlayOS game manifest (`com.playos.sample-jungle-cave`, `bin/game`, `gles3`, `x86_64`, `api_version` 1) | staged by `playos deploy` or manual ustar |
| `assets/icon.png` | PlayOS library icon (copy of `vita/sce_sys/icon0.png`, 128×128); shell loads `<game>/assets/icon.png` | payload |
| `playos_compat.{h,c}` | PSP→PlayOS shims (`PSP_MODULE_INFO`, `PSP_TEXTURE_*`, `PSP_SetTextureFormat`/`SetVsync` no-ops, `PSP_TextCache*`), `cave_playos_screen_camera()`/`cave_playos_world_camera()`, `cave_playos_save_path()`, `cave_playos_log_startup()`, `cave_playos_set_pacing()`, signal/quit helper | PlayOS only |
| `rlpsp_light2d_playos.c` | PlayOS lightmap on a 240×136 `LoadRenderTexture` + 64×64 falloff + ADDITIVE/MULTIPLIED composite (RT flip, screen camera re-applied after `EndTextureMode`) | PlayOS only |
| `psp_counters_playos.c` | PlayOS `PspCountersReset/Dump/Swap*` stubs + `COUNT <tag> frames=N playos=1` | PlayOS only |
| `audio_data.h` | WAV byte arrays (both) + XM (PSP only) | shared header |
| `psp_counters.c` | PSP `--wrap` GL/GU/swap counters | PSP only (`OBJS`) |
| `psp_counters.h` | shared counter API; `<GL/gl.h>` guarded by `PLATFORM_PSP` (line 18) | both |
| `Makefile` | PSP build switches (`NATIVE`, `FRAMES`, `VSYNC`, `LIGHTS`, `LIGHT_DOWNSCALE`, `DEBUG_FLAGS`, …) | PSP |
| `vita/CMakeLists.txt` | Vita CMake project: v2d subdir, options, generated audio header, target, `v2d_add_vpk` | Vita |
| `vita/CMakePresets.json` | `cmake --preset vita` (Ninja, `$VITASDK` toolchain, `V2D_DIR=$env{V2D_DIR}`, `../build-vita`) | Vita |
| `vita/vita_compat.{h,c}` | PSP shims: vsync, texture format/constants, text-cache table, empty module macros, `vita_screen_camera()`, `vita_save_path()` | Vita |
| `vita/include/platforms/rlpsp_light2d.h` | shadow header with the same `PspLight2D*` API/struct fields as raylib-psp | Vita |
| `vita/rlpsp_light2d_vita.c` | lightmap on a v2d 240×136 RT + falloff + ADDITIVE/MULTIPLIED composite | Vita |
| `vita/psp_counters_vita.c` | same `PspCountersReset/Dump/Swap*` functions from v2d stats/audio/memory | Vita |
| `vita/audio/creepy_cavern_crawl.ogg` | 45.05 s 48 kHz stereo Vorbis, 1,047,281 B, sha256 `1266d026…` (same 8-ch/6-pattern/23-sample track as the PSP XM) | embedded at build via `v2d/tools/embed_blob.py` → `build-vita/generated/audio_data_vita.{c,h}` (`audio_creepy_cavern_ogg`, `_size`) |
| `vita/sce_sys/` | indexed `icon0.png`, livearea `bg.png`/`startup.png`/`template.xml` (+`pic0.png`) | packed by `v2d_add_vpk` |
| `vita/README.md` | build commands, options, controls, OGG provenance | docs |
| `build-vita*/` | CMake build trees (ignored by repo `.gitignore` `build-*/`): `build-vita` release interactive; `build-vita-capture` CAVE_TEST capture/soak; `build-vita-title` TITLE_TEST+shots; `build-vita-nolights` LIGHTS=0 | generated |
| `docs/` | `index.md`, `memory-map.md` (this file), `sprint-001-psvita-port.md` | docs |

### 4.3 Single-source guard map (`main.c` = 5391 lines, working tree 2026-12-26)

Every shared-file Vita branch is `#if defined(CAVE_VITA)` (or `#if !defined(CAVE_VITA)` around
PSP-only code). The table below keeps the original Vita-port baseline anchors; the current tree is 5478
lines (after the hero/title WIPs and the PlayOS port). Re-grep before editing; current PlayOS
anchors are in §4.10.
`psp_counters.h` line 18 is the only guard in a shared header.

| Concern | `main.c` anchor | PSP path (`CAVE_VITA` unset) | Vita path (`CAVE_VITA=1`) |
|---|---|---|---|
| Build note (comment) | 94–102 | — | Vita build command, 2× scaling note, title quit note |
| PSP-only headers | 141–144 | `<pspkernel.h>`, `<psppower.h>` | omitted |
| Vita-only headers | 156–159 | — | `"vita_compat.h"`, `"audio_data_vita.h"` |
| Module macros | ~161–162 | `PSP_MODULE_INFO`, `PSP_MAIN_THREAD_ATTR` | empty `extern int …` declarations from `vita_compat.h` |
| Save load | 2714 | `intothecaves.sav`, `host0:/intothecaves.sav` | `vita_save_path()` → `v2d_user_dir()/intothecaves.sav`, logs `CAVE highscore loaded score/cave/path` |
| Save store | 2751 | same two paths, 2 ints | `vita_save_path()` + logs `CAVE highscore saved …`; note `CAVE_TEST` skips both, `TITLE_TEST` saves |
| World camera `makeCaveCam` | 3094 | `offset=(240,136)`, `zoom=ZOOM` (2.25) | `offset=(480,272)`, `zoom=ZOOM*2` (4.5); exact 2× world projection; `updateCamera`/margins/snap/culling/light math stay logical |
| Music load | 3890 | `LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, sizeof)` | `LoadMusicStreamFromMemory(".ogg", audio_creepy_cavern_ogg, audio_creepy_cavern_ogg_size)` |
| Music log | 3901 | `CAVE audio … xmBytes=…` | `CAVE audio … bytes=1047281` (same WAV loads/logic shared) |
| Title quit | 4139 | unused | in `GS_TITLE`: `backPressed` (Circle/Select) → `CAVE quit requested` + `v2d_request_close()` |
| `main()` init | 4664 | — | `SetExitKey(KEY_NULL)`, `v2d_set_input_deadzone(0.0f)`, log `CAVE vita v2d=… build=…` |
| FPS cap | 4673 | `SetTargetFPS(0)` after `PSP_SetVsync(VSYNC)` | `SetTargetFPS(0)` compiled out (v2d treats 0 as uncapped; `PSP_SetVsync` shim sets vblank 1); `PSP_CLOCK_MHZ` block never defined on Vita |
| Boot seed | 4691–4697 | time/address seed | same, or `CAVE_FIXED_SEED` (works on both platforms when defined) |
| Loop condition | 4719–4723 | `for (; (FRAMES <= 0) \|\| (frame < FRAMES); frame++)` | same **&& `!WindowShouldClose()`** |
| Input poll | 4737 | — | `PollInputEvents()` before `readInput()` (becomes the frame's single poll; `BeginDrawing` skips its own) |
| Draw block (CAVE_TEST) | 4759 | plain calls | `BeginMode2D(vita_screen_camera()); drawBackdrop(); EndMode2D(); drawWorld(t); BeginMode2D(vita_screen_camera()); drawLighting(t); drawHud(…); EndMode2D();` |
| Draw block (gameplay / title) | 4777 / 4795 | plain calls / `drawTitleScreen` | same screen-camera wrapping around `drawBackdrop`+`drawLighting`+`drawHud`; title/credits branch wraps `drawTitleScreen` in `vita_screen_camera()` (zoom 2) |
| Screenshot hook | 4806–4840 | — | `#if defined(CAVE_VITA) && defined(CAVE_VITA_SHOTS)`: after `EndDrawing()` call `v2d_screenshot()` at pinned frames (CAVE_TEST 0/60/150/300/599/340/365; TITLE_TEST 5/25/85/115/131; play 30/120) |
| Power tick | 4842 | `scePowerTick` every 60 frames | compiled out |
| Atlas unload | 4866 | — | `UnloadTexture(atlas)` so v2d shutdown reports `textures: live=0` (PSP didn't unload it) |
| Shutdown | 4873–4883 | unloads/save/`audioClose`/`DONE`, then `while(1)` tick+delay | same cleanup then `CloseWindow()` + return (logs `shutdown: complete`, exits process) |
| Shared header | `psp_counters.h:18` | `#include <GL/gl.h>` | skipped (`PLATFORM_PSP` not defined) |

### 4.4 Vita CMake contract

```sh
export VITASDK=/home/psvita/vitasdk
export V2D_DIR=/home/psvita/vita-work/v2d          # v2d 2.2.0 checkout (external dependency)
cd psp-tests/samples/psp/psp_2d_jungle_cave
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR
cmake --build build-vita                           # -> build-vita/psp_2d_jungle_cave.vpk
```

| Cache option | Default | Meaning |
|---|---|---|
| `V2D_DIR` | `$ENV{V2D_DIR}` (fatal if unset/missing) | external v2d source tree, added with `add_subdirectory` |
| `GAME_TITLE_ID` | `VJCV00001` | 9-char title ID → VPK + `V2D_TITLE_ID` compile define → `ux0:data/VJCV00001/` |
| `CAVE_FRAMES` | `0` (interactive) | frame limit → `-DFRAMES=`; capture `600`, title test `150`, soak `18000` |
| `CAVE_VSYNC` | `1` | → `-DVSYNC=1` (shim sets `v2d_set_vblank_interval`) |
| `CAVE_LIGHTS` / `CAVE_LIGHT_DOWNSCALE` | `1` / `1` | lightmap pass + 480×272 target, falloff 128 (validated 1..3; 2 = 240×136 + 64 falloff; 0 = control arm) |
| `CAVE_HD_BACKDROP` | ON | 512×272 backdrop (OFF = 256×128 baseline, faster boot) |
| `CAVE_POST` | OFF | post pass: 480×272 scene RT + `v2d_grade_draw` 2× blit (`vita/vita_post.c`); OFF = direct 2× path |
| `CAVE_FIXED_SEED` | empty | fixed boot seed, e.g. `0x5EED1234u`, passed as `-DCAVE_FIXED_SEED=…` |
| `CAVE_TEST` | OFF | scripted 600-frame gameplay input, `GS_PLAY` at boot, saves off |
| `TITLE_TEST` | OFF | scripted menu input, saves stay on |
| `CAVE_VITA_SHOTS` | OFF | blocking `v2d_screenshot()` shots at pinned frames (never timing/soak) |
| `CAVE_PROFILE` | OFF | `V2D_PROFILING=ON` (v2d) + `CAVE_PROFILE=1` → `SPLIT` submit timing + `PROF tag samples/frame_ms/wait_ms/record_ms/submit_ms` span line |

Key CMake rules (see `vita/CMakeLists.txt`):

- **Title ID scope:** `add_compile_definitions(V2D_VITA=1 V2D_TITLE_ID="${GAME_TITLE_ID}")`
  before `add_subdirectory("${V2D_DIR}" …)` — v2d compiles `v2d_user_dir()`, log and shader-cache
  paths from `V2D_TITLE_ID`; wrong/missing scope sends data to `ux0:data/VITD00001`.
- **Game defines target-only:** `target_compile_definitions(psp_2d_jungle_cave PRIVATE
  CAVE_VITA=1 FRAMES=… VSYNC=… CAVE_LIGHTS=… CAVE_LIGHT_DOWNSCALE=… [conditionals])` so they do
  not leak into the v2d subtree. `V2D_BUILD_EXAMPLES OFF`, `V2D_BUILD_TESTS OFF`.
- **Include paths:** `vita/` (`vita_compat.h`), `vita/include` (shadow `platforms/rlpsp_light2d.h`),
  `../../../../profile` (`psp_selfreport.h`; `PSP_PROFILE_SELF` undefined → empty macro),
  `${build}/generated` (`audio_data_vita.h`), v2d `include/` transitively via the `v2d` target.
  Quoted includes resolve from `main.c`'s own directory first (`audio_data.h`, `psp_counters.h`),
  so `psp_counters.h` carries its own `PLATFORM_PSP` guard and cannot be shadowed with `-I`.
- **Compile/link:** template flags (`-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -g
  -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter -fsigned-char`),
  `-Wl,--gc-sections -Wl,--defsym=__sce_headroom=0x1000`; link `v2d` +
  `SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub SceSysmem_stub
  SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub`.
- **Generated OGG header:** `add_custom_command` (`make_directory` + `DEPENDS` on OGG and
  `embed_blob.py`) runs `python3 ${V2D_DIR}/tools/embed_blob.py --input
  vita/audio/creepy_cavern_crawl.ogg --out generated/audio_data_vita.c --header
  generated/audio_data_vita.h --symbol audio_creepy_cavern_ogg`; the generated `.c` is compiled
  into the target (`extern const unsigned char audio_creepy_cavern_ogg[];` +
  `#define audio_creepy_cavern_ogg_size N`). Python 3 also drives v2d's font/shader blobs.
- **Packaging:** `include("${V2D_DIR}/cmake/v2d_vita.cmake")`;
  `v2d_add_vpk(psp_2d_jungle_cave TITLEID ${GAME_TITLE_ID} APP_NAME "Jungle Cave" VERSION 01.00
  SCE_SYS vita/sce_sys)` → `build-vita/psp_2d_jungle_cave.vpk`; `deploy.sh` reads `VITA_TITLEID`
  from `$BUILD_DIR/CMakeCache.txt` (always pass `BUILD_DIR=$PWD/build-vita*`).

### 4.5 PSP → Vita behaviour mapping (shims and platform differences)

| Concern | PSP build | Vita build |
|---|---|---|
| Initialisation | PSP module macros from `<pspkernel.h>`; `scePowerSetClockFrequency` if `CLOCK`; `PSP_SetVsync(VSYNC)`; `SetTargetFPS(0)` | `vita_compat.h` empty module macros (valid `extern int` declarations); `SetExitKey(KEY_NULL)`; `v2d_set_input_deadzone(0.0f)`; `PSP_SetVsync` → `v2d_set_vblank_interval(VSYNC?1:0)`; `SetTargetFPS(0)` compiled out (v2d 0 = uncapped) |
| Screen / pixel art | 480×272 framebuffer, `Camera2D` zoom 2.25 world; PSP screen-space draws at 1× | v2d fixed 960×544; screen-space draws under `vita_screen_camera()` `{offset 0, target 0, zoom 2}` (1 logical px → 2×2 physical); world `zoom=ZOOM*2=4.5, offset=(480,272)` → exactly 2× PSP projection; world art texel 3 physical px (tile 54 px, player 54×72); point filters unchanged; HUD 1-logical-px border = 2 physical px |
| Texture format | `PSP_SetTextureFormat(5551)` around backdrop/title, else 8888 (VRAM map §2.8) | shim no-op; v2d uploads RGBA8 + generated mips (textures peak 2,053,444 B, CDRAM 2,347,844 B) |
| Text cache | `PSP_TextCacheCreate/Replay` (PSP texture cache for 4 HUD labels) | `vita_compat.c` static table (8 slots, 4 used) replayed with `DrawTextEx`; v2d default font = DejaVu subset base 10 with the same `<10→10` clamp/spacing rule as raylib-psp, glyph metrics differ slightly |
| Lighting | `rlpsp_light2d` FBO 240×136 (downscale 2): clear ambient, additive 64×64 falloff quads, `GL_ZERO, GL_SRC_COLOR` multiply composite | `vita/rlpsp_light2d_vita.c`: same API on `LoadRenderTexture(240,136)` + 64×64 white-RGB `(1-d)^2` falloff (bilinear, clamp); premultiplied textures + `BLEND_ADDITIVE` `(ONE,ONE)` = alpha-weighted light (raylib `SRC_ALPHA,ONE` equivalent); opaque ambient (alpha 255) + `BLEND_MULTIPLIED` = `src*dst`; one RT switch/frame; `EndTextureMode` clears the batch camera → shim re-`BeginMode2D(vita_screen_camera())`; `CAVE_LIGHTS=0` compiles it out |
| Sound FX | `spring.wav` 16-bit / `coin.wav` 8-bit, 22.05 kHz mono, `LoadWaveFromMemory` → ME audio | same `audio_data.h` arrays through v2d `LoadWaveFromMemory`/`dr_wav` (supports 8-bit; linear 22.05→48 kHz resample); volumes identical |
| Music | 8-ch XM `audio_creepy_cavern_xm` via ME sequencer (`AUDIO: music fmt=xm path=me_seq`) | 48 kHz stereo OGG `audio_creepy_cavern_ogg` via v2d streaming decoder (no XM/MOD in v2d); compressed copy + 16 KiB scratch on newlib heap, 64 KiB ring + PCM in the 4 MiB audio block; loop/seek/underruns in `V2dAudioStats` |
| Save path | `intothecaves.sav` in cwd, then `host0:` | `vita_save_path()` = `v2d_user_dir()/intothecaves.sav` → `ux0:data/VJCV00001/` (created at `InitWindow`); same 2-int format; logs `CAVE highscore loaded/saved … path=…` |
| Input | raylib-psp `IsGamepadButton*`/`GetGamepadAxisMovement` on native PSP pad | v2d maps Vita pad to the same `GAMEPAD_*` enums (Cross=jump, Square=shoot, Start=next, Circle/Select=back, D-pad + left stick); `PollInputEvents()` before `readInput()` (frame guard makes it the single poll; zero added latency); `v2d_set_input_deadzone(0)` leaves the game's own 0.30 deadzone/rescale; default exit key START cleared by `SetExitKey(KEY_NULL)` |
| Counters / logs | `psp_counters.c` wraps `gl*`/`sceGuDrawArray`/`eglSwapBuffers` (`--wrap`); `COUNT` fields are GL/GU/swap | `psp_counters_vita.c` fills the same 4 functions from `v2d_stats`/`v2d_texture_get_stats`/`v2d_audio_stats`/`v2d_memory_stats`; `COUNT CAVE frames=… draws=… verts=… commands=… tex_switches=… tex_live=… tex_bytes=… tex_peak=… font_pages=… audio_xruns=… audio_underruns=… audio_clipped=… audio_decode_errors=… audio_mix_avg_us=… cdram/main/audio=…`; `Swap*` = 0 unless `CAVE_PROFILE` (prof submit span) |
| Lifecycle | after `DONE` parks in `while(1) { scePowerTick; sceKernelDelayThread(500000); }` | loop checks `!WindowShouldClose()`; after cleanup calls `CloseWindow()` (logs `shutdown: complete`, exits process); interactive quit = Circle/Select on `GS_TITLE` → `v2d_request_close()` (`CAVE quit requested`) |
| Profiling self-report | `PSP_PROFILE_SELF_REPORT` (`psp_selfreport.h`, off unless `PSP_PROFILE_SELF=1`) | header expands empty (`PSP_PROFILE_SELF` undefined) |

### 4.6 Verification workflow and measured results

**PSP (from repo root; toolchain via `export PSPDEV=/home/psp/pspdev; export PATH=$PSPDEV/bin:$PATH`)**

```sh
cd psp-tests/samples/psp/psp_2d_jungle_cave
make clean && make                                            # default 600-frame capture build
make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150
make clean && make LIGHTS=0                                   # control arm
```

Post-port PSP regression (2026-12-26): default, `CAVE_TEST` and `TITLE_TEST` builds **0
warnings**; PSP-preprocessed `main.c` **0** `CAVE_VITA`/`vita_`/`v2d_` tokens. On the guard-only
tree (before the hero-sprite redesign now in the same working tree) the default `EBOOT.PBP` was
1,452,630 B / PRX 1,452,266 B, sha256
`efa63504eab5229d86f2a020bf4076087ca0077ded6a3c3940844576069396b7`, byte-stable across rebuilds;
a default rebuild with the hero redesign gives PRX 1,450,610 B / EBOOT 1,450,974 B (artifact
hashes change with art/code edits, so re-measure after shared-source changes). Previous PSP
budgets (§3.4): PSP-1000 CAVE_TEST 600 f
16.683 ms / 59.94 fps, work 5.048 ms; title 16.678 ms / 59.96 fps, work 4.906 ms; Street 3.008 ms
work. PSP hardware parity log (same fixed seed) is pending PSP-lane write access (the PSPLink
`host0:` lane dir `/home/psp/psp-lanes/p1000` is psp-owned); run the `CAVE_TEST` build on the
PSP side and diff `CAVE TEST` lines against the Vita capture log.

**PS Vita (PCH-1000 fw 3.70, default clocks; v2d 2.2.0 @ `1b4df0d`)**

```sh
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cd psp-tests/samples/psp/psp_2d_jungle_cave
cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
cmake --build build-vita
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk   # 6 entries, 0/0
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave              # OK
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10 install           # first time; then fast loop without install
# variants (separate build dirs): -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
#                                 -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DTITLE_TEST=ON -DCAVE_VITA_SHOTS=ON ...
```

Measured on PCH-1000 fw 3.70 (2026-12-26), all from the same `main.c`:

| Run | Config | Result |
|---|---|---|
| Release VPK | default (`CAVE_FRAMES=0`, lights on) | `build-vita/psp_2d_jungle_cave.vpk`, 1,322,356 B, sha256 `93ff7c262afa3081fdea3eedb005df94f68c62b53547c663b296d7b0d3346d25`; `check_vpk` 6 entries 0/0, `check_no_gl` OK |
| Clean capture | `CAVE_TEST=ON FRAMES=600 CAVE_FIXED_SEED=0x5EED1234u`, no shots | `STATS frames=600 vsync=1 avg_ms=16.656 fps=60.04`; frame logs 16.61–16.76 ms; `COUNT … draws=14384 verts=996384 commands=14384 tex_switches=4800 tex_live=9 tex_bytes=2053444 tex_peak=2053444 font_pages=1 audio_xruns=0 audio_underruns=0 audio_clipped=0 audio_decode_errors=0 cdram=2347844/33554432 main=0/8388608`; `render targets: live=0`, `textures: live=0 created=9 freed=9`, `shutdown: complete` |
| Soak | `CAVE_TEST=ON FRAMES=18000 CAVE_FIXED_SEED=0x5EED1234u` | 302.004 s, 59.60 avg fps (`STATS 16.746 ms / 59.72 fps`), 0 audio errors over 28,274 buffers, memory/textures constant, clean shutdown |
| Lights off control | `CAVE_LIGHTS=0 CAVE_TEST=600` seed | `avg_ms=16.643 fps=60.09`, draws 11,984, textures 6 (2,009,756 B), no `LIGHT2D` log |
| Scripted + shots | `CAVE_TEST=600` + `CAVE_VITA_SHOTS=ON` | full scripted events (pot→potion, chick, rope, completion, next cave), `l0=191/150,62` at frame 0, 7 PNGs; `TITLE_TEST` 150 f + 5 PNGs (states 0→3→0→2→0→1→0→4, `music=1 sfx=0` after toggle) |
| Saves | TITLE_TEST with FTP-seeded `intothecaves.sav` (1234,7) | `CAVE highscore loaded score=1234 cave=7 path=ux0:data/VJCV00001/intothecaves.sav`; title `BEST 001234`, high score `001234 / BEST CAVE 07`; resaved at exit; save reset to (0,0) afterwards |
| Input / quit | release VPK + VitaCompanion synthetic input | Cross start (`CAVE start run`), Square pots broken (hold ≥0.3–0.6 s), D-pad + left stick collect, Start no exit, Circle on title → `CAVE quit requested` → `DONE` → `shutdown: complete` |
| Pixel probes | 960×544 screenshots | ~99% non-black fill; HUD 1-logical-px border = 2 physical px; lightmap `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; lamp pool luminance 237 vs dark 19, title torch glow 97 vs dark 25 |
| Audio | release/capture logs | `MUSIC: loaded type=2 rate=48000 ch=2 frames=2162400 compressed=1047281 bytes`; `CAVE audio jump=1 coin=1 music=1 bytes=1047281`; `sounds_live=0`, `music: live=0 underruns=0 decode_errors=0`; `audio=132912` block, music mem max 1,063,665 B |

Evidence archive: `/home/psvita/vita-work/cave-vita-evidence/` (`README.md`, `*.log`,
`probes.txt`, `screenshots/` 14 PNGs, `vpk/`). Full task/evidence/sprint result:
[sprint-001-psvita-port.md](sprint-001-psvita-port.md).

### 4.7 Invariants when changing the game (all builds)

1. **Edit the shared file once.** Put platform differences in a small guard; keep `Makefile`,
   `vita/` and the PlayOS root shims out of the PSP `OBJS`.
2. **Keep logical coordinates.** Gameplay, camera logic (`updateCamera`), light positions
   (`buildFrameLights`) and draw calls stay in 480×272 logical units; only `makeCaveCam`, the
   screen-camera wrapping and `vita_screen_camera()` / `cave_playos_screen_camera()` encode the
   target scale. Do not replace the camera scheme with a canvas RT (v2d and PlayOS raylib both
   have single-level `BeginTextureMode`; the lightmap pass is the only RT switch).
3. **New draw paths must work under all cameras.** Screen-space drawing belongs inside the
   `vita_screen_camera()` / `cave_playos_screen_camera()` sections; world drawing inside
   `drawWorld`/`makeCaveCam`. Anything drawn between `BeginTextureMode`/`EndTextureMode` gets a
   cleared camera — re-apply it (both v2d and PlayOS raylib).
4. **Text:** v2d has a different default font (metrics), same size clamp; PlayOS raylib uses the
   built-in bitmap font; check screenshots for fixed-layout HUD text when changing strings/sizes.
5. **Before committing:** PSP `make clean && make` 0 warnings; PSP-preprocessed source 0
   Vita/PlayOS tokens; Vita `cmake --build build-vita`, `check_vpk.py`, `check_no_gl.sh`;
   PlayOS `playos validate .`, `playos build . --profile device --variant es3` (musl, 0 warnings)
   and `--profile desktop`; fixed-seed `CAVE_TEST` 600 f + `TITLE_TEST` on Vita/PlayOS (and PSP
   when the lane is available); update §4.6/§4.11 numbers and the sprint/evidence if behaviour or
   perf changes.

### 4.8 Dual-build traps (new in the port)

- File-scope PSP module macros stubbed as `((void)0)` are invalid C at file scope — use
  declarations (`extern int cave_vita_…_dummy`); see `vita_compat.h`.
- `V2D_TITLE_ID` compiles into v2d: define it before `add_subdirectory(v2d)` or logs/saves land
  in `ux0:data/VITD00001`.
- `SetTargetFPS(0)` on v2d sets uncapped vblank and undoes `PSP_SetVsync`; compile it out on Vita.
- `SetExitKey(KEY_NULL)` is mandatory (v2d default exit key `KEY_ESCAPE` = START).
- Call `PollInputEvents()` before `readInput()` (outside an open frame); a poll inside an open
  frame is ignored by the guard.
- RT scene switches (`BeginTextureMode`/`EndTextureMode`) clear the batch camera and reset batch
  blend; the lightmap shim re-applies the 2× camera and sets blends explicitly.
- `psp_counters.h` is next to `main.c`, so quoted-include resolution finds it before any `-I`
  shadow; guard its `<GL/gl.h>` with `PLATFORM_PSP` instead of shadowing.
- `CAVE_TEST` disables save/load; `TITLE_TEST` keeps them enabled (do not assume both disable
  saves). `CAVE_FIXED_SEED` applies to both platforms; unpinned runs randomise the level.
- `v2d_screenshot()` blocks on readback and must run after `EndDrawing()`; keep `CAVE_VITA_SHOTS`
  out of timing/soak builds (blocking shots inflate the window fps).
- v2d's first `GetFrameTime()` spans boot setup (`InitWindow`→first `EndDrawing`), so `STAT`/`SPLIT`
  over short runs read ~0.5–0.7 ms higher than `STATS`/frame logs; use `STATS` and steady frame
  lines for 60 fps claims.
- PSP hardware parity runs need write access to the PSPLink `host0:` lane directory (psp-owned);
  the Vita CMake build and checks need only `VITASDK` + `V2D_DIR`.

### 4.9 PlayOS (ROG Ally) build — CMake contract (sprint-002)

Everything stays in the sample directory root — no `playos/` project folder, no forked source:
`CMakeLists.txt`, `manifest.json`, `assets/icon.png`, `playos_compat.{h,c}`,
`rlpsp_light2d_playos.c`, `psp_counters_playos.c`; the shared `vita/include/platforms/rlpsp_light2d.h`
shadow header and `../../../profile/psp_selfreport.h` are reused via include paths. Generated
`build-playos-*` trees are ignored by `build-*/`.

```sh
export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
export PATH="$PLAYOS_SDK/bin:$PATH"
cd psp-tests/samples/psp/psp_2d_jungle_cave
playos validate .                                    # manifest v1 (id com.playos.sample-jungle-cave)
playos build . --profile device  --variant es3 --build-dir build-playos-device
playos build . --profile desktop             --build-dir build-playos-desktop
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-capture \
  -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-desktop.sh" . build-playos-desktop-capture \
  -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
PLAYOS_REFDISTRO=/home/nikmes/playos/playos-refdistro \
  "$PLAYOS_SDK/scripts/build-emulator.sh" . build-playos-emulator --timeout 150
```

| Option | Default | Meaning |
|---|---|---|
| `PLAYOS_PROFILE` | `device` | `device` (musl + `PLATFORM_PLAYOS` + real libplayos) or `desktop` (host gcc + desktop raylib + host libplayos shim); sets `CAVE_PLAYOS_DEVICE` for non-desktop |
| `PLAYOS_RAYLIB_VARIANT` | `es3` | `es3` (`raylib-playos.pc`) or `gl43` (`raylib-playos-gl43.pc`); optional, es3 used for all evidence |
| `CAVE_FRAMES` | `0` | `-DFRAMES=`; interactive when ≤ 0; 600 capture/title, 18000 soak |
| `CAVE_VSYNC` | `1` | `-DVSYNC=`; device: `platform_playos_set_frame_pacing(VSYNC, 60)` + `SetTargetFPS(0)`; desktop: `SetTargetFPS(60/0)` |
| `CAVE_LIGHTS` / `CAVE_LIGHT_DOWNSCALE` | `1` / `2` | light pass on/off (0 = control arm) + 240×136 RT (3 = 160×91, optional unrun) |
| `CAVE_TEST` / `TITLE_TEST` | OFF | defined only when ON (main.c tests use `#if defined(...)`; never pass `=0`) |
| `CAVE_FIXED_SEED` | empty | e.g. `0x5EED1234u` for cross-target log diffs |

`playos validate --installed <payload-dir>/com.playos.sample-jungle-cave` validates id ==
directory, executable and icon before staging. On a dev image with S94 `playos-devd`:
`playos deploy . --host $ALLY --build-dir build-playos-device --json`, `playos run . --profile
device --host $ALLY --build-dir build-playos-device --no-build`, `playos logs <id> --profile device
--host $ALLY`. The Ally dev image `0.3.49` predates S94 (`playos deploy` → `not_a_dev_device`):
stage a deterministic ustar (`playos_cli.deploy.make_ustar`) of `manifest.json` + `bin/game` +
`assets/icon.png` into `/data/games/com.playos.sample-jungle-cave`, `chmod -R a+rX`, then
`playos-dev games launch <id>` / `logs game:<id>` / `shot --out`.

### 4.10 PlayOS guard map and shims (`main.c` = 5956 lines working tree, 2026-12-27; table anchors re-grepped on the 5538-line tree — later polish adds lines, re-grep)

Every shared-file PlayOS branch is `#if defined(CAVE_PLAYOS)` / `#elif defined(CAVE_PLAYOS)`;
PSP-only code is `#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)`.

| Concern | `main.c` anchor | PlayOS path (`CAVE_PLAYOS=1`) |
|---|---|---|
| PSP-only headers | 163 | omitted (`!defined(CAVE_VITA) && !defined(CAVE_PLAYOS)`) |
| PlayOS includes | 181–184 | `#elif defined(CAVE_PLAYOS) #include "playos_compat.h"` (before module macros 187–188) |
| Save load | 2819–2872 (`CAVE_VITA` 2822; `CAVE_PLAYOS` 2837) | `cave_playos_save_path()` → `playos_storage_get_saves_path()/intothecaves.sav`; `fopen`/2-int validation; skips when path empty; log `CAVE highscore loaded … path=%s` |
| Save store | 2874–2913 (`CAVE_PLAYOS` 2888) | `playos_storage_atomic_write(path, v, sizeof(v))`; log `CAVE highscore saved … path=%s` / warning on failure |
| World camera `makeCaveCam` | 3234–3244 (`CAVE_PLAYOS` 3239) | `return cave_playos_world_camera((Vector2){camTX,camTY}, ZOOM)` (offset = screen centre, zoom = `ZOOM * scale`) |
| `PSP_SetTextureFormat` | 3483/3505, 4380/4382 | no-op in `playos_compat.c` |
| Audio init/close | 4119–4180 (`CAVE_VITA` in audio init; log 4161/4164) | non-Vita XM path: `LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, sizeof)`; log `CAVE audio jump=1 coin=1 music=1 [thunder=…] xmBytes=180963` (the owner WIP procedural thunder SFX is `!CAVE_PLAYOS`, so `thunder=0`) |
| HUD text cache | (removed 2026-12-27) old `hudInit` 4182, replays 4199–4202; `drawHud` | HUD title/subtitle labels and the 8-slot `PSP_TextCache` usage were removed; status row uses plain `DrawText` (`MeasureText` spacing), no panel; HUD FPS still uses wall-clock `playos_hud_fps` (1906, updated 5488) |
| On-screen hints/credits | 4234 (completion hint), 4833 (credits line) | PlayOS labels (`A / START: NEXT CAVE`, `BUILT ON RAYLIB 6.0 - PLAYOS SDK`); PSP/Vita unchanged |
| Title quit | 4417–4426 (`CAVE_VITA`) | Vita-only; PlayOS exits via lifecycle `TERMINATE`/SIGTERM (no title quit binding) |
| PlayOS helpers | 5166–5233 (`playos_bg` 5166, `playos_quit` 5167, `playos_audio_set_active` 5169, `playos_handle_lifecycle` 5183) | static `playos_bg`/`playos_quit`, `playos_audio_set_active()` (`SetMasterVolume`/`PauseMusicStream`/`ResumeMusicStream`, keeps OPTIONS prefs), `playos_handle_lifecycle()` (`playos_lifecycle_poll`, logs `CAVE lifecycle event=…`, SUSPEND saves+pauses, BACKGROUND pauses, FOREGROUND/RESUME resumes, TERMINATE sets quit) |
| `main()` init | 5238–5319 (`CAVE_PLAYOS` 5240–5252, 5261–5265; `PSP_SetVsync` 5270; `SetTargetFPS(0)` guard 5271–5273; light load 5276) | `SetExitKey(KEY_NULL)`, `cave_playos_install_signals()`, `cave_playos_set_pacing(VSYNC)`, `cave_playos_log_startup()` (`CAVE playos api=… os=… device=… window=WxH`); `CAVE_WINDOW=WxH` desktop-only window override (reproduce device surface under Xvfb; device backend ignores size); PSP `SetTargetFPS(0)` excluded |
| Loop condition / top | 5322–5342 (`CAVE_PLAYOS` 5325, 5331–5342) | loop includes `FRAMES`, `!cave_playos_quit_requested()`, `!playos_quit`, `!WindowShouldClose()`; top: `playos_handle_lifecycle()`, break on quit, background cheap frame (`BeginDrawing/ClearBackground/EndDrawing`, `WaitTime(0.05f)`, `frame--`, `lastFrameLogT` update, `continue`) |
| Input poll | 5358 (`CAVE_VITA`) | none (raylib polls inside `EndDrawing()`; no mid-frame `PollInputEvents`) |
| Draw blocks | 5387/5414/5436 (`CAVE_PLAYOS` branches) | wrap `drawBackdrop`, `drawLighting`+`drawHud`, `drawTitleScreen` in `BeginMode2D(cave_playos_screen_camera())`; `drawWorld(t)` uses `makeCaveCam` |
| Screenshot hook | 5447 (`CAVE_VITA_SHOTS`) | Vita-only; PlayOS evidence via `playos-dev shot` (shell wlr-screencopy; includes running game) |
| FRAME log | 5481–5491 (`CAVE_PLAYOS`) | wall-clock 60-frame rate (`60.0/(now-lastFrameLogT)`), avoiding raylib `GetFPS` low-sample bias; also updates `playos_hud_fps` |
| Power tick | 5494, 5533 | `scePowerTick` excluded on PlayOS |
| Atlas unload / shutdown | 5510–5537 | atlas unloaded; `DONE frames N`; `CAVE shutdown complete`; `CloseWindow(); return 0` (no PSP park loop) |

PlayOS shims: `rlpsp_light2d_playos.c` implements `platforms/rlpsp_light2d.h` on a
`LoadRenderTexture(ceil(480/downscale), ceil(272/downscale))` — default downscale 1 on the
device (`480×272`, 128×128 falloff on PlayOS) / 2 on desktop (`240×136`, 64×64 falloff),
bilinear/clamp, log `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`; additive lights into
the RT, then `EndTextureMode` (in `CAVE_POST` mode `cave_playos_post_resume_scene()` re-binds the
480×272 scene RT first) →
`BeginMode2D(cave_playos_screen_camera())` → `BLEND_MULTIPLIED` compositing
`DrawTexturePro(rt.texture, {x0*tw/480, (272-y1)*th/272, (x1-x0)*tw/480, -(y1-y0)*th/272},
{x0,y0,x1-x0,y1-y0})` over `cave_playos_screen_bounds()` (negative source height unflips the
bottom-up FBO; source top anchored at logical row `y1`) → leaves the screen camera active for the
following glow/HUD/menu draws; additive fallback if the RT is invalid. `playos_compat.c` cameras:
near-16:9 surfaces are full-bleed (`scale = fill` when the crop is ≤ 3 logical px per axis:
1920×1080 → 4.0× integer, logical y 1..271), other aspects letterbox (`scale = min(w/480,h/272)`);
screen camera `offset=(lx,ly), zoom=scale`, world camera `offset=(lx+240*scale, ly+136*scale),
zoom=ZOOM*scale`; save path; startup log; SIGTERM/SIGINT flag; pacing.

### 4.11 PlayOS verification (ROG Ally dev image, 2026-12-26) and traps

- Device: ROG Ally RC71L, dev image (`PLAYOS_VERSION=dev`, kernel 7.4, build date
  2026-12-26T18:41:38Z), libplayos 0.7.0, profile `default`; install via manual ustar on the
  pre-S94 devd (`0.3.49`), launcher `playos-dev games launch`; `/data/games/com.playos.sample-jungle-cave`
  = `manifest.json` + `bin/game` + `assets/icon.png`; library lists "Creepy Cavern Crawl".
- Boot/title/gameplay: `CAVE playos api=1 os=unknown device=ROG Ally RC71L_RC71L window=1920x1080`,
  `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`, `CAVE lights ready=1 240x136 downscale=2
  fallback=0 lights=44 glow=5`, `CAVE audio jump=1 coin=1 music=1 xmBytes=180963` (ALSA 48000 Hz
  stereo, STREAM total 2158986 frames).
- Pacing/perf: `platform_playos_set_frame_pacing(1, 60)`; `FRAME n fps 60`; `CAVE_TEST` 600 f
  `STATS avg_ms=16.672 fps=59.98`; `TITLE_TEST` 150 f `16.691 / 59.91`; clean interactive run
  `16.668 / 59.99`; desktop `16.662 / 60.02`; `playos-dev perf` game metrics fps_avg 60, p50 16 ms,
  p95 20 ms, max 21 ms, 300 frames/5001 ms, CPU 4%, RSS 39,668 KB. `CAVE_LIGHTS=0` arm:
  `16.659 / 60.03`, no `LIGHT2D` log.
- Saves: `/data/profiles/default/saves/com.playos.sample-jungle-cave/intothecaves.sav`; seeded
  `(1234,7)` loaded (`CAVE highscore loaded score=1234 cave=7 path=…`), HIGH SCORE screen
  `001234` / `BEST CAVE 07`, resaved `(1234,7)` at exit; `CAVE_TEST` skips saves.
- Fixed-seed parity (`0x5EED1234u`): device and desktop `CAVE_TEST` 600 f logs identical for
  shared lines (`CAVE level=1 seed=5eed1234`, `CAVE TEST frame=0 pos=(18.0,72.0) …`,
  `CAVE complete level=1 chicks=23/23 potions=2 score=450`, `CAVE level=2 seed=195b7aa6`,
  `CAVE next level=2 …`, frame 599 `pos=(208.2,168.0) … score=800`, `DONE frames 600`);
  `TITLE_TEST` 150 f device: states 0→3→0→2→0→4, `music=0 sfx=1` from frame 40, `CAVE start run
  seed=…`, `DONE frames 150`.
- Lifecycle/input: virtual pad `SOUTH` starts, `DPAD_Y`/`DPAD_X` axes navigate/move, `WEST`
  shoots, `KEY_PROG1` uinput keyboard toggles the PlayOS overlay (`reserved button 0x94 action=1`,
  `CAVE lifecycle event=BACKGROUND`/`FOREGROUND`); `playos-dev games terminate` (SIGTERM) exits
  cleanly (`DONE` + `CAVE shutdown complete`, exit 0). Overlay "Quit Game" TERMINATE path not
  navigated (overlay started before the virtual pad); parked.
- Screenshots (`playos-dev shot`, shell `SIGUSR1` → `wlr-screencopy`, 1920×1080): title, options
  (MUSIC OFF / SOUND FX OFF), credits, HIGH SCORE `001234 / BEST CAVE 07`, gameplay, overlay;
  probes: lamp pool 240.3 vs dark 19.6 (12.2×), title torch 102.6 vs dark 20.8 (4.9×);
  full-bleed 4× integer scale (2026-12-27 edge fix: no side margins, smooth edge columns to
  x=0/1919); HUD 1-px border = 4 physical
  px. Evidence: `/home/nikmes/playos-evidence/jungle-cave-playos/`.
- Emulator: `build-emulator.sh` PASSED (autostart, manifest/exec/sandbox checks, compositor
  rendered; QEMU/TCG, boot/schema only).
- PSP regression: default/`CAVE_TEST`/`TITLE_TEST` 0 warnings; PSP-preprocessed `main.c` 0
  `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens. Vita regression not rerun (vitasdk/v2d
  permission-denied for this account; no Vita sources changed).

Current-tree note (2026-12-26, concurrent owner title/thunder WIP, `main.c` 5478 lines, sha256
`7649b235…`): the PlayOS port was rebuilt on this tree (0 warnings; device binary sha256
`440076df…`), desktop `CAVE_TEST` 16.662 ms / 60.02 fps, Ally launch logs
`CAVE audio jump=1 coin=1 music=1 thunder=0 xmBytes=180963`, `lights=43 glow=5`, `FRAME 60..180
fps 60`, `STATS frames=357 avg_ms=16.668 fps=60.00`, `DONE frames 357`, `CAVE shutdown complete`;
the WIP procedural thunder SFX is compiled out for PlayOS (`!defined(CAVE_PLAYOS)`).
2026-12-27 note (`main.c` 5538 lines, concurrent owner WIP + HUD FPS + edge fix; device binary
sha256 `6bf1db14…`, desktop 0 warnings): anchors above are re-grepped on this 5538-line tree;
near-16:9 surfaces now fill the screen (4× integer at 1920×1080) instead of letterboxing 7 px
side margins, fixing the parallax edge strips; `CAVE_WINDOW=WxH` enables desktop 1080p repro.

Sprint JC-A6 smooth motion + refresh (2026-12-27, `main.c` 6402 lines, sha256 `18c46694…`;
device default `eb9daed7…` 60 Hz, 120 Hz build `a2742bfd…`): implemented and verified on the
Ally — full record in `docs/sprint-006-smooth-motion-and-refresh.md` §12. Essentials:

- **Camera split** (`view_pixel_scale` 3212, `camera_apply_render` 3243, `updateCamera` 3260):
  logic state (`camTarget/camSmooth/camVel`) advances once per logic tick in `updateGame`
  (`3169`); the render camera `camTX/camTY` (draw-only readers) is snapped to whole surface
  pixels (`floorf(smooth*ZOOM*scale+0.5)/(ZOOM*scale)`): PSP scale 1 = unchanged, PlayOS 4→1 px,
  Vita direct 2→1 px (Vita post RT stays 2 px). Spring `cam_smooth_damp` (0.18/0.14 s) with
  `CAM_LOOKAHEAD_X/Y 0.10/0.03 s` and soft catch-up `CAM_CATCHUP_MAX 600` px/s.
- **Interpolation** (`CAVE_INTERP`, ON PlayOS / OFF PSP+Vita by default): unified main loop with
  `interpMode` only for interactive `FRAMES == 0` above 60 Hz (60 Hz and all test/soak builds run
  the one-tick path `alpha = 1`); `renderScene` (5932) extracted; `render_prev_snapshot`/
  `render_prepare` (3388/3410) lerp player/bullets/fx/title transition floats (`DRAW_*` macros),
  `snap_world_px` (3457) snaps moving entity origins to the physical-pixel grid; time-based
  visuals use `tRender`; `readInputLatched` (5793) latches the four gamepad press edges per
  render frame. `CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0` logs are byte-identical to baseline
  (desktop/device `CAVE_TEST` 16.671/16.669 ms, 59.99 fps, identical `l0=154/133,55`).
- **Ally refresh**: root `CMakeLists.txt` `CAVE_PLAYOS_REFRESH` string `60` (default) | `120`
  (validated), `CAVE_INTERP` ON; `playos_compat.c` `cave_playos_pacing_target()`,
  `CAVE_REFRESH` env override (invalid → build value), `PACING target=%d vsync=%d mode=%s`;
  test/soak builds and `CAVE_INTERP=0` builds are capped to 60 Hz pacing so logic never runs
  above 60 in tests. Logs: `PACING target=120 vsync=1 mode=interp120`,
  `INTERP mode=on (logic 60 Hz, render interpolated)`, `PRESENT fps=120 logic=60 dropped=0`
  (once per second) while `FRAME n fps 60`/`STATS`/`COUNT`/HUD stay logic-rate.
- **Measured**: Ally 60 Hz `CPU 24 ticks/3 s = 8 %`, RSS 40.5 MB; 120 Hz title CPU ~14.8 %,
  gameplay CPU 41 ticks/3 s ≈ 13.7 %, RSS 40.1 MB, `dropped=0`; desktop `CAVE_REFRESH=120`
  logs interp120, invalid 999 falls back to 60. PSP default/`CAVE_TEST`/`TITLE_TEST`/`INTERP=1`
  0 warnings, preprocessed 1,314,996 B / 0 PlayOS tokens (hardware not re-run); Vita build
  `blocked` (toolchain permissions; only the `CAVE_INTERP` CMake option added). Evidence:
  `/home/nikmes/playos-evidence/jungle-cave-playos/` (`jc-s6-*.png`, `probes.txt`).

Sprint JC-A2 visual polish (2026-12-27, `main.c` 5956 lines, device binary sha256 `3bb03c4f…`
default `CAVE_POST=ON`, `CAVE_POST=OFF` arm `cc421fb5…`, desktop 0 warnings): implemented and
verified on the Ally — see `docs/sprint-003-rog-ally-visual-polish.md` §12 for the full record.
Highlights:

- **HD backdrop** (`CAVE_HD_BACKDROP` default ON): PlayOS bakes the 3 layers at 512×272
  (`BG_W/H/S` 3282–3296, `BG_TILE_W 512`; `bgDx/bgDy` design-space sampling keeps the 256×128
  silhouette shapes; `bgColumn`/`bgSpike`/`bgMask`/`bgPaint` scale by `BG_S`; strips scale by
  `BG_S` in `drawBackdropLayers` 3610); log `BACKDROP layers 512x272 scale=2`. 1 backdrop texel
  = 4 physical px at 1080p. PSP/Vita keep 256×128 5551.
- **Sharper lightmap** (`CAVE_LIGHT_DOWNSCALE` default 1 device / 2 desktop, validated 1..3):
  `make_falloff` 128×128 when downscale ≤ 1; log `LIGHT2D target 480x272 downscale=1`.
- **Glow/vignette/dust/fog** (PlayOS only): `GLOW_TEX_N 128` + third 1.15r ring (alpha
  ga·0.16) in gameplay/title; generated 64×36 `vignetteTex` (`buildPlayosVignetteTexture` 4529,
  `drawPlayosVignette` 4555) drawn after lighting before HUD/menu/text; 36 deterministic additive
  dust motes (`drawPlayosDust` 4565, skipped when `CAVE_LIGHTS=0`); `FOG_W/H 256×96` on PlayOS.
- **Post-process pass** (`CAVE_POST`, default ON device / OFF desktop): `playos_compat.c`
  (`cave_playos_post_init/active/begin/end/resume_scene/shutdown`, `cave_playos_surface_override`)
  renders the frame into a 480×272 scene RT; the lightmap pass re-binds the scene RT after its
  own `EndTextureMode` (`rlpspEndLight2D` calls `cave_playos_post_resume_scene()`); the scene RT
  is drawn to the window with a GLSL 330 shader (bloom + grade + vignette; device log
  `SHADER: … translated GLSL 330 -> GLSL ES 3.00 (PlayOS)`, `POST scene 480x272 shader=1 ready=1`).
  `CAVE_POST=OFF` is the direct-to-window path, identical to the pre-post polish build.
- **`CAVE_LIGHTS=0` compile fix**: title fallback glow block guarded (`#endif` moved after the
  `else` block) — the arm now compiles (pre-existing unused-var warnings remain in that arm).
- Measurements (Ally): 60 fps steady (`FRAME n fps 60`), CPU 8 % with post ON (24 ticks / 3 s,
  `/proc`), RSS 40 MB; `CAVE_TEST` 600 f `STATS 16.669 ms / 59.99 fps`, `score=450`, frame 599
  `pos=(208.2,168.0) score=800`, clean shutdown; desktop `CAVE_TEST` (480×272) identical shared
  lines 16.728 ms / 59.78 fps; `TITLE_TEST` 150 f states 0..2..0..1..0..4, `DONE frames 150`;
  PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings, PSP-preprocessed `main.c` 1,310,299 B with 0
  PlayOS tokens; option arms `-DCAVE_HD_BACKDROP=OFF`, `-DCAVE_LIGHT_DOWNSCALE=2`, `-DCAVE_POST=OFF`
  build 0 warnings. Evidence: `/home/nikmes/playos-evidence/jungle-cave-playos/` (`jc-s3-*.png`).

PlayOS traps:

- **Camera is draw-only; spring is logic.** `camTX/camTY` have no simulation readers — keep the
  spring state (`camSmooth/camVel/camTarget`) advancing exactly once per logic tick from
  `updateGame`, and never in the render pass. Test/soak arms force `alpha = 1` and the legacy
  one-tick path; `interpMode` only activates for interactive `FRAMES == 0` with target > 60 Hz.
- **Refresh/pacing caps.** `CAVE_PLAYOS_REFRESH` is 60 (default) or 120; `CAVE_REFRESH` env is
  parsed first (invalid → build value); `VSYNC=0` ignores the target; builds with
  `CAVE_INTERP=0` or test/soak arms (`FRAMES > 0`, `CAVE_TEST`, `TITLE_TEST`) are capped to
  60 Hz pacing (`cave_playos_set_pacing`), else logic would run at 120 Hz. `PRESENT` is a
  separate render-frame log; `FRAME`/`STATS`/`COUNT`/HUD stay logic-60.
- **Single-level render targets.** PlayOS raylib `BeginTextureMode`/`EndTextureMode` have no FBO
  stack (`EndTextureMode` restores the window); sequential target switches are legal and FBO
  content persists (the `CAVE_POST` scene RT relies on it). Re-applying `BeginTextureMode(sceneRT)`
  after the light RT switch requires the **surface override** (`cave_playos_surface_override(480,
  272)`): the screen/world cameras derive scale from `GetScreenWidth/Height`, so drawing into a
  480×272 RT without the override renders only the top-left 1/4 at 4× zoom.
- **CAVE_POST shader.** `playos_shader_compat.h` only rewrites the `#version 330` header and adds
  ES precision; keep the fragment shader in raylib GLSL 330 style (`in`/`out`, `texture()`,
  `fragTexCoord`/`fragColor`, no `colDiffuse` dependency unless set). Validate on device (logs
  `translated GLSL 330 -> GLSL ES 3.00`); `CAVE_POST=OFF` stays the safe fallback.
- **Glow source rects.** `buildGlowTexture` size is `GLOW_TEX_N` (128 PlayOS, 64 elsewhere); all
  glow `DrawTexturePro` calls use `(float)glowTex.width/height` — do not hard-code 64 again.
- **Render-target flip.** FBO textures sample bottom-up; composite the lightmap with a
  negative-height source rect anchored at logical row `y1` (`{x0*tw/480, (272-y1)*th/272,
  (x1-x0)*tw/480, -(y1-y0)*th/272}`) or lighting is mirrored/misaligned vertically. Full-bleed
  16:9 crops 1 logical px top/bottom (`y0=1, y1=271`), so the anchor matters.
- **Edge strips.** Do not letterbox 16:9 by a few px: the 512-logical-wide parallax layers put
  an adjacent high-contrast texel into the margin (visible vertical line). Near-16:9 fills the
  screen at 4.0×; other aspects letterbox fully.
- **Pacing.** `SetTargetFPS(60)` nanosleep pacing measured ~55.6 fps on the Ally; use the
  backend's `platform_playos_set_frame_pacing(VSYNC, 60)` with `SetTargetFPS(0)` on device
  (`cave_playos_set_pacing`). Desktop keeps `SetTargetFPS(60)`.
- **`GetFPS()` sampling.** raylib's `GetFPS` is a 30-sample average that reads low when sampled
  once per 60 frames (HUD showed 57–58 on a 60.0 fps loop); the PlayOS `FRAME` log and the HUD
  (`playos_hud_fps`) use a wall-clock 60-frame window instead. `STATS` uses wall elapsed, so a
  run that was backgrounded includes background time.
- **Screenshots.** Do not use raylib `TakeScreenshot()` on device — it prefixes the read-only
  game cwd (`CORE.Storage.basePath`). Use `playos-dev shot` (devd `screenshot` → shell `SIGUSR1`
  → wlr-screencopy, includes a running game; lands in the profile screenshots dir).
- **Devd virtual pad.** `input button DPAD_*` (BTN_DPAD) did not move the selection; use
  `input axis DPAD_Y ±1` / `DPAD_X ±1` (ABS_HAT) and `SOUTH`/`WEST`/`EAST` buttons. The virtual pad
  is only selected by a process started after `input attach` and with the physical xpad unbound
  (`echo 1-2:1.0 > /sys/bus/usb/drivers/xpad/unbind`, rebind after).
- **Deploy path.** `0.3.49` devd lacks S94 `games_deploy` (`not_a_dev_device`): use manual ustar
  staging + `playos-dev games launch`. `playos deploy/run` use `--build-dir build-playos-device`.
- **Test defines.** `main.c` uses `#if defined(CAVE_TEST)` / `#if defined(TITLE_TEST)`; the CMake
  project defines them only when ON (passing `=0` would enable the test arms).

### 4.12 PS Vita visual polish (sprint-004, implemented 2026-12-27)

The sprint-003 PlayOS polish is **reused** on Vita by widening its guards to
`(defined(CAVE_PLAYOS) || defined(CAVE_VITA))` — no second implementation, no new switch:
HD backdrop (`BG_W/H/S` 512×272/2 + `bgDx/bgDy` design space + `BACKDROP layers` log), `GLOW_TEX_N
128`, `FOG_W/H 256×96`, vignette + 36 dust motes, and the `CAVE_POST` post pattern. Vita-only
code: `vita/vita_post.c/.h` (`vita_post_init/active/begin/end/resume_scene/shutdown`),
`vita_compat.c` post-aware screen camera, `rlpsp_light2d_vita.c` `make_falloff` 128 when
`CAVE_LIGHT_DOWNSCALE <= 1` + post hooks, `drawPlayosVignette` `CAVE_VITA` bounds branch, and
`BOOT`/`PROF` timing logs (`psp_counters_vita.c`). `CAVE_HD_BACKDROP=ON`, `CAVE_LIGHT_DOWNSCALE=1`
validated 1..3, `CAVE_POST=OFF` defaults in `vita/CMakeLists.txt`; `main.c` defaults stay
2/1/0 for PSP/PlayOS.

Measured on PCH-1000 fw 3.70, default clocks (333/222/111/111), v2d `v2d-a2a458b`:

| Case | Result |
|---|---|
| Default CAVE_TEST 600 f clean | `STATS frames=600 vsync=1 avg_ms=16.663 fps=60.01`; frame logs 16.60–16.73 ms; `COUNT draws=15584 verts=1083668 tex_switches=5400 tex_live=11 tex_bytes=6051596 cdram=7126796/33554432`; sim identical (`frame 599 pos=(208.2,168.0) score=800`); `render targets: live=0`, `textures: live=0`, `shutdown: complete` |
| Boot logs | `BACKDROP layers 512x272 scale=2`, `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0`, `CAVE lights ready=1 480x272 downscale=1 fallback=0 lights=44 glow=65540`; textures 128×128 glow/falloff, 512×272×3 backdrop (linear, 1,398,208 B each), 256×96 fog, 64×36 vignette |
| Uncapped (`CAVE_VSYNC=0` + `CAVE_PROFILE=ON`) | default 14.337 ms (69.8 fps), `PROF ... record_ms=1.999 submit_ms=11.716`; nolights 6.330 ms; pre-sprint baseline 11.335 ms; title 12.478 ms |
| `CAVE_HD_BACKDROP=OFF` | `BACKDROP layers 256x128 scale=1`, 256×128 swizzled ×3; edge-step parity with baseline (2-px steps 5 vs 5); boot 627 ms |
| `CAVE_LIGHT_DOWNSCALE=2` | `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`, `STATS avg_ms=16.677 fps=59.96`, cdram 6,280,460 |
| `CAVE_LIGHTS=0` | builds 0 warnings, runs 16.655 ms / 60.04 fps, `BACKDROP layers 512x272 scale=2`, cdram 5,876,836 |
| `CAVE_POST=ON` (600 f) | `POST scene 480x272 ready=1`, `STATS avg_ms=16.667 fps=60.00`, `COUNT draws=16184 tex_switches=6000 cdram=8201996`, `PROF submit_ms=13.300`, RTs unloaded `live=0`, sim identical |
| Boot timing | 466 ms (pre-sprint) → 1112 ms default (+646 ms; accepted, see sprint-004 §12); `BOOT` lines: backdrop bake 355 ms + upload 337 ms (NPOT linear 512×512 padded mips ≈112 ms each), lights 75 ms, rest 360 ms, level gen 11 ms |
| Probes | backdrop texels 2 physical px vs 4 (zoom crops + edge-step grid); vignette title corners 60.4/30.9/33.9 → 56.1/22.7/25.6; lamp halo r80 57.0 → 64.1 lum; HUD glyph lum ratio 0.988 |
| PSP / PlayOS | PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings, preprocess 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_` tokens; PlayOS unchanged by guard-diff (all 39 `CAVE_VITA` mentions are widened guards or Vita-only arms; PlayOS build blocked — SDK under `/home/nikmes` inaccessible) |

Traps / invariants (sprint-004 §8 + §11):

- **v2d cannot nest `BeginTextureMode`** ("RT: nested BeginTextureMode ignored"). Post mode:
  `vita_post_begin()` binds the 480×272 scene RT; `rlpspBeginLight2D()` calls `EndTextureMode()`
  before binding the lightmap RT; `rlpspEndLight2D()` calls `vita_post_resume_scene()` to
  re-bind the scene RT, then composites multiplied. A v2d RT has one shared color buffer
  (`scenesPerFrame=2` is the GXM scene ring) so contents persist; scene RT begun twice/frame
  (limit 2), 3 RT switches (limit 7), 4 display scenes (limit 8).
- **Post-aware cameras:** while `vita_post_active()`, `vita_screen_camera()` is zoom 1 and
  `makeCaveCam()` uses the PSP branch (`offset=(240,136)`, `zoom=2.25`); the final
  `EndTextureMode` + `v2d_grade_draw` is the only 2× step (top-down source `{0,0,480,272}`, no
  PlayOS V flip).
- **Fill-rate on SGX543:** the PlayOS 1.15r third glow ring + 128 texture pushed uncapped frame
  time to 18.764 ms (53 fps) — `GLOW_OUTER_R/A` now give Vita two rings (0.40r + 0.90r×0.28)
  while PlayOS keeps its third ring; lightmap downscale 1 costs ~0.94 ms over downscale 2.
  Never trust a vsync-locked `STATS` for headroom — build `CAVE_VSYNC=0` + `CAVE_PROFILE=ON`.
- **Boot cost of HD backdrop:** 512×272 NPOT uploads are linear, padded to 512×512 with CPU
  mips (1.4 MB / ~112 ms each); shared CPU bake 355 ms. `-DCAVE_HD_BACKDROP=0` is the fast-boot
  rollback (~627 ms).
- **Deterministic probes:** `t = frame/60.0f` + fixed seed make screenshots at a frame
  comparable across builds; capture the fallback arm at the same frame for parity.
- **Vignette bounds:** `cave_playos_screen_bounds()` is PlayOS-only; the Vita branch uses
  logical `0,0,480,272`.

Evidence: `/home/psvita/vita-work/cave-vita-evidence/polish/` (`baseline/`, `hd/`, `post/`,
`final/`, `perf/`, `probes/`).

### 4.13 PSP visual polish (sprint-005, implemented 2026-12-27)

`Makefile` `POLISH ?= 1` (default) adds `-DCAVE_PSP_POLISH`; `POLISH=0` builds bit-identical
title/cave/ttest PRXs to the T0 baseline (`cmp` equal). The `CAVE_PSP_POLISH` arm reuses the
shared PlayOS/Vita blocks, widened only where needed:

- `buildPlayosVignetteTexture` guard 4562 + PSP branch 4567 (`w=64,h=32` POT, 8,192 B 8888);
  `drawPlayosVignette` takes the existing `#else` bounds `0,0,480,272`; `drawPlayosDust`
  (36 additive motes, `CAVE_LIGHTS`-gated) unchanged.
- Draw order: title guard 5394–5396 (after `drawTitleHero`, before menu/sub-screens);
  `CAVE_TEST` 5880–5883 and `GS_PLAY` 5915–5918 PSP `#else` arms between `drawLighting(t)` and
  `drawHud(t,frame)` so HUD/menu stay bright.
- Init 5741 (`buildPlayosVignetteTexture()` after `buildFogTexture`, 8888 active before
  `buildBackdropTextures` sets 5551) and unload 6015.
- `GLOW_TEX_N` / `GLOW_OUTER_R/A` / `FOG_W/H` are **not** widened for PSP: 128×128 bilinear glow
  (CAVE_TEST 55.42 fps / title 52.40), 0.90r ring (59.17 / 53.74) and 256×64 fog (title 54.01)
  were measured over the 60 fps gate on PSP-1000 222 MHz and reverted; comments at the defines
  record this. PSP Street held 60 fps with all three.
- `make LIGHTS=0` warning cleanup: full `#if CAVE_LIGHTS` chains around lamp/campfire/torch
  locals (lamp 5149–5153 + 5156–5157, campfire 5164–5171, torch 5237–5243), 15 warnings → 0 on
  all arms.
- VRAM: final `requested=892932 used=2007552 free=89600 largest=56832 failures=0 evictions=0`,
  `RESIDENCY shadow=630784 evictions=0 failed=0`; `LIGHTS=0 POLISH=1` requested 598,020 / free
  384,512.
- Perf: see §3.4. Probes (frame 599, fixed seed, identical on both lanes): title corners
  25.7/15.7/3.2/33.6 → **16.6/10.2/2.9/22.9**, centre 44.3→42.9, menu bright mean 209.99→210.13;
  cave corners 54.6/11.9/24.3/46.5 → **42.4/10.3/16.0/31.6**, centre 49.9→47.8, panel
  199.65→199.46. Details/evidence: `docs/sprint-005-psp-visual-polish.md` §12 and
  `/home/psp/evidence/jungle-cave/sprint-005/`.

### 4.14 Experimental camera zoom (sprint-007, implemented 2026-12-27)

`main.c` 6510 lines, sha256 `566c69dc…`; device default binary `d8efb34d…`; full record in
`docs/sprint-007-experimental-camera-zoom.md` §12, evidence in
`/home/nikmes/playos-evidence/jungle-cave-playos/` (`z-*.png`, `probes.txt`).

- **Runtime zoom**: `viewZoom` (logic) / `viewZoomRender` (draw) next to baseline `ZOOM 2.25f`
  (`222–246`); presets `{2/3, 1, 4/3, 2}` (`ZOOM_PRESETS`), `zoomPreset`, `ZOOM_EASE_RATE 12`;
  `updateZoom` (`3399`, called from `updateGame` at `3201` before `updateCamera`) steps preset on
  L/R shoulder edges and eases with `1-expf(-12*dt)`, snapping `< 0.001`; log
  `ZOOM preset=%d k=%.3f view=%.3f` on preset change. Reset to preset 1 on `startNewRun`
  (`2971–2977`); persists across levels within a run.
- **Pixel grid**: `camera_apply_render` (`3271`) and `snap_world_px` (`3535`) use
  `q = viewZoomRender*view_pixel_scale()`; entity draws (bullets `4209`, fx `4226`,
  player/muzzle `4275`) compile under `#if CAVE_INTERP || CAVE_ZOOM`; `makeCaveCam` (`3366`),
  `drawWorld` culling (`3947–3948`), `buildFrameLights` (`4359`, pos `4393–4395`, radius
  `viewZoomRender/3`), `drawBackdropLayers` (`3903`, gameplay only) and the `CAVE_TEST`
  `CAVE FIRE` log (`4084–4085`) all read `viewZoomRender`. Title `tkz = 3/ZOOM` (`5355`) and the
  title backdrop (`driftScale > 0` → base `ZOOM`) stay unchanged.
- **Interpolation (120 Hz)**: `CavePrevState.viewZoom` (`3459`); `render_prepare` (`3480`)
  computes `viewZoomRender`; render loop calls `render_prepare` **before**
  `camera_apply_render` (`6428–6441`); `readInput` (`5864–5865`) maps
  `GAMEPAD_BUTTON_LEFT/RIGHT_TRIGGER_1`, `readInputLatched` (`5876`) latches the edges.
- **Options**: `CAVE_ZOOM` default ON all targets; `CAVE_ZOOM_TEST_INDEX` (0..3, default 1)
  measurement hook — tests (`CAVE_TEST`/`TITLE_TEST`/`FRAMES > 0`) lock the zoom to it; root
  `CMakeLists.txt` (`CAVE_ZOOM`, `CAVE_ZOOM_TEST_INDEX`), `Makefile` (`CAVE_ZOOM ?= 1`, `ZTEST`),
  `vita/CMakeLists.txt` (`CAVE_ZOOM`, `CAVE_ZOOM_TEST_INDEX`).
- **Measured (Ally)**: all 4 presets visually correct (`z-066x/1x/133x/2x.png`); L/R log lines
  `preset=2 k=1.333 view=3.000`, `preset=1 k=1.000 view=2.250`, `preset=0 k=0.667 view=1.500`;
  120 Hz + zoom `PRESENT fps=120 logic=60 dropped=0`, `preset=3 k=2.000 view=4.500`;
  `CAVE_INTERP=OFF` + zoom 60 Hz; `CAVE_TEST` `CAVE_ZOOM_TEST_INDEX=0` `l0=103/133,55`, `=3`
  `l0=308/133,55` (`154*k`), 16.673/16.670 ms, 59.98/59.99 fps; desktop 1× `CAVE_TEST` parity
  unchanged (`l0=154/133,55`, score 450/800). All PlayOS arms 0 warnings.
- **PSP**: 6 build arms (default / `CAVE_TEST` / `TITLE_TEST` / `CAVE_ZOOM=0` / `ZTEST=0/3`)
  0 warnings, preprocessed 0 PlayOS tokens; hardware measurement `blocked` (no console) so the
  zoom-out GE budget is unmeasured and no PSP cap was applied. `CAVE_INTERP=0` now uses the
  `snap_world_px` entity path at 1× too (per sprint §4.1).
- **Vita**: `blocked` (toolchain permission denied); only `vita/CMakeLists.txt` options added.

### 4.15 Gameplay HUD layout + HUD BAR option (2026-12-27)

`main.c` 6510 lines, sha256 `50fb3970…` (after the HUD tweak + OPTIONS toggle; still on top of
sprint-007):

- Removed the upper-left game-name labels (`hudTitleId`/`hudTitleShId`/`hudSubId`/`hudSubShId`,
  `hudInit`, and the `hudInit()` call); no `PSP_TextCache` usage remains in `main.c`.
- `drawHud` now draws a **horizontal transparent status bar** at the top-left (`hx = 10`,
  `hy = 8`, font size 10, no `DrawRectangle`/`DrawRectangleLines` plate): `CAVE %02d`,
  `CHICKS %02d/%02d`, `POTIONS %02d`, `SCORE %05d`, `%d FPS` left-to-right, each followed by
  `MeasureText(buf, 10) + 12` px; `snprintf` into a local 32-byte buffer. Text spans roughly
  x = 10..335 logical px at 480×272. The whole bar is guarded by `hudBarEnabled` (default 1).
- **OPTIONS menu** now has 4 items: `MUSIC`, `SOUND FX`, `HUD BAR`, `BACK` (`optSel` cycles
  `% 4`, left/right or confirm toggles items 0..2, confirm on BACK returns to title).
  `HUD BAR ON/OFF` toggles `hudBarEnabled`; only audio toggles call `applyAudioSettings()`.
  Setting is runtime-only like MUSIC/SOUND FX (defaults ON each launch).
- Intro label and level-complete overlay are unchanged (they are not part of the HUD BAR
  toggle); title/credits unchanged.
- `titleTestInput` updated: frame 40 toggles SOUND FX ON, frame 48 down → HUD BAR, frame 54
  toggles HUD BAR OFF, frame 60 toggles it back ON, frame 70 down → BACK, frame 76 back to title,
  then CREDITS/HIGH SCORE/START GAME shifted to frames 85/90/100/108/115/125/127/130. TITLE_TEST
  log now appends `hud=%d`. Desktop run: frame 49 `state=3 opt=2 sfx=1 hud=1`, frame 59
  `opt=2 hud=0`, frame 69 `opt=2 hud=1` (restored), states `0→3→0→2→0→1→0→4`, `DONE 150`.
- Verified: desktop `CAVE_TEST` 600 fixed-seed parity unchanged (level=1 score=450, frame 599
  `pos=(208.2,168.0) l0=154/133,55 score=800`, `DONE 600`); screenshots `hud-bar-desktop.png`,
  `hud-options-menu.png`, `hud-options-hudbar.png`; PlayOS device (`7ec87f5e…`), desktop and PSP
  default/`CAVE_TEST`/`TITLE_TEST` build 0 warnings; PSP preprocessed image 0 `playos` tokens.
  ROG Ally install/verification pending user go-ahead (do not launch without asking).

### 4.15 Depth pass 1 (sprint-008, implemented 2026-12-28)

`main.c` 7039 lines, sha256 `164486f8…`; gates `CAVE_DEPTH` (master) + `CAVE_DEPTH_FG`,
`CAVE_DEPTH_SHADOWS`, `CAVE_DEPTH_HERO_LIGHT`, `CAVE_DEPTH_MIST`, `CAVE_DEPTH_TINT` (always
0/1, `#if CAVE_DEPTH`, `#ifndef` defaults `main.c` 231–248; root `CMakeLists.txt` options
36–41, `_DEF` 82–111, defines 181–186; `vita/CMakeLists.txt` options + per-gate defines;
`Makefile` vars `CAVE_DEPTH=1`, `CAVE_DEPTH_FG=0`, `CAVE_DEPTH_SHADOWS=1`,
`CAVE_DEPTH_HERO_LIGHT=1`, `CAVE_DEPTH_MIST=0`, `CAVE_DEPTH_TINT=1` — PSP defaults FG/MIST 0
until PSP hardware measurement; PlayOS/Vita default all ON).

- **Foreground plane** (`3976–4141`): `fgTex` 512×128 RGBA8 + v2d mips (349,520 B) on
  PlayOS/Vita, 256×64 5551 (32,768 B, own `PSP_SetTextureFormat` 5551→8888 pair) on PSP;
  design canvas 256×64, top rows 0..23 stalactites+vines, bottom rows 40..63 rocks/ferns/
  grass; `buildForegroundTexture` 3998 (init 6740, unload 7003, log `FG plane 512x128
  scale=2`); `drawForeground` 4114: 1.35× parallax `camTX*1.35*viewZoomRender`, copies from
  the visible bounds (`cave_playos_screen_bounds` on PlayOS), 512×48 top at `y0+sway` /
  bottom at `y1-48`.
- **Shadows + y-sort** (`4260–4331`, `4572–4634`): `floor_y_below` (clamped ≤16 rows,
  T_ROCK/T_PLAT), `drawGroundShadow` (two 1-world-unit rects at `floorf(gy)-1/-2`,
  height-scaled `s`/`a`, hero 12/105, chick 8/85, potion 6/70), sprite helpers
  `drawPotionSprite` 4144 / `drawChickSprite` 4152 / `drawBulletSprites` 4161 /
  `drawFxSprites` 4178 / `drawPlayerSprite` 4194, `s_depthSort[105]` + `sortDepthItems`
  4309 (baseY asc, tie potion < chick < hero, idx), sorted pass then bullets/fx; gate-off
  path uses the same helpers in the original order.
- **Hero light** (`4761–4814`): appended in `buildFrameLights` after torches
  (`n < TORCH_MAX + 1`), `lights[TORCH_MAX + 1]`, `g_torchLightCount` 4660 keeps the glow
  loop torches-only; render hero pos `rPlX/rPlY` under `CAVE_INTERP || CAVE_ZOOM`; radius
  `110*flick*(viewZoomRender/3)`, colour `{255,176,104}`; ambient `{68,74,98}` under gate;
  `l0` (torch 0) unchanged.
- **Dust + mist** (`5278–5400`): `drawPlayosDust(t, depth)` — title `depth=0` legacy 36
  motes; gameplay `depth=1` 40 far / 20 mid / 10 near (2×2 + core) with camera parallax
  0.15/0.40/0.90; `drawGameplayMist` 5347 (`fogTex`; 2 bands PlayOS/Vita, 1 band PSP; two
  copies `off-512`/`off`).
- **Tints** (`3914–3930`): gameplay only (`driftScale <= 0`) `{132,148,182}` /
  `{178,182,200}` / `{96,100,124}` at both backdrop `DrawTexturePro` calls; title WHITE.
- **Order** (`renderScene` 6496): lighting → `drawGameplayMist` → `drawForeground` →
  vignette → dust → HUD in all 6 gameplay/`CAVE_TEST` arms; title arms untouched.

Measured on PCH-1000 fw 3.70 (v2d `v2d-a2a458b`): default `CAVE_TEST` 600 f clean
`STATS avg_ms=16.658 fps=60.03`, `FG plane 512x128 scale=2`, `uploaded 512x128 ... 349520
bytes`, `COUNT ... tex_live=12 tex_bytes=6401116 cdram=7476316/33554432` (baseline
6,051,596 / 7,126,796), sim lines identical, `live=0`, boot 1080 → 1121 ms (+41 ms);
uncapped 14.986 ms (66.73 fps) vs 14.241 ms (70.22 fps) OFF = +0.745 ms; `CAVE_DEPTH=OFF`
`cave_gp_000.png` and title/credits screenshots pixel-identical to pre-sprint;
`CAVE_POST=ON` 16.667 ms / 60.00 fps, `POST scene 480x272`, cdram 8,551,516; `CAVE_LIGHTS=0`
16.651 ms / 60.06 fps (FG built), cdram 6,226,356. PSP: build-only at `CLOCK=0`
(default/`CAVE_TEST`/`TITLE_TEST`/`CAVE_DEPTH=0`/FG+MIST arm/`LIGHTS=0 POLISH=0`/`CAVE_ZOOM=0
CAVE_INTERP=0`) 0 warnings; preprocess 0 PlayOS/Vita tokens; depth-0 preprocess 0 depth
tokens; PSP hardware + PlayOS build `blocked`. Evidence:
`/home/psvita/vita-work/cave-vita-evidence/depth1/`; sprint record:
`docs/sprint-008-depth-pass-1-foreground-atmosphere.md` §12.

### 4.16 Architecture refactor (sprint-011, implemented 2026-12-28)

The single 7,039-line `main.c` was split into a platform-free core and a platform HAL.
Note: line anchors in §1–§4.15 above refer to the pre-refactor single file and are
historical; locate symbols by file after this refactor.

- **Core layout (`src/`):** `main.c` (508 lines: boot, main loop, lifecycle event handler,
  pacing), `config.h` (platform selection Low PSP / Mid Vita / High PlayOS / Stub, capability
  macros + option defaults), `core.h` (constants/types/inline math), `state.h`/`state.c`
  (`CaveGame`, `CaveRender`, `CaveAssets`, `CaveUi`, `cave_state_init()`), `game.c`
  (`startNewRun`, `updateGame`), `save.c` (HAL save), `input.c`, `tests.c`, `scene.c`
  (single render order), `art/atlas.c`, `world/world.c`, `world/camera.c`,
  `render/{backdrop,foreground,entities,world,lighting,hud,fx}.c`, `ui/title.c`,
  `audio/audio.c`, `hal/hal.h`.
- **Platform backends (`platform/`):** `playos/hal_playos.c` (+ `playos_compat.*`,
  `rlpsp_light2d_playos.c`, `psp_counters_playos.c`), `vita/hal_vita.c`
  (+ `vita_compat.*`, `vita_post.*`, `rlpsp_light2d_vita.c`, `psp_counters_vita.c`),
  `psp/hal_psp.c` (+ `psp_counters.*`), `stub/hal_stub.c` (headless proof),
  `platform/include/platforms/rlpsp_light2d.h`.
- **HAL (`src/hal/hal.h`):** `HalCaps` + window/lifecycle/pacing/screen cameras/post/lightmap/
  save/profiling hooks (`hal_world_camera`, `hal_view_pixel_scale`, `hal_save_read/write`,
  `hal_lightmap_*`, `hal_frame_*`, `hal_lifecycle_poll`, …). Core never includes platform
  headers; `tools/check-core-guards.sh` enforces this.
- **Profiles (`src/config.h`):** legacy options remain valid (`CAVE_LIGHTS`, `CAVE_POST`,
  `CAVE_INTERP`, `CAVE_ZOOM`, `CAVE_DEPTH*`, `CAVE_HD_BACKDROP`, `CAVE_TEST`, `TITLE_TEST`,
  `CAVE_FIXED_SEED`, …) with per-platform defaults: PSP Low (HD off, post/interp off,
  downscale 2, depth `FG=0/MIST=0`, polish via `CAVE_PSP_POLISH`), Vita Mid (HD, downscale
  1, post grade off default, OGG audio, boot logs), PlayOS High (post shader device on,
  interp on, 60/120 Hz, lifecycle/pacing/atomic save), Stub.
- **Assets/tests/tools:** `assets/audio_data.h` (moved; Vita CMake generates
  `audio_data_ogg.h`), `tests/host/host_main.c` (host ctest with stub HAL), `tools/
  {check-parity,check-core-guards,build-matrix,capture-probes}.sh`, `baseline/` pre-refactor
  desktop CAVE_TEST/TITLE_TEST logs; `docs/architecture.md`, `docs/new-platform.md`.
- **Verified 2026-12-28:** build matrix OK (host/stub 0 warnings, ctest 1/1; PlayOS desktop
  + CAVE_TEST/TITLE_TEST + device 0 warnings; PSP default/CAVE_TEST/TITLE_TEST 0 warnings;
  PSP preprocess 0 platform tokens); desktop CAVE_TEST/TITLE_TEST logs match baseline;
  `cave_stub_game` runs `DONE frames 1`; device binary sha256 `81a85836…` (runtime not
  launched); Vita build blocked (`/home/psvita` permissions).

## 5. Traps / invariants for AI agents

1. **Build native only:** always `NATIVE=1`; this sample targets the PSPGU native 2D path
   (`GL_VERSION: 1.1 pspgu-native`). Clean after changing `FRAMES`/`DEBUG_FLAGS`.
2. **POT textures only:** PSP pads non-POT textures to 256×256; new textures must be powers of
   two. VRAM headroom is **89,600 B** with PSP polish (97,792 B at T0 baseline; the old
   130,560 B figure predates the fog texture), `largest=56832` fragmented by 8,192-aligned
   render-target promotion; every run must log `failures=0 evictions=0` and record `largest`.
3. **`ZOOM` coupling:** visible-area math (`halfW/halfH`), dead-zone margins (fractions),
   camera screen-pixel snap (`1/ZOOM`), light radius (`ZOOM/3`), and title backdrop compensation
   (`tkz=3/ZOOM`) all assume the current value. Changing `ZOOM` without all of them breaks
   pixel stability, lighting scale or title framing. Since sprint-007 gameplay uses runtime
   `viewZoom`/`viewZoomRender` (§4.14): title `tkz` and the title backdrop keep base `ZOOM`;
   camera snap, entity snap, culling, lights, backdrop gameplay and `makeCaveCam` must all read
   `viewZoomRender`; `updateZoom` runs before `updateCamera`; `render_prepare` runs before
   `camera_apply_render`; tests lock zoom to `CAVE_ZOOM_TEST_INDEX` (default 1).
4. **Title screen is not Camera2D:** logo (2×), hero (3×), menu positions and lightmap are fixed
   screen-space; only the backdrop uses the faked title camera. Title/idle hero frames (y=98,
   with lantern + shovel) and gameplay frames (y=36/62, free hands, lantern on pack) are
   separate sprite sets — keep both intact. Backdrop layers are stretched to
   512×272 anchored y=0 with no vertical shift — do not revert to bottom-aligned 512×256.
5. **DrawTexturePro semantics in this fork:** `dest.x/y` is the pivot and `origin` is the offset
   to the texture top-left at zero rotation (quad starts at `dest - origin`); positive rotation is
   clockwise. Hanging lamp example: `dest=(tx,ty)`, `origin=(6,0)`, rotation `-ang` makes the
   ring sit on the chain end. Getting this wrong leaves sprites detached.
6. **Rock autotile draw contract:** boundary cells draw only the edge tile at `(x-2, y-2, 16,16)`
   (transparent notches/padding, dark outline on air side only); interior cells draw only the
   fill tile. Drawing fill underneath edge tiles reveals blocky filled notches.
7. **Audio format:** `audio_creepy_cavern_xm` is an 8-channel XM converted from the user MOD
   because libmeaudio's MOD parser is 4-channel only; do not replace it with the `.mod` file.
8. **CAVE_TEST determinism:** `startNewRun`/`caveGenerate` seed comes from `GetTime()` + address
   in normal builds, but `CAVE_TEST` runs use a generated level 1 whose start room is fixed T0;
   positions/timings are asserted via logs. Re-run the full 600f script after physics changes.
9. **Frame rate traps:** the lightmap pass, additive glow and backdrop layers are GE-fill
   sensitive on the PSP-1000. Measure with `STATS`/`SPLIT` on both lanes after any draw change.
10. **Save in tests:** `loadHighScore`/`saveHighScore` are excluded in `CAVE_TEST` only
    (`TITLE_TEST` saves, which is how the Vita save roundtrip was verified); normal play writes
    `intothecaves.sav` in the hostfs first, then `host0:` (Vita: `ux0:data/VJCV00001/`).
11. **Dual-build rules:** keep all new Vita-only code under `vita/` and every shared-file edit
    inside `CAVE_VITA`/`PLATFORM_PSP` guards; PSP-preprocessed `main.c` must stay free of Vita
    tokens and compile with 0 warnings. Never set `V2D_TITLE_ID` after `add_subdirectory(v2d)`.
    Full contract, trap list and commands: §4.7–§4.8.

## 6. Related references

- Repo sample docs: `docs/samples/index.md` (feature and
  measurement history, images `psp_2d_jungle_cave.png` / `psp_2d_jungle_cave_gameplay.png`).
- Engine memory map / ledger: `docs/psp/memory-map.md`
  (search `psp_2d_jungle_cave` for the change ledger).
- Evidence: `/home/psp/evidence/jungle-cave/final-summary.md` and `run-*` captures/logs.
- PS Vita port sprint (closed, evidence, commands): [sprint-001-psvita-port.md](sprint-001-psvita-port.md);
  Vita build/shim notes: `vita/README.md`; evidence archive:
  `/home/psvita/vita-work/cave-vita-evidence/` (logs, `probes.txt`, 14 screenshots, VPK).
- ROG Ally / PlayOS port sprint (closed, evidence, commands):
  [sprint-002-rog-ally-playos.md](sprint-002-rog-ally-playos.md); PlayOS contract/traps: §4.9–§4.11
  above; evidence archive: `/home/nikmes/playos-evidence/jungle-cave-playos/` (logs, `probes.txt`,
  screenshots, `README.md`).
- v2d 2.2.0 lessons from this port: `LL-130`..`LL-133` and recipe
  `psp-sample-to-v2d-port.md` in `/home/psvita/vita-work/v2d/docs/`.
- PlayOS portability notes: `playos-memorymap` `08-gotchas.md` / `RECIPES/` (PlayOS raylib RT,
  pacing, lifecycle, devd deploy/screenshot/input) and `playos-raylib` skill.
