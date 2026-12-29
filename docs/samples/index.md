# Samples

Screenshots of every sample ported so far, captured on a PSP-1000 at 480×272. Each row keeps the sample name
beside its screenshot; the capture shown is the first of a byte-identical pair, and the second was required to
match before it was trusted. The page grows with [Phase 13](../psp/phases/13-samples-porting/index.md) and will
eventually cover all 227 upstream samples across the eight categories.

## PSP

Samples written for this port rather than ported from upstream raylib.

| Sample | Screenshot |
|---|---|
| `psp_showcase` | ![psp_showcase](images/psp_showcase.png) |
| `psp_2d_showcase` | ![psp_2d_showcase](images/psp_2d_showcase.png) |
| `psp_3d_pirate_seas` | ![psp_3d_pirate_seas](images/psp_3d_pirate_seas.png) |
| `psp_3d_endless_seas` | ![psp_3d_endless_seas](images/psp_3d_endless_seas.png) |
| `psp_2d_jungle_run` | ![psp_2d_jungle_run](images/psp_2d_jungle_run.png) |
| `psp_2d_jungle_cave` | ![psp_2d_jungle_cave](images/psp_2d_jungle_cave.png) |

**`psp_showcase`** — a stress demo for the 3D path as it stands after sprint 078. 400 lit, textured cubes ride a
sine wave under an orbiting camera, split into two merged colour runs (cool/warm), over a fogged checker ground,
with a 2D HUD. It draws about **24 fps** at 480×272 on a PSP-1000, with **2 merged draws** for the 400 cubes and
one per-object draw for the ground; the HUD reports the live count and frame rate.

Source: `psp-tests/samples/psp/psp_showcase/`. Build with `make` (runs until power-off) or `make FRAMES=600`
(stops after 600 frames, prints statistics and sleeps, which is what the capture workflow needs).

**`psp_2d_showcase`** — the 2D counterpart and the other half of the benchmark pair. 1,300 additive glow
particles in three arms, a 250-star field, a 160-particle hot core and 16 ring sprites, over a 40-band gradient:
about **1,566 sprites** drawn in **6 draws / 4 texture runs** per frame at **29.6 fps** (33.8 ms). The animation is
driven by the **frame index**, so frame N draws exactly the same scene on every build; the counters come from the
link-time `--wrap` harness (`draws`, `binds`, vertices), which is what makes a before/after comparison meaningful.

Source: `psp-tests/samples/psp/psp_2d_showcase/`. `make FRAMES=300` for the capture build, `make SPRITES=3000
STARS=0` to sweep the load.

**`psp_3d_pirate_seas`** — a native PSPGU 3D showpiece: pirate galleons and sloops sail a sunset open sea past two
islands with beacons and vegetation — a large main island in the mid-ground and a nearer low-poly island off the
starboard bow — viewed from a **close chase camera** behind the lead galleon. Sculta-authored
models (with a `ship_far` LOD for the distant ships) carry **Verlet cloth-simulated sails** (each sail a pinned
4×3 grid solved at ~30 Hz with structural/shear constraints and gusty wind, repacked per update into its baked GE
entry via `rlpspBakedUpdate` so it still draws through the fast instanced GE path; the `ship_far` LOD keeps static
sails) and use **PBR-style metallic-roughness materials** mapped onto
the GE fixed-function pipeline: cool ambient, a warm sun key and a soft camera-facing fill give lit/shadow
separation, roughness maps to bounded Blinn-Phong shininess, metal F0 stays unclipped (gold/iron sheen instead of
white-hot spots), sails carry a warm backlit emissive, and a shared tiled detail map with box UVs adds weathered
grain/mottling/pores (the PSP GE has no programmable shaders; one shared detail texture avoids the ~80 µs per-bind
GE state cost). The sea is a camera-aligned **Gerstner-wave** (trochoidal)
ocean with horizontal orbital displacement, analytic normals, an inverse-displacement sampler for hulls/buoys/
wakes, **buoyancy** spring-damper heave/pitch/roll, and **Jacobian crest foam** (surface-compression driven
overlay on its own denser camera-aligned 15×12 grid with a tileable lacy crest texture, so foam reads as scattered
streaks instead of large faceted plates). The water is **depth-absorbed** (Beer–Lambert-style transmittance along
the view ray drives per-vertex alpha and turquoise-to-deep-teal tint) and drawn transparent over a procedural
**sea floor** of sand, dunes and shallow sandbar/reef shelves so the sand shows through in the shallows. The
islands and their plantation are authored as Sculta models (`island`, `island_low`, `palm_low` — 60 verts — and
`tree_low`) and baked once at load into the existing `island` and `palm` model parts as combined world-space
geometry (`mergeModelInstances`), so the 15 vegetation instances (a neat two-row palm plantation plus tall palms
and broadleaf trees on the main island; palms and trees on the far island) and both islands cost no per-frame
instance draws: the driver's `DrawMeshInstanced` costs one GE draw per instance and the GE vertex path has only
~2–3k lit vertices of headroom. Island placement keeps every ship lane clear, and the far island sits inside the
42–150 m fog range so it keeps detail instead of fading to a flat fog silhouette. Ships
sail fixed-depth lanes that wrap off-screen, so the scene loops seamlessly and never empties out. Rippling Jolly
Roger flags, cannon broadside flash/smoke and foam wakes, additive lantern/beacon glows, drifting sky clouds,
`PSP_TextCache` HUD and procedural ocean/wind/rain/thunder/cannon audio on the libmeaudio ME stream complete it.
A **22 s weather cycle** drives a storm phase: the sky, sea and lighting darken and cool and the 2D cloud
quads cross-fade into a **raymarched storm cloud deck** — a fixed-point volumetric march through a 38–105 m
cloud slab (wind-drifted bilinear density field × vertical profile, front-to-back opacity/light
accumulation) rendered into a 36×12 sky plate two rows per frame and uploaded to a GE bilinear texture;
64 slanted rain streaks fall across the screen, raindrop impacts spawn expanding 3D ripple rings on the water surface
(104°-sprite foam/ripple atlas, so they stay in the wake-foam batch), and deterministic **fractal lightning**
strikes roll through: each bolt is generated once per strike by recursive midpoint displacement (depth-5 main
channel with recursive child forks, amplitudes shrinking 0.52x per level), cached as ~60–120 line segments, and
drawn during the double-pulse flash with additive batched GL_LINES (blue glow pass + white-blue core), followed
by delayed low-passed thunder. The 2D cloud quads fade out by 25% storm while the raymarched plate fades in, so
the two cloud layers never double-fill the frame during transitions. The procedural audio mix was softened
(-7 dB surf, gentler low-passed wind, lighter rain hiss and shorter thunder tail) and `AUDIO_BUF` is 2048 so
storm refills stay inside the frame. It holds
**60 fps** in continuous play (`avg 16.70 ms` / 59.87 fps over the 600-frame capture, VSYNC=1; 49 of 51 continuous
samples at 60 fps with two 58 fps samples at the cloud-crossfade/audio-refill transitions; uncapped 14.89 ms) at
480×272, with **~100 GE draws/frame** and `work 11.75 ms`; pad controls orbit/zoom the chase camera, X/SQUARE
fire, TRIANGLE resets.

Source: `psp-tests/samples/psp/psp_3d_pirate_seas/`. Build with `make` (FRAMES=600 VSYNC=1 capture run) or
`make FRAMES=0` for the continuous playable build; `make AUDIO=0`, `make TRIG_VFPU=0`, `make USE_PSP_RAYMATH=0`
and `make PROF=1` select the control/profile arms.

**`psp_3d_endless_seas`** — an **endless procedural ocean** you steer yourself, built on the same native PSPGU
pipeline. You drive a galleon with the analog nub (or D-pad): up/down is throttle (up to 11 m/s, slow reverse),
left/right is rudder (yaw rate scales with boatspeed), and the **chase camera stays locked directly behind the
stern** — 29 m back and 0.34 rad above the horizon, position and look target sprung so turns swing the view while
the bow stays centred; X fires the broadside and TRIANGLE drops speed. Everything ahead streams around the ship
with no world edge:
- **Ocean**: the camera-aligned 21×13 Gerstner-wave grid with analytic normals, horizontal orbital
  displacement, Jacobian crest foam and depth-absorbed water over a procedural sea floor, all evaluated from
  world coordinates so sailing forever never repeats or ends. The swell is a real open-ocean set — a 40 m
  primary swell, an 18 m cross sea and 8 m chop (amplitudes 1.55 / 0.85 / 0.38 m, steepness sum 0.92, 3.2 m
  orbital displacement inverted with 3 fixed-point steps for buoyancy). The floor sits at ~10–14 m so deep
  water is solid blue instead of showing sand everywhere; every island in the 115 m near list raises a shelf
  into the shallows (clamped −1.2 m), so only approaches show turquoise water and sand, and the floor mesh
  compacts out the deep triangles. Water fog is disabled for the water pass (it turned the mid sea into a
  brown haze); instead the per-vertex colour blends deep blue → magenta dusk → horizon gold following the sky's
  own sunset gradient, brightness-modulated by wave facets, over a neutral grey ripple map (a coloured ripple
  map skewed the warm reflection brown). Waves never fade with world position, so the sea stays alive in every
  direction.
- **Procedural islands**: a deterministic hash of each 120 m world cell decides whether an island exists
  (36 % of cells), whether it is a **big rocky island with watchtower/foliage** or a **low-poly islet**, and its
  position (inside 30–70 % of the cell), yaw and scale. A pool (up to 48 islands within 400 m) is sorted
  near→far and rebuilt whenever the ship has moved 32 m; each frame it is culled by 320 m range and the
  horizontal FOV cone and split into two instanced draws. Palms and a broadleaf tree are merged into the
  island models at bake time (`gen_models.py` composites `islet_grove` 348 v and `island_grove` 1,214 v, from
  `island_low`/`island` plus `palm_low`/`tree_low`), so vegetation adds no per-tree draws.
- **Streaming ships**: the player galleon plus two cloth-sailed sloops and two distant `ship_far` sails live in
  the same unbounded world. NPC ships sail hashed crossing headings, arc gently, steer away from islands and
  each other, and respawn deterministically ahead of the player when they fall more than 260 m away or 120 m
  behind. A start picker searches cell centres for a big island 65–115 m ahead with 40 m clearance and aims the
  bow slightly off it, so the first view opens on a palm-lined island beside a sloop.
- **Feel**: hulls heave/pitch/roll on wave samples at bow/stern/port/starboard, scrape and slide along island
  shores (heading deflects off the inward normal), and separate from each other; cloth sails are repacked per
  update via `rlpspBakedUpdate`, storm cycle (raymarched cloud deck, fractal lightning, rain, ripples, thunder)
  and procedural ME audio carry over from `psp_3d_pirate_seas`.
It holds **60 fps** at 480×272: the 600-frame VSYNC=1 capture averages **16.716 ms / 59.82 fps**
(`work 12.949 ms`, ~100 GE draws/frame), a driven autopilot run averages 16.723 ms / 59.80 fps (heave −2.2…+0.4 m,
pitch ±0.31 rad, roll ±0.22 rad), the uncapped 420-frame profile runs at 15.27 ms, and a continuous playable run
logged 39/41 FPS samples at 60 fps with two 59 fps samples at the storm-transition windows.

Source: `psp-tests/samples/psp/psp_3d_endless_seas/`. Build with `make` (FRAMES=600 VSYNC=1 capture run) or
`make FRAMES=0` for the continuous playable build; `make AUDIO=0`, `make TRIG_VFPU=0`, `make USE_PSP_RAYMATH=0`
and `make PROF=1` select the control/profile arms; `make CLOCK=333` is the PSP-1000 (Lane A) build — it calls
`scePowerSetClockFrequency(333,333,166)` **after** audio init (calling it before `InitAudioDevice` stalls the ME
startup) and takes a PSP-1000 from ~31 fps at the default 222/111 MHz to 60 fps, matching the PSP Street's
333/166 MHz default; `make DEBUG_FLAGS="-DAUTOPILOT"` turns on the scripted helm test arm (`AUTODBG` / `AUTOCAM`
/ `AUTOISL` / `SLOW` logs) and `make DEBUG_FLAGS="-DTEST_SHELF"` parks the ship beside the first big island for
inspecting the shallow shelf.

**`psp_2d_jungle_run`** — an **infinite 2D side-scrolling jungle runner** with parallax scrolling, built for
the native PSPGU 2D path (`PSP_BATCH=1`, ~21 GE draws/frame, **work 2.75 ms** at 60 fps on the PSP-1000 at
its default 222 MHz, no clock bump). Every asset is generated at boot into one 256×160 RGBA atlas (160 KiB
VRAM): six 12×16 runner frames (four run, jump, dead), four **outlined high-contrast obstacles** (bright
blue-grey rock, warm orange-brown log with cut face, ochre stump with cut top, lime/berry thorn bush), banana
pickup, leaf particle, four cloud sprites, tileable strips for far mountains / mid hills / jungle canopy / near
trees, ground tile, foreground frond strip, bushes/fern silhouettes, ground decorations (tufts, flowers,
pebbles) and ground shadow sprites. Obstacles and the runner carry a 1-pixel dark outline, bright saturated
palettes and a soft shadow ellipse on the grass so they read clearly against the green layers.
- **Parallax via Camera2D**: a 240×136 virtual canvas at **zoom 3 with offset y = −136** (ground top at screen
  y=176) — the 1.5× zoom makes every sprite, obstacle and parallax tile 1.5× bigger while the gameplay logic
  stays in the same logical coordinates. One `Camera2D` per layer scrolls its target at that layer's factor:
  two cloud bands (0.04 / 0.09 + slow drift), far mountains 0.14, mid hills 0.27, jungle silhouette 0.45, near
  trees 0.65, gameplay + ground 1.0, foreground fronds/bushes/leaves 1.35. Layer targets are rounded to logical
  pixels so the pixel art stays crisp at integer 3× scaling.
- **Procedural background trees** (16 unique skeletons generated at boot from a clock-seeded RNG,
  baked into a 256×96 RGBA tree atlas): recursive branching (L-system-style rewrite — each limb
  splits into 2–3 jittered, shorter, thinner children for oak / tall / emergent species),
  biased random-walk curved trunks and quadratic-Bezier drooping fronds for palms, tiered
  horizontal branches for the emergent species, leaf clusters at branch tips and per-tree
  palettes (fresh green, yellow-green, teal, olive) with haze mixing for the mid-distance
  row. Trees stream as individual sprites on two parallax layers (mid 0.50 small row, near
  0.65 large row) with hashed gaps/positions/variants, so each launch gets a fresh jungle
  backdrop.
- **Audio**: CC0 rFXGen jump (`spring.wav`) and collect (`coin.wav`) sounds embedded from
  upstream raylib example resources and loaded in memory (`LoadWaveFromMemory` +
  `LoadSoundFromWave`); background tracker module `mini1111.xm` ("i wANNA wALk wiTH U" by
  tPORt, Mod Archive Distribution license — royalty-free with attribution) played through
  the ME sequencer (`LoadMusicStreamFromMemory`, `AUDIO: music fmt=xm path=me_seq`).
- **Endless procedural world**: obstacles/bananas are streamed ahead from a deterministic hash per spawn step
  (types weighted over rock/log/stump/bush, occasional pairs, banana arcs at jump apex over obstacles, gaps
  sized for the jump arc at max speed); ground details, foreground bush/fern placements and drifting leaves are
  hashed per world chunk. Restarting replays the same layout (deterministic), and the game auto-restarts 3.2 s
  after a crash so an idle console keeps running.
- **Gameplay**: auto-runner ramps 80 → 158 logical px/s over the first ~5500 px; jump with X / D-pad up
  (gravity 900, jump 230 → 29 px apex, 0.51 s airtime); score = distance + 10 per banana; AABB hit vs obstacles,
  dust and banana-spark particles, crash overlay with score and X/START retry; static HUD labels via
  `PSP_TextCache`, dynamic score via `DrawText`.
It holds **60 fps** at 480×272: after the 1.5× scale-up and procedural tree/audio additions, 600f VSYNC=1
with the autopilot bot averages **16.685 ms / 59.93 fps** (`work 2.424 ms`, ~21 draws/frame, 5 jumps,
11 bananas, 0 deaths, score 225), ME audio reports 0 underruns / 0 clips (`me_seq=1`, 16 voices), and
continuous play on both the PSP-1000 (222 MHz default) and PSP Street logs `FRAME 60…360 fps 60`.

Source: `psp-tests/samples/psp/psp_2d_jungle_run/`. Build with `make` (FRAMES=600 VSYNC=1 capture run) or
`make FRAMES=0` for the playable build; `make VSYNC=0` uncapped; `make CLOCK=333` for a PSP-1000 clock bump;
`make DEBUG_FLAGS="-DAUTOPILOT"` enables the scripted jump bot (`AUTODBG` every 120 frames).

**`psp_2d_jungle_cave`** — **"Creepy Crawler"**, a polished **Spelunky-style cave explorer** built
on the native PSPGU 2D path (`PSP_BATCH=1`, **boot-free work ~4.6 ms** in gameplay / **~6.0 ms**
on the title at 60 fps on a PSP-1000 at its default 222 MHz, no clock bump; PSP Street ~2.7 ms
gameplay / ~3.6 ms title; `POLISH=1` default adds a 64×32 vignette + 36 dust motes, VRAM free
89,600 B). World pixel art is authored at **1.5× art detail** (18×18 art-texel tiles on a
12×12 logical grid, 18×24 player): at **Camera2D zoom 2.25** one art texel maps to
**1.5×1.5 screen px** (visible art grid **320×181** inside the 480×272 screen), so tiles draw
at **27×27 px**, the player at **27×36 px**, and the visible view is **~213×121 logical px =
17.8×10.1 tiles** (up from 13.3×7.5 tiles at zoom 3). Everything is generated at boot into one 256×256 RGBA atlas
(256 KiB VRAM): four seamless 18×18 dark rock **fill** variants (18..89,18), 15 exposure-mask
24×24 rock **edge tiles** × 3 variants (18×18 cell + 3-art-px pad, rows y ≥ 128, 10 per row),
wooden one-way platform, braided
rope, clay pot, four 18×18 wall-torch frames (left/right wall mount × two flame frames: iron
wall plate + arm, angled wooden stick, cup, flame), an 18×18 hanging oil-lamp body, two 12×12
chick frames, 9×15 potion flask, six 18×24 player frames (four run, jump, rope climb) in 20×26
slots plus six mirrored left-facing copies with a 1-pixel dark outline, three gameplay-only
hero slots at (180/200/220, 62) (idle exhale/inhale without shovel, alternate climb frame),
and decoration sprites:
two 18×18 hanging vines, three 18×18 floor plants (grass tuft + flower, fern, red-spotted
mushroom), two 18×6 moss strips, two 24×15 lying skeletons (skull + ribs/spine, skull + crossed
bones) and two 18×15 treasure chests (closed, open with gold glint).
- **Autotile rock that blends** (re-worked from the `/tmp/cave-tiles.png` reference sheet):
  the rock vocabulary is a near-black slate mass with sparse wrapped rounded pebble ovals —
  no tile border — and exposed faces made of rounded blue-slate cobblestones. **Interior**
  rock cells (rock on all 4 sides) draw one of four seamless 18×18 fill variants (dark
  slate 44–66 base + wrapped pebble blobs of (34,36,54) / (78,82,104) + specks, subtle
  236–251 brightness tint). **Boundary** rock cells (4-bit exposure mask N/E/S/W = neighbour
  is air) draw one baked **24×24 edge tile** (18×18 cell + 3-art-px transparent pad, 3
  variants per mask picked by cell hash) at 16×16 logical px offset by (−2,−2), so cobbles
  protrude up to 2 logical px into the air and small notches between stones let the backdrop
  show through: top faces get bright cobbles ((168,192,220) highlight / (120,146,184) lit /
  (76,96,130) shadow / (34,42,62) seam), left faces lit slate cobbles, right faces and
  undersides darker stones, plus larger corner cobbles (NW brightest) and 1-px dark outline
  ((20,22,34)) on the air side only, so unexposed cell edges join seamlessly. A few small
  interior pebbles are scattered just inside each exposed face. Result: floors, ceilings,
  walls and stacked rock have a lumpy cobbled silhouette instead of a straight tile grid;
  moss strips (12×4) still overlay a quarter of top faces. One draw per rock cell (was two
  for boundary cells).
- **Title screen & menus**: a separate 256×64 **5551** texture holds the two-line rock logo
  **"CREEPY" / "CRAWLER"**, built from 5×7 block glyphs where every block is a **randomly
  rounded pebble-like rock**: 2–4 of the stone's corner texels are cut per block (chosen by
  the block hash) so the dark rock outline wraps each rounded stone and the square corners show
  the backdrop instead, with lit top/left bevels, dark bottom/right, specks and moss; line 1
  "CREEPY" (6 letters) uses smaller 3×3-px stones (6×6 px on screen), line 2 "CRAWLER" (7
  letters) keeps the big 4×4-px stones (8×8 px on screen); per-line glyph advances are
  tightened (`TITLE_ADV` 16 / 21 texels vs the 15 / 20-px glyph width) so the letters nearly
  touch, and "CREEPY" is seated directly on top of "CRAWLER" (line tops y=46 / 92) sharing the
  same quake translation; drawn at 2× over the drifting parallax backdrop.
  **Each letter is drawn as its own quad with a small random tilt** — every letter leans 2.0–5.5°
  left or right and sits higher or lower (hash-chosen per letter, e.g. R in CRAWL +5.1°,
  W −3.4°, V −4.2°, N +4.4°; line-1 offsets scaled by 17/22) so the words read as hand-stacked
  stone; the decorations on the letters (moss, vines, grass, ferns, skeletons) are
  anchored to their letter and follow its tilt — and the shared quake translation too, so
  every moss, grass, fern, vine and skeleton shakes together with the letters and
  the torch. **Idle hero**: the lantern-and-shovel cave explorer (redrawn after the reference
  prospector: wide-brim brown hat, long grey beard, teal coat, gold-buckled belt, canvas
  backpack, brown boots, glowing hanging lantern in the back hand and a planted shovel in
  the front hand — the title/idle sprite) stands at the bottom right of the title
  screen (mirrored atlas idle frames at y=98, drawn 3× = 54×72 px, crisp after the lightmap)
  with a soft ground shadow under his boots and cycles postures every 11 s: stand (slow
  3.2 s breathing: exhale frame → inhale frame with the upper body 1 texel higher) → scratches
  his head (two hand-jitter frames with a squint, shovel planted) → hand on hip looking up →
  resting both hands on the shovel → stand. Six new 18×24 idle frames (+ mirrored copies) were added to the free atlas band
  y=98..123 (the title screen has no BEST label and no bottom hint text; high score stays on
  the HIGH SCORE screen). **Gameplay sprite** keeps the same
  explorer look but has **free hands (no shovel)** with the lantern hanging on the pack: the
  4-frame run cycle (0-3) swings arms and legs naturally (front leg / passing / far leg /
  passing, opposite arm swing, lantern bobbing), jump (4) has tucked legs and arms out, and
  rope/ladder climb (5) grips with both hands; a dedicated **alternate hand-over-hand climb
  frame** at atlas (220,62) toggles with frame 5 while climbing (distance-driven), and
  **gameplay idle breathing** uses two gameplay-only poses at atlas (180,62)/(200,62) — exhale
  ~0.9 s, inhale ~1.4 s (upper body 1 texel up, legs planted), 3.2 s cycle — mirrored at draw
  time with a negative source width for left-facing poses.
  The first line "CREEPY" carries moss on the C and R, a grass tuft on the first E and a
  skeleton lying across the Y; the second line "CRAWLER" shudders slowly and
  smoothly like a small earthquake (gentle 0.5–1.3 Hz sines with a slow 0.9 rad/s envelope,
  integer ±1–2 px steps) together with its moss on the C and W, vine over the L, fern on the
  E, moss on the final R and the wall torch mounted on the right end of that
  R; "CREEPY" rides the same quake translation, and gusts above 0.55 add a 24 Hz ±0.8 px
  flutter. The
  torch's **trembling light** uses stronger flicker (0.90 + 0.07sin11.3t + 0.05sin26.7t +
  0.035sin4.7t), radius/brightness pulses, ±7 px position jitter, the same 240×136 downscale-2
  lightmap as gameplay (ambient (72,78,102) + a soft fill light + the torch, torch colour
  (255, 150·k, 62·k) capped at k 1.0 so the hot core is a warm fire orange) and an orange additive
  radial glow (core (255,194,86) → edge (255,132,44), alpha 40+g·0.24 capped at 120), plus 8
  rising embers; the wall-torch flame palette is warmed (yellows/whites shifted to orange).
  A **campsite campfire** sits on the right side next to the hero on a **cobblestone rock floor
  ledge** (five 2×-scale rock edge tiles: 48×48 px each with the 18-art-px cell = 36 px, top
  surface y=252, left tile with its rounded west face mask N|W, the rest top-only mask N;
  `drawTitleFloor` draws it before the lightmap so the campfire light warms the stones; campfire
  at x 357..387, ground y 252, 30×30 px two-frame campfire sprite alternating at 9 Hz, ground
  shadow, 5 drifting smoke puffs, 6 flame licks and 4 rising embers drawn crisp after the
  lightmap) with its own
  trembling warm light in the title lightmap (radius 178·flicker, colour (255, 146·k, 54·k),
  12.7/27.3/5.1 Hz flicker, ±2.5/1.8 px jitter) and a matching additive radial glow
  (0.40 r / 0.74 r passes); the campfire is rendered via `drawTitleCampfireScene` /
  `drawTitleCampfireEmbers` helpers. A **top-left ceiling rock ledge**
  (3 rock edge tiles at 2× art scale, 48×48 px, cell top y=−24 so underside cobbles show at
  y≈0..18, masks S|W / S / S|E) and a matching **top-right ceiling ledge** (x 372/408/444,
  masks S|W / S / S) are drawn before the lightmap by `drawTitleCeilingTiles`; they carry the
  **swinging hanging oil lamp** and the logo's **suspension chains**. The lamp hangs from
  anchor (48,12) on a 22 px chain following the pendulum angle `0.30 sin(2.6t+0.7) + 0.09
  sin(5.6t+1.2)` rad plus wind push, 30×30 `rcLamp` body rotated with the chain and drawn
  crisp after the lightmap (`drawTitleLamp`) so it hangs and swings over the title; it adds a
  fourth trembling warm light to the title lightmap (radius 175·flicker, colour (255, 150·k,
  62·k), 9.7/21.3/4.1 Hz flicker, ±1.5/1.0 px jitter) plus additive glow (0.40 r / 0.74 r).
  Two **chains** (`drawTitleChain`: 2×2 grey links every ≤3 px) run from the ledges at
  (108,18) and (402,18) to the rotated top-centre of "CRAWLER"'s C and final R
  (`titleLetterTop`), drawn behind the letters so they follow the quake and wind. The
  background weather adds **140 rain streaks in two depth groups** drawn before the scrolling
  backdrop layers (so the rock silhouettes hide them and they only show through gaps): near
  drops (3/4) are 4–7 × 1×3 px segments at 170–260 px/s with alpha 175–255, far drops (1/4)
  are 2–3 segments at 110–170 px/s with alpha 95–165; each streak fades from a faint tail to
  a bright head and always falls downward at a calm pace with a gentle consistent lean
  (`-1.2 + (s3−0.5)·0.5` px per 3 px y). A **soft drifting fog layer** (`buildFogTexture`:
  tileable 128×48 RGBA fBm noise, 3 octaves, edge-faded) is stretched into three
  alpha-blended bands (y 44/116/190, h 72/90/82, base alpha 38/52/64, speed 5/9/14 px/s + wind
  travel) that scroll seamlessly as two 512-px copies each, breathe ±3 px vertically and
  brighten with lightning (`+30·flash`); `drawTitleFog` runs after the backdrop layers and
  behind the logo/menu/hero, and credits keep the mist. There is a **lightning strike every ~5.2 s** (fast attack + decay double
  flash that lifts the lightmap ambient to cool blue-white and reveals a jagged bolt behind the
  logo); every strike also plays a **procedural thunder crack-boom** (synthesized at boot: 2.0 s
  mono 22.05 kHz 16-bit, two high-passed noise cracks at t=0 and 0.21 s matching the double
  strike, then a rolling low-passed rumble with sub-bass thump and decaying echoes, normalized
  to 0.88 peak, 88 KiB heap; `genThunderSound` -> `sThunder`/`thunderOk`, loaded with
  `LoadSoundFromWave`). `updateTitle` detects each strike crossing `floor((t+1.7)/5.2)` and
  plays it when SOUND FX is enabled (title and credits; sound is off by default); the boot log
  now reads `CAVE audio jump=1 coin=1 music=1 thunder=1 xmBytes=180963`. **Dynamic wind**: a
  signed 1D Perlin force (`titleNoise1` gradient noise; `titleWindAt` = 0.58·n(0.33t+3.1) +
  0.30·n(1.05t+17.3) + 0.16·n(2.70t+41.9), clamped ±1) drives a layered response every title
  frame: it pushes the whole rock logo downwind (+2.6 px x, +0.8 px y, plus the 24 Hz flutter
  above 0.55), adds to the lamp pendulum angle (±0.62 rad, total clamped ±0.9 rad, with a 9 Hz
  flutter), bends campfire smoke puffs, flame licks and embers sideways, nudges the rain
  sideways a little (wind drift ±0.4 px per segment plus `titleWindTravel·0.25` clamped to
  ±3000 px; the rain never moves upward or reverses) and, above |wind| 0.08, reveals a visual
  feedback layer: 26 translucent horizontal gust streaks (alpha 16–70, length 8–30 px) and 18
  blown olive/brown leaves drifting down and across the lower screen (`y` loops 150–245 at
  10–24 px/s), both moving with the accumulated wind travel so direction and strength read at
  a glance (credits keep the wind, rain, fog, lamp, campfire and hero). Menu: **START GAME**, **OPTIONS** (music ON/OFF, sound FX ON/OFF),
  **CREDITS** (enter transition: the menu accelerates leftwards out of the screen and the
  hanging rock logo - letters, chains, decorations and torch - accelerates upwards out of
  the screen, both using cubic ease-in `p³` over `CREDITS_INTRO_DUR` 0.75 s; the torch light
  rides up with the torch and fades out with `1-p³`; the credit text starts only after both
  are gone; the storm backdrop, rock floor ledge, campfire (with its light/glow/embers),
  both ceiling ledges + hanging oil lamp and the idle explorer hero stay on screen while the
  credit lines - procedural art, rFXGen CC0 SFX, the Creepy Cavern Crawl track - scroll up
  slowly from the bottom of the screen at 16 px/s, looping, as a column centered in the
  left part of the screen (center x=120; each line centered to the others via
  `xLine = floor(cx - MeasureTextEx(...).x/2)` clamped to >=4 px; title line 12 px, body
  lines 10 px - `DrawText` clamps 9 px to 10 px - leaving the right-side campfire and hero
  clear), with no fixed hint text; lines are drawn via `DrawTextEx` with a fractional y and
  the default font texture switched to BILINEAR while credits scroll, fixing the 1-px
  stepping of the old `floorf(yy)` path (16 px/s = 0.267 px per 60 fps frame))
  and **HIGH SCORE** (best
  score + best cave, persisted to `intothecaves.sav` when writable); D-pad up/down moves,
  X/START selects, Circle goes back. The four menu items are **left-aligned in a column on the
  left side** of the screen (x=24; y 166–236: START GAME / OPTIONS / CREDITS / HIGH SCORE) in
  bright yellow; the selected item has **no box or bullet** — it is
  drawn with a soft additive glow halo (4 edge + 4 diagonal additive text passes) and a smooth
  in-place scale pulse (10.0–11.4 px via 0.5 + 0.5·sin(4.6t), anchored at the left x=24) so it
  is easy to spot.
  Scoring: chick +100, potion +50, cave clear +250; the
  gameplay status panel shows CAVE / CHICKS / POTIONS / SCORE / FPS and the completion overlay
  shows the run score. A `DEBUG_FLAGS="-DTITLE_TEST"` build steps through every menu screen and
  starts a run automatically (logged `TITLE TEST frame=… state=… menu=… opt=… music=… sfx=…`;
  it opens with `music=0 sfx=0` by default and frame 40 flips SOUND FX to `sfx=1`);
  TITLE_TEST opens CREDITS at frame 80 and closes it at frame 95 (inside the 0.75 s
  transition, so no credit text yet); the transition and scrolling are verified with a
  temporary longer credits hold build (credits held to frame 805, FRAMES=700): frame 105
  capture shows the menu slid left and the logo moved up mid-transition; frame 430 shows the
  credits scrolling with each line centered around x=120.)
- **Level method (Spelunky rooms)**: a 4×4 grid of 10×8 tile rooms (40×32 tiles = 480×384 logical
  px, multiple screens). A randomized **Kruskal spanning tree** over the 16 rooms (24 grid edges,
  Fisher-Yates shuffled with a per-level xorshift RNG) picks 15 connecting edges, each setting exit
  bits `L/R/U/D` on both rooms; ~22 % of the remaining edges are added as loop shortcuts. Rooms are
  stamped from 8 hand-designed ASCII templates (`#` rock, `.` empty, `=` one-way platform, `R` rope,
  `P` pot, `H` ladder), then doorways are carved (2-tile-high passages at floor+2 on horizontal exits) and
  vertical exits get a 2-tile-wide shaft with a **continuous rope spanning both rooms** (rope runs
  rows 0–5 / 1–7 / 0–7 per exit mask, so the upper room's rows 6–7 and the lower room's rows 0–1
  alias into one climbable rope). A BFS asserts all 16 rooms are reachable (`conn=16` logged). The
  start room always connects right (template T0: floor rope, ladder up to the 3-wide left ledge,
  right ledge, pot) so its floor stays a clean tutorial room; vertical shafts never touch it.
  **Ladders** appear in templates T0/T1/T5/T7 as `H` tiles drawn with a wooden rail + 3-rung
  18×18 atlas tile (atlas 162,62): T0 ladder col 2 rows 4–5 up to the left ledge, T1 ladder col 6
  rows 4–5 under the middle of a 3-wide ledge (cols 5–7), T5 col 6 rows 4–5 under a 3-wide
  ledge, T7 col 6 rows 4–5 under a 3-wide ledge; a ladder can end in the middle of a platform:
  climbing up at the ladder top steps onto the platform surface (`plY` = platform row top,
  grounded, re-grab lock 8), and pressing down while standing on the platform directly above a
  ladder climbs down onto it (top of the ladder cell).
- **Population**: the start room gets a tutorial chick, a potion and a tutorial pot that always
  drops a potion. Every other room gets 1 mandatory chick + 50 % chance of a second, a 50 % extra
  pot, plus template pots; 3–5 free potions are scattered on unused floor cells. Breaking a pot
  (touch or bullet) checks a hash of `(levelSeed, col, row)` for a 70 % potion drop, so the layout is
  deterministic for a level seed while each new cave or boot differs (boot seed from `GetTime()` +
  address).
- **Platformer physics**: foot-centred 8×14 box; run 90 logical px/s with **acceleration
  600 px/s² (0→90 in 0.15 s) and deceleration 900 px/s² (0.10 s stop, also used when reversing
  direction)**; the **analog nub** scales run speed (0.30 deadzone, rescaled to full range outside
  it, D-pad overrides at full speed, `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)`); jump 255
  with gravity 620 (≈52 px apex, 4.3 tiles), jump-cut to −120 on release; one-way platforms only
  land from above; rock blocks X and Y; falling caps at 360 px/s. Ropes: box overlap + up/down attaches (snapping x
  to rope centre), climb up 60 px/s and down 75 px/s (1.25× faster), clamped to the contiguous rope run (top clamped below the
  ceiling); jump (X) detaches with a 0.9× jump and 12-frame re-grab lock; left/right detaches;
  holding down at the bottom steps off. The rope-climb animation (frames 5/1) only advances while
  actually moving up or down and is driven by distance climbed, so climbing down (75 px/s)
  animates faster than up; hanging still on the rope holds the gripping pose (frame 5).
  **Step dust**: running on the ground emits a small grey-brown dust puff behind the feet
  every 10 px (~0.11 s at run speed; 2×2 px particle with backward + slight upward velocity,
  0.22–0.32 s life, deterministic `fxSeed` variation); landing after a fall faster than
  70 px/s spawns a 3–6 particle dust burst spreading left/right along the ground (count grows
  with impact speed: jump/ledge falls ~4, big drops ~6). Jump takeoff already puffs two dust
  particles.
  Ladders use the same climb speeds, grab/detach rules and distance-driven animation as ropes
  (frames 5/1), plus the platform-end dismount above; a ladder's top/bottom clamps to its own
  contiguous run of `H` cells. Pistol: 0.22 s cooldown, 8 live bullets at 230 px/s, 0.75 s
  life, destroyed by rock, breaks pots; muzzle flash and impact sparks. Pickups collect on box
  overlap with spark particles and the collect SFX.
- **Completion loop**: collecting every chick marks the cave complete (`ALL CHICKS FOUND!` overlay);
  X/START or 4 s auto-advance generates the next cave from a hash of the previous seed and the
  level number (`CAVE level=… seed=… rooms=16 conn=16 chicks=… pots=… potions=…`).
- **Camera and background**: `Camera2D` on a 240×136 canvas, **zoom 2.25** (1 art texel = 1.5
  screen px; tiles 27×27 px, player 27×36 px), offset centred, **smooth dead-zone window
  camera**: the target stays put while the player moves inside a window of the ~213×121
  logical px view — **34.4%..55.0% horizontally and 17.6%..83.8% vertically** (margins are
  fractions of the view; the ~80 logical px tall vertical window is larger than the 52 px
  jump height, so normal jumps don't scroll vertically) — is pushed when the player leaves
  the window and clamped to the level; the displayed camera eases exponentially toward that
  target (12 Hz horizontal / 16 Hz vertical, ~95 % settled in 0.25 s), is held inside the view
  while catching up (slack 8 px horizontal, 6 px at the bottom / 20 px from the top) and
  **snapped to whole screen pixels** (1/ZOOM logical px) so the non-integer zoom keeps a
  stable texel pattern while scrolling; the visible area is ~213×121 logical px (17.8×10.1
  tiles) and only that tile window is drawn, with per-tile rock brightness tint from a cell
  hash. The parallax backdrop is three **256×128** POT silhouette
  textures (point filtered, drawn at 512×272 — 2× horizontally, 272/128 vertically — anchored at
  the top so the layers always fill the whole 480×272 screen with no gradient strip at the top,
  periodic in x,
  stored as 16-bit **5551** = 64 KiB each = 192 KiB total; POT dimensions avoid the driver's
  padding to 256×256, and the lightmap FBO is allocated before other textures so VRAM never
  fragments; the 256×256 rock atlas brings requested VRAM to 851,972 B, 130,560 B free, 0 evictions / 0 failures), modelled on the
  *Parallax_Backgrounds_Cave* reference pack (flat-tone rock silhouettes from a light far wall
  to a dark foreground, lighter = farther): **texture 0** bakes the far design (ceiling/floor
  bands joined by five huge wavy rock curtains/columns) and the mid design (a staggered row of
  four rock columns + a few ceiling/floor spikes) into one parallax plane (factor 0.10);
  **texture 1** (0.28) is the cave frame — ceiling band with long pointed stalactites, floor
  band with pointed stalagmites, two full-height rock pillars; **texture 2** (0.55) is the dark
  foreground ceiling lip with small teeth + low rocky floor ledge, drawn as two thin horizontal
  strips (texture rows 0–19 and 110–127; the middle is empty) to save GE fill rate. Every shape
  is textured with a vertical gradient, hash mottling/cracks/specks, a bright lit rim along
  exposed top edges and a softer under-rim along exposed bottom edges, over a cool cave-haze
  gradient (30,42,68 → 8,11,20) with no vertical shift (the full-height stretch keeps the
  layers covering the screen at every camera position), so the dark interior of every
  room shows layered blue cave rock that lights up under torches. Nearer layers always move
  faster than the ones behind them: camera parallax factors 0.10 / 0.28 / 0.55 (far+mid plane
  → cave frame → foreground), and the title-screen drift also increases toward the front
  (2 / 4 / 7 px/s in camera units, ×2.25 screen px/s at ZOOM 2.25); on the **title screen** the
  backdrop layers scroll **sub-pixel** (unrounded layer offsets) with **bilinear filtering**
  enabled on the three layer textures (`setBackdropFilter(1)` at boot/title; `startNewRun` and
  `CAVE_TEST` switch back to point with `setBackdropFilter(0)`) so the slow 6–21 px/s drift
  glides smoothly instead of ticking one pixel at a time, while gameplay keeps crisp point
  filtering and integer-floored offsets; the title screen scales its
  backdrop camera by 3/ZOOM so the title backdrop keeps the original ZOOM-3 drift speed and
  range; the backdrop layers are also stretched to the full 272 px height so the title
  background reaches the top edge — previously the bottom-aligned 512×256 layers left a
  16-px gradient strip at the top); gameplay layers have no time drift. Light radii are multiplied by ZOOM/3 so
  lights keep the same world-space radius at any zoom. In
  gameplay the parallax is
  driven only by the camera centre (camTX/camTY, the eased dead-zone camera), so the backdrop
  stays completely still while the player stands idle (or moves within the camera dead zone) and
  only scrolls when the camera pans with the player, eased along with it. **HUD**: a compact transparent
  title top-left (12 px `JUNGLE CAVE` + 7 px subtitle with 1 px dark shadow, no plate), the status
  panel top-right (CAVE / CHICKS / POTIONS / FPS via `DrawText`), a fading `CAVE n` intro label at
  the top centre, and the completion overlay; the bottom controls bar was removed and static
  labels use `PSP_TextCache`.
- **Audio**: CC0 rFXGen jump/collect sounds (`spring.wav`, `coin.wav`) and the user-provided
  track **Creepy Cavern Crawl** (`creepy_cavern_crawl.mod`, an 8-channel ProTracker module with
  23 samples and 6 patterns, effects 0xy/4xy/Cxx/Fxx). libmeaudio's MOD parser is 4-channel only
  (accepts M.K./M!K!/4CHN/FLT4), so the file is converted losslessly to an 8-channel XM (same
  channels, samples delta-encoded, effects preserved; verified with libmeaudio's own `me_xm_parse`
  + `me_xm_pack` and against libopenmpt decoding: identical 45.076 s duration, 0.987 RMS-envelope
  correlation) and embedded as `audio_creepy_cavern_xm` (180,963 B) through the ME sequencer
  (`AUDIO: music fmt=xm path=me_seq`, `CAVE audio ... xmBytes=180963`, 0 underruns / 0 clips).
  **Sound is OFF by default** (`musicEnabled = sfxEnabled = 0`): the music stream is not
  started at boot (`StopMusicStream` in `applyAudioSettings`, `UpdateMusicStream` skipped
  while off), all `PlaySound` calls are guarded by `sfxEnabled`, and OPTIONS → MUSIC /
  SOUND FX turns them ON; toggling MUSIC ON calls `PlayMusicStream` (starts from the top).
  With sound off the ME stats log `backend=0 blocks=0 underruns=0`.
- **Cave decoration** (non-interactive, placed per level seed by hash): hanging vines under rock
  ceilings (26 % of empty cells with rock above), floor plants (grass/fern/mushroom, 26 % of free
  supported cells), moss strips (18×6) on a quarter of the top-facing rock tiles, and per room a
  lying skeleton 24×15 (~65 %) and treasure chest 18×15 (~55 %, closed or open) placed on free floor cells —
  the start room holds one fixed skeleton and one closed chest. Decoration cells are reserved so
  pickups never overlap them. Water drips fall from exposed rock undersides: ~24 % of candidate
  ceiling cells (23–35 drips per level) cycle every 1.2–2.2 s with a gravity-accelerated 2×3 px
  drop that lands on the first rock/platform below (0.24 s expanding splash + two droplets); the
  start room gets three fixed drips on a staggered 1.8 s cycle so at least one drop or splash is
  always on screen there. Drips, vines, moss and plants are drawn between the tiles and the
  pickups/player, so they sit behind the action and light up with the torches.
- **Campsite campfires** (non-blocking light sources): the start room has a fixed campfire on the
  floor (col 2 row 5) and ~55 % of the other rooms get one on a random free supported cell. Each
  is drawn from two 18×18 frames (stone ring, crossed logs, glowing coals, two flame shapes; 12×12
  logical, alternating at 9 Hz) with **fire and smoke particle effects**: 6 animated flame licks
  (2–3 px warm tongues rising up to ~8 px from the flame body, yellow → orange → red as they
  climb, drawn behind the sprite so their bases merge into the flame), 5 smoke puffs (1–3 px
  squares rising ~17 px on 1.6–2.2 s cycles, widening and fading from warm lit grey (188,170,146)
  to cool dark grey (118,116,120), alpha up to 155, with a trailing sub-puff) and 4 rising embers.
  It also feeds its own warm `LIGHT_FIRE` light (radius 230 px, colour (255, 146·k, 54·k),
  stronger 12.7/27.3/5.1 Hz flicker and ±2 px jitter) into the same lightmap + additive glow.
  Lights per level are now 39–47 (torches, lamps, campfires); the start-room campfire sits inside
  the fixed tutorial room beside the skeleton/chest and under the ceiling drip line.
- **Torch and oil-lamp lighting** (platform 2D lightmap + additive glow, `platforms/rlpsp_light2d.h`):
  lights are mounted on rock surfaces, never floating in the air or on the floor. **Wall torches**
  sit in free cells beside a rock wall (rows 2–4, facing the wall; left/right mounted sprites) and
  **oil lamps** hang from rock ceilings/block undersides on a short chain — the chain runs from the
  rock anchor down to the lamp's top ring and the lamp body swings as a pendulum about that ring
  (`0.30 sin(2.6t+φ) + 0.09 sin(5.6t+1.7φ)` rad, light travelling with the body). Each room gets 1–2 torches and 0–1
  lamp chosen from rock-adjacent cells, plus campfires (above; 39–47 lights per level); the start room has a fixed
  left-wall torch at col 1 row 3 and a ceiling lamp at col 6 row 1. Every light feeds a warm
  `PspLight2D` into a 240×136 downscale-2 colour lightmap (`rlpspBeginLight2D` ambient
  `(78, 84, 108)` + additive warm falloffs `(255, 168·k, 90·k)`, radius 235 px torches / 265 px
  lamps / 230 px campfires × 0.90–1.10 × flicker, multiplied over backdrop + world by `rlpspEndLight2D`). On top of
  the lightmap a 64×64 warm radial gradient (`buildGlowTexture`) is drawn twice per light with
  `BLEND_ADDITIVE` (inner 0.40×radius at α≈100, outer 0.74×radius at ≈0.34×α; orange fire gradient
  core (255,194,86) → edge (255,132,44)) with warm light colour (255, 150·k, 62·k) capped at
  k 1.0, so the light core stays orange instead of blowing out to white (measured around a
  gameplay torch: avg RGB (127,108,71) → (90,65,31), avg luma 110.6 → 69.7). Torches tremble
  with a per-light seed
  phase (9.7 / 21.3 / 4.1 Hz radius+brightness sines, ±3/±2 px centre jitter; CAVE_TEST logs
  `l0=radius/g,b`, 150–185 screen px at ZOOM 2.25 (world radius unchanged, see ×ZOOM/3), g
  134–150 across frames). Lights cull to the visible screen;
  `LIGHTS=0` disables the pass and `LIGHT_DOWNSCALE=3` picks a coarser target. Cost on the PSP-1000:
  the lightmap is +0.66 ms (measured before), the additive glow adds ≈+0.58 ms (work 2.849 → 3.434 ms
  with lights+glow), still 60 fps.
![psp_2d_jungle_cave gameplay](images/psp_2d_jungle_cave_gameplay.png)

- **Test arm** `DEBUG_FLAGS="-DCAVE_TEST"`: scripted 600-frame run covering bullet→pot→potion,
  floor pickups, rope attach/climb, jump off to the ledge, wall stop, bullet-on-rock, walk off and
  fall, re-attach/climb, jump off, forced completion, next cave, and walking through cave 2's
  doorway to x=227 logical (which pans the camera) — logging `CAVE TEST frame=… pos=… ground=…
  rope=… chicks=… potions=… pots=… bullets=… level=… complete=…` every 60 frames and
  `CAVE pot broken / chick / potion / complete / next` events.
It holds **60 fps** at 480×272: 600f VSYNC=1 on the PSP-1000 averages **16.685 ms / 59.93 fps** on
the title screen with wind + fog + rain + lightning + campfire + floor ledge + ceiling hanging lamp
and chains (`work 9.043 ms`, swap 10.912 ms; TITLE_TEST 200f on Street 16.707 ms / 59.85 fps,
work 8.765 ms) and **16.681 ms / 59.95 fps** in the CAVE_TEST gameplay run on the PSP Street
(`work 4.707 ms`, lights ~40-50 with campfires), ME audio with sound off
`backend=0 blocks=0 underruns=0 clips=0`;
the playable build (lights ~40 per level, silent by default) logs `FRAME 60…720 fps 60` on the
PSP-1000 (222 MHz default) and `FRAME 60…780 fps 60` on the PSP Street. VRAM
with 1.5× art + 256×256 RGBA atlas (256 KiB, was 128 KiB) + 3× 256×128 5551 backdrop textures +
5551 rock title + 128×48 RGBA fog (32 KiB pot): requested 884,740 B of the 982,528 B free at boot
(97,792 B left), 0 residency evictions / 0 reloads / 0 allocation failures across 600 frames.
Camera zoom, smoothing and acceleration were verified on hardware: the scripted run reads
`frame=60 pos=(73.5,72.0)` (was 79.5 before acceleration) and `frame=420 pos=(43.5,72.0)`
(was 49.5) while still completing level 1 (score 450, level 2 loads); the extended doorway walk
reaches `frame=480 pos=(133.5,72.0)`, `frame=540 pos=(223.5,72.0)`, `frame=599 pos=(227.2,72.0)`
and a temporary CAVE CAM trace shows the target rising 0 → 109.92 logical px (right margin
117.3 px) while the eased, screen-pixel-snapped display (0.444 logical px steps at ZOOM 2.25)
follows with ~7.5 px lag and settles at 109.78 / 109.92 after the player stops. The title
backdrop is stretched to the full 272 px height so the parallax rock reaches the top edge
(sampled top 8 rows now contain 23 distinct colours instead of a flat gradient strip).

Source: moved to the standalone game repo `github.com/nikmes/creepy-cavern-crawl` (no longer
kept under `psp-tests/samples/psp/`); it builds PSP standalone with its own `Makefile` against
the raylib-psp libraries installed in the PSPDEV toolchain. Build with `make` (FRAMES=600 VSYNC=1
capture run) or `make FRAMES=0` for the playable build; `make DEBUG_FLAGS="-DCAVE_TEST"` enables
the scripted test arm; `make LIGHTS=0` disables the torch light pass (control arm);
`make LIGHT_DOWNSCALE=3` uses a coarser lightmap target; `make VSYNC=0` uncapped;
`make POLISH=0` disables the PSP visual polish (bit-identical to the pre-sprint build);
`make CLOCK=333` for a PSP-1000 clock bump.

Controls: D-pad left/right or the analog nub run (nub scales speed), up/down grabs and climbs
ropes/ladders, X jumps, Square shoots, START advances after a completed cave.


## Core

| Sample | Screenshot |
|---|---|
| `core_basic_window` | ![core_basic_window](images/core_basic_window.png) |
| `core_custom_logging` | ![core_custom_logging](images/core_custom_logging.png) |
| `core_random_values` | ![core_random_values](images/core_random_values.png) |
| `core_3d_camera_mode` | ![core_3d_camera_mode](images/core_3d_camera_mode.png) |
| `core_2d_camera_mouse_zoom` | ![core_2d_camera_mouse_zoom](images/core_2d_camera_mouse_zoom.png) |
| `core_2d_camera_platformer` | ![core_2d_camera_platformer](images/core_2d_camera_platformer.png) |
| `core_2d_camera` | ![core_2d_camera](images/core_2d_camera.png) |
| `core_3d_camera_first_person` | ![core_3d_camera_first_person](images/core_3d_camera_first_person.png) |
| `core_3d_camera_fps` | ![core_3d_camera_fps](images/core_3d_camera_fps.png) |
| `core_3d_camera_free` | ![core_3d_camera_free](images/core_3d_camera_free.png) |
| `core_3d_picking` | ![core_3d_picking](images/core_3d_picking.png) |
| `core_basic_screen_manager` | ![core_basic_screen_manager](images/core_basic_screen_manager.png) |
| `core_compute_hash` | ![core_compute_hash](images/core_compute_hash.png) |
| `core_custom_frame_control` | ![core_custom_frame_control](images/core_custom_frame_control.png) |
| `core_delta_time` | ![core_delta_time](images/core_delta_time.png) |
| `core_directory_files` | ![core_directory_files](images/core_directory_files.png) |
| `core_input_actions` | ![core_input_actions](images/core_input_actions.png) |
| `core_random_sequence` | ![core_random_sequence](images/core_random_sequence.png) |
| `core_scissor_test` | ![core_scissor_test](images/core_scissor_test.png) |
| `core_screen_recording` | ![core_screen_recording](images/core_screen_recording.png) |
| `core_storage_values` | ![core_storage_values](images/core_storage_values.png) |
| `core_text_file_loading` | ![core_text_file_loading](images/core_text_file_loading.png) |
| `core_world_screen` | ![core_world_screen](images/core_world_screen.png) |

## Shapes

| Sample | Screenshot |
|---|---|
| `shapes_logo_raylib` | ![shapes_logo_raylib](images/shapes_logo_raylib.png) |
| `shapes_math_angle_rotation` | ![shapes_math_angle_rotation](images/shapes_math_angle_rotation.png) |
| `shapes_outlines_thickness` | ![shapes_outlines_thickness](images/shapes_outlines_thickness.png) |
| `shapes_circle_sector_drawing` | ![shapes_circle_sector_drawing](images/shapes_circle_sector_drawing.png) |
| `shapes_rectangle_advanced` | ![shapes_rectangle_advanced](images/shapes_rectangle_advanced.png) |
| `shapes_ball_physics` | ![shapes_ball_physics](images/shapes_ball_physics.png) |
| `shapes_basic_shapes` | ![shapes_basic_shapes](images/shapes_basic_shapes.png) |
| `shapes_bouncing_ball` | ![shapes_bouncing_ball](images/shapes_bouncing_ball.png) |
| `shapes_clock_of_clocks` | ![shapes_clock_of_clocks](images/shapes_clock_of_clocks.png) |
| `shapes_colors_palette` | ![shapes_colors_palette](images/shapes_colors_palette.png) |
| `shapes_dashed_line` | ![shapes_dashed_line](images/shapes_dashed_line.png) |
| `shapes_digital_clock` | ![shapes_digital_clock](images/shapes_digital_clock.png) |
| `shapes_drag_puzzle` | ![shapes_drag_puzzle](images/shapes_drag_puzzle.png) |
| `shapes_easings_ball` | ![shapes_easings_ball](images/shapes_easings_ball.png) |
| `shapes_easings_box` | ![shapes_easings_box](images/shapes_easings_box.png) |
| `shapes_easings_rectangles` | ![shapes_easings_rectangles](images/shapes_easings_rectangles.png) |
| `shapes_easings_testbed` | ![shapes_easings_testbed](images/shapes_easings_testbed.png) |
| `shapes_ellipse_collision` | ![shapes_ellipse_collision](images/shapes_ellipse_collision.png) |
| `shapes_following_eyes` | ![shapes_following_eyes](images/shapes_following_eyes.png) |
| `shapes_hilbert_curve` | ![shapes_hilbert_curve](images/shapes_hilbert_curve.png) |
| `shapes_lines_bezier` | ![shapes_lines_bezier](images/shapes_lines_bezier.png) |
| `shapes_math_sine_cosine` | ![shapes_math_sine_cosine](images/shapes_math_sine_cosine.png) |

## Textures

| Sample | Screenshot |
|---|---|
| `textures_image_loading` | ![textures_image_loading](images/textures_image_loading.png) |
| `textures_logo_raylib` | ![textures_logo_raylib](images/textures_logo_raylib.png) |
| `textures_screen_buffer` | ![textures_screen_buffer](images/textures_screen_buffer.png) |
| `textures_srcrec_dstrec` | ![textures_srcrec_dstrec](images/textures_srcrec_dstrec.png) |
| `textures_cellular_automata` | ![textures_cellular_automata](images/textures_cellular_automata.png) |
| `textures_gif_player` | ![textures_gif_player](images/textures_gif_player.png) |
| `textures_image_rotate` | ![textures_image_rotate](images/textures_image_rotate.png) |
| `textures_npatch_drawing` | ![textures_npatch_drawing](images/textures_npatch_drawing.png) |
| `textures_particles_blending` | ![textures_particles_blending](images/textures_particles_blending.png) |
| `textures_sprite_animation` | ![textures_sprite_animation](images/textures_sprite_animation.png) |
| `textures_textured_curve` | ![textures_textured_curve](images/textures_textured_curve.png) |
| `textures_tiled_drawing` | ![textures_tiled_drawing](images/textures_tiled_drawing.png) |
| `textures_image_kernel` | ![textures_image_kernel](images/textures_image_kernel.png) |
| `textures_image_processing` | ![textures_image_processing](images/textures_image_processing.png) |
| `textures_image_text` | ![textures_image_text](images/textures_image_text.png) |
| `textures_polygon_drawing` | ![textures_polygon_drawing](images/textures_polygon_drawing.png) |
| `textures_raw_data` | ![textures_raw_data](images/textures_raw_data.png) |
| `textures_background_scrolling` | ![textures_background_scrolling](images/textures_background_scrolling.png) |
| `textures_blend_modes` | ![textures_blend_modes](images/textures_blend_modes.png) |
| `textures_bunnymark` | ![textures_bunnymark](images/textures_bunnymark.png) |

`textures_image_rotate` shows the 45° case introduced in P13-S7; the 90° and -90° rotations were captured in
P13-S2. The P13-S2 and P13-S7 texture samples use different pspgu arms where needed; the sprint pages record which
arm produced each capture.

## Audio

Nine of the eleven `examples/audio` samples. `audio_sound_positioning` waits for Phase 10's 3D path;
`audio_spectrum_visualizer` waits for the P13-S16 shader policy.

| Sample | Screenshot |
|---|---|
| `audio_sound_loading` | ![audio_sound_loading](images/audio_sound_loading.png) |
| `audio_sound_multi` | ![audio_sound_multi](images/audio_sound_multi.png) |
| `audio_music_stream` | ![audio_music_stream](images/audio_music_stream.png) |
| `audio_mixed_processor` | ![audio_mixed_processor](images/audio_mixed_processor.png) |
| `audio_module_playing` | ![audio_module_playing](images/audio_module_playing.png) |
| `audio_raw_stream` | ![audio_raw_stream](images/audio_raw_stream.png) |
| `audio_stream_callback` | ![audio_stream_callback](images/audio_stream_callback.png) |
| `audio_amp_envelope` | ![audio_amp_envelope](images/audio_amp_envelope.png) |
| `audio_stream_effects` | ![audio_stream_effects](images/audio_stream_effects.png) |

Not in this gallery: `batch_check` (the deterministic render gate). Its captures are archived in
`/home/psp/evidence/sprint030/`.
