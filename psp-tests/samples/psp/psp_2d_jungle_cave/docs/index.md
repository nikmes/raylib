# AI orientation — read this first

**Game:** *Creepy Cavern Crawl* (sample/internal name `psp_2d_jungle_cave`)
**Target:** Sony PSP (PSP-1000 at 222 MHz and PSP Street), 480×272 @ 60 fps, native PSPGU via raylib-psp —
**PS Vita** (PCH-1000 fw 3.70, 960×544 @ 60 fps, native SceGxm via v2d 2.2.0) — and **ROG Ally /
PlayOS** (1920×1080 fullscreen @ 60 fps, raylib 6.0 `PLATFORM_PLAYOS` + PlayOS SDK, libplayos
0.7.0) from the **same `main.c`** and the same checkout (memory map §4; sprint-002; planned
visual polish in sprint-003)
**Source:** one file — `main.c` (5771 lines in the current tree: 4712-line baseline + `CAVE_VITA`
guards + hero redesign/sound-off default + `CAVE_PLAYOS` guards + title/fog/rain/credits work)
plus `psp_counters.c`/`psp_counters.h`
(PSP frame/GE counters), `audio_data.h` (embedded WAV/XM byte arrays), `vita/` (Vita shims,
lightmap, counters, OGG asset, CMake build) and the PlayOS files at this directory root
(`CMakeLists.txt`, `manifest.json`, `assets/icon.png`, `playos_compat.*`,
`rlpsp_light2d_playos.c`, `psp_counters_playos.c`). No external art assets.

This folder's `docs/` is an **AI-first memory map**: dense, anchored and task-oriented so an AI
agent can get oriented fast without reading all 4712 lines. Build it with:

```sh
mkdocs build --strict -f psp-tests/samples/psp/psp_2d_jungle_cave/mkdocs.yml -d /tmp/jc-mkdocs
```

## Reading order for an AI agent

1. **This page** — quick facts, build/verify commands, routing table.
2. **[Design & architecture memory map](memory-map.md)** — code map with line anchors, data flow,
   state machines, memory/VRAM layout, invariants, tests and traps. **§4 is the build system /
   single-source PSP+Vita+PlayOS contract** (guard map, CMake options, shims, results, traps).
3. **[PS Vita port sprint plan](sprint-001-psvita-port.md)** — closed sprint plan, evidence,
   commands and measured results for the Vita port (T10 PSP hardware log pending).
4. **[ROG Ally / PlayOS port sprint plan](sprint-002-rog-ally-playos.md)** — closed sprint plan
   and evidence for the PlayOS SDK build of the same `main.c` in this same directory
   (`CAVE_PLAYOS` guards, PlayOS shims, manifest, Ally verification; Vita regression rerun parked
   on toolchain permissions).
5. **[ROG Ally / PlayOS visual polish sprint plan](sprint-003-rog-ally-visual-polish.md)** —
   **implemented 2026-12-27** look-and-feel sprint for the Ally (PlayOS 512×272 backdrop, sharper
   480×272 lightmap + 128 falloff, 128 glow + wider halo, vignette/dust, 256×96 fog, `CAVE_POST`
   bloom/grade/vignette shader pass — default ON device after validation; crisp font and 120 Hz
   parked) — all PlayOS-only guards, same single-source PSP/Vita/PlayOS tree.
6. **[PS Vita visual polish sprint plan](sprint-004-vita-visual-polish.md)** — **implemented
   2026-12-27** on the PCH-1000: sprint-003 look-and-feel reused on **PS Vita** by widening the
   `CAVE_PLAYOS` guards to `CAVE_VITA` (512×272 HD backdrop, 480×272 lightmap downscale 1 + 128
   falloff, 128 glow with a Vita-tuned two-ring halo, vignette / dust / 256×96 fog, optional
   `CAVE_POST` scene-RT + `v2d_grade_draw` pass, default OFF). Same single `main.c`, single
   `vita/` CMake build, existing `CAVE_HD_BACKDROP`/`CAVE_LIGHT_DOWNSCALE`/`CAVE_POST` options;
   PSP/PlayOS unchanged; 60 fps held (`STATS avg_ms=16.663`), boot +646 ms accepted (HD-off
   rollback).
7. **[PSP visual polish sprint plan](sprint-005-psp-visual-polish.md)** — **implemented
   2026-12-27** on PSP-1000 + PSP Street with `Makefile` `POLISH=1` default → `CAVE_PSP_POLISH`:
   64×32 POT vignette + 36 dust motes after lighting before HUD/menu, plus the 15 `LIGHTS=0`
   warnings cleanup (0 warnings on all arms). Measured on PSP-1000: 128×128 glow
   (CAVE_TEST 55.42 fps / title 52.40), 0.90r outer ring (CAVE_TEST 59.17) and 256×64 fog
   (title 54.01) exceed the GE-fill/60 fps budget and were reverted per the sprint fallback
   (glow stays 64×64 + 0.74r/0.34, fog stays 128×48); vignette + dust hold 59.89–59.99 fps.
   VRAM with polish: `requested 892,932 B / free 89,600 B` (T0 baseline 884,740 / 97,792; the
   old 130,560 B figure predated fog). HD backdrop/downscale 1/post remain excluded (§4.5).
8. **[Smooth motion + 60/120 Hz sprint plan](sprint-006-smooth-motion-and-refresh.md)** —
   **implemented 2026-12-27** motion/refresh sprint across all three targets from the same
   `main.c`: physical-pixel camera snap (PlayOS 4→1 px steps, Vita 2→1, PSP unchanged 1 px),
   critically damped spring camera + look-ahead + soft catch-up, fixed 60 Hz logic with render
   interpolation (`CAVE_INTERP` ON PlayOS / OFF PSP+Vita), configurable Ally refresh
   (`CAVE_PLAYOS_REFRESH` 60 default / 120 opt-in, `CAVE_REFRESH` env) — validated on the Ally
   (`PRESENT fps=120 logic=60 dropped=0`, CPU ~14 %, RSS 40 MB; 60 Hz default identical);
   tests unchanged, no filtering/zoom changes.
9. **[Experimental camera zoom sprint plan](sprint-007-experimental-camera-zoom.md)** —
   **planned** experiment: runtime `viewZoom`/shoulder L/R gameplay camera zoom with clean
   pixel-grid presets `{2/3, 1, 4/3, 2}` (integer art texels on Ally/Vita/PSP), camera/entity
   snap on the render zoom, 60/120 Hz interpolation aware, tests locked to 1×; PSP zoom-out
   gated by GE measurement; title/menus/HUD unchanged.
10. Before editing, `grep` the symbol name in `main.c` and confirm its line anchor — memory-map
   §1–§3 anchors are from commit `a1728af23` (`main.c` 4712 lines, pre-Vita); the T0 tree was
   6022 lines and the current tree is 6047 lines (6022 + sprint-005 PSP polish guards/comments:
   Vita + PlayOS guards + title/credits/fog/rain work + visual polish + PSP polish guards), and
   memory-map §4.3/§4.10/§4.12/§4.13 have current port guard anchors.

## Machine-readable summary

```yaml
game: psp_2d_jungle_cave        # "Creepy Cavern Crawl"
source: main.c                  # single translation unit, 6402 lines (4712 + CAVE_VITA + CAVE_PLAYOS guards + title/fog/rain/credits + visual polish + motion/interp); gcc 15.2
platform: psp                   # PSP-1000 222 MHz, PSP Street; always NATIVE=1 (PSP GU)
playos_target: rog-ally         # IMPLEMENTED (sprint-002): PlayOS SDK, raylib 6.0 PLATFORM_PLAYOS, libplayos 0.7.0, 1920x1080 fullscreen
playos_id: com.playos.sample-jungle-cave   # installed dir /data/games/<id>; build files at this sample root, no separate folder
playos_build: playos build . --profile device --variant es3 --build-dir build-playos-device
playos_music: XM                # embedded audio_creepy_cavern_xm (PlayOS raylib SUPPORT_FILEFORMAT_XM=1); OGG fallback
playos_save: /data/profiles/<profile>/saves/com.playos.sample-jungle-cave/intothecaves.sav
playos_tests: CAVE_TEST / TITLE_TEST + CAVE_FIXED_SEED shared; CMake options CAVE_TEST/TITLE_TEST/CAVE_FRAMES/CAVE_FIXED_SEED
playos_pacing: platform_playos_set_frame_pacing(1, 60) on device (SetTargetFPS(60) on desktop)
motion: sprint-006 implemented: physical-px camera snap + spring camera + fixed-step render interpolation; CAVE_PLAYOS_REFRESH=60 default / 120 opt-in (CAVE_REFRESH env); CAVE_INTERP=ON PlayOS / OFF PSP+Vita; logs PACING/INTERP/PRESENT
zoom_plan: sprint-007 (planned) experimental L/R shoulder gameplay zoom, presets k={2/3,1,4/3,2} (integer art texels Ally/Vita/PSP), runtime viewZoom in camera/culling/lights/backdrop, tests locked 1x
playos_polish: CAVE_HD_BACKDROP=ON (512x272 backdrop), CAVE_LIGHT_DOWNSCALE=1 device/2 desktop, CAVE_POST=ON device/OFF desktop (bloom/grade/vignette shader; OFF=direct path)
budgets_playos: {cave_test_avg_ms: 16.672, fps: 59.98, title_test_fps: 59.91, lights_off_ms: 16.659, interactive_fps: 59.99}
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
textures: [atlas, title 256x64 5551, 3x bg 256x128 5551, lightmap 240x136, glow 64x64, falloff 64x64, fog 128x48, font 128x128, vignette 64x32 8888 (POLISH=1)]
vram: requested 892932 B / free 89600 B / largest 56832 / shadow 630784 B / 0 evictions (PSP log VRAM/RESIDENCY [assets], POLISH=1; T0 baseline 884740 / 97792 / 622592)
polish_psp: POLISH=1 default (Makefile CAVE_PSP_POLISH): 64x32 POT vignette + 36 dust motes after lighting before HUD/menu, LIGHTS=0 0-warning cleanup; glow 64x64+0.74r and fog 128x48 kept (128 glow, 0.90r ring, 256x64 fog measured over the PSP-1000 GE gate and reverted - sprint-005 §12)
audio: OFF by default (musicEnabled=sfxEnabled=0; OPTIONS toggles ON); ME sequencer XM + CC0 WAV; libmeaudio pool 1024 KiB
save: intothecaves.sav          # high score / best cave, host0: fallback; disabled in test arms
tests: CAVE_TEST / TITLE_TEST   # scripted 600f gameplay / 200f menu runs (DEBUG_FLAGS)
budgets_psp1000: {cave_test_bootfree_ms: 4.578, title_bootfree_ms: 6.037, avg_ms: 16.68, fps: 59.9}   # T0: 3.988 / 5.729; POLISH=1 final
budgets_street:  {cave_test_bootfree_ms: 2.744, title_bootfree_ms: 3.639, avg_ms: 16.68, fps: 59.9}   # T0: 2.417 / 3.461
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

ROG Ally / **PlayOS** (sprint-002 implemented; same `main.c`, files stay in this sample directory —
root `CMakeLists.txt` + `manifest.json` + PlayOS shims; 1920×1080 = 480×272 logical full-bleed at
exact 4.0× on near-16:9, logical y 1..271, no side margins; letterbox fallback for other aspects):

```sh
export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
export PATH="$PLAYOS_SDK/bin:$PATH"
cd psp-tests/samples/psp/psp_2d_jungle_cave
playos validate .
playos build . --profile device  --variant es3 --build-dir build-playos-device
playos build . --profile desktop             --build-dir build-playos-desktop
# scripted variants: build-device.sh . build-playos-capture -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
#                    (same TITLE_TEST / soak / CAVE_LIGHTS=0 arms; CMake options in memory-map §4.9)
playos deploy . --host "$ALLY" --build-dir build-playos-device --json   # needs dev image with S94 playos-devd
# 0.3.49 old devd (no games_deploy): stage manifest.json + bin/game + assets/icon.png as a ustar into
# /data/games/com.playos.sample-jungle-cave, chmod -R a+rX, then playos-dev games launch <id>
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
- PlayOS motion (sprint-006): `PACING target=60 vsync=1 mode=logic60` (default) or
  `PACING target=120 vsync=1 mode=interp120` + `INTERP mode=on (logic 60 Hz, render interpolated)`;
  120 Hz logs `PRESENT fps=120 logic=60 dropped=0` once per second while `FRAME n fps 60`,
  `STATS`/`COUNT` and HUD FPS stay at the 60 Hz logic rate; `CAVE_REFRESH=120` env overrides the
  desktop build target; test/soak builds are capped to 60 Hz pacing.
- PlayOS (sprint-002 + sprint-003 polish): `CAVE playos api=1 os=… device=… window=1920x1080`,
  `LIGHT2D target 480x272 downscale=1 ready=1 fallback=0` (240×136 with `-DCAVE_LIGHT_DOWNSCALE=2`),
  `BACKDROP layers 512x272 scale=2` (`-DCAVE_HD_BACKDROP=OFF` → 256x128),
  `SHADER: [ID n] translated GLSL 330 -> GLSL ES 3.00 (PlayOS)` + `POST scene 480x272 shader=1 ready=1`
  (`CAVE_POST=ON`; `-DCAVE_POST=OFF` skips it), `CAVE lights ready=1 480x272 downscale=1 fallback=0 …`,
  `CAVE audio jump=1 coin=1 music=1 [thunder=0] xmBytes=180963`, `CAVE highscore loaded/saved … path=/data/profiles/<profile>/saves/<id>/intothecaves.sav`,
  `CAVE lifecycle event=BACKGROUND`/`FOREGROUND` (overlay), `FRAME n fps 60` (wall-clock 60-frame window),
  `STATS frames=600 … avg_ms≈16.67 fps≈60`, `COUNT CAVE frames=600 playos=1`, `DONE frames 600` +
  `CAVE shutdown complete`; fixed-seed `CAVE TEST` lines identical to desktop/Vita (`TITLE_TEST`
  `music=0 sfx=1`, final `state=4`). On-device screenshots via `playos-dev shot` (shell wlr-screencopy).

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
| Vita visual polish (implemented, sprint-004) | memory-map §4.12; `docs/sprint-004-vita-visual-polish.md`; widened `CAVE_PLAYOS \|\| CAVE_VITA` guards in `main.c` (`BG_W/H/S` 3282–3292, `buildBackdropTextures` 3544+, `drawBackdropLayers`, `GLOW_TEX_N`/`GLOW_OUTER_R/A`, `FOG_W/H`, vignette/dust), `vita/vita_post.c/.h`, `vita/rlpsp_light2d_vita.c`, `vita/CMakeLists.txt` | 512×272 backdrop, 480×272 lightmap + 128 falloff, 128 glow with 2 rings (Vita fill-rate adaptation), vignette/dust, 256×96 fog; `CAVE_POST=ON` scene RT 480×272 + `v2d_grade_draw` (validated 60 fps, default OFF); `STATS avg_ms=16.663 fps=60.01`, cdram 7.13 MB; boot +646 ms accepted; fallbacks `-DCAVE_HD_BACKDROP=0`, `-DCAVE_LIGHT_DOWNSCALE=2`, `-DCAVE_LIGHTS=0` |
| PlayOS / ROG Ally build (implemented, sprint-002) | `docs/sprint-002-rog-ally-playos.md`; root `CMakeLists.txt`, `manifest.json`, `assets/icon.png`, `playos_compat.*`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c` | `CAVE_PLAYOS` guards (main.c 160/178 headers, 2810/2865 saves, 3218 `makeCaveCam`, 4081/4131 audio, 4144/4158 HUD cache, 4623 title, 5123/5127 lifecycle/audio, 5196 main, 5265 loop, 5328/5355/5377 draw blocks, 5457/5464 unload/exit); camera-scaling 480×272→1920×1080; 240×136 lightmap RT; XM kept; `platform_playos_set_frame_pacing` on device; files stay in this sample directory |
| PlayOS gotchas / traps (icon note: `assets/icon.png` is ignored by the repo `psp-tests/**/*.png` rule — commit it with `git add -f`) | `docs/memory-map.md` §4.9–4.11; sprint-002 §11 | single-level `BeginTextureMode`/no nested RT; RT flip; re-apply screen camera after `EndTextureMode`; `platform_playos_set_frame_pacing` vs `SetTargetFPS` (sleep overshoot → 55 fps); `playos-dev shot` (shell wlr-screencopy), not raylib `TakeScreenshot`; virtual-pad `BTN_DPAD` ignored → use `DPAD_Y/X` axes; old devd on 0.3.49 lacks `games_deploy` |
| ROG Ally visual polish (implemented, sprint-003) | `docs/sprint-003-rog-ally-visual-polish.md`; PlayOS-only guards in `main.c` (`BG_W/H/S` 3282, `bgDx/bgDy`, `buildBackdropTextures` 3544, `drawBackdropLayers` 3610, `GLOW_TEX_N` 4003, `buildPlayosVignetteTexture` 4529, `drawPlayosVignette` 4555, `drawPlayosDust` 4565, `FOG_W/H` 4337), `rlpsp_light2d_playos.c` (lightmap/falloff), `playos_compat.c` (`cave_playos_post_*`, `cave_playos_surface_override`), root `CMakeLists.txt` (`CAVE_LIGHT_DOWNSCALE`, `CAVE_HD_BACKDROP`, `CAVE_POST`) | 512×272 backdrop (design-space sampling), lightmap 480×272 downscale 1 + 128 falloff, 128 glow + wider ring, vignette/dust, 256×96 fog, `CAVE_POST` scene-RT shader pass (bloom/grade/vignette; default ON device); `CAVE_LIGHTS=0` build fixed; PSP/Vita code paths untouched (0 PlayOS tokens) |
| PSP visual polish (implemented, sprint-005) | memory-map §2.8/§3.4/§4.13/§5; `docs/sprint-005-psp-visual-polish.md` §12; `main.c` guards 4562/4567/5394/5741/5880/5915/6015, glow/fog defines 4024–4037/4367–4373, `Makefile` (`POLISH ?= 1` → `-DCAVE_PSP_POLISH`; `POLISH=0` bit-identical to T0 title/cave/ttest) | shipped: 64×32 POT vignette (8,192 B) + 36 dust motes after lighting before HUD/menu + `LIGHTS=0` 0-warning cleanup; 128 glow / 0.90r ring / 256×64 fog built and measured over the PSP-1000 60 fps GE gate (52–59 fps) and reverted per fallback; final VRAM `requested=892932 free=89600 largest=56832`, shadow 630,784, 0 failures/evictions; final perf title 16.681/59.95, CAVE_TEST 16.698/59.89, TITLE_TEST 16.675/59.97, LIGHTS=0 16.678/59.96 (Lane A), Street 59.93–59.99; no HD/downscale 1/post |
| Smooth motion + refresh (implemented, sprint-006) | `docs/sprint-006-smooth-motion-and-refresh.md` §12; shared `main.c`: `view_pixel_scale` 3212, `cam_smooth_damp` 3224, `camera_apply_render` 3243, `updateCamera` 3260, `render_prev_snapshot`/`render_prepare` 3388/3410, `snap_world_px` 3457, `DRAW_TITLE_WIND_TRAVEL` 4874, `readInputLatched` 5793, `renderScene` 5932, unified loop 6175+; `playos_compat.c` (`cave_playos_pacing_target` 242, `CAVE_REFRESH`, `PACING` log); root `CMakeLists.txt` (`CAVE_PLAYOS_REFRESH` 60/120, `CAVE_INTERP`), `Makefile`/`vita/CMakeLists.txt` (`CAVE_INTERP`, default 0) | physical-px camera snap (PlayOS 4→1 px, Vita direct 2→1 px, PSP unchanged), spring camera + look-ahead + soft catch-up, fixed 60 Hz logic + interpolated render (player/bullets/fx/title floats, time-based visuals, gamepad edge latch), Ally 60 Hz default / 120 Hz opt-in (`PRESENT fps=120 logic=60 dropped=0`), test arms capped to 60 Hz and byte-identical logs; desktop env override; PSP build-only, Vita blocked |
| Experimental camera zoom (planned, sprint-007) | `docs/sprint-007-experimental-camera-zoom.md`; shared `main.c`: `ZOOM` call sites 3243/3249, 3260/3262–3263, 3343–3358, 3457/3459, 3825, 3868–3869, 4005–4006, 4314–4316, title `tkz` 5276 (unchanged); `CaveInput` 1865, `readInput`/`readInputLatched` 5793; sprint-006 camera/render anchors 3212/3243/3260/3388/3410 | runtime `viewZoom`/`viewZoomRender` in gameplay camera/culling/lights/backdrop (base `ZOOM 2.25f` + title kept); L/R shoulder presets `{2/3, 1, 4/3, 2}` with short ease + exact settle; camera/entity snap on `viewZoomRender`; 120 Hz zoom interpolation; log `ZOOM k=…`; tests locked 1×; PSP zoom-out GE-gated; title/HUD unchanged |
| Docs / memory map | `docs/index.md`, `docs/memory-map.md`, `docs/sprint-001-psvita-port.md`, `docs/sprint-002-rog-ally-playos.md`, `docs/sprint-003-rog-ally-visual-polish.md`, `docs/sprint-004-vita-visual-polish.md`, `docs/sprint-005-psp-visual-polish.md`, `docs/sprint-006-smooth-motion-and-refresh.md`, `docs/sprint-007-experimental-camera-zoom.md` | `mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs` |

Full details, memory layout, state machine, tests and traps: **[memory-map.md](memory-map.md)**.
