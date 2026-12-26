# Design & architecture memory map

Anchors are line numbers in `main.c` at commit `a1728af23` (`main.c` = 4712 lines).
Always re-check with `grep -n "<symbol>" main.c` before editing; line numbers drift.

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
multiplied over the scene plus additive radial glow.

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
`audio_creepy_cavern_xm` (180,963 B).

## 2. Runtime architecture

### 2.1 Frame loop (`main` 4570, loop 4618)

```
dt = 1/60 fixed; t = frame/60
[CAVE_TEST]   in = testInput(frame); if frame==340 testForceCollectAll();
              updateGame(dt,&in); if(!camInit) updateCamera(dt);
[else]        in = readInput() or titleTestInput(frame)   (TITLE_TEST)
              if GS_PLAY: updateGame(dt,&in) else updateTitle(dt,&in,t)
              if GS_PLAY && !camInit: updateCamera(dt)    (level-transition init)
if musicOk: UpdateMusicStream(bgm)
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
7. `drawHud` (screen-space): cached title/subtitle strings (`hudInit`), status panel, intro
   label, completion overlay.

Backdrop (`drawBackdrop` 3337): gradient + three 256×128 5551 textures (`bgLayer[3]`) drawn at
512×272 (horizontal wrap 3 copies, `bgSY = 272/128 = 2.125`, anchored y=0 so the full screen is
covered). Parallax factors `{0.10, 0.28, 0.55}` (far+mid, cave frame, foreground strips). Gameplay
drift 0 (moves only with camera); title drift `{2,4,7}` px/s compensated by `tkz=3/ZOOM` so it
matches the old ZOOM-3 speed. Foreground layer draws only source rows 0–19 and 110–127 (two
strips).

Title (`drawTitleScreen` 4156) is screen-space: gradient → 140 rain streaks → backdrop layers →
lightning bolt → rock logo (256×64 5551 texture, two lines "CREEPY CAVERN" / "CRAWL", per-letter
hash tilt/offset, rounded pebble stones, anchored decorations) → trembling torch + glow/embers →
lightmap (same 240×136 target, ambient + fill + torch) → hero (mirrored idle frames at atlas
y=98, drawn 3× = 54×72) → menu glow/tremble → BEST score. Title camera is faked by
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
| `x=f*20, y=36` (+ mirrored `x=(6+f)*20`) | player frames 0–5 (run 0–3, jump 4, rope 5), 20×26 slots, 18×24 content |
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

From PSP boot log (`VRAM [assets]`):

| Texture | Size / format | Bytes | Purpose |
|---|---|---|---|
| id 5 | 256×256 PSM3 (8888) | 262,144 | main atlas |
| id 3 | 240×136 PSM3 | 262,144 | 2D lightmap render target (downscale 2) |
| id 10 | 128×128 PSM3 | 65,536 | light2d support / falloff |
| id 2, id 4 | 64×64 PSM3 | 16,384 ×2 | glow / light support |
| id 6 | 256×64 PSM1 (5551) | 32,768 | rock title logo |
| id 7–9 | 256×128 PSM1 (5551) | 65,536 ×3 | parallax backdrop layers |

Totals: **requested 851,972 B**, used 1,966,592 B of reserved 1,114,112 B? (log fields:
`reserved=1114112 requested=851972 used=1966592 free=130560 largest=122368 failures=0`), 10
resident assets, 0 evictions / 0 reloads / 0 allocation failures. Texture format is switched to
`PSP_TEXTURE_5551` around backdrop/title creation and restored to `PSP_TEXTURE_8888` afterward.
Dominant RAM consumer besides the executable is the audio pool (`AUDIO: libmeaudio pool=1024 KiB`).

### 2.9 Audio, save, input

- `audioInit` 3791: loads `audio_jump_wav` and `audio_coin_wav` (`LoadWaveFromMemory`) and
  `LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, sizeof(...))`; ME sequencer path
  logged as `AUDIO: music fmt=xm path=me_seq`. `applyAudioSettings` 2668 starts/stops/volume by
  `musicEnabled/sfxEnabled`; `UpdateMusicStream` every frame if `musicOk`; `audioClose` 3828.
- Save: `loadHighScore` 2675 / `saveHighScore` 2695 use `intothecaves.sav` then
  `host0:/intothecaves.sav`; stores 3 ints (`highScore`, `highCave`, ...); compiled out under
  `CAVE_TEST`/`TITLE_TEST`.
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
10 frames. 200-frame build expected ~60 fps.

### 3.3 Perf budget (measured, latest)

- PSP-1000 (222 MHz default): CAVE_TEST 600f **16.683 ms / 59.94 fps**, work **5.048 ms**,
  swap 12.988 ms; title capture 600f **16.678 ms / 59.96 fps**, work **4.906 ms**, swap 13.131
  ms.
- PSP Street: CAVE_TEST 600f **16.677 ms / 59.96 fps**, work **3.008 ms**, swap 14.559 ms.
- Play build (`FRAMES=0`): `FRAME 60..840 fps 60` on both lanes.
- Artifacts: capture PRX 1,452,266 B; play PRX 1,443,878 B; EBOOT 1,444,242 B.
- New features must not break 60 fps on PSP-1000; watch `SPLIT work` and GE fill (full-screen
  quads are expensive — a 4-layer backdrop once dropped the game to 52 fps).

## 4. Traps / invariants for AI agents

1. **Build native only:** always `NATIVE=1`; this sample targets the PSPGU native 2D path
   (`GL_VERSION: 1.1 pspgu-native`). Clean after changing `FRAMES`/`DEBUG_FLAGS`.
2. **POT textures only:** PSP pads non-POT textures to 256×256; new textures must be powers of
   two. VRAM headroom is only 130,560 B (`failures=0 evictions=0` required).
3. **`ZOOM` coupling:** visible-area math (`halfW/halfH`), dead-zone margins (fractions),
   camera screen-pixel snap (`1/ZOOM`), light radius (`ZOOM/3`), and title backdrop compensation
   (`tkz=3/ZOOM`) all assume the current value. Changing `ZOOM` without all of them breaks
   pixel stability, lighting scale or title framing.
4. **Title screen is not Camera2D:** logo (2×), hero (3×), menu positions and lightmap are fixed
   screen-space; only the backdrop uses the faked title camera. Backdrop layers are stretched to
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
10. **Save in tests:** `loadHighScore`/`saveHighScore` are excluded in `CAVE_TEST`/`TITLE_TEST`;
    normal play writes `intothecaves.sav` in the hostfs first, then `host0:`.

## 5. Related references

- Repo sample docs: `docs/samples/index.md` (feature and
  measurement history, images `psp_2d_jungle_cave.png` / `psp_2d_jungle_cave_gameplay.png`).
- Engine memory map / ledger: `docs/psp/memory-map.md`
  (search `psp_2d_jungle_cave` for the change ledger).
- Evidence: `/home/psp/evidence/jungle-cave/final-summary.md` and `run-*` captures/logs.
- PS Vita port plan: [sprint-001-psvita-port.md](sprint-001-psvita-port.md).
