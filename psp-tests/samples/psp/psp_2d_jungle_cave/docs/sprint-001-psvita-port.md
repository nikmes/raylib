# Sprint JC-V1 — PS Vita port of `psp_2d_jungle_cave`

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and both build systems live here) |
| Repository / base | `raylib-psp` `master` @ `a1728af23` (`jungle cave: add PS Vita port sprint plan`); `main.c` last changed in `2b080607c` (ZOOM 2.25 camera + full-height `drawBackdropLayers` stretch both committed). Working tree clean at readiness review (§0.1); verify with `git -C /home/psp/raylib-psp status` and re-check anchors if newer commits landed |
| Vita library | v2d **2.2.0** @ `1b4df0de1` — separate checkout at `/home/psvita/vita-work/v2d`, consumed as an external dependency via `V2D_DIR` (not a sibling game project) |
| PSP toolchain | `PSPDEV=/home/psp/pspdev` (`docs/psp/environment.md`), PSPSDK `psp-config` |
| Vita toolchain | `VITASDK=/home/psvita/vitasdk`; `arm-vita-eabi-gcc`, `vita-elf-create`, `vita-make-fself`, `vita-pack-vpk`, CMake ≥ 3.20, Ninja, Python 3 |
| Devices | PSP-1000 (32 MB, PSPLink) and PS Vita **PCH-1000 fw 3.70** (model `0x10000`, default clocks), VitaCompanion on the LAN |
| Title / version (proposed) | title ID `VJCV00001` (4 letters + 5 digits), APP_VER `01.00`, name "Jungle Cave" |
| Started / closed | 2026-12-26 / 2026-12-26 |
| Tasks | 15/16 `done`; T10 `blocked` on PSP-lane write access for the PSP hardware parity log (see §12) |
| Status | **Closed (2026-12-26)** — implemented and verified on PCH-1000 fw 3.70 at 60 fps; PSP build regression clean; PSP hardware parity log pending |

## 0. Handover

**Situation.** `main.c` is a 4712-line, single-file, procedural 2D platformer (Creepy Cavern Crawl)
that currently builds only for the PSP with the sample `Makefile` + raylib-psp. This sprint adds a
PS Vita build **inside this same directory** (`vita/`) that compiles the *same* `main.c` against
v2d 2.2.0 for PS Vita, while the existing PSP `make` path keeps working unchanged from the same
checkout. No game logic changes are planned; the work is a thin PSP compatibility layer, a v2d
lightmap shim, a 480x272 → 960x544 screen mapping, an XM → OGG music asset swap, and Vita save
path/lifecycle handling.

**Read before acting**, in this order:

1. `../../../../../../vita-work/v2d/README.md` and `docs/api-stability.md` — v2d 2.2.0 public
   surface (raylib 6.2 2D subset + native extensions; `V2D_*`/`SceGxm` only).
2. `../../../../../../vita-work/v2d/docs/getting-started.md` — template → VPK → console,
   `deploy.sh`, `v2d_user_dir()`, logs, `SetExitKey(KEY_NULL)`.
3. `../../../../../../vita-work/v2d/docs/recipes/gxm-render-targets-and-blend-modes.md` —
   render targets, scene switching (**no nested `BeginTextureMode`**), blend-mode table.
4. `../../../../../../vita-work/v2d/docs/recipes/vita-pad-and-touch-mapping.md` — pad/gamepad
   enum mapping, deadzone, default exit key.
5. This sample's `main.c` (top header comment describes every subsystem), `Makefile`,
   `psp_counters.c/.h`; `../../../../../../vita-work/creepy-cavern-crawl/README.md` and
   `music/creepy_cavern_crawl_preview.ogg` (the 45 s 8-channel music asset).
6. Reference port pattern: `../../../../../../vita-work/space-invaders-v2d/CMakeLists.txt`
   (v2d `add_subdirectory` + `V2D_DIR` + `v2d_add_vpk`), and
   `../../../../../../vita-work/galaga-vita` (480x272 canvas + 2x blit, 60 fps).

**First action.** Run T0: record the PSP baseline artifacts and the v2d/host compile-probe result
(commands in §0 and §5) before touching any file.

**Hard rules.**

- **One source tree, two builds.** All new files live under this sample directory (the only
  path this account can write: `/home/psp/raylib-psp` and `.git` are psp-owned; the sample dir
  carries an ACL for `psvita`). Repo root files (`.gitignore`, `CONVENTIONS.md`, …) must not be
  modified; use a sample-local `.gitignore` if needed. Commits are made by the repo owner.
- **The PSP build must not change behaviour.** Every edit to a PSP-shared file (`main.c`,
  `psp_counters.h`, optional `Makefile`) is wrapped in `#if defined(CAVE_VITA)` or
  `#if defined(PLATFORM_PSP)`; with `CAVE_VITA` undefined the preprocessing and code generation for
  the PSP build must stay equivalent. New Vita-only code lives under `vita/` and is never added to
  the PSP `Makefile`'s `OBJS`.
- **Native SceGxm only.** No GL/GLES/EGL/vitaGL/Piglet/SDL graphics; `v2d/scripts/check_no_gl.sh`
  must pass on the game ELF. v2d public headers only (`include/raylib.h`, `include/v2d.h`);
  do not include `src/` internals.
- **No per-frame allocation/file I/O added by the game.** Draw calls stay inside
  `BeginDrawing..EndDrawing`; render-target switches only inside a frame; no `sceGxmFinish` in the
  loop. Do not call `BeginTextureMode` while another RT mode is active (v2d rejects nesting).
- **Do not add an XM/MOD decoder to v2d for this sprint.** v2d supports WAV/OGG/MP3/QOA music;
  the XM is replaced on Vita by the existing 48 kHz stereo OGG render of the same track (§5).
- **Evidence only from the real devices.** The host probe checks compilation/API only; PS Vita
  speed/pixels/audio come from the PCH-1000 with device, firmware, clocks and build id logged.
  Never send VitaCompanion `destroy`/`reboot`; keep the console reachable. Long runs should stay
  short/focused (console stall state precedent).
- **Learnings write-back is part of the work, not an afterthought.** Whenever implementing a task
  teaches something reusable or another port would hit it (v2d behaviour, GXM/RT/blend rule,
  PSP→Vita mapping, audio/asset conversion, input/timing, measurement technique), record it in
  the `/home/psvita/` knowledge base **in the same working session**:
  - new/updated `LL-NNN` entry with evidence + action in
    `/home/psvita/vita-work/v2d/docs/lessons-learned.md` (next free number; append-only);
  - new/updated recipe in `/home/psvita/vita-work/v2d/docs/recipes/` + index row in
    `docs/recipes/README.md` (generic, with verification and pitfalls);
  - generalizable facts copied into the canonical skill draft
    `/home/psvita/vita-work/v2d/docs/skill/psvitadeveloper/SKILL.md` / `references/*.md`
    with a source tag (`[measured: device, firmware, date]`, `[public: …]`, `[derived]`,
    `[practice]`, `[practice, LL-NNN]`), then synchronise the installed skill with
    `bash /home/psvita/vita-work/v2d/scripts/install_skill.sh` (validates frontmatter, rejects
    repo-relative links/`TODO`, copies to `~/.kimi-code/skills/psvitadeveloper/` and diffs).
  - Keep repo-specific detail in v2d docs and generic technique in the skill; do not put
    `docs/`/`src/` relative links in the skill. T15 audits the complete write-back at close.
- **Do not revert PSP-side work.** At readiness review the tree was clean at `a1728af23`
  (`main.c` last changed in `2b080607c`: ZOOM 2.25 camera + full-height backdrop stretch). If
  newer commits or a WIP diff appear before/during implementation, preserve them; re-read
  `main.c` at task start — line numbers in this doc are anchors and will drift.

**Commands.**

```sh
# ---- PSP (unchanged; run in the PSP-side environment, psp user) ----
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
cd /home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
make clean && make                                   # default FRAMES=600 capture build
make clean && make DEBUG_FLAGS="-DCAVE_TEST" FRAMES=600   # scripted run

# ---- PS Vita (this account; v2d checkout is the external library dependency) ----
export VITASDK=/home/psvita/vitasdk
export V2D_DIR=/home/psvita/vita-work/v2d
cd /home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR
cmake --build build-vita
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk   # expect 0 errors / 0 warnings
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave             # expect PASS
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10 install           # first time install
BUILD_DIR=$PWD/build-vita $V2D_DIR/scripts/deploy.sh --no-build \
  --vpk build-vita/psp_2d_jungle_cave.vpk --log-wait=10                   # fast loop

# ---- capture / A-B variants ----
cmake -S vita -B build-vita-capture -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR \
  -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234 -DCAVE_VITA_SHOTS=ON
cmake --build build-vita-capture
```

**Do not touch.** Game rules, room templates, physics constants, scoring, title-screen art/strings
and the deterministic `CAVE_TEST`/`TITLE_TEST` scripts (parity is the point of the port);
`audio_data.h` (PSP WAV/XM data stays byte-identical); the PSP `Makefile` targets/CFLAGS (an
extra phony `vita:` shortcut is optional and must not affect `all`); any repo-root or PSP-library
source. No new public API in v2d.

**Done means** §10 below, with evidence in each task row.

## 0.1 Readiness review (2026-12-26)

Audited this plan against `raylib-psp` `master` @ `a1728af23` (`main.c` 4712 lines, last changed
in `2b080607c`, working tree clean) and v2d 2.2.0 @ `1b4df0de1`. The host syntax probe was
re-run on the current `main.c` against v2d headers + the PSP-only shim: **exit 0, 0 errors,
0 warnings**. Every anchor in §6.4 was re-checked at 4712 lines. **Verdict: ready for
implementation — no blocking unknowns.** Facts verified during the review and pinned decisions:

1. **Title ID is compiled into v2d, not just the VPK.** `v2d_user_dir()` returns
   `V2D_DATA_DIR` (`"ux0:data/" V2D_TITLE_ID`) expanded inside v2d's own sources from the
   `V2D_TITLE_ID` compile definition (`src/platform/vita/v2d_vita_internal.h`). Therefore
   `V2D_TITLE_ID="${GAME_TITLE_ID}"` (and `V2D_VITA=1`) must be added with directory scope
   (`add_compile_definitions(...)`) **before** `add_subdirectory("${V2D_DIR}" ...)`; game-only
   defines (`CAVE_VITA`, `FRAMES`, `VSYNC`, `CAVE_LIGHTS`, `CAVE_LIGHT_DOWNSCALE`, `CAVE_TEST`,
   `TITLE_TEST`, `CAVE_FIXED_SEED`, `CAVE_VITA_SHOTS`, `CAVE_PROFILE`) use
   `target_compile_definitions(psp_2d_jungle_cave PRIVATE ...)` so they do not leak into the v2d
   subtree. `v2d__log_init()` (called by `InitWindow`) runs `v2d__ensure_data_dir()` →
   `sceIoMkdir("ux0:data")`, `ux0:data/<TITLE>`, `ux0:data/<TITLE>/shaders`, so the save file and
   log directory exist before `loadHighScore()`. `v2d_add_vpk()` sets the `VITA_TITLEID` cache
   variable with FORCE; `deploy.sh` reads `VITA_TITLEID:` from `$BUILD_DIR/CMakeCache.txt`.
2. **Input timing is solved, not accepted as latency.** `InitWindow` polls once
   (`v2d__vita_input_init()` → `v2d__vita_input_poll()`), which opens and marks the frame polled
   (`v2d__input_update()` sets `frame_open=1`, copies `prev←cur`, computes pressed/released
   edges, sets `polled=1`). `BeginDrawing` only polls if the frame is not yet polled
   (`if (v2d__input_frame_begin()) v2d__vita_input_poll();` returns 0 when already polled), and
   `EndDrawing` closes the frame. A `PollInputEvents()` call made at loop top therefore becomes
   the frame's single poll: `readInput()` sees the fresh snapshot **and** fresh press edges, then
   `BeginDrawing` skips its poll. Pin: on Vita call `PollInputEvents()` immediately before
   `readInput()` (guarded in the main loop, or at the top of `readInput`); no `CAVE_TEST` effect
   (scripted input ignores the pad). Verify with the hardware press pass (T9).
3. **Deadzone.** `v2d_set_input_deadzone(0.0f)` is accepted (clamped 0..0.9) and sets
   `s.deadzone = 0`; `normalize_stick` then leaves the normalized raw value untouched (only exact
   centre is 0), so the game's own 0.30 deadzone + rescale produces the PSP curve. Call it after
   `InitWindow` on Vita.
4. **Exit key.** v2d default `s.exit_key = KEY_ESCAPE`, mapped from `V2D_PAD_START` →
   `KEY_ESCAPE`/`GAMEPAD_BUTTON_MIDDLE_RIGHT`; `WindowShouldClose()` includes
   `v2d__input_exit_requested()` (`IsKeyPressed(KEY_ESCAPE)`). `SetExitKey(KEY_NULL)` after
   `InitWindow` is mandatory because the game uses START for confirm/next-cave.
5. **Vblank / FPS cap.** `v2d_vblank_interval_for_fps(0)` returns 0 and `SetTargetFPS(0)` logs
   "uncapped vblank pacing" and sets 0. Keep `PSP_SetVsync(VSYNC)` (shim →
   `v2d_set_vblank_interval(VSYNC ? 1 : 0)`) and compile `SetTargetFPS(0)` out under `CAVE_VITA`.
6. **Camera transform coverage and scene reset confirmed.** `v2d_batch_add_quad_fast()` →
   `batch_emit_quad_prepared()` applies the active Camera2D to every fast quad (solid rects,
   sprites, `DrawTexturePro`, text glyph quads); gradients go through
   `v2d_batch_add_quad_verts()` with the same camera branch. `v2d_batch_new_scene()` resets
   `camera` (zeroed), `cam_c/cam_s`, `scissor_active`, run state and batch blend to ALPHA, and
   `gxm_apply_scene_state()` calls it on both `BeginTextureMode()` and `EndTextureMode()`. The
   global `v2d__blend_state` survives but the batch camera does not — the light2d shim must
   re-`BeginMode2D(vita_screen_camera())` after `EndTextureMode()` and set blends explicitly.
7. **Render-target limits and timing.** `LoadRenderTexture(240,136)` is valid after `InitWindow`
   and before the first frame (GPU pools initialized at GXM init; `core_render_texture` does the
   same); display `scenesPerFrame = 8`, `V2D_MAX_TEX_MODE_SWITCHES = 7` RT switches per frame,
   RT `scenesPerFrame = 2`; the per-frame light pass is one RT switch (display scene → RT →
   display scene). RT backing texture is LINEAR min/mag → the 240x136 lightmap composites
   bilinearly to (0,0,480,272) logical under the 2x screen camera. A second switch per frame
   (e.g. title/gameplay overlap) is also within limits; never nest.
8. **Premultiplied textures make additive light work like PSP.** v2d premultiplies uploaded RGBA8
   (`premultiply_rgba()` in `src/core/v2d_texload.c`) and ADDITIVE is `(ONE, ONE)`, so a
   white-RGB / alpha-falloff texture tinted by `light.color` adds alpha-weighted colour —
   equivalent to raylib's additive `(SRC_ALPHA, ONE)` semantics. `ClearBackground(ambient)` with
   alpha 255 keeps the lightmap opaque under ONE/ONE additive (clamped), so `BLEND_MULTIPLIED`
   (`DST_COLOR, 1-SRC_A`) computes `src*dst`. Title `glowTex` halos therefore keep their PSP
   shape; still verify with pixel probes (T5).
9. **Audio asset and memory accounting.** OGG: Vorbis 48 kHz stereo, 160 kbps, 45.05 s,
   1,047,281 B, sha256 `1266d0261d61a2a5a979b12500dded26d1a1549b53c654009d5ed0b96bed085e`
   (`creepy-cavern-crawl/music/creepy_cavern_crawl_preview.ogg`, v5 8ch/6 patterns/23 samples,
   same arrangement as the embedded XM). `V2D_MUSIC_MAX_COMPRESSED` is 32 MiB. The compressed
   copy (`malloc`) and the 16 KiB decode scratch (`V2D_MUSIC_DECODE_CHUNK = 4096` frames × 2 ch ×
   2 B, `malloc`) live on the newlib heap (default weak `_newlib_heap_size_user` = 32 MiB); the
   64 KiB stream ring and the sound PCM copies live in the 4 MiB audio block
   (`heap_alloc(&s.heap, ...)`; spring ~31 KB + coin ~36 KB S16). `music_mem_used` accounts
   `compressed + 16 KiB` (~1.06 MB). dr_wav handles the 8-bit coin WAV (u8→s16) — confirm on
   device. `audioClose()` must stay before `CloseWindow()`.
10. **Screenshot API.** `v2d_screenshot(name)` → `TakeScreenshot()` → `LoadImageFromScreen()`,
    which requires being outside `BeginDrawing..EndDrawing` (otherwise readback fails with a
    warning), blocks for the readback, saves relative names to `v2d_user_dir()/<name>`, and logs
    `SCREENSHOT: saved [path] (960x544)`. `CAVE_VITA_SHOTS` hooks only after `EndDrawing()` and
    only in shot builds (never in timing/soak runs).
11. **Packaging assets.** `v2d/templates/v2d_game/sce_sys/` provides indexed `icon0.png`
    (128×128), `livearea/contents/bg.png` (840×500), `startup.png` (280×158), `template.xml`,
    plus `pic0.png`; `v2d_add_vpk()` packs icon0/bg/startup/template.xml (optional `APP_FILES`
    pairs for extra files), `check_vpk.py` enforces indexed PNGs, `check_no_gl.sh` takes artifact
    path(s) to scan, Python 3.12 is available for `embed_blob.py`/shader/font generation.
12. **Include resolution.** Quoted `"psp_counters.h"` and `"audio_data.h"` resolve from
    `main.c`'s own directory (sample root); `platforms/rlpsp_light2d.h` has no sample-root
    `platforms/` dir so `-I ${CMAKE_CURRENT_LIST_DIR}/include` (`vita/include/platforms/...`)
    wins; `psp_selfreport.h` comes from `-I ${CMAKE_CURRENT_LIST_DIR}/../../../profile`
    (`PSP_PROFILE_SELF` defaults to 0 → empty macro, no PSP headers); `psp_counters.h` needs
    its `<GL/gl.h>` include guarded by `#if defined(PLATFORM_PSP)`. `main.c` must include
    `"vita_compat.h"` under `CAVE_VITA` right after `"psp_selfreport.h"` because
    `PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR` at lines 147–148 expand to the shim's empty macros
    before use; add `-I ${CMAKE_CURRENT_LIST_DIR}` (or place the header in `vita/include/`) so
    the quoted include resolves.
13. **Counters symbol.** `main.c` references only `PspCountersReset`, `PspCountersDump`,
    `PspCountersSwapCalls`, `PspCountersSwapSeconds` — the `pspCounters` variable is never
    referenced (`grep -n pspCounters main.c` is empty), so the Vita counters file only needs the
    four functions (it may still define the struct symbol).
14. **Re-verified anchors (4712-line `main.c`).** PSP headers 133–134; `platforms/rlpsp_light2d.h`
    142; module macros 147–148; `loadHighScore` 2675 / path 2678; `saveHighScore` 2695 / path
    2698; `makeCaveCam` 3024; texture-format calls 3267/3289, 4030/4032; `drawLighting` 3754;
    `audioInit` 3791 (`LoadMusicStreamFromMemory` 3817); `hudInit` 3840 (text-cache creates
    3844–3850, replays 3857–3860); `drawTitleScreen` 4156 (title light passes 4237–4239 and
    4338–4340); `loadHighScore`/`saveHighScore` call sites 2675/2695; `main()` 4570
    (`PSP_SetVsync` 4577, `SetTargetFPS(0)` 4578, light load 4581, draw block 4650–4664,
    `scePowerTick` 4680, light unload 4696, `while(1)` tail ~4704–4710).

**Pinned choices from this review** (the remaining open points in the draft are now decided):

- **Quit path (T3):** on `GS_TITLE` only, `in->backPressed` (Circle or Select, both unused on
  the title screen today) sets a Vita-only close request → `v2d_request_close()` + log
  `CAVE quit requested`. No new OPTIONS item; controls otherwise identical to PSP.
- **Input (T9):** `PollInputEvents()` immediately before `readInput()` in the Vita loop +
  `v2d_set_input_deadzone(0.0f)` after `InitWindow`.
- **Fixed seed (T10):** guarded `#if defined(CAVE_FIXED_SEED)` replacing the `GetTime()`/address
  seed mix with `(unsigned int)(CAVE_FIXED_SEED)` (applies to PSP builds too when
  `DEBUG_FLAGS=-DCAVE_FIXED_SEED=0x5EED1234u` is passed); `if (seed == 0u) seed = 1u;` stays.
- **Shots (T11):** `CAVE_VITA_SHOTS` calls `v2d_screenshot()` after `EndDrawing()` only at:
  `CAVE_TEST` frames 0/60/150/300/599 → `cave_gp_000/060/150/300/599.png`; completion frames
  340/365 → `cave_complete_340/365.png`; `TITLE_TEST` frames 5/70/85/125/130 →
  `cave_title_005/070/085/125/130.png` (title, options, credits, high score, play).
- **Audio source (T6):** `vita/audio/creepy_cavern_crawl.ogg` is a verbatim copy of the v5
  preview OGG (sha256 above); provenance recorded in `vita/README.md`/T6 evidence.
- **CMake define scope (T1/T2):** `V2D_VITA=1` + `V2D_TITLE_ID` directory-scope before
  `add_subdirectory(v2d)`; all `CAVE_*`/`FRAMES`/`VSYNC` defines target-scope on the game.
- **Compat header include (T2):** guarded `#include "vita_compat.h"` in `main.c` after the
  existing includes; header at `vita/vita_compat.h` with `-I ${CMAKE_CURRENT_LIST_DIR}`.

## 1. Objective

From one checkout of this sample directory:

1. `make` still produces the existing PSP build (same code path, same behaviour; guarded additions
   compile out), and
2. `cmake -S vita -B build-vita … && cmake --build build-vita` produces a `VJCV00001` VPK built from
   the **same `main.c`** against v2d 2.2.0,

such that on a physical **PS Vita PCH-1000 fw 3.70** the game boots to the title screen at
480x272 logical / 960x544 physical (exact 2x), renders title, gameplay, HUD, parallax backdrop and
the torch/lamp/campfire lightmap, plays the 45 s OGG music and WAV SFX, saves/loads
`intothecaves.sav` under `ux0:data/VJCV00001/`, runs a fixed-seed `CAVE_TEST` 600-frame log whose
gameplay state matches the PSP run, holds 60 fps, and exits cleanly (`shutdown: complete`, no core
dump).

## 2. Why now

The sample is the most complete native 2D game written on raylib-psp (procedural art/atlas, room
graph generation, camera, lighting, audio, persistence, deterministic tests). Porting it to v2d
validates the v2d 2.2.0 raylib-compatible surface on a real non-trivial game and produces one
codebase that ships for both handhelds. The host compile probe already confirms every raylib call
the game makes exists in v2d headers, so the remaining work is bounded and testable task by task.

## 3. Scope

**In:** `docs/` (this sprint), new `vita/` build + shims + assets under the sample directory;
minimal `#if defined(CAVE_VITA)` / `#if defined(PLATFORM_PSP)` guards in `main.c` and
`psp_counters.h`; optional phony `vita` target in the sample `Makefile`; PSP regression
verification; hardware verification/evidence.

**Out:** gameplay/art/content changes; 960x544-native re-layout (keep 480x272 logical × 2 exact);
new XM/MOD decoder in v2d; v2d public API changes or library fixes (file issues/follow-ups
instead); PSP build-system changes (no CMake port of the PSP side); emulator/Vita3K verification
claims; PS TV/peripheral testing; adding new VPKs to v2d itself.

## 4. Preconditions

- [ ] PSP baseline recorded (T0): clean `make` artifact hashes + `CAVE_TEST`/`TITLE_TEST` logs.
- [ ] Working tree checked at start: clean at `a1728af23` / `main.c` `2b080607c` at readiness
      review; record any newer HEAD/WIP diff so it is preserved when guards are added.
- [ ] `VITASDK=/home/psvita/vitasdk` works (`arm-vita-eabi-gcc`, `vita-elf-create`,
      `vita-make-fself`, `vita-pack-vpk`, `$VITASDK/share/vita.cmake`,
      `$VITASDK/share/vita.toolchain.cmake`); CMake ≥ 3.20 + Ninja + Python 3.
- [ ] `v2d` checkout at `/home/psvita/vita-work/v2d` clean at `1b4df0d` (v2.2.0); its host tests
      pass (`cmake --preset host && cmake --build --preset host && ctest --preset host`) and it
      builds for Vita once (`cmake --preset vita && cmake --build --preset vita`).
- [ ] Console reachable via VitaCompanion (FTP 1337 / cmd 1338, default `192.168.0.109`) and
      `libshacccg.suprx` present on the console (`ur0:data/external/libshacccg.suprx` then
      `ur0:data/libshacccg.suprx`); app log `ux0:data/VJCV00001/log.txt` readable.
- [ ] Baseline core-dump count recorded (`psp2core-*` count) for the evidence runs.
- [ ] `vita/` + `docs/` can be created in this directory (ACL for `psvita` confirmed; repo root
      and `.git` are not writable by this account — commit is done by the repo owner).

## 5. Verified survey and baseline facts (2026-12-26)

### 5.1 Source and PSP build

- `main.c`: **4712 lines** at the time of drafting; single-file game. Constants: `VW 240`,
  `VH 136`, `S 2` → **480x272 logical screen**, `ZOOM 2.25f` (camera zoom out committed at
  `a475d2a1b`), `ROOM 10x8`, 4x4 rooms, `TILE 12`, `CAVE_LIGHTS 1`, `CAVE_LIGHT_DOWNSCALE 2`.
  `FRAMES` default 600, `VSYNC` default 1 in the PSP `Makefile`.
- Rendering entry points: `drawBackdrop()` (gradient + 3 parallax layers), `drawWorld()` (world
  `Camera2D`), `drawLighting()` (`rlpsp_light2d` pass + additive glow sprites), `drawHud()`
  (text/rectangles), `drawTitleScreen()` (screen-space title/credits/menu, includes its own
  light2d + glow + hero + embers), `buildFrameLights()` (returns `PspLight2D` in **480x272
  logical screen coordinates**).
- Save: `loadHighScore()` / `saveHighScore()` use `fopen("intothecaves.sav")` then
  `"host0:/intothecaves.sav"`, 2 `int`s (`highScore`, `highCave`); disabled under `CAVE_TEST`.
- Audio: `audioInit()` / `audioClose()` / `applyAudioSettings()`; assets in `audio_data.h`:
  - `audio_spring_wav` 31,262 B — RIFF, 1 ch, **16-bit, 22050 Hz** (jump);
  - `audio_coin_wav` 18,114 B — RIFF, 1 ch, **8-bit, 22050 Hz** (collect);
  - `audio_creepy_cavern_xm` 180,963 B — "Extended Module", 8 ch, 6 patterns, 23 samples
    (converted losslessly from the 8-channel MOD "Creepy Cavern Crawl").
- Deterministic tests: `CAVE_TEST` (`testInput()` scripted 0..460 frames, `testForceCollectAll()`
  at frame 340, per-60-frame `CAVE TEST` log lines, `gameState = GS_PLAY` at boot, save
  disabled, debug `CAVE FIRE`/light lines) and `TITLE_TEST` (scripted menu navigation with
  `TITLE TEST` lines). **Note:** boot seed is derived from `GetTime()` + address, so cross-device
  log comparison needs a fixed-seed knob (T10 adds `CAVE_FIXED_SEED`).
- Current main.c still passes the host compile probe against v2d headers (see 5.3).

### 5.2 v2d 2.2.0 facts that drive the design

- Public surface: `include/raylib.h` (raylib 6.2 2D subset + superset helpers) and
  `include/v2d.h` (native extensions: `v2d_user_dir`, `v2d_request_close`,
  `v2d_set_vblank_interval`, `v2d_stats`, `v2d_texture_get_stats`, `v2d_memory_stats`,
  `v2d_audio_stats`, `v2d_set_input_deadzone`, `v2d_screenshot`, profiling, effects/transition/
  grade, custom 2D Cg shaders). Static library built as an `add_subdirectory` target (`v2d`);
  exposes `${V2D_SOURCE_DIR}/include` publicly, defines `V2D_VITA=1`, `V2D_TITLE_ID`,
  `V2D_BUILD_ID`; links Sce stubs (`SceCtrl/Touch/Audio`; executable also links Display/Gxm/
  ShaccCg/LibKernel/Sysmem/Iofilemgr/Power). Options to force in the parent: `V2D_BUILD_EXAMPLES
  OFF`, `V2D_BUILD_TESTS OFF`, optional `V2D_PROFILING ON`.
- **Fixed screen 960x544** (stride 1024). `InitWindow(480, 272, …)` logs "requested 480x272,
  screen is fixed at 960x544" and continues; `GetScreenWidth/Height()` return 960/544. There is
  no automatic scaling: the game draws in physical pixels. The chosen mapping is a 2x screen
  `Camera2D` (§6.4).
- **Camera2D transforms every quad at record time** (shapes, gradient, sprites, rotated sprites,
  text glyphs, `DrawTexturePro` — all go through `V2dVertex` emit with camera apply), including
  when the camera is set by `BeginMode2D`. `EndMode2D` clears the camera (no stack). Tile
  snapping: the game's per-screen-pixel camera snap divides by `ZOOM`; at `ZOOM*2` one screen
  pixel is `1/(2*ZOOM)` logical → preserved.
- **Render targets**: `LoadRenderTexture(w,h)` (RGBA8 linear, internal S8D24 depth, RT texture
  LINEAR-filtered, `scenesPerFrame = 2`; valid to create after `InitWindow` before the first
  frame), `BeginTextureMode` only inside `BeginDrawing..EndDrawing` and **not nested** (logs and
  ignores nested calls); `EndTextureMode` resumes a display scene; display target supports
  `scenesPerFrame = 8` / max 7 RT switches per frame; RT textures are readable in the same frame
  after `EndTextureMode`; image is upright. Both `BeginTextureMode` and `EndTextureMode` call
  `gxm_apply_scene_state()` → `v2d_batch_new_scene()`, which resets the batch camera, scissor,
  run state and batch blend to ALPHA (the global `v2d__blend_state` survives and is re-applied on
  the next draw). `SceGxmBeginScene` with NULL depth fails in raw GXM, v2d always binds depth;
  `EndDrawing` auto-closes an open RT mode with a warning.
- **Blend modes**: ALPHA `ONE, 1-SRC_A`; ADDITIVE `ONE, ONE`; MULTIPLIED `DST_COLOR,
  1-SRC_A` (alpha `DST_ALPHA, 1-SRC_A`); ADD_COLORS `ONE, ONE`; SUBTRACT `ONE, ONE` (color
  SUBTRACT, alpha ADD). With an **opaque** lightmap (`alpha = 255`) MULTIPLIED computes
  `dst = src * dst`, matching PSP `glBlendFunc(GL_ZERO, GL_SRC_COLOR)`. Uploaded RGBA8 textures
  are premultiplied (`premultiply_rgba()` in `v2d_texload.c`), so ADDITIVE `(ONE, ONE)` on a
  white-RGB / alpha-falloff texture adds alpha-weighted colour — the same result as raylib's
  additive `(SRC_ALPHA, ONE)`; `ClearBackground(ambient)` with alpha 255 keeps the lightmap
  opaque through ONE/ONE additive, so the multiply composite stays `src*dst`.
- **Audio**: `LoadWaveFromMemory` via `dr_wav` (supports 8-bit u8→s16 and native-rate S16;
  mixer linearly resamples `rate*pitch/48000`; mono→stereo), `LoadMusicStreamFromMemory`
  supports `.wav`, `.ogg`, `.mp3`, `.qoa` only (max compressed 32 MiB, `V2D_MUSIC_DECODE_CHUNK`
  4096 frames; compressed copy ~1.05 MB + 16 KiB decode scratch are newlib-heap `malloc`s, the
  64 KiB stream ring and sound PCM live in the 4 MiB audio block; decode thread on USER_2,
  mixer on USER_1; OGG decode measured RTF 0.029); **no XM/MOD** (`docs/api.md`: "FLAC/XM/MOD
  remain absent").
- **Input**: `PollInputEvents()` polls and commits a snapshot with press/release edges; a poll
  when no frame is open (before `BeginDrawing`, after `EndDrawing`) opens the frame's single poll
  slot (`prev←cur`, edges computed, `polled=1`), and `BeginDrawing` then skips its own poll
  (`v2d__input_frame_begin()` returns 0 when already polled); `EndDrawing` closes the frame.
  `InitWindow` also polls once. Calling `PollInputEvents()` immediately before `readInput()` is
  therefore the supported zero-latency pattern. Mapping: CROSS=`RIGHT_FACE_DOWN`/`KEY_SPACE`,
  CIRCLE=`RIGHT_FACE_RIGHT`/`KEY_BACKSPACE`,
  SQUARE=`RIGHT_FACE_LEFT`/`KEY_Z`, TRIANGLE=`RIGHT_FACE_UP`/`KEY_X`, D-pad = `LEFT_FACE_*`,
  START=`MIDDLE_RIGHT`/`KEY_ESCAPE`, SELECT=`MIDDLE_LEFT`/`KEY_TAB`; left stick
  `GAMEPAD_AXIS_LEFT_X` normalized `raw<128 ? (raw-128)/128 : (raw-128)/127` with a default
  **0.2 per-axis deadzone (zeroing, no rescale)**. Default exit key `KEY_ESCAPE` = START (the
  game uses START for "next cave"/menu select → **must call `SetExitKey(KEY_NULL)`**).
- **Text**: `GetFontDefault()` is the embedded DejaVuSans subset TTF loaded at base size 10 (A8
  atlas page, ~1 MiB); `DrawText`/`MeasureText` apply the **same** clamp as raylib-psp
  (`fontSize < 10 → 10`, `spacing = fontSize/10`); glyph metrics/widths differ from PSP's
  bitmap font (centred text adapts via `MeasureText`; fixed HUD text needs a visual check).
- **Lifecycle**: `InitWindow` → `BeginDrawing`/`EndDrawing` loop → `CloseWindow()` (logs
  `CloseWindow: frames=…`, `shutdown: complete`, closes log, **calls `sceKernelExitProcess(0)`**).
  `WindowShouldClose()` = not ready || `v2d_request_close()` || exit-key pressed. No PSP power
  tick/delay APIs needed; PS Vita has no PSP `psp2/kernel` analog for `scePowerTick` /
  `sceKernelDelayThread` usage in the PSP tail.
- **Logging**: `TraceLog` to `ux0:data/<TITLE_ID>/log.txt` + stdout; file I/O helpers use
  `sceIo*`; relative reads resolve in `app0:`, writes belong under `ux0:data/<TITLE_ID>/`
  (`v2d_user_dir()` returns `"ux0:data/VJCV00001"`).
- **Validation scripts**: `scripts/check_vpk.py <vpk>`, `scripts/check_no_gl.sh <elf>` (scans
  symbols for `gl*`/`egl*`/`vgl*`/`vitaGL*`/`Piglet*`), `scripts/deploy.sh` (reads title ID from
  `$BUILD_DIR/CMakeCache.txt`; defaults `VITA_IP=192.168.0.109`, `VITA_IFACE=wlo1`,
  `VITA_SRC_IP=192.168.0.139`; install first, fast loop afterwards; checks new `psp2core-*`).
- **Template assets**: `templates/v2d_game/sce_sys/` (`icon0.png`, `livearea/contents/bg.png`,
  `startup.png`, `template.xml`) must be indexed PNGs (`check_vpk.py` enforces); copy as a base
  for `vita/sce_sys/`.

### 5.3 Verified compatibility probe (host, draft time)

Every raylib/2D function, type, enum and constant called by `main.c` exists in v2d headers. The
unmodified `main.c` compiles cleanly against v2d's headers when the PSP-only symbols are
supplied by a shim header:

```sh
# host-only API probe (no project files touched; shim headers in /tmp)
gcc -fsyntax-only -std=c11 -Wall -Wno-unused-function \
  -I<vita_compat_include> -I<v2d>/include -I<sample_dir> \
  -include <vita_compat_header> main.c
# result: exit 0, 0 errors, 0 warnings
```

Missing-from-v2d (must be shimmed/guarded, not raylib): `PSP_SetVsync`,
`PSP_SetTextureFormat`, `PSP_TEXTURE_5551/8888`, `PSP_TextCacheCreate`, `PSP_TextCacheReplay`,
`rlpspLoadLight2DTarget`, `rlpspUnloadLight2DTarget`, `rlpspBeginLight2D`,
`rlpspDrawLight2D`, `rlpspEndLight2D`, `PspCountersReset/Dump/SwapSeconds/SwapCalls`,
`PSP_MODULE_INFO`, `PSP_MAIN_THREAD_ATTR`, `PSP_PROFILE_SELF_REPORT`,
`PSP_POWER_TICK_ALL`, `scePowerTick`, `scePowerSetClockFrequency`, `sceKernelDelayThread`,
`<pspkernel.h>`, `<psppower.h>`.

### 5.4 Music asset

- `~/vita-work/creepy-cavern-crawl/music/creepy_cavern_crawl_preview.ogg` — Vorbis, **48 kHz
  stereo, 160 kbps, 45.05 s, 1,047,281 B**, sha256
  `1266d0261d61a2a5a979b12500dded26d1a1549b53c654009d5ed0b96bed085e`, rendered through
  METracker's `jar_mod` from the v5 8-channel MOD. `creepy-cavern-crawl/README.md` describes the same arrangement as the PSP
  sample's embedded XM (8 channels, 6 patterns, 23 samples, order 0..5 = 45 s loop). This is the
  drop-in replacement for the XM on Vita (generate from the embedded XM if an exact renderer is
  available; otherwise document the v5 OGG as the chosen render and record the tracks' identity).
- v2d `LoadMusicStreamFromMemory` copies the compressed data once (1.05 MB heap) and loops the
  stream in the decoder (`Music.looping` default true) — no file I/O at playback.

### 5.5 Scaling analysis (recommended approach)

- Externally the Vita must show the 480x272 logical game at exact 2x on 960x544 (nearest point
  sprites, 2x2 texel blocks), matching the Galaga/low-res pattern already proven at 60 fps.
- **Chosen: screen-space 2x `Camera2D`** (instead of a canvas RT). All screen-space draw code
  (`drawBackdrop`, `drawLighting`, `drawHud`, `drawTitleScreen`, credits) stays in the game's
  existing 480x272 coordinates and is drawn under a camera
  `{ target=(0,0), offset=(0,0), zoom=2, rotation=0 }`; the world camera in `makeCaveCam()` uses
  `offset=(VW*S, VH*S)=(480,272)` and `zoom=ZOOM*2` (=4.5 at current ZOOM 2.25). The camera
  transform handles sprites, rectangles, gradients and glyph quads alike; `updateCamera` culling
  and the non-integer-zoom pixel snap remain logical and unchanged; light positions from
  `buildFrameLights()` stay in 480x272 logical screen coordinates.
- Rejected alternative: render the game to a 480x272 RT then 2x blit. It conflicts with the
  lightmap pass (nested `BeginTextureMode` is rejected by v2d) unless `drawLighting` and the
  title light pass are restructured into sequential scene passes. Keep that as fallback only if
  the camera approach hits an unexpected v2d issue; record the reason if adopted.

### 5.6 Lightmap shim analysis

PSP semantics (`src/platforms/rlpsp_light2d.c`): `BeginLight2D` opens a half-resolution colour
target (`480/downscale × 272/downscale` = 240x136 @ downscale 2), clears it to the ambient colour,
enables additive blending; `DrawLight2D` emits a 64x64 radial falloff quad per light at
`((pos − r)/downscale, (pos − r)/downscale, 2r/downscale)` tinted by `light.color`;
`EndLight2D` closes the target and multiplies it over the full screen using
`glBlendFunc(GL_ZERO, GL_SRC_COLOR)`; fallback when RT is unavailable = additive falloff straight
to screen.

Vita shim (`vita/rlpsp_light2d_vita.c`) with the **same struct fields/functions** so `main.c`
lighting code is untouched:

- `rlpspLoadLight2DTarget(downscale)`: `LoadRenderTexture(ceil(480/downscale),
  ceil(272/downscale))` (240x136), 64x64 `GenImageColor` falloff texture (alpha `(1-d)^2`,
  `LoadTextureFromImage`, `TEXTURE_FILTER_BILINEAR`, `TEXTURE_WRAP_CLAMP`), `ready`,
  `width/height`, `downscale`, `format=0`.
- `rlpspBeginLight2D`: `BeginTextureMode(rt)`, `ClearBackground(ambient)` (ambient alpha 255 →
  lightmap alpha stays 255 under ONE/ONE additive), `BeginBlendMode(BLEND_ADDITIVE)`.
- `rlpspDrawLight2D`: finite/radius/alpha guards + cull against target bounds; draw falloff quads
  with light tint (same coordinates/size as PSP).
- `rlpspEndLight2D`: `EndTextureMode()` → the new display scene has the camera cleared, so
  re-apply the 2x screen camera (shim calls `BeginMode2D(vita_screen_camera())`);
  `BeginBlendMode(BLEND_MULTIPLIED)`, `DrawTexturePro(rt.texture, src 240x136, dst (0,0,480,272),
  WHITE)`, `EndBlendMode()` (returns to ALPHA). Non-ready fallback: additive falloff quads
  straight to screen under the current camera, restore ALPHA.
- Camera/RT interaction: because the main scene is the display target, the light pass is a
  single RT switch (display scene #1 → RT scene → display scene #2). One RT per pass; never
  nested. `CAVE_LIGHTS=0` compiles none of this.

### 5.7 Expected performance basis (v2d measurements, to be confirmed on device)

- 5k sprites: 7.3 ms record, 60 fps; 900 mixed shapes: 14.8 ms, 60 fps; 900x600 rotated sprites
  with camera transform similar class; title screen ≈ 500–1000 quads (rain streaks 140×4,
  letters, menu glyphs, hero) + 3 backdrop layers; gameplay ≈ 150–400 quads + one 240x136
  lightmap pass + one full-screen multiply + backdrop layers + HUD text.
- Low-res RT + 2x blit paths measured 60.2 fps; full-screen 3-tap CRT is the only known heavy
  path and is not used here. Expect large headroom; measure record/submit on PCH-1000.

## 6. Layout and pinned decisions

### 6.1 Files (all inside this sample directory)

```
psp_2d_jungle_cave/
  Makefile                    # PSP build, unchanged (+ optional phony `vita` target)
  main.c                      # shared source; only guarded CAVE_VITA blocks
  audio_data.h                # PSP WAV+XM, byte-identical
  psp_counters.c/.h           # PSP harness; psp_counters.h gets one PLATFORM_PSP guard on <GL/gl.h>
  docs/
    sprint-001-psvita-port.md # this file
  vita/
    CMakeLists.txt            # Vita build (top-level project; add_subdirectory(v2d))
    CMakePresets.json         # optional convenience preset (toolchain + V2D_DIR from env)
    .gitignore  (or sample-local)  # build dirs/artifacts if repo root ignores do not cover all
    include/platforms/rlpsp_light2d.h   # shadow header found via -I
    rlpsp_light2d_vita.c      # light2d API on v2d RT + blend modes
    vita_compat.h/.c          # PSP_* shims, text-cache table, screen camera, save path helper;
                              # header included from main.c (`-I ${CMAKE_CURRENT_LIST_DIR}`)
    psp_counters_vita.c       # PspCounters* on v2d stats
    audio/creepy_cavern_crawl.ogg       # 45 s 48 kHz stereo OGG (checked in binary)
    sce_sys/                  # icon0.png, livearea/contents/{bg,startup}.png, template.xml
  build-vita/                 # generated; already ignored by repo `.gitignore` (`build-*/`)
```

### 6.2 Build commands and CMake contract

- Source dir `vita/`, build dir `build-vita/` at the sample root (ignored by repo root
  `.gitignore` line `build-*/`; verify `.vpk`/`.velf`/`.self`/`.vpk_param.sfo` are covered or add
  a sample-local `.gitignore`).
- `vita/CMakeLists.txt`: `cmake_minimum_required(VERSION 3.20)`, project, C11 + GNU extensions;
  cache vars `V2D_DIR` (fallback `$ENV{V2D_DIR}`, fatal error if unset/missing), `GAME_TITLE_ID`
  default `VJCV00001`; `V2D_BUILD_EXAMPLES OFF`, `V2D_BUILD_TESTS OFF` (FORCE);
  `if(VITA)` include `$ENV{VITASDK}/share/vita.cmake` and **before**
  `add_subdirectory(v2d)` set directory-scope `add_compile_definitions(V2D_VITA=1
  V2D_TITLE_ID="${GAME_TITLE_ID}")` (v2d compiles `v2d_user_dir()`/log paths from
  `V2D_TITLE_ID`), compile options copied from the v2d template
  (`-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -g -ffunction-sections
  -fdata-sections -Wall -Wextra -Wno-unused-parameter -fsigned-char`), link options
  `-Wl,--gc-sections -Wl,--defsym=__sce_headroom=0x1000`. All game-only defines
  (`CAVE_VITA=1`, `FRAMES`, `VSYNC`, `CAVE_LIGHTS`, `CAVE_LIGHT_DOWNSCALE`, `CAVE_TEST`,
  `TITLE_TEST`, `CAVE_FIXED_SEED`, `CAVE_VITA_SHOTS`, `CAVE_PROFILE`) use
  `target_compile_definitions(psp_2d_jungle_cave PRIVATE ...)` so they do not leak into the
  v2d subtree. Python 3 (3.12 available) is required for v2d's font/shader blob generation and
  `embed_blob.py`.
- Options → defines: `CAVE_FRAMES` (default **0** = interactive play; capture builds pass 600 or
  set `CAVE_TEST=ON`), `CAVE_VSYNC` (default 1), `CAVE_LIGHTS` (default 1),
  `CAVE_LIGHT_DOWNSCALE` (default 2), `CAVE_TEST` (OFF), `TITLE_TEST` (OFF), `CAVE_FIXED_SEED`
  (empty = time seed; hex/int string → `-DCAVE_FIXED_SEED=…`), `CAVE_VITA_SHOTS` (OFF),
  `CAVE_PROFILE` (OFF → `V2D_PROFILING=ON` on the v2d subdirectory before it is added).
- `add_subdirectory("${V2D_DIR}" "${CMAKE_BINARY_DIR}/v2d")`; target
  `psp_2d_jungle_cave`: sources `${CMAKE_CURRENT_LIST_DIR}/../main.c`,
  `vita_compat.c`, `rlpsp_light2d_vita.c`, `psp_counters_vita.c` + generated audio `.c`.
  Include dirs: `${CMAKE_CURRENT_LIST_DIR}` (vita_compat.h), `${CMAKE_CURRENT_LIST_DIR}/include`
  (shadow `platforms/rlpsp_light2d.h`), `${CMAKE_CURRENT_LIST_DIR}/../../../profile`
  (`psp_selfreport.h`; with `PSP_PROFILE_SELF` undefined it expands empty, no PSP headers),
  generated dir (`audio_data_vita.h`); v2d's public include comes transitively from
  `target_link_libraries(... v2d)`. `audio_data.h` and `psp_counters.h` resolve in `main.c`'s
  own directory (quoted include); the latter needs the GL-include guard (T2).
- Link: `v2d` + `SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub SceSysmem_stub
  SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub`.
- Packaging: `include("${V2D_DIR}/cmake/v2d_vita.cmake")`;
  `v2d_add_vpk(psp_2d_jungle_cave TITLEID ${GAME_TITLE_ID} APP_NAME "Jungle Cave" VERSION 01.00
  SCE_SYS ${CMAKE_CURRENT_LIST_DIR}/sce_sys)` → `build-vita/psp_2d_jungle_cave.vpk`.
- Audio asset generation: `add_custom_command` (with
  `COMMAND ${CMAKE_COMMAND} -E make_directory ${gen}`, `DEPENDS` on the OGG and
  `${V2D_DIR}/tools/embed_blob.py`, `VERBATIM`) running
  `python3 ${V2D_DIR}/tools/embed_blob.py --input vita/audio/creepy_cavern_crawl.ogg --out
  ${gen}/audio_data_vita.c --header ${gen}/audio_data_vita.h --symbol audio_creepy_cavern_ogg`
  (emits `extern const unsigned char audio_creepy_cavern_ogg[];` and
  `#define audio_creepy_cavern_ogg_size N` — note the `extern` declaration, the generated `.c`
  must be compiled into the target and `${gen}` added to include dirs). `main.c` includes
  `audio_data_vita.h` under `CAVE_VITA` and loads `.ogg` with
  `audio_creepy_cavern_ogg_size` instead of `sizeof(audio_creepy_cavern_xm)` (the `TraceLog`
  byte-count argument needs the same guard).
- Optional convenience: phony `vita` target in the sample `Makefile` invoking the CMake
  configure/build above with `V2D_DIR ?= $(V2D_DIR)`; it must not alter default `all`/`clean`.

### 6.3 Compatibility shim (`vita/vita_compat.h/.c`)

`main.c` includes `"vita_compat.h"` under `CAVE_VITA` right after the existing includes (so the
`PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR` macros at lines 147–148 expand empty before use); the
header itself includes `"raylib.h"` and declares the PSP-only symbols below.

Provide exact-signature shims used by the guarded `main.c`:

- `PSP_SetVsync(int enable)` → `v2d_set_vblank_interval(enable ? 1 : 0)`.
- `PSP_SetTextureFormat(int format)` → no-op (v2d uploads RGBA8 with mips; total texture budget
  is tiny — atlas 256x256, backdrop 3×256x128, title 256x64, glow 64x64, default font ~1 MiB).
- `PSP_TEXTURE_5551/4444/8888/AUTO`, `PSP_TEXTURE_5650` constants.
- `PSP_TextCacheCreate(Font font, const char *text, Vector2 position, float fontSize,
  float spacing, Color tint)` / `PSP_TextCacheReplay(int id)`: static table (4 entries used by
  `hudInit()`: "JUNGLE CAVE" ×2 sizes/colours, "SPELUNKY CAVE EXPLORER" ×2); create stores
  parameters (strings are literals), replay calls `DrawTextEx(font, text, position, fontSize,
  spacing, tint)` and returns 1 (0/-1 on invalid id). No texture cache needed (≤ 100 glyph
  quads/frame); no GL.
- `PSP_MODULE_INFO(name, attr, major, minor)`, `PSP_MAIN_THREAD_ATTR(attr)` → empty;
  `PSP_POWER_TICK_ALL` unused; `PSP_PROFILE_SELF_REPORT` comes from `../../../profile` header.
- Screen camera helper: `Camera2D vita_screen_camera(void)` →
  `{ offset={0,0}, target={0,0}, rotation=0, zoom=2 }`; 480x272 logical → 960x544 physical.
- Lifecycle helpers: `vita_save_path(char *buf, size_t n)` →
  `"%s/intothecaves.sav", v2d_user_dir()`; `vita_screen_camera()` (§6.3 bullet above);
  the Vita loop calls `PollInputEvents()` before reading input; the title-screen
  `backPressed` → `v2d_request_close()` quit path lives in `main.c`'s title handling (guarded).

### 6.4 Guarded `main.c` changes (complete inventory; anchors re-verified 2026-12-26 at 4712 lines)

Anchors are for the `2b080607c` `main.c`; grep by the listed symbol if the file moved.

| Area | Current anchor (4712-line `main.c`) | PSP code | Vita (`CAVE_VITA`) plan |
|---|---|---|---|
| PSP headers | `#include <pspkernel.h>` / `<psppower.h>` (133–134) | included | `#if !defined(CAVE_VITA)` around both |
| Vita-only includes | after `psp_selfreport.h` (143–144) | — | `#include "vita_compat.h"` (defines empty module macros, `PSP_*` shims, `vita_screen_camera`), `#include "audio_data_vita.h"` |
| Module macros | 147–148 | `PSP_MODULE_INFO`, `PSP_MAIN_THREAD_ATTR` | empty macros from `vita_compat.h` |
| Save paths | `loadHighScore` 2675 (path 2678), `saveHighScore` 2695 (path 2698) | `"intothecaves.sav"`, `"host0:/intothecaves.sav"` | `vita_save_path()` under `CAVE_VITA` |
| World camera | `makeCaveCam()` 3024–3031 | `offset=(VW*S*0.5,VH*S*0.5)`, `zoom=ZOOM` | `offset=(VW*S,VH*S)`, `zoom=ZOOM*2` |
| Texture format | 3267/3289, 4030/4032 | `PSP_SetTextureFormat(5551/8888)` | shim no-op (no guard needed) |
| Lightmap | `drawLighting` 3754–3768, title paths 4237–4239 / 4338–4340, load 4581, unload 4696 | `rlpsp*Light2D` calls | unchanged code; Vita shim implements the API |
| Music load + log | `audioInit` 3791, load 3817, log 3824–3825 | `.xm` + `audio_creepy_cavern_xm` | `.ogg` + `audio_creepy_cavern_ogg`/`_size` (both load and log byte count) |
| Text cache | `hudInit` 3840 (creates 3844–3850), `drawHud` 3854 (replays 3857–3860) | `PSP_TextCache*` | shim (parameter table + `DrawTextEx`) |
| `main()` init | 4570–4578 | `InitWindow`, profile report (4573), clock (4574–4575), `PSP_SetVsync` (4577), `SetTargetFPS(0)` (4578) | `SetExitKey(KEY_NULL)`; `v2d_set_input_deadzone(0.0f)`; `PSP_SetVsync(VSYNC)`; compile out `SetTargetFPS(0)` (v2d maps 0 → uncapped); clock block PSP-only; log v2d version/build id |
| Boot log | 4606–4612 | `CAVE boot seed`, `CAVE lights ready` | unchanged (optionally add v2d device/build line) |
| Frame loop | `for (; (FRAMES <= 0) || (frame < FRAMES); frame++)` 4618 | — | `&& !WindowShouldClose()` under `CAVE_VITA`; fixed seed under `CAVE_FIXED_SEED` |
| Input timing | loop top 4621–4632 (`testInput` 4624, `readInput` 4632) | — | Vita: `PollInputEvents()` before input read (guarded, in the non-`CAVE_TEST` branch); v2d's frame guard makes it the frame's single poll |
| Frame draw block | 4650–4664 | `drawBackdrop(); drawWorld(t); drawLighting(t); drawHud(t, frame);` (4650–4653 / 4657–4660) / title branch 4664 | Vita: wrap with screen camera — `BeginMode2D(vita_screen_camera()); drawBackdrop(); EndMode2D(); drawWorld(t); BeginMode2D(vita_screen_camera()); drawLighting(t); drawHud(t, frame); EndMode2D();`; title/credits branch: `BeginMode2D(cam); drawTitleScreen(...); EndMode2D();` |
| Power tick | 4680 | `scePowerTick(PSP_POWER_TICK_ALL)` every 60 frames | `#if !defined(CAVE_VITA)` |
| Shutdown | 4696–4710 (`while (1)` 4706) | unloads, save, `audioClose`, `DONE`, `while(1) tick/delay` | unloads/save/`audioClose`/`DONE` unchanged; Vita calls `CloseWindow()` (exits the process) and returns; no PSP tick/delay |
| Capture hooks | after `EndDrawing()` 4667 | — | `#if defined(CAVE_VITA_SHOTS)` `v2d_screenshot()` at pinned frames (only in shot builds; blocking readback; outside the frame) |
| Quit path | title input handling | — | `#if defined(CAVE_VITA)` in `GS_TITLE` (`updateTitle` path) on `in->backPressed` → `v2d_request_close()` + log `CAVE quit requested` (Circle/Select are unused on the title screen on PSP) |
| Shared header | `psp_counters.h` line ~12 | `#include <GL/gl.h>` | `#if defined(PLATFORM_PSP)` around it (PSP CFLAGS define `PLATFORM_PSP`; Vita does not) |

Nothing else in `main.c` needs changing: all drawing, physics, generation, HUD, title, audio and
test logic stay shared.

### 6.5 Task list

Status vocabulary (exact words, single-grep auditable): `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline snapshot, toolchain and device preconditions | `done` | tree clean at `a1728af23`/`2b080607c`; host probe 0/0; v2d 1b4df0d; PCH-1000 + VitaCompanion reachable | §8 rows |
| T1 | Vita build scaffold in `vita/` (`CMakeLists.txt`, presets, `sce_sys`, ignore rules) | `done` | configures/builds against v2d; `check_vpk.py` 6 entries 0/0; `check_no_gl.sh` OK; PSP `make` untouched | `vita/`, release VPK sha `93ff7c26…` (1,322,356 B) |
| T2 | Vita compat shim layer + guarded PSP API in shared files | `done` | same source compiles for PSP and Vita; PSP preprocessed output has 0 Vita tokens; host probe 0/0 | `vita/vita_compat.*`, `psp_counters.h`, `vita/README.md` |
| T3 | Lifecycle, frame loop, exit key and interactive quit path | `done` | boot → title 60 fps; `SetExitKey(KEY_NULL)`; Circle on title → `CAVE quit requested` → `DONE` → `shutdown: complete`; FRAMES=0 and 600 | `final_release_run.log`, `quit_run.log`, `title_run.log` |
| T4 | 480x272 → 960x544 2x screen camera + world camera scale | `done` | screenshots 960×544 ~99% non-black; HUD 1-logical-px border = 2 physical px; framing/tiles match; 60 fps | `screenshots/`, `probes.txt` |
| T5 | Lightmap shim on v2d render target + blends | `done` | `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; lamp lum 237 vs dark 19; title torch glow 97 vs dark 25; `CAVE_LIGHTS=0` arm runs | `capture_clean_run.log`, `nolights_run.log`, `probes.txt` |
| T6 | Audio: OGG music asset + WAV verification + options | `done` | `MUSIC loaded type=2 rate=48000 ch=2 frames=2162400 compressed=1047281`; `jump=1 coin=1 music=1`; 0 xruns/underruns/clipped/decode_errors; `sfx=0` after options toggle; clean unload | `final_release_run.log`, `title_run.log`, `capture_clean_run.log` |
| T7 | High-score save/load under `ux0:data/VJCV00001` | `done` | seeded save (1234,7) loaded, shown as BEST 001234 / BEST CAVE 07, resaved at exit; final save reset to (0,0) | `save_roundtrip.log`, `screenshots/cave_highscore_115_saved.png` |
| T8 | Counters/reporting shim on v2d stats | `done` | `STATS`/`STAT`/`SPLIT` + `COUNT CAVE` lines (draws 14384, verts 996384, commands 14384, tex_switches 4800, tex_bytes 2053444, 0 audio errors); shutdown live=0 | `capture_clean_run.log`, `soak_run.log` |
| T9 | Input timing, deadzone and control parity | `done` | `PollInputEvents()` + `v2d_set_input_deadzone(0)`; synthetic Cross/Square/D-pad/stick/Start/Circle pass; no START exit; title Circle quit | `interactive_a.log`, `interactive_b.log`, `quit_run.log` |
| T10 | Deterministic scripted validation (`CAVE_FIXED_SEED`, `CAVE_TEST`, `TITLE_TEST`) | `blocked` | Vita side verified (seed `5eed1234`, level log + full `CAVE TEST` sequence, `TITLE TEST` state sequence, saves); PSP hardware log not run: PSPLink `host0:` lane dir is psp-owned/read-only for this account (PSP build is ready, 0 warnings) | `capture_run.log`, `title_run.log`, `save_roundtrip.log`; dependency: PSP lane write access |
| T11 | Visual/pixel parity screenshots (title, gameplay, completion, lights off) | `done` | 14 screenshots 960×544 + probes; title/options/credits backdrop/highscore/play, 5 gameplay, 2 completion, saved variants; differences documented (§12) | `screenshots/`, `probes.txt` |
| T12 | Performance, pacing, memory and 300 s soak on PCH-1000 | `done` | clean 600 f: `avg_ms=16.656 fps=60.04`; 300 s soak 18,000 f: 302.0 s, 59.60 fps, audio 0 errors, cdram/textures constant, clean shutdown, 0 new dumps | `capture_clean_run.log`, `soak_run.log`, `nolights_run.log` |
| T13 | PSP regression + single-checkout workflow verification | `done` | default/`CAVE_TEST`/`TITLE_TEST` PSP builds 0 warnings; preprocessed PSP source 0 Vita tokens; default `EBOOT.PBP` sha `efa63504…` stable on the guard-only tree (hero-sprite redesign in the same working tree changes artifact hashes/sizes); both builds from one tree | `psp_build_default.log` |
| T14 | Docs, packaging, evidence archive and sprint close | `done` | `main.c` header + `vita/README.md` + this sprint updated; final VPK 1,322,356 B sha `93ff7c26…`; evidence indexed; task log/status closed | this file, `vita/README.md`, `/home/psvita/vita-work/cave-vita-evidence/` |
| T15 | Learnings write-back: `LL-NNN` entries, recipe(s), skill draft + installed skill sync | `done` | v2d `LL-130`..`LL-133`, recipe `psp-sample-to-v2d-port.md` + index, skill draft updated; `install_skill.sh` OK (7 references, repo and installed copies match) | v2d docs + `~/.kimi-code/skills/psvitadeveloper/` |

### Task log (append-only)

- 2026-12-26 — sprint drafted from the feasibility investigation; all tasks `todo`.
- 2026-12-26 — readiness review against `a1728af23` / `main.c` `2b080607c` (4712 lines) and v2d
  `1b4df0de1`: host probe re-run 0 errors/0 warnings; anchors re-verified; open choices pinned
  (§0.1: CMake define scope/title ID, `PollInputEvents()` timing, deadzone, exit key, vblank,
  RT/camera reset, premultiplied additive, OGG source/hash, screenshot rules, quit path, shot
  frames, fixed-seed guard); status **ready for implementation**, all tasks `todo`.
- 2026-12-26 — T1/T2 implemented: `vita/` scaffold (CMake, presets, compat/light2d/counters
  shims, OGG asset, `sce_sys`, README) + guarded `main.c`/`psp_counters.h`; two build fixes
  (profile include path 4 levels; file-scope module macros as `extern int` declarations);
  VPK `check_vpk` 6 entries 0/0, `check_no_gl` OK.
- 2026-12-26 — T3–T8, T11, T12, T13 verified on PCH-1000 fw 3.70 (v2d build
  `v2d-1b4df0d-20261226T223246Z`..): boot/title 60 fps, lightmap ready, OGG+WAV audio ok, save
  path/roundtrip, interactive press pass, Circle title quit clean, pixel probes, clean 600 f
  capture (`avg_ms=16.656 fps=60.04`), 300 s soak (`18000` f, 302.0 s, 59.60 avg fps),
  `CAVE_LIGHTS=0` arm (`16.643 ms`, 6 textures); PSP default/scripted builds 0 warnings,
  preprocess 0 Vita tokens, `EBOOT.PBP` `efa63504…` stable (hero-redesign rebuild PRX 1,450,610 B / EBOOT 1,450,974 B).
- 2026-12-26 — T10 `blocked`: Vita fixed-seed `CAVE_TEST`/`TITLE_TEST` logs/evidence complete;
  PSP hardware parity log needs the psp-owned PSPLink `host0:` lane dir (not writable here);
  PSP binary is built and ready for the PSP side.
- 2026-12-26 — T14/T15: final release VPK `93ff7c26…`, evidence archived under
  `/home/psvita/vita-work/cave-vita-evidence/`, `LL-130`..`LL-133` + recipe + skill draft
  written and `install_skill.sh` synced; sprint closed.

## 7. Detailed task specifications

### T0 — Baseline snapshot and preconditions

- Record: current HEAD, `main.c` SHA256 + line count and any working-tree diff (clean at
  readiness review — `a1728af23` / `main.c` `2b080607c`; preserve any newer WIP);
  `make clean && make` PSP artifact sizes/SHA256 (`main.o`, `psp_2d_jungle_cave.elf`, `.prx`,
  `EBOOT.PBP`); PSP `make DEBUG_FLAGS=-DCAVE_TEST FRAMES=600` log (or the psp-side equivalent
  already archived) and `TITLE_TEST` log; the host compile probe command + result (0 errors).
- Record: v2d HEAD `1b4df0de1`, tag `2.2.0`, host tests 34/34 (or whatever current), v2d compile
  definitions/`V2D_BUILD_ID`, `check_vpk.py`/`check_no_gl.sh` paths.
- Device: PCH-1000 fw 3.70, model `0x10000`, default clocks as logged by v2d; `libshacccg.suprx`
  present; VitaCompanion responds; current `psp2core-*` count.
- Store the T0 notes in the sprint's measurement section or an evidence file under `docs/`
  (do not add binaries to the repo).

### T1 — Vita build scaffold in `vita/`

- Create `vita/CMakeLists.txt` per §6.2 (target `psp_2d_jungle_cave`, v2d via
  `add_subdirectory`, options/defines, `v2d_add_vpk`, generated audio header command,
  `-I vita`, `-I vita/include`, `-I ../../../profile`, link stubs). Define
  `V2D_VITA=1` + `V2D_TITLE_ID="${GAME_TITLE_ID}"` at directory scope **before**
  `add_subdirectory(v2d)` — v2d compiles `v2d_user_dir()`/log paths from `V2D_TITLE_ID` (§0.1
  item 1); keep `CAVE_*`/`FRAMES`/`VSYNC` target-scoped.
- Create `vita/include/` and placeholder shim sources enough to compile at T2; for T1, configure
  proves v2d builds inside the project (`v2d` target, generated shader/font blobs, `libv2d.a`).
- Copy LiveArea base assets from `v2d/templates/v2d_game/sce_sys/` into `vita/sce_sys/`
  (indexed PNGs per `check_vpk.py`); app name "Jungle Cave"; title ID `VJCV00001`, version
  `01.00`; log the chosen ID in the sprint.
- Optional `vita/CMakePresets.json` (vita preset: Ninja, toolchain
  `$env{VITASDK}/share/vita.toolchain.cmake`, `V2D_DIR` from `$env{V2D_DIR}` or cache) and a
  sample-local `.gitignore` covering `build-vita*/`, `*.vpk`, `*.velf`, `*.self`,
  `*.vpk_param.sfo` not already covered (repo root already ignores `build-*/`, `*.o`,
  `EBOOT.PBP`).
- Acceptance: `cmake -S vita -B build-vita …` configures; `cmake --build build-vita` produces
  `libv2d.a` + game `.self`/`.vpk`; `check_vpk.py` reports 0 errors / 0 warnings;
  `check_no_gl.sh build-vita/psp_2d_jungle_cave` passes; PSP `make` in the sample dir was not
  changed by the new files.

### T2 — Compat shim layer and guarded shared-header/PSP API

- Add `vita/vita_compat.h/.c` per §6.3 (vsync, texture format constants/no-op, text-cache
  table + `DrawTextEx` replay, empty module macros, screen camera helper, save path helper).
- Add `vita/include/platforms/rlpsp_light2d.h` (shadow header; the real raylib-psp header is not
  on the Vita include path).
- `psp_counters.h`: wrap `#include <GL/gl.h>` in `#if defined(PLATFORM_PSP)` (PSP CFLAGS define
  `PLATFORM_PSP`; verify the PSP build still sees it).
- `main.c` guards T2 introduces: PSP headers include guard, `#include "vita_compat.h"` right
  after `"psp_selfreport.h"` (resolves via `-I ${CMAKE_CURRENT_LIST_DIR}`; supplies empty module
  macros and the `PSP_*` prototypes), `audio_data_vita.h` include under `CAVE_VITA`, no other
  behavior yet (`CAVE_VITA` compile only).
- Acceptance: PSP `make` clean; Vita `cmake --build` reaches link/run of the shared `main.c`
  (or compile-only object) with no warnings under `-Wall -Wextra -Wno-unused-parameter`; host
  syntax probe still 0 errors; `CAVE_VITA` undefined preprocessing on PSP has no new tokens.

### T3 — Lifecycle, frame loop, exit key and interactive quit

- `main()` under `CAVE_VITA`: after `InitWindow` call `SetExitKey(KEY_NULL)` (v2d default exit
  key `KEY_ESCAPE` is START, which the game uses for "next cave"/confirm). Keep
  `PSP_SetVsync(VSYNC)` (shim sets `v2d_set_vblank_interval(VSYNC ? 1 : 0)`) and **skip**
  `SetTargetFPS(0)` on Vita (v2d treats 0 as uncapped and it would undo the vblank interval);
  log v2d version/build id/device/clocks.
- Skip the `PSP_CLOCK_MHZ` block and the per-60-frame `scePowerTick` call on Vita; keep
  `GetTime`/`GetFrameTime`/`GetFPS` accumulation (`GetFrameTime` in v2d is wall
  EndDrawing→EndDrawing, matching raylib).
- Loop condition under `CAVE_VITA`: `(FRAMES <= 0 || frame < FRAMES) && !WindowShouldClose()`.
- Interactive quit (pinned in §0.1): on `GS_TITLE` only, `in->backPressed` (Circle or Select;
  both are unused on the title screen on PSP — back is only active in sub-screens) calls
  `v2d_request_close()` and logs `CAVE quit requested`, under `CAVE_VITA`. Gameplay and
  sub-screen controls stay identical to PSP; no OPTIONS menu change.
- End of `main()` under `CAVE_VITA`: after unloads/save/`audioClose`/`DONE` call `CloseWindow()`
  (logs `CloseWindow: …`, `shutdown: complete`, exits the process) and return; do **not** enter
  the PSP `while(1) { scePowerTick; sceKernelDelayThread(500000); }` tail.
- Acceptance: boot to title (FRAMES=0 build), clean exit through the quit path and through
  FRAMES=600 capture build; log ends with `shutdown: complete`; no new core dumps; pressing
  START on title does not quit (it selects the menu item).

### T4 — 480x272 → 960x544 2x screen camera and world camera scale

- Screen-space sections draw under `BeginMode2D(vita_screen_camera())` (`offset=(0,0)`,
  `target=(0,0)`, `zoom=2`, `rotation=0`):
  - gameplay: `drawBackdrop()` → `EndMode2D()` → `drawWorld(t)` (its own world camera; it calls
    `EndMode2D()` at exit) → `BeginMode2D(vita_screen_camera())` → `drawLighting(t)` →
    `drawHud(t, frame)` → `EndMode2D()`;
  - title/credits: `BeginMode2D(vita_screen_camera()); drawTitleScreen(t, frame); EndMode2D();`
    (`drawTitleScreen` internal light pass must leave the 2x screen camera active after its
    RT switch — the light shim re-applies it in `rlpspEndLight2D`, see T5; the credits branch
    also calls the light shim then returns, keeping the camera).
- `makeCaveCam()` under `CAVE_VITA`: `offset=(VW*S, VH*S)` (480, 272), `zoom=ZOOM*2`
  (= 4.5 at current `ZOOM 2.25`). Do **not** change `ZOOM` itself: `updateCamera`, backdrop
  factors, `buildFrameLights` (`sx=(lx-camTX)*ZOOM+VW*S*0.5`, `r=radius*flick*(ZOOM/3)`) and
  title backdrop compensation (`tkz=3/ZOOM`) are all logical and stay valid. World culling in
  `drawWorld` uses the half-extents computed from `VW*S*0.5/ZOOM` logical → unchanged.
- Verify rounding: the game's non-integer-zoom snap (`camTX=floor(camSmoothL*ZOOM+0.5)/ZOOM+halfW`)
  still lands on whole logical screen pixels, which are whole physical pixels at 2x; check a
  scrolling sequence for stable texel pattern (no shimmer) in screenshots.
- Acceptance: 960x544 screenshot shows the game filling the whole screen (no 480x272 quarter,
  no letterbox); 2x2 texel blocks visible (point filter); centered geometry matches PSP
  layout ×2 (probe center + corners; e.g. clear colour/tile/HUD positions); title screen
  logo/menu/hero/backdrop fill 960x544; credits roll centered.

### T5 — Lightmap shim on v2d RT + blend modes

- Implement `vita/rlpsp_light2d_vita.c` + `vita/include/platforms/rlpsp_light2d.h` per §5.6 with
  the exact `PspLight2DTarget` / `PspLight2D` fields used by `main.c`
  (`lightTarget.ready`, `.falloff.id`, `.downscale`, `.width`, `.height`; light `.position`,
  `.radius`, `.color`).
- `rlpspLoadLight2DTarget`: `LoadRenderTexture(ceil(480/ds), ceil(272/ds))`, falloff 64x64
  (alpha `(1-d)^2`, bilinear, wrap clamp), `ready = IsRenderTextureValid(rt) && falloff.id != 0`,
  log `LIGHT2D target 240x136 downscale=2 ready=1` (mirror the PSP log shape).
- `rlpspBeginLight2D`: if not ready → additive fallback mode; else
  `BeginTextureMode(rt); ClearBackground(ambient); BeginBlendMode(BLEND_ADDITIVE);`.
  `ClearBackground` uses ambient alpha 255 → lightmap alpha stays 255 even after ONE/ONE
  additive light quads (clamped), so the multiply composite is `src*dst`.
- `rlpspDrawLight2D`: skip non-finite/radius ≤ 0/alpha 0; cull against target bounds; draw the
  falloff texture with `DrawTexturePro` at `(x−r)/ds, (y−r)/ds, 2r/ds × 2r/ds` tinted
  `light.color` (identical coordinates/size to PSP). v2d premultiplies uploaded RGBA8, so the
  white-RGB / alpha-falloff texture under ADDITIVE `(ONE, ONE)` adds `alpha*color` — the same
  energy as raylib's `SRC_ALPHA, ONE` additive; no shader or manual premultiply in the shim. The falloff texture is white RGB with an
  alpha ramp; v2d premultiplies it on upload, so ADDITIVE `(ONE, ONE)` adds `alpha*color`
  (the PSP path's `SRC_ALPHA, ONE` equivalent) — no shader or premultiply code needed in the
  shim.
- `rlpspEndLight2D`: ready path → `EndTextureMode()` (v2d resumes a display scene; its
  `gxm_apply_scene_state()` → `v2d_batch_new_scene()` zeroes the batch camera, scissor and batch
  blend) → `BeginMode2D(vita_screen_camera())` → `BeginBlendMode(BLEND_MULTIPLIED)` →
  `DrawTexturePro(rt.texture, src (0,0,rt.w,rt.h), dst (0,0,480,272), WHITE)` →
  `EndBlendMode()` (restores ALPHA). The shim always sets blends explicitly rather than relying
  on scene-switch state. Fallback path → additive falloff straight to screen, then
  `EndBlendMode()`.
- `rlpspUnloadLight2DTarget`: `UnloadTexture(falloff)` + `UnloadRenderTexture(rt)`, zero struct.
- Do not nest `BeginTextureMode` anywhere: the game draws to the display target, the light pass
  is one RT switch; display `scenesPerFrame=8` covers Begin + one switch; RT
  `scenesPerFrame=2` covers one scene.
- Acceptance: boot log `CAVE lights ready=1 240x136 downscale=2 fallback=0 lights=… glow=…`;
  pixel probes on a 960x544 screenshot at fixed frame: (a) far dark area ≈ scene × ambient
  (78,84,108)/255, (b) near a torch/lamp/campfire center warmer/brighter than far area, (c)
  additive glow halo pixels present outside the light pool (`drawLighting` glow), (d) title
  screen torch light + credits ambient light pass work; `CAVE_TEST` line `l0=<r>/<g>,<b>`
  matches PSP formula; `-DCAVE_LIGHTS=0` builds and renders with no lightmap and no crash;
  `-DCAVE_LIGHT_DOWNSCALE=3` builds and logs 160x91 target.

### T6 — Audio: OGG music, WAV verification, options

- Vendor the OGG: copy `~/vita-work/creepy-cavern-crawl/music/creepy_cavern_crawl_preview.ogg`
  (1,047,281 B, sha256
  `1266d0261d61a2a5a979b12500dded26d1a1549b53c654009d5ed0b96bed085e`) to
  `vita/audio/creepy_cavern_crawl.ogg` (record source path/sha256/why it matches the XM:
  8 ch, 6 patterns, 23 samples, 45.05 s). Generate `audio_data_vita.c/.h` at build time via
  `v2d/tools/embed_blob.py` (`audio_creepy_cavern_ogg`, `audio_creepy_cavern_ogg_size`;
  `make_directory` + `DEPENDS` on the OGG and script). Memory expectation: compressed copy
  ~1.05 MB + 16 KiB decode scratch on the newlib heap, 64 KiB ring + sound PCM in the 4 MiB
  audio block (see §0.1 item 9).
- `audioInit()` guarded: on Vita load `".ogg"` with `audio_creepy_cavern_ogg`/`_size`; keep the
  WAV loads unchanged (`LoadWaveFromMemory`/`LoadSoundFromWave`). Verify both WAVs decode:
  spring 16-bit 22.05 kHz mono and coin **8-bit** 22.05 kHz mono (`dr_wav` u8→s16 path) —
  if coin fails validation, investigate v2d's 8-bit WAV handling and record; convert asset
  offline only as a last resort with a documented note.
- Keep volumes/options (`musicEnabled`/`sfxEnabled`, `SetMusicVolume/SetSoundVolume`,
  `applyAudioSettings`) unchanged. On Vita 22.05 kHz sources are linearly resampled by v2d;
  note quality difference vs PSP ME (subjective, manual listen check).
- Log line: guarded byte count (`CAVE audio jump=%d coin=%d music=%d bytes=%d`) so the XM
  symbol is not referenced on Vita.
- Acceptance: `CAVE audio jump=1 coin=1 music=1`, `MUSIC: loaded type=… rate=48000 ch=2 …` in
  log, `v2d_audio_stats` xruns/underruns/clipped/decode_errors = 0 after 60 s+; loop wraps
  seamlessly across the 45 s boundary; OPTIONS toggles mute/unmute music and SFX; clean
  `UnloadMusicStream`/`UnloadSound`/`CloseAudioDevice`; 0 core dumps; audio memory within the
  4 MiB block.

### T7 — High-score persistence under `ux0:data/VJCV00001`

- Add `vita_save_path(char *buf, size_t n)` → `snprintf(buf, n, "%s/intothecaves.sav",
  v2d_user_dir())`; `loadHighScore`/`saveHighScore` under `CAVE_VITA` use it (single absolute
  path; v2d creates `ux0:data/<TITLE>` at log init). Keep the 2-`int` format and the
  `highCave < 1000` sanitisation.
- Acceptance: play/complete to raise score, quit, inspect log + relaunch: `BEST %06d` and
  `BEST CAVE` match saved values; corrupt/missing file → starts at 0 without crash; `CAVE_TEST`
  builds still skip save/load; file exists at `ux0:data/VJCV00001/intothecaves.sav`.

### T8 — Counters and reporting on Vita

- Add `vita/psp_counters_vita.c` defining the same functions `main.c` calls
  (`PspCountersReset`, `PspCountersDump`, `PspCountersSwapCalls`, `PspCountersSwapSeconds`) and
  the `pspCounters` symbol if kept (struct from the shared guarded `psp_counters.h`).
- `PspCountersReset`: zero + record start time. `PspCountersDump(tag, frames)`: gather
  `v2d_stats()` (draws, vertices, commands, texture_switches, textures_live, texture_bytes,
  peak, text stats), `v2d_audio_stats()` (xruns, underruns, clipped, decode_errors, mix_us
  avg/max, music/streams live), `v2d_memory_stats()` (cdram/main/audio used/peak/total);
  print one `COUNT CAVE frames=…` line with v2d field names (draws, vertices, commands,
  texture_switches, textures_live, texture_bytes, texture_peak_bytes, audio_xruns,
  audio_underruns, audio_clipped, cdram_used/cdram_total, main_used/main_total).
- `PspCountersSwapSeconds/Calls` (pinned): return 0 in the default build (log it once; `SPLIT`
  then reports work ≈ frameAvg and `STATS`/`STAT` stay authoritative); when `CAVE_PROFILE=ON`
  (`V2D_PROFILING=ON`), populate them from the `V2D_PROF_SPAN_SUBMIT`/`WAIT` spans so `SPLIT`
  reports record+wait vs submit of `EndDrawing`. Keep main's `STATS`/`STAT`/`SPLIT` log lines
  unchanged (they come from `GetTime`/`GetFrameTime`).
- Acceptance: final log has `STATS`, `STAT`, `SPLIT`, `COUNT CAVE` lines with plausible
  non-zero counts (draws ≈ quads/frame × frames), `STAT n=600 avg≈16.6…` at VSYNC=1, texture
  live returns to 0 after unloads (v2d texture stats line), memory stable across soak;
  no per-frame allocations observed in v2d stats/memory deltas.

### T9 — Input timing, deadzone and control parity

- Verify v2d's pad mapping against the game's `readInput()`:
  D-pad left/right/up/down = `LEFT_FACE_*`; Cross = `RIGHT_FACE_DOWN` (`jumpPressed`/`jumpHeld`);
  Square = `RIGHT_FACE_LEFT` (`shootHeld`); Start = `MIDDLE_RIGHT` and Select = `MIDDLE_LEFT`
  (`nextPressed`), Circle = `RIGHT_FACE_RIGHT` and Select (`backPressed`); left stick =
  `GAMEPAD_AXIS_LEFT_X`.
- Pin (readiness review §0.1 item 2): call `PollInputEvents()` immediately before the input
  read in the Vita main loop (guarded in the non-`CAVE_TEST` branch). v2d's frame guard makes
  that the frame's single poll: it copies `prev←cur`, samples the pad and computes
  press/release edges; `BeginDrawing` then skips its own poll and `EndDrawing` closes the frame.
  `readInput()` sees fresh state and edges with zero added frame latency; `CAVE_TEST` is
  unaffected (scripted input does not poll the pad). Verify on hardware that each press fires
  exactly once (press/release pass).
- Call `v2d_set_input_deadzone(0.0f)` after `InitWindow` on Vita so the game's own 0.30
  deadzone + rescale is the only one (v2d default 0.2 zeroing otherwise double-applies).
- Hardware press pass via VitaCompanion (synthetic input; short press/release commands,
  `release all` afterwards): title navigation (D-pad up/down, Cross select), OPTIONS toggles
  (music/SFX), CREDITS/HIGH SCORE back (Circle), START GAME → gameplay: move, jump (Cross,
  short press = short hop), rope climb (up/down), shoot (Square breaks pot), complete cave →
  next cave (Start/Cross), back/quit paths. Confirm START never exits (`SetExitKey(KEY_NULL)`).
- Acceptance: all controls behave as PSP; no stuck keys/edges; analog stick runs at full speed
  near deflection and stops in the centre; log evidence of the press pass events; no START exit.

### T10 — Deterministic scripted validation (`CAVE_FIXED_SEED`, `CAVE_TEST`, `TITLE_TEST`)

- Add an optional compile-time fixed boot seed in `main.c` (guarded, harmless to PSP default;
  applies to both builds when defined):

  ```c
  #if defined(CAVE_FIXED_SEED)
      unsigned int seed = (unsigned int)(CAVE_FIXED_SEED);
  #else
      unsigned int seed = (unsigned int)((long long)(GetTime()*1000000.0))*2654435761u;
      seed ^= (unsigned int)(uintptr_t)&seed;
      seed ^= 0xC0FFEE11u;
  #endif
      if (seed == 0u) seed = 1u;
  ```

  Log as usual (`CAVE boot seed=…`). PSP runs become comparable with
  `DEBUG_FLAGS="-DCAVE_FIXED_SEED=0x5EED1234u"`; Vita with `-DCAVE_FIXED_SEED=0x5EED1234u`.
- Build PSP and Vita capture variants with the same seed, `CAVE_TEST=1`, `FRAMES=600`
  (Vita `-DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234`), run both, and diff
  the logs for: `CAVE level=1 seed=…`, `CAVE pot broken …`, `CAVE chick …`, `CAVE potion …`,
  `CAVE TEST frame=… pos=(…) ground=… rope=… chicks=… potions=… pots=… bullets=… level=…
  complete=… l0=… score=…`, `CAVE complete …`, `CAVE next level …`. Expected: identical
  gameplay/light state (physics/update are frame-indexed fixed dt; no renderer dependence);
  time-derived values (`avg_ms`, `fps`, audio load order if any) differ as expected.
- Build/run `TITLE_TEST=1` on both (seed pinned) and diff the `TITLE TEST frame=… state=…
  menu=… opt=… music=… sfx=… level=… score=…` sequence: states/menus/options must match
  (level no/score start values; boot seed affects only room layout, not the title sequence).
- If any `CAVE TEST` field differs: isolate (camera/rendering vs physics/input); only
  rendering-host differences are acceptable and must be explained in the task log.
- Acceptance: log diff evidence archived; identical fields documented; no unexplained diff.

### T11 — Visual/pixel parity screenshots

- Add optional `CAVE_VITA_SHOTS` hook (guarded, only in shot builds) calling
  `v2d_screenshot()` after `EndDrawing()` (`TakeScreenshot` → `LoadImageFromScreen` must run
  outside `BeginDrawing..EndDrawing`; it blocks for the readback, logs
  `SCREENSHOT: saved [path] (960x544)` and writes relative names to `v2d_user_dir()`). Pinned
  frames/files: `CAVE_TEST` frames 0/60/150/300/599 → `cave_gp_000/060/150/300/599.png`,
  completion frames 340/365 → `cave_complete_340/365.png`; `TITLE_TEST` frames 5/70/85/125/130
  → `cave_title_005/070/085/125/130.png` (title, options, credits, high score, play). Copy the
  PNGs to the evidence folder; never enable the hook in timing/soak runs.
- Probes/checks: screen filled 0..960×0..544; 2x2 texel blocks (point filter) in a tile/logo
  region; HUD panel/status text in the right half (x≈660..940, y≈12..156 physical = logical
  ×2); player/room geometry matches PSP framing ×2 at same seed/frame; light pool/dark
  region/glow probes (T5); title logo/menu/hero/torch regions; credits text centered and
  scrolling; completion overlay banner.
- Compare against PSP captures where available (`docs/psp` / PSP evidence directory; PSP raw
  captures are 480x272 — scale 2x nearest for side-by-side). Known acceptable differences:
  default-font glyph metrics/width (v2d DejaVu subset vs PSP bitmap font), sub-pixel AA of
  scaled glyphs, 5551-vs-8888 texel values for backdrop/title (PSP stores 5551, v2d RGBA8 →
  same visual palette, exact pixel values may differ slightly), lightmap target bilinear
  sampling. Everything else (geometry, colours of procedural atlas, layout) should match.
- Acceptance: screenshots archived with probes and pass/fail notes; any HUD clipping/overflow
  from font width fixed with guarded layout tweaks or documented as accepted difference.

### T12 — Performance, pacing, memory and 300 s soak (PCH-1000)

- Builds: default (`CAVE_FRAMES=0`), capture (`CAVE_TEST=1 CAVE_FRAMES=600 CAVE_FIXED_SEED=…`),
  300 s soak (`CAVE_TEST=1 CAVE_FRAMES=18000 CAVE_FIXED_SEED=…`, no shots), and A/B:
  `CAVE_LIGHTS=0`, `CAVE_LIGHT_DOWNSCALE=3`, optionally `CAVE_PROFILE=ON`.
- Measure on PCH-1000 fw 3.70 (record device/firmware/clocks/build id/VPK sha): `STATS`
  (`avg_ms`, `fps`), `STAT` frame avg, `SPLIT` (work/swap), v2d per-60-frame `frame N: … ms`
  lines, `COUNT CAVE` (draws, vertices, commands, texture switches, textures live/bytes, audio
  xruns/underruns/clipped/decode errors, cdram/main/audio used/peak), 0 new `psp2core-*`, clean
  `shutdown: complete`.
- Budgets (§9): steady 60 fps (VSYNC=1), avg wall ≤ 16.7 ms; game render record + lightmap
  pass with headroom (target record ≤ 4 ms gameplay / ≤ 6 ms title — confirm actual); memory
  flat across soak; textures freed at exit (v2d live=0); audio errors 0.
- If any route misses 60 fps: identify the cost (lightmap RT switch / blend composite / title
  glyph count / font page) with `CAVE_PROFILE=ON` spans and the LIGHTS/downscale A/B, then
  optimize only with measurements; record negative experiments too.
- Acceptance: measurement table filled in §8 with build ids; soak log shows stable
  fps/memory/audio and exits cleanly at 18000 frames; no new core dumps.

### T13 — PSP regression and single-checkout workflow

- With all guards in place build the PSP side clean (`make clean && make` and
  `make clean && make DEBUG_FLAGS=-DCAVE_TEST FRAMES=600`, plus `TITLE_TEST`), compare with T0:
  no warnings introduced; `main.o`/ELF/PRX/EBOOT sizes/hashes recorded (note build-time effects
  if any — compare function code/disassembly of touched functions and the `CAVE_TEST`/`TITLE_TEST`
  logs on device/PSPLink if available); confirm `CAVE_VITA` blocks compile out
  (`psp-gcc -E`/`gcc -dM` check or object diff) and `psp_counters.h` still includes GL for
  `PLATFORM_PSP`.
- Verify the two commands from the same working tree work in sequence: `make` (PSP) then
  `cmake -S vita -B build-vita … && cmake --build build-vita` (Vita) and vice versa; the
  Makefile's default targets and `clean` do not delete `vita/` or `build-vita/`; `vita/` files
  are not picked up by PSP `OBJS = main.o psp_counters.o`.
- Acceptance: PSP build passes + behaves as baseline; both builds coexist in one checkout;
  T13 evidence in task row.

### T14 — Docs, packaging, evidence archive and close

- Update documentation: `main.c` header comment (build section: add Vita build command,
  controls/quit differences, title ID, save location); `Makefile` comment if a `vita` target is
  added; this sprint file (task statuses, evidence, measurements, result, follow-ups);
  `vita/README.md` or the sprint doc documenting the OGG provenance/regeneration, V2D_DIR
  dependency pin, and title ID/data dir `ux0:data/VJCV00001`.
- Final packaging: rebuild release VPK with default options (interactive, `CAVE_FRAMES=0`),
  `check_vpk.py` 0/0, `check_no_gl.sh` pass, record VPK sha256 and size; verify `shutdown:
  complete` on the release binary; archive logs/screenshots/measurements in the evidence path
  chosen for the sprint; learnings write-back is audited by T15.
- Acceptance: docs consistent with code; all task rows have evidence; sprint closed in header
  and task log.

### T15 — Learnings write-back (lessons-learned, recipes, psvitadeveloper skill)

- Collect from T1–T14 (and the investigation that produced this sprint) everything that is
  reusable beyond this sample: what v2d accepts/rejects (non-nested `BeginTextureMode`,
  fixed 960x544 + camera scaling, `DrawText` size clamp, default font metrics vs PSP bitmap
  font, `SetTargetFPS(0)` vs vblank, default exit key = START, input polling timing), the
  PSP→Vita compatibility shim pattern (PSP-only functions, `psp_counters` substitution,
  save path via `v2d_user_dir()`), lightmap on RT + `BLEND_MULTIPLIED` with opaque lightmap,
  OGG replacement for XM/MOD music + `embed_blob.py` asset workflow, deterministic cross-device
  log comparison with a fixed seed, and any measurement/pixel-probe technique that worked.
- Write each item to its `home/psvita` location:
  - `/home/psvita/vita-work/v2d/docs/lessons-learned.md` — append `LL-NNN` entries in the
    existing format (context, observed numbers/evidence, **Lesson**, **Evidence** paths,
    **Action** files); no duplicate numbers; findings that contradict existing entries update
    them with a note rather than silently replacing.
  - `/home/psvita/vita-work/v2d/docs/recipes/` — add/update a focused recipe (likely candidates:
    a PSP-sample → v2d port recipe covering shared source + guarded compatibility layer +
    2x screen/world camera scaling + lightmap/RM + audio/asset substitution, and a
    render-target/blend or input-timing update if the implementation reveals new pitfalls);
    add the row to `docs/recipes/README.md`; cross-link recipe ↔ `LL-NNN`.
  - `/home/psvita/vita-work/v2d/docs/skill/psvitadeveloper/SKILL.md` and
    `references/*.md` — copy the generalized facts with source tags; keep the skill free of
    repo-relative paths and `TODO`; then run
    `bash /home/psvita/vita-work/v2d/scripts/install_skill.sh` and confirm it reports the repo
    and installed copies match (`~/.kimi-code/skills/psvitadeveloper/`).
- Record the written entries and the `install_skill.sh` result in this task row (and update
  the sprint's Result); if nothing new is reusable for a section, state that explicitly.
- Acceptance: `LL-NNN`/recipe/skill diff reviewed; `install_skill.sh` validation OK; entries
  carry evidence (device/firmware/clocks/build id or host-test name); no repo-relative links
  in the skill; installed skill synced.

## 8. Measurements

Protocol: device only; one variable per run; control → change → control; every row carries
device/firmware/clocks/build id/VPK sha. Host checks are labelled host.

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| PSP regression | PSP EBOOT `efa63504…` (main.c `2b080607c` + guards, pre-hero redesign) | `make` default / `CAVE_TEST` / `TITLE_TEST` | warnings / hash / tokens | 0 / stable / 0 Vita tokens | build-level only; PSP device run blocked (T10) |
| Host API probe | main.c @ `2b080607c` | `gcc -fsyntax-only` vs v2d headers + shim | errors/warnings | 0 / 0 | draft + readiness + implementation |
| Vita first boot | v2d `…20261226T224431Z` | FRAMES=0 title → play → quit | boot + shutdown | title 60 fps; `CAVE quit requested` → `DONE` → `shutdown: complete` | `final_release_run.log`, `quit_run.log` |
| Vita clean capture | v2d `…20261226T223836Z` | `CAVE_TEST` 600 f, seed `0x5EED1234`, shots OFF | `STATS avg_ms/fps`, frame ms | 16.656 / 60.04; 16.61–16.76 ms | `capture_clean_run.log` |
| Vita clean capture counters | same | 600 f | draws / verts / commands / tex_sw / tex_bytes / RT / tex live | 14384 / 996384 / 14384 / 4800 / 2,053,444 / 0 / 0 | `COUNT CAVE` line |
| Vita scripted + shots | v2d `…20261226T223836Z` | `CAVE_TEST` 600 f, shots ON | events + 7 PNGs | pot/chick/potion/rope/complete/cave 2; `l0=191/150,62` at frame 0; 960×544 shots | `capture_run.log`, `screenshots/` |
| Vita scripted title | `TITLE_TEST` 150 f, shots ON | states + saves | states 0→3→0→2→0→1→0→4, `music=1 sfx=0`; save roundtrip 1234/7 | `title_run.log`, `save_roundtrip.log` |
| Vita lights off | `CAVE_LIGHTS=0`, seed `5eed1234` | `CAVE_TEST` 600 f | avg_ms / fps / draws / textures | 16.643 / 60.09 / 11984 / 6 (2,009,756 B) | `nolights_run.log` |
| Vita lightmap probe | release VPK `93ff7c26…`/capture | screenshots | lamp lum vs dark; title glow vs dark | 237.2 vs 18.7 (~12.7×); 97.3 vs 25.5 (~3.8×); cover ~99% | `probes.txt` |
| Vita interactive | release VPK `93ff7c26…` | title + play + synthetic input | input/quit | Cross start, Square pots, D-pad/stick collect, Start no exit, Circle quit clean | `interactive_a/b.log`, `quit_run.log` |
| Vita parity diff | PSP vs Vita | `CAVE TEST` 600 f fixed seed | identical log fields | Vita verified; PSP pending (T10 blocked) | `capture_run.log`, PSP command in §12 |
| Vita soak | v2d `…20261226T223836Z` | `CAVE_TEST` 18000 f, seed `5eed1234` | fps / audio / memory / live | 302.004 s, 59.60 avg fps (`STATS 16.746 ms / 59.72`), 0 audio errors, cdram 2,347,844 constant, tex created 9 freed 9, RT/tex live 0 | `soak_run.log` |
| Downscale 3 arm | `CAVE_LIGHT_DOWNSCALE=3` | — | — | not run (optional arm); build option wired | follow-up |

## 9. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| Frame wall time | ≤ 16.7 ms (60 fps, VSYNC=1) gameplay and title | 16.656 ms avg (600 f), 16.746 ms avg (18,000 f soak), frames 16.61–16.76 ms | final |
| Game CPU record (gameplay / title) | target ≤ 4 ms / ≤ 6 ms incl. lightmap pass, verify | not separately instrumented; `STATS` wall 16.65–16.75 ms and lights off 16.643 ms (Δ ≈ 0.013 ms, within noise); v2d submit/wait hidden by vsync pacing | final |
| Per-frame allocations | 0 (v2d invariant; game uses static arrays) | v2d stats/memory constant across 18,000 f (`cdram 2,347,844`, `tex_bytes 2,053,444` peak same) | final |
| CDRAM / MAIN pools | textures + 2 RTs + 1 MiB font page well within v2d pools | cdram 2,347,844 / 33,554,432 B; main 0 / 8,388,608 B; textures peak 2,053,444 B (9 live, freed 9) | final |
| Audio memory | 4 MiB audio block holds the 64 KiB music ring + sound PCM (~70 KB); OGG compressed 1.05 MB + 16 KiB decode scratch are newlib-heap (`malloc`, 32 MiB default heap) | `audio=132,912` block used; `music mem max=1,063,665 B`; `sounds mem=132,912 B` | final |
| Audio errors | xruns = underruns = clipped = decode_errors = 0 | 0/0/0/0 over 18,000 f; 28,274 output buffers; mix avg/max 1064/1362 µs | final |
| Shutdown | `shutdown: complete`, textures/render targets live=0, no new core dump | `render targets: live=0`, `textures: live=0 created=9 freed=9`, `shutdown: complete`, 0 new `psp2core` | final |

## 10. Exit criteria

- [x] Objective (§1) met: same `main.c`, PSP `make` unchanged in behaviour (build-level
      regression + 0 Vita tokens; PSP device parity is T10, blocked), Vita `cmake` produces
      `VJCV00001` VPK; numbers and logs in §8.
- [x] T1–T15 `done` with evidence in each row, T10 `blocked` with a recorded reason/dependency.
- [x] PS Vita PCH-1000 fw 3.70: title + gameplay + HUD + lightmap + audio + saves at 60 fps,
      clean quit and clean capture/soak shutdown, 0 new core dumps, 0 audio errors.
- [~] Fixed-seed `CAVE_TEST` 600-frame gameplay/light logs verified on the Vita (`seed=5eed1234`,
      full scripted sequence, `TITLE_TEST` states); identical PSP hardware log pending T10
      (blocked on psp-owned PSPLink `host0:` write access); visual probes/screenshots archived.
- [x] `check_vpk.py` 0 errors / 0 warnings, `check_no_gl.sh` PASS, VPK sha recorded
      (`93ff7c262afa3081fdea3eedb005df94f68c62b53547c663b296d7b0d3346d25`).
- [x] PSP regression clean (T13) and both builds run from one checkout.
- [x] Learnings written back (T15): `LL-130`..`LL-133` in `v2d/docs/lessons-learned.md`,
      recipe `psp-sample-to-v2d-port.md` + index, canonical skill draft updated and installed
      copy synced via `install_skill.sh`.

## 11. Risks, unknowns and mitigations

- **Nested render targets.** v2d rejects `BeginTextureMode` while another RT mode is active.
  Mitigation: screen-camera 2x approach (no canvas RT), light pass is a single RT switch; if
  the camera approach fails, restructure light passes into sequential scene passes and record
  the reason.
- **Lightmap exactness.** PSP composite is `GL_ZERO, GL_SRC_COLOR`; v2d `BLEND_MULTIPLIED` gives
  `src*dst` only with an opaque lightmap (ambient alpha 255; v2d premultiplied textures make
  ONE/ONE additive alpha-weighted, so the lightmap stays opaque and the falloff energy matches
  PSP — confirmed in source, still verify by pixel probes). Check probes vs PSP and the
  `LIGHTS=0`/downscale arms; adjust only if measured wrong (additive-only fallback is not
  equivalent — treat as failure).
- **Camera/RT camera reset.** Confirmed: both `BeginTextureMode` and `EndTextureMode` run
  `gxm_apply_scene_state()` → `v2d_batch_new_scene()`, which zeroes the batch camera (and
  resets batch blend to ALPHA while the global blend survives). The light shim must
  re-`BeginMode2D(vita_screen_camera())` after `EndTextureMode` and set blends explicitly; the
  title/credits paths must keep that camera active for their subsequent glow/menu draws. Verify
  in T4/T11 screenshots (menu/hero not shrunk).
- **Text metrics.** v2d default font = DejaVu subset base 10; PSP bitmap font differs in width
  and line height. Centered text adapts via `MeasureText`; fixed HUD strings (status panel at
  logical x=330..470) may need guarded layout nudges. Compare screenshots before changing
  anything; record accepted deltas.
- **Input snapshot timing.** Pinned to `PollInputEvents()` before `readInput()` on Vita (v2d's
  frame guard makes it the single poll of the frame; §0.1 item 2). Residual risk is an edge
  being double-fired or dropped if the frame-open state diverges (e.g. re-entrant polls or a
  call while a frame is open) — verify each button fires exactly once in the T9 press pass.
- **Audio.** v2d has no XM/MOD decoder: use the OGG render of the same 8-channel track and
  document identity; coin WAV is 8-bit (verify dr_wav path); 22.05 kHz linear resampling differs
  from PSP ME (manual listen check); loop seam and options toggles checked in T6.
- **Fixed seed for parity.** Boot seed is time-derived; without `CAVE_FIXED_SEED` cross-device
  logs are not comparable. Keep the knob guarded so default PSP/Vita play still randomises.
- **Non-integer ZOOM 2.25.** Camera snapping uses `1/ZOOM` logical px; at ×2 world camera it is
  two physical pixels (shared snap) and world art texels become 3 physical px at ZOOM 2.25.
  Check scrolling stability in T4/T11 (ZOOM 2.25 committed in `a475d2a1b`; keep the ×2 formula
  relative to `ZOOM` so future PSP zoom changes carry over).
- **Console/device state.** Long screenshot-heavy runs can hit the documented mid-frame stall;
  use short focused runs, never `destroy`/`reboot`, keep console reachable, record core-dump
  counts before/after, `libshacccg.suprx` must exist on console (user-provided).
- **Permissions.** Only this sample dir is writable by `psvita` (ACL); repo root and `.git` are
  psp-owned. New files stay in the sample dir; commits/PSP-device builds are done by the PSP
  side. Any newer PSP-side commits/diffs in `main.c` must be preserved (read the file at task
  start and re-check the anchors).
- **v2d version drift.** Pin v2d 2.2.0 @ `1b4df0d` for the sprint; if v2d changes during the
  port, record the new commit/build id and re-run T0/T10/T12.

## 12. Result

**Status (2026-12-26): implemented and verified on PS Vita; 15/16 tasks `done`, T10 `blocked` on
PSP-lane write access for the PSP hardware parity log.** The PS Vita port builds from the same
`main.c` in the same sample directory and runs on a PCH-1000 (fw 3.70, default clocks) at
steady 60 fps while the PSP `make` build remains intact.

**Shipped**
- `vita/` — `CMakeLists.txt`, `CMakePresets.json`, `vita_compat.{h,c}`,
  `rlpsp_light2d_vita.c`, `include/platforms/rlpsp_light2d.h`, `psp_counters_vita.c`,
  `audio/creepy_cavern_crawl.ogg` (sha256 `1266d026…`, 1,047,281 B), `sce_sys/`, `README.md`.
- Guarded shared-source edits (`CAVE_VITA` / `PLATFORM_PSP`): `main.c` (PSP includes, module
  macros, save path via `v2d_user_dir()`, `.ogg` music load/log, world camera 2×, screen-camera
  wrapping, `CAVE_FIXED_SEED`, `SetExitKey(KEY_NULL)`, deadzone 0, `PollInputEvents()`,
  `WindowShouldClose()`/`CloseWindow()`, title `backPressed` quit, atlas unload,
  `CAVE_VITA_SHOTS` hook, header comment) and `psp_counters.h` (`<GL/gl.h>` guard).
- Final release VPK (interactive, `CAVE_FRAMES=0`): `build-vita/psp_2d_jungle_cave.vpk`,
  **1,322,356 B**, sha256 **`93ff7c262afa3081fdea3eedb005df94f68c62b53547c663b296d7b0d3346d25`**;
  title `VJCV00001` "Jungle Cave"; data dir `ux0:data/VJCV00001/` (log, save, GXP shader cache).
- Evidence archived at `/home/psvita/vita-work/cave-vita-evidence/` (`*.log`, `probes.txt`,
  `screenshots/` 14 PNGs).

**Verified on PCH-1000 fw 3.70**
- Boot/title 60 fps; clean 600-frame fixed-seed `CAVE_TEST`: `STATS avg_ms=16.656 fps=60.04`,
  frame logs 16.61–16.76 ms; 300 s soak (18,000 frames): 302.004 s, **59.60 avg fps**,
  `STATS 16.746 ms / 59.72 fps`, audio 0 xruns/underruns/clipped/decode_errors, CDRAM 2,347,844 B
  constant, textures created 9 / freed 9 / live 0, render targets live 0, `shutdown: complete`,
  no new core dumps. (`STAT`/`SPLIT` show ~17.3–17.4 ms over 600 f because v2d's first
  `GetFrameTime()` spans `InitWindow`→first `EndDrawing` boot setup; steady frame logs and
  `STATS` are authoritative. Noted as a porting caveat, not a game cost.)
- `CAVE_LIGHTS=0` control arm: `avg_ms=16.643 fps=60.09`, draws 11,984, textures 6
  (2,009,756 B) — lightmap pass cost within run noise (Δ ≈ 0.013 ms).
- Visuals: 14 screenshots at 960×544, ~99% non-black; HUD 1-logical-px border renders 2
  physical px; world tiles 54 px / art texel 3 px; lightmap target 240×136 ready, lamp pool
  luminance 237 vs dark 19 (~12.7×), title torch glow 97 vs dark 25 (~3.8×); title, options,
  credits backdrop, high score, play, 5 gameplay, 2 completion overlay, saved-save variants.
- Audio: `MUSIC: loaded type=2 rate=48000 ch=2 frames=2162400 compressed=1047281 bytes`,
  `CAVE audio jump=1 coin=1 music=1 bytes=1047281` (OGG + 16-bit spring + 8-bit coin WAV);
  `sounds_live=0`, `music: live=0 underruns=0 decode_errors=0`, clean device close; OPTIONS
  toggle verified (`music=1 sfx=0` after the scripted toggle).
- Saves: FTP-seeded `intothecaves.sav` (1234,7) → `CAVE highscore loaded score=1234 cave=7`,
  title BEST 001234, HIGH SCORE `001234` / `BEST CAVE 07`, resaved at clean exit; save reset to
  (0,0) and left on the console title screen with the final release build.
- Input: synthetic Cross (start), Square (pots broken; holds ≥0.3–0.6 s), D-pad and left stick
  (movement + pickups), Start (no exit; frames continue), Circle on title → `CAVE quit
  requested` → `close requested` → `DONE` → `shutdown: complete`.
- PSP regression (T13): default, `DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u"` and
  `TITLE_TEST` builds compile with **0 warnings**; PSP-preprocessed `main.c` contains **0**
  `CAVE_VITA`/`vita_`/`v2d_` tokens; on the guard-only tree the default PSP `EBOOT.PBP`
  (1,452,630 B, sha256 `efa63504eab5229d86f2a020bf4076087ca0077ded6a3c3940844576069396b7`) was
  byte-identical across rebuilds; the hero-sprite redesign in the same working tree changes
  artifact sizes/hashes (default rebuild PRX 1,450,610 B / EBOOT 1,450,974 B), so re-measure
  after shared-source changes; both builds run from one tree.

**Blocked / remaining**
- **T10 PSP hardware parity log.** The PSPLink `host0:` lane directory
  (`/home/psp/psp-lanes/p1000`) is psp-owned and not writable by this account, so the PSP build
  (`psp_2d_jungle_cave.prx`) could not be staged/launched on the PSP-1000 from here. PSP side
  command for the parity run:
  `make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600`,
  then diff the `CAVE level=1 seed=5eed1234 …` / `CAVE TEST frame=…` / `CAVE complete …` /
  `CAVE next level …` lines against `cave-vita-evidence/capture_run.log` (gameplay/light state
  is shared simulation; video/audio/input are host-independent). `TITLE_TEST` parity uses
  `DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150` vs `title_run.log`.
- **Optional `CAVE_LIGHT_DOWNSCALE=3` arm** was wired in CMake but not run (optional arm).
- **Credits roll screenshot.** `TITLE_TEST` holds the CREDITS screen for only 15 frames
  (0.25 s) so `cave_credits_085.png` shows the storm backdrop before the roll reaches the
  screen; the state sequence (`state=2` frames 85–94) is verified in `title_run.log` and the
  scroll code is unchanged. A manual-navigation capture is a follow-up.
- **Accepted differences** (as anticipated): default-font metrics (DejaVu subset vs PSP bitmap
  font) slightly change text widths; lightmap RT is sampled bilinearly; PSP 5551 textures are
  uploaded as RGBA8 on v2d. No layout overflow observed in screenshots.

**Decisions that held:** screen+world Camera2D 2× scaling (no canvas RT; works with the
non-nested RT lightmap pass), premultiplied additive/multiply lightmap on a 240×136 RT,
`PollInputEvents()` before input read, title-screen `backPressed` quit, OGG-for-XM with
`embed_blob.py`, fixed-seed scripted tests. **New learnings:** v2d `LL-130`..`LL-133`, recipe
`psp-sample-to-v2d-port.md` + index, skill draft updated and installed (7 references, repo and
installed copies match).

## 13. Follow-ups

- True 960x544-native art/layout option (redraw at 2x detail) — separate visual sprint.
- Native XM/MOD playback in v2d (would let Vita use the embedded XM directly) — v2d backlog.
- Optional 2x vs 1x letterboxed display mode / stretch toggle for preference.
- PS TV / external-controller pad pass.
- Shared `psp_compat` layer for other raylib-psp samples ported to v2d (if this pattern
  repeats).
