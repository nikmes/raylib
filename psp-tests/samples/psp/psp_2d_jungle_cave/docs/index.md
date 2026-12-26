# AI orientation — read this first

**Game:** *Creepy Cavern Crawl* (sample/internal name `psp_2d_jungle_cave`)
**Target:** Sony PSP (PSP-1000 at 222 MHz and PSP Street), 480×272 @ 60 fps, native PSPGU via raylib-psp
**Source:** one file — `main.c` (4712 lines, procedural art + gameplay + UI) plus
`psp_counters.c`/`psp_counters.h` (frame/GE counters) and
`audio_data.h` (embedded WAV/XM byte arrays). No external art assets.

This folder's `docs/` is an **AI-first memory map**: dense, anchored and task-oriented so an AI
agent can get oriented fast without reading all 4712 lines. Build it with:

```sh
mkdocs build --strict -f psp-tests/samples/psp/psp_2d_jungle_cave/mkdocs.yml -d /tmp/jc-mkdocs
```

## Reading order for an AI agent

1. **This page** — quick facts, build/verify commands, routing table.
2. **[Design & architecture memory map](memory-map.md)** — code map with line anchors, data flow,
   state machines, memory/VRAM layout, invariants, tests and traps.
3. **[PS Vita port sprint plan](sprint-001-psvita-port.md)** — if the task touches the Vita port.
4. Before editing, `grep` the symbol name in `main.c` and confirm its line anchor — line numbers
   below are verified at commit `a1728af23` (`main.c` 4712 lines) and drift on edit.

## Machine-readable summary

```yaml
game: psp_2d_jungle_cave        # "Creepy Cavern Crawl"
source: main.c                  # single translation unit, ~4.7k lines, C99-ish, PSPDEV gcc 15.2
platform: psp                   # PSP-1000 222 MHz, PSP Street; always NATIVE=1 (PSP GU)
screen: 480x272                 # VW*S x VH*S = 240*2 x 136*2, VSYNC 1
zoom: 2.25                      # visible ~213.3x120.9 logical px = 17.8x10.1 tiles (TILE=12)
level: 4x4 rooms of 10x8 tiles  # 40x32 tiles = 480x384 logical px; 8 ASCII templates T0..T7
atlas: 256x256 RGBA             # 256 KiB VRAM, 4 fill tiles + 45 rock edge tiles + sprites
textures: [atlas, title 256x64 5551, 3x bg 256x128 5551, lightmap 240x136, glow 64x64]
vram: requested 851972 B / free 130560 B / 0 evictions (PSP log: VRAM [assets])
audio: ME sequencer XM (Creepy Cavern Crawl) + CC0 WAV jump/coin; libmeaudio pool 1024 KiB
save: intothecaves.sav          # high score / best cave, host0: fallback; disabled in test arms
tests: CAVE_TEST / TITLE_TEST   # scripted 600f gameplay / 200f menu runs (DEBUG_FLAGS)
budgets_psp1000: {cave_test_work_ms: 5.05, title_work_ms: 4.91, fps: 60}
budgets_street:  {cave_test_work_ms: 3.01, fps: 60}
```

## Build & verify (canonical commands)

Run from the raylib-psp repo root. Always `clean` when changing `FRAMES` / `DEBUG_FLAGS` / flags.

```sh
# playable build (FRAMES=0) — native PSPGU only
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=0 VSYNC=1

# 600-frame scripted gameplay test (flow + counters + perf)
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"

# 200-frame scripted menu flow
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=200 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"

# 600-frame title capture (no scripted input)
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1
```

Useful make switches: `LIGHTS=0`, `LIGHT_DOWNSCALE=3`, `VSYNC=0`, `CLOCK=333`,
`TRIG_VFPU=0`, `PSP_PROFILE_SELF=1`. Never build the GL path for this sample.

Hardware run: copy the PRX into the PSPLink hostfs lane (`p1000` port 11000, `street` port 10000),
reset with `pspsh -p <port> -e reset`, send `./<prx>`, then capture with
`pspsh -p <port> -e "scrshot host0:/<name>.raw"` and convert with
`python3 tools/scrshot2png.py <raw> <png>`. Read images with an image-capable tool.

## Expected verification signals

- CAVE_TEST: `CAVE complete level=1 ... score=450`, `CAVE level=2 ...`, no `PANIC`;
  `STATS ... fps=59.9x`, `AUDIO: meaudio stats ... underruns=0 clips=0`; `DONE frames 600`.
- TITLE_TEST: `TITLE TEST` lines step through every menu state and `CAVE start run seed=...`;
  final state `state=4` (GS_PLAY), 60 fps.
- Title capture: `STATS ... fps=59.96` at `ZOOM 2.25`; VRAM `failures=0 evictions=0`.
- Play build (`FRAMES=0`): `FRAME ... fps 60` lines and `AUDIO: music fmt=xm path=me_seq`.

## Routing table: "where do I change X?"

| Task | Look at (symbol / anchor in `main.c`) | Notes |
|---|---|---|
| Movement / jump / gravity | constants 185–195, `updateGame` 2729, `moveX` 2440, `moveY` 2461 | Changing physics invalidates CAVE_TEST timings — retune `testInput` 4512 |
| Rope / ladder behaviour | `findRopeOverlap` 2512, rope branch in `updateGame` | `T_ROPE=3`, `T_LADDER=5`; mid-platform ladder dismount |
| Camera framing / smoothing | `updateCamera` 2979, `makeCaveCam` 3024, `ZOOM` 166 | Margins are view fractions; display snaps to 1/ZOOM logical px |
| Level layout / rooms | templates 1598–1684, `applyTemplate` 1825, `buildEdges` 1845, `caveGenerate` 1949 | 4×4 rooms, Kruskal + loops, BFS `conn=16` |
| Tile art (rock/autotile) | `rockFillGen` 605, `rockEdgeGen` 654, `genTiles` 831, draw case `T_ROCK` in `drawWorld` 3343 | Atlas 256×256; 15 masks × 3 variants at y≥128; `rcRockEdge` 1572 |
| Atlas layout / VRAM | `buildAtlas` 1529, `rc*` rects 1570–1592 | POT textures only; 8888 atlas, 5551 backdrop/title |
| Decor / torches / lamps / campfires | `genDecor` 1144, placement in `caveGenerate`, `drawWorld` 3343 | `TORCH_MAX 80`, `DECO_MAX 192`, `DRIP_MAX 48` |
| Lighting & glow | `buildFrameLights` 3700, `drawLighting` 3754, `buildGlowTexture` 3676 | Light radius × `ZOOM/3`; lightmap 240×136 downscale 2 |
| Parallax backdrop | `buildBackdropTextures` 3260, `drawBackdropLayers` 3299 | 3× 256×128 5551 drawn 512×272 from y=0; factors .10/.28/.55 |
| Title screen / menus | `buildTitleTexture` 3943, `updateTitle` 4041, `drawTitleScreen` 4156 | Screen-space, not Camera2D; backdrop camera × `3/ZOOM` |
| HUD text / overlays | `hudInit` 3840, `drawHud` 3854 | Static strings cached via `PSP_TextCache` |
| Input mapping | `readInput` 4489, `CaveInput` 1709 | D-pad + nub (deadzone 0.30); X jump, Square shoot |
| Audio / music | `audioInit` 3791, `applyAudioSettings` 2668, `audio_data.h` | XM is 8-channel (MOD→XM converted); don't revert to `.mod` |
| High score save | `loadHighScore` 2675, `saveHighScore` 2695 | `intothecaves.sav`, host0 fallback; off in test arms |
| Test scripts | `testInput` 4512, `titleTestInput` 4545, `main` loop 4618 | `CAVE_TEST`, `TITLE_TEST` |
| Performance regressions | `PspCounters*`, `psp_counters.c`, logs `SPLIT`/`STATS` | PSP-1000 222 MHz is the tight target |

Full details, memory layout, state machine, tests and traps: **[memory-map.md](memory-map.md)**.
