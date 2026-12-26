# AI orientation — read this first

**Game:** *Creepy Cavern Crawl* (sample/internal name `psp_2d_jungle_cave`)
**Target:** Sony PSP (PSP-1000 at 222 MHz and PSP Street), 480×272 @ 60 fps, native PSPGU via raylib-psp —
**and PS Vita** (PCH-1000 fw 3.70, 960×544 @ 60 fps, native SceGxm via v2d 2.2.0) from the **same
`main.c`** and the same checkout (memory map §4); **ROG Ally / PlayOS** (1920×1080, raylib 6.0
`PLATFORM_PLAYOS` + PlayOS SDK) is specified in `sprint-002-rog-ally-playos.md` (**not implemented
yet**)
**Source:** one file — `main.c` (4980 lines at HEAD `d56ebcdbc`: 4712-line baseline + `CAVE_VITA`
guards + hero-sprite redesign + sound-off default; a concurrent hero-sprite WIP may be ahead in
the working tree) plus `psp_counters.c`/`psp_counters.h` (PSP frame/GE counters), `audio_data.h`
(embedded WAV/XM byte arrays) and `vita/` (Vita shims, lightmap, counters, OGG asset, CMake
build). The planned PlayOS build keeps everything in this same directory (root `CMakeLists.txt`,
`manifest.json`, PlayOS shims). No external art assets.

This folder's `docs/` is an **AI-first memory map**: dense, anchored and task-oriented so an AI
agent can get oriented fast without reading all 4712 lines. Build it with:

```sh
mkdocs build --strict -f psp-tests/samples/psp/psp_2d_jungle_cave/mkdocs.yml -d /tmp/jc-mkdocs
```

## Reading order for an AI agent

1. **This page** — quick facts, build/verify commands, routing table.
2. **[Design & architecture memory map](memory-map.md)** — code map with line anchors, data flow,
   state machines, memory/VRAM layout, invariants, tests and traps. **§4 is the build system /
   single-source PSP+Vita contract** (guard map, CMake options, shims, results, traps).
3. **[PS Vita port sprint plan](sprint-001-psvita-port.md)** — closed sprint plan, evidence,
   commands and measured results for the Vita port (T10 PSP hardware log pending).
4. **[ROG Ally / PlayOS port sprint plan](sprint-002-rog-ally-playos.md)** — open sprint plan
   (all tasks `todo`) for the PlayOS SDK build of the same `main.c` in this same directory
   (`CAVE_PLAYOS` guards, PlayOS shims, manifest, Ally verification).
5. Before editing, `grep` the symbol name in `main.c` and confirm its line anchor — memory-map
   §1–§3 anchors are from commit `a1728af23` (`main.c` 4712 lines, pre-Vita; current tree 4980 lines); the current tree is
   4980 lines (Vita guards + hero redesign + sound-off default), and memory-map §4.3 has current
   port guard anchors.

## Machine-readable summary

```yaml
game: psp_2d_jungle_cave        # "Creepy Cavern Crawl"
source: main.c                  # single translation unit, 4980 lines (4712 + CAVE_VITA guards + hero redesign + sound-off default); gcc 15.2
platform: psp                   # PSP-1000 222 MHz, PSP Street; always NATIVE=1 (PSP GU)
playos_target: rog-ally         # PLANNED (sprint-002): PlayOS SDK, raylib 6.0 PLATFORM_PLAYOS, libplayos 0.7.0, 1920x1080 fullscreen
playos_id: com.playos.sample-jungle-cave   # proposed id; build files at this sample root, no separate folder
playos_build: playos build . --profile device --variant es3 --build-dir build-playos-device
playos_music: XM                # embedded audio_creepy_cavern_xm (PlayOS raylib SUPPORT_FILEFORMAT_XM=1); OGG fallback
playos_save: /data/profiles/<profile>/saves/com.playos.sample-jungle-cave/intothecaves.sav
playos_tests: CAVE_TEST / TITLE_TEST + CAVE_FIXED_SEED shared; CMake options CAVE_TEST/TITLE_TEST/CAVE_FRAMES/CAVE_FIXED_SEED
screen: 480x272                 # VW*S x VH*S = 240*2 x 136*2, VSYNC 1
vita_target: psvita             # PCH-1000 fw 3.70, 960x544 = exact 2x logical, SceGxm via v2d 2.2.0
vita_title: VJCV00001           # VPK build-vita/psp_2d_jungle_cave.vpk; data ux0:data/VJCV00001/
vita_build: cmake -S vita -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
vita_music: OGG                 # audio/creepy_cavern_crawl.ogg 48 kHz stereo 45.05 s (v2d has no XM/MOD)
vita_save: ux0:data/VJCV00001/intothecaves.sav
vita_tests: CAVE_TEST / TITLE_TEST + CAVE_FIXED_SEED shared; CAVE_VITA_SHOTS for PNGs
budgets_vita: {cave_test_avg_ms: 16.656, fps: 60.04, soak_fps: 59.60, lights_off_ms: 16.643}
zoom: 2.25                      # visible ~213.3x120.9 logical px = 17.8x10.1 tiles (TILE=12)
level: 4x4 rooms of 10x8 tiles  # 40x32 tiles = 480x384 logical px; 8 ASCII templates T0..T7
atlas: 256x256 RGBA             # 256 KiB VRAM, 4 fill tiles + 45 rock edge tiles + sprites
textures: [atlas, title 256x64 5551, 3x bg 256x128 5551, lightmap 240x136, glow 64x64]
vram: requested 851972 B / free 130560 B / 0 evictions (PSP log: VRAM [assets])
audio: OFF by default (musicEnabled=sfxEnabled=0; OPTIONS toggles ON); ME sequencer XM + CC0 WAV; libmeaudio pool 1024 KiB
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

Useful make switches (PSP): `LIGHTS=0`, `LIGHT_DOWNSCALE=3`, `VSYNC=0`, `CLOCK=333`,
`TRIG_VFPU=0`, `PSP_PROFILE_SELF=1`. Never build the GL path for this sample.

PS Vita — same `main.c`, external v2d 2.2.0 checkout; full contract in memory-map §4:

```sh
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cd psp-tests/samples/psp/psp_2d_jungle_cave
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
cmake --build build-vita                      # -> build-vita/psp_2d_jungle_cave.vpk (VJCV00001)
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk    # 6 entries 0/0
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave              # OK
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10 install           # then without install
# variants: -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
#           -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_VITA_SHOTS=ON
#           -DCAVE_LIGHTS=0   -DCAVE_FRAMES=18000 (soak)   -DCAVE_PROFILE=ON
```

Vita controls: same as PSP, plus Circle or Select on the title screen quits (`v2d_request_close`).

ROG Ally / **PlayOS — planned** (sprint-002, not implemented yet; same `main.c`, files stay in this
sample directory — root `CMakeLists.txt` + `manifest.json` + PlayOS shims):

```sh
export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
export PATH="$PLAYOS_SDK/bin:$PATH"
cd psp-tests/samples/psp/psp_2d_jungle_cave
playos validate .
playos build . --profile device  --variant es3 --build-dir build-playos-device
playos build . --profile desktop             --build-dir build-playos-desktop
# scripted: -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u (same TITLE_TEST/soak arms)
playos deploy . --host "$ALLY" --json        # dev image with S94 playos-devd (S94 deploy loop)
```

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
- Vita boot: `CAVE audio jump=1 coin=1 music=1 bytes=1047281`,
  `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`, `FRAME ... fps 60`; Circle/Select on
  title → `CAVE quit requested` → `DONE` → `shutdown: complete` (textures/RT live=0).
- Vita CAVE_TEST fixed seed (`0x5EED1234`): `CAVE level=1 seed=5eed1234`,
  `CAVE TEST frame=… pos=(18.0,72.0) …` at frame 0, `CAVE complete level=1 … score=450`,
  `STATS frames=600 … avg_ms≈16.65 fps≈60.04`, `COUNT CAVE … draws=14384 verts=996384 … audio_xruns=0`,
  `DONE frames 600`. Soak 18,000 f: `fps≈59.6`, `shutdown: complete`.
- PlayOS (planned, sprint-002): `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`,
  `CAVE audio jump=1 coin=1 music=1 xmBytes=180963`, `CAVE playos api=1 os=… device=… window=1920x1080`,
  `CAVE lifecycle event=BACKGROUND`/`FOREGROUND`/`TERMINATE`, `STATS frames=600 … avg_ms≈16.7 fps≈60`,
  `COUNT CAVE frames=600 playos=1`, `DONE frames 600` + `CAVE shutdown complete`; fixed-seed
  `CAVE TEST`/`TITLE TEST` lines identical to PSP/Vita (`TITLE_TEST` now `music=0 sfx=1`, `state=4`).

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
| Audio / music | `audioInit` 3791, `applyAudioSettings` 2707, `audio_data.h` | Sound off by default (OPTIONS toggles); XM is 8-channel (MOD→XM converted); don't revert to `.mod` |
| High score save | `loadHighScore` 2675, `saveHighScore` 2695 | `intothecaves.sav`, host0 fallback; off in test arms |
| Test scripts | `testInput` 4512, `titleTestInput` 4545, `main` loop 4618 | `CAVE_TEST`, `TITLE_TEST` |
| Performance regressions | `PspCounters*`, `psp_counters.c`, logs `SPLIT`/`STATS` | PSP-1000 222 MHz is the tight target |
| PS Vita build / single source | memory-map §4; `vita/CMakeLists.txt`, `vita/vita_compat.*`, `vita/rlpsp_light2d_vita.c`, `vita/psp_counters_vita.c` | `CAVE_VITA` guards; exact 2x screen/world cameras; OGG music; `V2D_TITLE_ID` before `add_subdirectory(v2d)` |
| Vita resolution / lighting | memory-map §4.3/§4.5; `makeCaveCam` 3094, draw-block guards 4759–4800 | 960x544 = 2x 480x272; 240x136 lightmap RT; re-apply screen camera after `EndTextureMode` |
| Vita audio / saves | `vita/audio/creepy_cavern_crawl.ogg`; `main.c` 3890/3901 and 2714/2751 | OGG (v2d has no XM/MOD); save under `ux0:data/VJCV00001/` |
| PlayOS / ROG Ally build (planned) | `docs/sprint-002-rog-ally-playos.md`; root `CMakeLists.txt`, `manifest.json`, `playos_compat.*`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c` | `CAVE_PLAYOS` guards; PlayOS SDK raylib 6.0; camera-scaling letterbox 480×272→1920×1080; 240×136 lightmap RT; XM kept; lifecycle/storage; files stay in this sample directory |
| Docs / memory map | `docs/index.md`, `docs/memory-map.md`, `docs/sprint-001-psvita-port.md`, `docs/sprint-002-rog-ally-playos.md` | `mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs` |

Full details, memory layout, state machine, tests and traps: **[memory-map.md](memory-map.md)**.
