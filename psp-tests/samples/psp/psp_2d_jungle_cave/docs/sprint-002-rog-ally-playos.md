# Sprint JC-A1 — ROG Ally (PlayOS) port of `psp_2d_jungle_cave`

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `d56ebcdbc` (`jungle cave: sound off by default (OPTIONS enables); docs/evidence for lantern-shovel hero and silent boot`); that commit's `main.c` is 4892 lines, sha256 `853a912253206fec54838d86f5cce87f3ae6f5ba63a02d76e41276083bb69cc9`. The working tree at review carries an uncommitted owner WIP hero-sprite edit: `main.c` **4980 lines**, sha256 `dbb636cb1871e19974d650a27e535595145d02096823fdb00bebc6a9a5ef275a`; §6.4 anchors were re-grepped on that 4980-line tree. Preserve the WIP; T0 re-baselines and re-greps if it moves again |
| PlayOS SDK | `/home/nikmes/playos/playos-tools/sdk` (exported 2026-12-26): raylib **6.0.0** (ES3 default + GL43 variant + desktop), `libplayos` **0.7.0** (`PLAYOS_API_VERSION 1`, minor 7), musl cross toolchain `x86_64-buildroot-linux-musl-gcc`, CLI `sdk/bin/playos` |
| PlayOS runtime | ROG Ally dev image `0.3.49` (slot b; kernel 7.4.0, Mesa 26.3.2, wlroots 0.20.2, libplayos 0.7.0, device profile `rog-ally`); `playos-devd` on 0.3.49 predates S94 `games_deploy` — see §5.9 |
| Devices | ROG Ally (2023) RC71L, 1920×1080, AMD Ryzen Z1 Extreme / AMDGPU. PSP-1000 and PS Vita PCH-1000 remain the other two targets |
| Title / version (proposed) | PlayOS id `com.playos.sample-jungle-cave`; name "Creepy Cavern Crawl"; version `1.0.0`; executable `bin/game`; graphics `gles3`; architecture `x86_64` |
| Started / closed | 2026-12-26 / 2026-12-26 |
| Tasks | T0–T12, T14–T16 `done`; T13 `blocked` (PSP clean; Vita regression rerun permission-denied); T15 `done` (PlayOS memory map/skill write-back) |
| Status | **Closed (2026-12-26)** — implemented and verified on the ROG Ally dev image (`0.3.49`, old devd → manual ustar staging): 1920×1080, 60 fps, XM audio, saves, input, overlay BACKGROUND/FOREGROUND, clean SIGTERM exit; PSP regression 0 warnings / 0 PlayOS tokens; Vita regression not rerun (toolchain permission-denied); overlay "Quit Game" lifecycle TERMINATE path and S94 `playos deploy` CLI path parked |

## 0. Handover

**Situation.** `main.c` is a single-file, procedural 2D platformer (*Creepy Cavern Crawl*;
4892 lines at HEAD `d56ebcdbc`, 4980 lines in the reviewed working tree with the WIP hero-sprite
edit) that already builds for PSP (`Makefile` + raylib-psp) and PS Vita (`vita/` CMake + v2d
2.2.0) from the same source and sample directory (sprint-001). This sprint adds a **ROG Ally /
PlayOS** build from that **same `main.c`, same repository, same directory** — no separate source
base, no new project folder, no fork. The PlayOS SDK ships raylib 6.0 with its `PLATFORM_PLAYOS`
backend (Wayland + EGL + GLES3, fullscreen) and `libplayos` (lifecycle, controller, storage,
logging). The work is a `CAVE_PLAYOS` guard pass in `main.c`, a small PSP→PlayOS compatibility
shim, a PlayOS render-target lightmap shim, a PlayOS counter stub, a root `CMakeLists.txt` +
`manifest.json` (+ one `assets/icon.png` payload file), dynamic 480×272 → fullscreen scaling,
PlayOS lifecycle/audio/save wiring, and verification on the Ally dev image.

**Read before acting**, in this order:

1. PlayOS workspace router and state: `/home/nikmes/playos/playos-memorymap/AGENTS.md`,
   `STATUS.md`, `INTENTS.md`; grep `08-gotchas.md` by symptom (do not read it end to end).
2. PlayOS skills (canonical): `/home/nikmes/playos/playos-refdistro/.kimi-code/skills/playos-raylib/SKILL.md`
   (raylib build contract, lifecycle/storage/audio rules, three profiles), `.../playos-sdk/SKILL.md`,
   `.../rogallydeveloper/SKILL.md` (Ally dev loop, manual staging fallback, logs, perf, rollback).
3. PlayOS raylib template: `/home/nikmes/playos/playos-tools/templates/raylib-game/`
   (`CMakeLists.txt`, `manifest.json`, `src/main.c` lifecycle pattern).
4. PlayOS SDK docs and headers: `playos-tools/docs/sdk.md`, `docs/graphics.md`;
   `playos-tools/sdk/include/playos/{playos.h,playos_lifecycle.h,playos_storage.h,playos_input.h,playos_logging.h}`.
5. PlayOS raylib backend (vendored): `/home/nikmes/playos/playos-shell/external/raylib/src/platforms/rcore_playos.c`
   (fullscreen surface, gamepad mapping, frame pacing, input poll), `rcore.c` (`BeginMode2D`/
   `EndMode2D`, `BeginTextureMode`/`EndTextureMode`, `EndDrawing`, `TraceLog`), `config.h`
   (`SUPPORT_FILEFORMAT_XM`), `rlgl.h` (blend functions).
6. PlayOS reference samples: `playos-samples/sdk-reference/src/main.c` (lifecycle/storage/logging),
   `invaders/src/main.c` (backgrounded game keeps `EndDrawing`, audio mute),
   `bunnymark`/`bullet-hell` (render-target canvas precedent — **not** used here, see §6.1).
7. This sample: `main.c` header comment, `docs/memory-map.md` §4 (PSP+Vita single-source
   contract), `docs/sprint-001-psvita-port.md` (port pattern + evidence style), `vita/` shims and
   `vita/include/platforms/rlpsp_light2d.h` (shared shadow header reused here).
8. Deploy/evidence mechanics: `playos-tools/sdk/py/playos_cli/{run.py,deploy.py}`
   (`stage_payload` copies manifest, executable, `assets/`, `resources/`),
   `playos-tools/tools/playos-dev/playos_dev.py` (`games launch`/`logs`, `shot`, `perf`).

**First action.** Run T0: record the baseline before touching any file (§7 T0).

**Hard rules.**

- **One source, one directory, three builds.** The game source stays `main.c`; the PSP
  `Makefile`, `psp_counters.c`, `audio_data.h` and the `vita/` tree stay untouched. New PlayOS
  files live in the **sample directory root** (`CMakeLists.txt`, `manifest.json`,
  `playos_compat.h`, `playos_compat.c`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c`) and
  `docs/`. Do **not** create a `playos/` project folder or a separate source tree. The only added
  subfolder is `assets/` holding the single `icon.png` payload file required by the shell's
  library icon lookup. Reuse `vita/include/platforms/rlpsp_light2d.h` via the CMake include path
  instead of adding a new header folder. Generated build dirs are `build-playos-*` (covered by
  the repo's `build-*/` ignore rule).
- **The PSP and PS Vita builds must not change behaviour.** Every shared-file edit is under
  `#if defined(CAVE_PLAYOS)`, `#elif defined(CAVE_PLAYOS)` or an extended
  `#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)`. PSP-preprocessed `main.c` must contain
  **0** `CAVE_PLAYOS`/`playos_` tokens (and Vita-preprocessed likewise); both builds compile
  with 0 warnings. Do not add PlayOS sources to the PSP `Makefile` `OBJS` or `vita/CMakeLists.txt`.
- **PlayOS public surface only.** raylib 6.0 (`raylib.h`) + `playos/playos.h` (lifecycle,
  storage, logging, input, system). No `control.sock`, no compositor internals, no DRM/KMS, no
  devd calls from the game. Device artifact is a musl `x86_64` binary; fullscreen Wayland/EGL/
  GLES3 via the `PLATFORM_PLAYOS` backend.
- **Frame loop contract.** Never skip `EndDrawing()`: on PlayOS `EndDrawing()` swaps the buffer
  and runs `PollInputEvents()` (Wayland pump + gamepad snapshot); a backgrounded game that stops
  calling it is killed by the compositor (~1.5 s). While backgrounded: skip simulation and audio,
  draw a cheap frame, call `EndDrawing()`, then `WaitTime(0.05f)`, and do **not** advance
  `frame`/`t`. `TERMINATE` must save and exit (cleanup, `CloseWindow()`, `return 0`) within 2 s.
  `WindowShouldClose()` is only the Wayland close request; it is never fed for `TERMINATE`.
- **Input timing.** Do not call `PollInputEvents()` mid-frame on PlayOS (it runs inside
  `EndDrawing()`; a second call in the same frame would consume `IsGamepadButtonPressed` edges).
  `readInput()` stays shared; the PlayOS backend maps PlayOS logical buttons to the same raylib
  gamepad enums and already strips `SYSTEM`/`QUICK_MENU`.
- **Audio contract (ADR-0007).** One PCM owner: `InitAudioDevice()` after `InitWindow()`; mute/
  pause music and SFX on `BACKGROUND`/`SUSPEND`, resume on `FOREGROUND`/`RESUME` **without
  changing the user's OPTIONS preferences**; `CloseAudioDevice()` before exit. Sound stays off
  by default (HEAD `d56ebcdbc`); OPTIONS toggles remain. Embedded XM is used as-is (verified
  compiled in); the Vita OGG is a fallback only if XM playback is measured broken.
- **Storage/sandbox.** The game directory is read-only (Landlock); write only the high score to
  `playos_storage_get_saves_path()/intothecaves.sav` via `playos_storage_atomic_write()`. No
  other file I/O, no network, no per-frame allocations.
- **Rendering contract.** Keep game logic, art generation, layout and draw coordinates in
  480×272 logical units (as PSP/Vita). Platform differences live only in `makeCaveCam`, the
  screen-camera wrapping and the PlayOS shims. Do **not** add a 480×272 canvas render target:
  PlayOS raylib's `BeginTextureMode`/`EndTextureMode` are single-level (`EndTextureMode` always
  restores the window) and the game interleaves the 240×136 lightmap RT inside the scene/title
  draw; the Vita-style camera scaling is the portable path.
- **Baseline facts.** HEAD `d56ebcdbc` is the committed truth: sound off by default
  (`musicEnabled = sfxEnabled = 0`); `TITLE_TEST` toggles SOUND FX ON at frame 40, so its logs
  now show `music=0 sfx=1` (the source comment at `main.c:4649` still says "OFF" — amend only
  if touched). Do not revert this change; preserve any newer commits/WIP; re-grep anchors.
- **Evidence only from real runs.** Host/desktop/emulator rows carry their profile label; Ally
  rows quote the image version, log lines and probe values. QEMU/TCG emulator is for boot,
  surface and log/schema checks only (never for 60 fps claims). Do not flash USB images or
  re-image the device without explicit human authorization; staging a game into `/data/games`
  and running it on a dev image is non-destructive. Terminate games via devd
  (`games terminate` / shell Quit / `--replace-running`), never by PID.
- **Learnings write-back is part of the work.** Anything reusable from this port (PlayOS raylib
  RT/blend/flip rule, camera scaling vs canvas RT, lifecycle/background/audio behaviour, XM
  playback, deploy path) is recorded in the PlayOS workspace in the same session: a `G-###`
  entry / recipe in `playos-memorymap` (`tools/check-map.sh`) and, where canonical, the
  `playos-raylib` skill (refdistro skill + user shim). T15 audits the write-back.

**Commands.**

```sh
# ---- baseline / shared (all run from the sample dir) ----
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
git -C /home/psp/raylib-psp -c safe.directory=/home/psp/raylib-psp status --short
sha256sum main.c; wc -l main.c

# ---- PSP (unchanged; PSP lane env) ----
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=600 VSYNC=1 DEBUG_FLAGS="-DCAVE_TEST"
make -C psp-tests/samples/psp/psp_2d_jungle_cave clean
make -C psp-tests/samples/psp/psp_2d_jungle_cave NATIVE=1 FRAMES=200 VSYNC=1 DEBUG_FLAGS="-DTITLE_TEST"

# ---- PS Vita (unchanged; regression) ----
export VITASDK=/home/psvita/vitasdk V2D_DIR=/home/psvita/vita-work/v2d
cd "$S"
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=$V2D_DIR
cmake --build build-vita
python3 $V2D_DIR/scripts/check_vpk.py build-vita/psp_2d_jungle_cave.vpk
$V2D_DIR/scripts/check_no_gl.sh build-vita/psp_2d_jungle_cave

# ---- PlayOS SDK (ROG Ally target) ----
export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
export PATH="$PLAYOS_SDK/bin:$PATH"          # `playos` CLI (S91/S94)
cd "$S"
playos validate .
playos build . --profile device  --variant es3  --build-dir build-playos-device
playos build . --profile desktop                --build-dir build-playos-desktop
file build-playos-device/bin/game               # interpreter must be ld-musl-x86_64.so.1

# scripted fixed-seed builds (shared simulation; same logs as PSP/Vita)
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-capture \
  -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-title \
  -DTITLE_TEST=ON -DCAVE_FRAMES=150 -DCAVE_FIXED_SEED=0x5EED1234u
"$PLAYOS_SDK/scripts/build-device.sh" . build-playos-nolights \
  -DCAVE_TEST=ON -DCAVE_FRAMES=600 -DCAVE_FIXED_SEED=0x5EED1234u -DCAVE_LIGHTS=OFF

# emulator (device build in QEMU/TCG; boot/schema/log only)
PLAYOS_REFDISTRO=/home/nikmes/playos/playos-refdistro \
  "$PLAYOS_SDK/scripts/build-emulator.sh" . build-playos-emulator --timeout 150

# desktop run (needs DISPLAY / WAYLAND_DISPLAY; run from the sample dir)
./build-playos-desktop/bin/game

# ---- Ally dev loop ----
ALLY=<ally-ip>            # e.g. 192.168.0.115; see rogallydeveloper skill + Settings → Network
DEV="python3 /home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py --host $ALLY"
# preferred (needs a dev image with S94 playos-dev: games_deploy / game_tar):
playos deploy . --host "$ALLY" --build-dir build-playos-device --json
playos run . --profile device --host "$ALLY" --build-dir build-playos-device --no-build --timeout 15
playos logs com.playos.sample-jungle-cave --profile device --host "$ALLY" --follow

# fallback on 0.3.49 (old devd: no games_deploy): build a payload dir explicitly and stage it
# as a deterministic ustar (manifest.json + bin/game + assets/icon.png) over SSH.
PAY=build-playos-device/game-payload
rm -rf "$PAY" && mkdir -p "$PAY/bin" "$PAY/assets"
cp manifest.json "$PAY/"; cp build-playos-device/bin/game "$PAY/bin/game"; cp assets/icon.png "$PAY/assets/icon.png"
PYTHONPATH="$PLAYOS_SDK/py" python3 -c \
  'from playos_cli.deploy import make_ustar; make_ustar("'"$PAY"'", "/tmp/jc.tar")'
ssh root@$ALLY 'rm -rf /data/games/com.playos.sample-jungle-cave.new && mkdir -p /data/games/com.playos.sample-jungle-cave.new'
ssh root@$ALLY 'tar -C /data/games/com.playos.sample-jungle-cave.new -xf -' < /tmp/jc.tar
ssh root@$ALLY 'chmod -R a+rX /data/games/com.playos.sample-jungle-cave.new; if [ -d /data/games/com.playos.sample-jungle-cave ]; then rm -rf /data/games/com.playos.sample-jungle-cave.old; mv /data/games/com.playos.sample-jungle-cave /data/games/com.playos.sample-jungle-cave.old; fi; mv /data/games/com.playos.sample-jungle-cave.new /data/games/com.playos.sample-jungle-cave'
$DEV games launch com.playos.sample-jungle-cave
$DEV logs game:com.playos.sample-jungle-cave -f
$DEV shot --out /tmp/jc-shot.png          # shell wlr-screencopy; captures a running game
```

## 0.1 Readiness review (2026-12-26)

- **Tree.** `raylib-psp` HEAD `d56ebcdbc90a4be21674723f146aaca9ae546bd6` (committed `main.c` =
  4892 lines, sha256 `853a912253206fec54838d86f5cce87f3ae6f5ba63a02d76e41276083bb69cc9`). The
  working tree at review carries an uncommitted owner WIP hero-sprite art edit (`main.c` =
  **4980 lines**, sha256 `dbb636cb1871e19974d650a27e535595145d02096823fdb00bebc6a9a5ef275a`;
  unrelated to this sprint) — **do not revert it**; §6.4 anchors were re-grepped on this
  4980-line tree and T0 re-baselines if it moves again. PSP artifacts and Vita `build-vita*`
  trees are present from the last runs. `docs/index.md` and `docs/memory-map.md` still quote
  4884 lines and older line counts — corrected in T14.
- **PlayOS SDK.** Exported at `/home/nikmes/playos/playos-tools/sdk` (2026-12-26): musl
  toolchain, desktop `libplayos.so` shim, `frameworks/raylib` 6.0.0 (ES3 + GL43 + desktop),
  `pkgconfig/playos.pc` 0.7.0 (`PLAYOS_API_VERSION 1`), `playos` CLI. Host currently has no
  `DISPLAY`/`WAYLAND_DISPLAY`: desktop builds work, desktop *runs* need a graphical session or
  xvfb; `playos-refdistro/output/emulator` exists for emulator checks.
- **API parity (verified).** Every raylib symbol `main.c` calls exists in the SDK's `raylib.h`
  and is exported by `frameworks/raylib/lib/libraylib.so.600`: 2D shapes/textures/text,
  `Camera2D`, `GenImageColor`, `LoadTextureFromImage`/`UnloadImage`/`UnloadTexture`,
  `SetTextureFilter`/`SetTextureWrap`, `DrawTexturePro`/`DrawRectangle`/`DrawRectangleLines`/
  `DrawRectangleGradientV`, `DrawText`/`MeasureText`/`TextFormat`/`GetFontDefault`,
  `LoadRenderTexture`/`UnloadRenderTexture`/`IsRenderTextureValid`, `LoadWaveFromMemory`/
  `UnloadWave`/`LoadSoundFromWave`/`UnloadSound`/`PlaySound`/`SetSoundVolume`/`IsWaveValid`/
  `IsSoundValid`, `LoadMusicStreamFromMemory`/`UnloadMusicStream`/`PlayMusicStream`/
  `StopMusicStream`/`PauseMusicStream`/`ResumeMusicStream`/`UpdateMusicStream`/
  `SetMusicVolume`/`IsMusicValid`, `InitAudioDevice`/`IsAudioDeviceReady`/`CloseAudioDevice`/
  `SetMasterVolume`, `InitWindow`/`CloseWindow`/`WindowShouldClose`/`SetExitKey`/
  `SetTargetFPS`, `BeginDrawing`/`EndDrawing`/`BeginBlendMode`/`EndBlendMode`/
  `BeginMode2D`/`EndMode2D`, `IsGamepadButtonDown`/`IsGamepadButtonPressed`/
  `GetGamepadAxisMovement`, `GetTime`/`GetFrameTime`/`GetFPS`, `TraceLog`.
  `config.h` sets `SUPPORT_FILEFORMAT_XM 1` and `libraylib.so.600` exports `jar_xm_*`.
- **Backend behaviour pinned.** `rcore_playos.c`: fullscreen `xdg_toplevel` sized from the
  compositor configure at `InitPlatform` (`:1093-1120`) and updated on later configure
  (`platform_set_render_size`); `eglSwapInterval(0)` (`rcore_playos.c:1252`); `EndDrawing`
  (`rcore.c:905-946`) calls `SwapScreenBuffer`, waits on `SetTargetFPS` via `WaitTime` and then
  `PollInputEvents` (`:935`); `PlayOSPollGamepad` (`rcore_playos.c:803-886`) maps the PlayOS
  controller snapshot (`SOUTH`→RIGHT_FACE_DOWN, `WEST`→RIGHT_FACE_LEFT,
  `EAST`→RIGHT_FACE_RIGHT, `START`/`SELECT`, D-pad, left stick; reserved
  `SYSTEM`/`QUICK_MENU`/`POWER` omitted) and keyboard/mouse is ignored. `BeginMode2D`/`EndMode2D`
  (`rcore.c:950-968`) load identity + matrix (no stack). `BeginTextureMode`/`EndTextureMode`
  (`rcore.c:1026-1077`) are single-level — `EndTextureMode` always restores the window
  framebuffer. `rlgl.h:2158-2159`: `RL_BLEND_ADDITIVE = (SRC_ALPHA, ONE)`,
  `RL_BLEND_MULTIPLIED = (DST_COLOR, ONE_MINUS_SRC_ALPHA)`. `TraceLog` (`rcore.c:1886`) writes
  to stdout (`vprintf`), and `playos-init` redirects stdout **and** stderr to
  `/data/log/game-<id>-stderr.log` (`playos-init/src/supervisor.c:76-77`, `:3005`).
- **PlayOS runtime model.** `playos-init` sets `PLAYOS_LIFECYCLE_FD`, `PLAYOS_GAME_ID`,
  `PLAYOS_PROFILE_ID`/`PLAYOS_SAVE_PATH`/`PLAYOS_CACHE_PATH`, `WAYLAND_DISPLAY`, cwd = game dir;
  Landlock grants the game dir read-only, the profile saves/cache dirs writable, `/dev/snd`,
  `/dev/input`, `/dev/dri`, `/dev/shm`, `/sys`, ALSA config; no network. Backgrounded games may
  be `SIGSTOP`ed after 500 ms as the non-cooperative fallback. `TERMINATE` expects exit within 2 s.
- **Ally.** Dev image `0.3.49` slot b, kernel 7.4.0, Mesa 26.3.2, libplayos 0.7.0, raylib ES3/GL43
  libs in the image, device profile `rog-ally`, 1920×1080 panel. `playos-devd` on 0.3.49 predates
  S94 (`games_deploy`/`game_tar`): `playos deploy` answers `not_a_dev_device` (STATUS row 94).
  Manual ustar staging + old devd `games launch`/`logs game:<id>` works; `playos deploy/run/logs`
  needs a dev image rebuilt with the current workspace (S94) and owner approval.
- **Pinned decisions.**
  1. **No separate folder / source base:** PlayOS files at the sample root; no `playos/` dir;
     reuse `vita/include/platforms/rlpsp_light2d.h`; `assets/icon.png` is the only added payload
     subfolder; `docs/` holds the sprint.
  2. **Guard:** `CAVE_PLAYOS` only in `main.c`; PSP/Vita codegen unchanged.
  3. **Scaling:** dynamic camera scaling + full-bleed on near-16:9 (`scale = 4.0` at 1920×1080;
     letterbox fallback `min(w/480, h/272)` for far-off aspects), no canvas RT.
  4. **Lighting:** PlayOS lightmap shim on a 240×136 `LoadRenderTexture` (same API as PSP/Vita),
     flipped on composite, screen camera re-applied after `EndTextureMode`.
  5. **Audio:** keep embedded XM (`SUPPORT_FILEFORMAT_XM=1`); OGG fallback only if broken;
     background mutes/pauses without touching OPTIONS prefs; sound stays off by default.
  6. **Saves:** `playos_storage_get_saves_path()/intothecaves.sav`, written with
     `playos_storage_atomic_write()`; same 2-int format.
  7. **Lifecycle:** poll every frame (handled in `main.c`, §6.3); `TERMINATE` → save + cleanup +
     `CloseWindow()` + `return 0`; `SUSPEND` → `saveHighScore()` (immediate save contract) then
     freeze sim (`frame`/`t` unchanged), cheap frame + `EndDrawing()` + `WaitTime(0.05)`,
     mute/pause audio; `BACKGROUND` → same freeze/mute without the save; `FOREGROUND`/`RESUME` →
     resume.
  8. **Pacing:** device uses `platform_playos_set_frame_pacing(VSYNC, 60)` + `SetTargetFPS(0)`
     (implemented via `cave_playos_set_pacing`; `SetTargetFPS(60)` measured ~55.6 fps on the
     Ally); desktop uses `SetTargetFPS(VSYNC ? 60 : 0)`; no extra `PollInputEvents()`;
     `PSP_SetVsync` is a no-op in the shim.
  9. **Manifest:** id `com.playos.sample-jungle-cave`; `executable: bin/game`; `api_version: 1`;
     `graphics: gles3`; `architecture: x86_64`; `controllers: true`; `network: false`;
     `icon: assets/icon.png` (copied from existing `vita/sce_sys/icon0.png`, 128×128; a 256×256
     render is optional).
  10. **PlayOS-only on-screen strings:** guarded `#if defined(CAVE_PLAYOS)` control hints (A
      select/jump, X shoot, B back, Start next cave) and the credits "built on" line; PSP/Vita
      strings unchanged.
  11. **Device path:** S94 `playos deploy/run/logs` on a dev image with the new devd
      (`--build-dir build-playos-device`), or manual ustar staging on 0.3.49; both recorded
      with the device image version.
  12. **Device screenshots:** `playos-dev shot --out` (devd `screenshot` → shell `SIGUSR1` →
      wlr-screencopy; captures a running game). Raylib `TakeScreenshot()` is not used on
      device because it prefixes the read-only game cwd (`rcore.c:1852`).
  13. **Evidence archive:** `/home/nikmes/playos-evidence/jungle-cave-playos/` (logs, probes,
      screenshots, `README.md`), mirroring the Vita sprint's external evidence directory.
- **Status: ready for implementation**, all tasks `todo`.

## 1. Objective

Build and run *Creepy Cavern Crawl* on the **ROG Ally under PlayOS** from the **same
`main.c`**, **same sample directory** and **same repository** (no separate source base, no new
project folder), using the **PlayOS SDK** (raylib 6.0 `PLATFORM_PLAYOS` + `libplayos`), at
fullscreen 1920×1080, 60 fps, with the lightmap, XM/WAV audio, high-score save, controller
input and PlayOS lifecycle working, while the existing PSP and PS Vita builds remain unchanged
and warning-free from the same checkout.

## 2. Why now

- The PlayOS SDK (S90–S94) now provides the complete loop for a raylib game: layered SDK
  export with raylib 6.0 ES3/GL43 + desktop framework, `playos` CLI build for device/desktop/
  emulator, manifest validation, and (on a devd-updated image) `playos deploy/run/logs`.
- This sample already proves the single-source pattern with the Vita port (sprint-001 closes
  15/16 tasks; the remaining one is a PSP hardware log). The `CAVE_VITA` guard map is the
  template for `CAVE_PLAYOS`.
- The ROG Ally is the reference PlayOS device `0.3.49` already ships raylib 6.0 ES3/GL43 and
  libplayos 0.7.0; a PSP-derived raylib game is a useful third target that exercises the
  raylib framework, render targets, audio and lifecycle on real hardware.

## 3. Scope

**In scope**

- Sample-root PlayOS build files: `CMakeLists.txt`, `manifest.json`, `assets/icon.png`.
- PlayOS shims: `playos_compat.h/.c` (PSP API shims, dynamic screen/world cameras, save path,
  lifecycle state, SIGTERM), `rlpsp_light2d_playos.c` (240×136 lightmap RT + blends),
  `psp_counters_playos.c` (counter stubs + `COUNT` log).
- Guarded `CAVE_PLAYOS` edits in `main.c`: include/header guards, save load/store, camera,
  main init/loop/lifecycle/draw blocks/exit, background audio pause, PlayOS hint/credit strings,
  build-note comment.
- Builds and verification: `playos validate`, device (musl) + desktop + emulator builds,
  fixed-seed `CAVE_TEST`/`TITLE_TEST` parity with PSP/Vita, Ally runtime checks (logs, audio,
  saves, lifecycle/overlay, controller, screenshots, perf/soak), PSP+Vita regression.
- Docs: this sprint close-out, `docs/index.md`, `docs/memory-map.md` (§4 three-target
  contract), `mkdocs.yml`; PlayOS workspace learnings write-back.

**Out of scope**

- Gameplay, physics, art, level or camera-logic changes; new assets/fonts (TTF/HUD redesign);
  2× native art redesign (Vita follow-up).
- Cloud services (leaderboards/achievements), `.gpk` packaging or store publishing, networking.
- Shipping the game inside the default PlayOS image (Buildroot package) — follow-up.
- OGG music switch unless the XM path is measured broken; GL43 device validation (option kept,
  ES3 is the primary build); production PlayOS image; QEMU FPS thresholds.
- Reopening PSP/Vita sprint-001 T10 (PSP hardware parity log).

## 4. Preconditions

- **Host:** Linux; PlayOS workspace at `/home/nikmes/playos` with the SDK exported at
  `/home/nikmes/playos/playos-tools/sdk` (`test -x "$PLAYOS_SDK/toolchain/bin/x86_64-buildroot-linux-musl-gcc"`);
  CMake ≥ 3.18, Ninja (desktop build uses host gcc + SDK desktop shim; device build uses the
  musl toolchain wrapper); Python 3 (CLI / manifest validator).
- **Display for desktop runs:** `DISPLAY` or `WAYLAND_DISPLAY` (or Xvfb). The current host has
  neither exported, so T0/T9 must start a graphical session or rely on emulator/Ally runs.
- **Emulator (optional):** `PLAYOS_REFDISTRO=/home/nikmes/playos/playos-refdistro` and an
  existing `output/emulator` image (present 2026-12-26); headless QEMU with TCG.
- **Toolchains for regression:** `PSPDEV=/home/psp/pspdev` and the PSP lane env
  (`tools/psp-lane.sh --lane b env`); `VITASDK=/home/psvita/vitasdk` +
  `V2D_DIR=/home/psvita/vita-work/v2d` (if a toolchain is unavailable, record the regression as
  build-level not rerun).
- **ROG Ally:** dev image (currently `0.3.49`, slot b) reachable over SSH with `playos-devd`
  running (`/run/playos/devd.ready`); IP from the rogallydeveloper skill / Settings → Network
  (e.g. `192.168.0.115`). `playos-dev` CLI host tool at
  `/home/nikmes/playos/playos-tools/tools/playos-dev/playos_dev.py`.
- **Authorization:** owner approval required before building/installing a new OS dev image or
  flashing USB media; SDK builds, `/data/games` staging, game launch and screenshots on the
  existing dev image need no re-image.
- **Repository state:** clean `raylib-psp` tree at HEAD `d56ebcdbc` (or newer; re-baseline in
  T0); sample directory writable; repo root files and `vita/` not modified.

## 5. Verified survey and baseline facts

### 5.1 Source, PSP and Vita baseline (2026-12-26)

- **Repo:** `raylib-psp` `master` HEAD `d56ebcdbc` (committed `main.c` 4892 lines, sha256
  `853a9122…`). The reviewed working tree carries an uncommitted owner WIP hero-sprite edit:
  `main.c` 4980 lines, sha256 `dbb636cb…`; all anchors in §6.4 are from that tree. Also
  `audio_data.h` 759,357 B (embedded `audio_spring_wav`, `audio_coin_wav`,
  `audio_creepy_cavern_xm`); `psp_counters.c/.h` (PSP `--wrap` counters);
  `vita/` (compat/light2d/counters shims, OGG, CMake, `sce_sys`).
- **PSP build:** `Makefile` + `../../Makefile.inc`, `NATIVE=1`, PSPSDK; default 600-frame
  capture, `CAVE_TEST`, `TITLE_TEST`; PSP-1000 222 MHz budgets `work 5.05 ms / 16.68 ms frame`,
  Street `3.01 ms`; `CAVE_TEST` expected `CAVE complete level=1 … score=450`, `STATS fps≈59.9x`,
  `DONE frames 600`.
- **Vita build:** `vita/CMakeLists.txt` + v2d 2.2.0; 960×544 exact 2×; OGG music; save
  `ux0:data/VJCV00001/intothecaves.sav`; closed sprint-001 results (CAVE_TEST 16.656 ms / 60.04
  fps, 18,000-frame soak 59.60 fps, 0 audio errors). T10 PSP hardware parity log remains blocked.
- **Sound-off commit (`d56ebcdbc`):** `musicEnabled = sfxEnabled = 0`; SFX plays gated on
  `sfxEnabled`; `applyAudioSettings()` calls `PlayMusicStream`/`StopMusicStream`;
  `UpdateMusicStream` gated on `musicEnabled`. `TITLE_TEST` toggles SOUND FX at frame 40 →
  expected `music=0 sfx=1` from frame 40 on; final state `4` (GS_PLAY) at frame 130.
- **Shared-source guard state:** on the 4980-line working tree `main.c` has `CAVE_VITA` guards
  at lines 144, 159, 2789, 2826, 3169, 3986, 3997, 4235, 4760, 4769, 4815, 4833, 4855, 4873,
  4891, 4902, 4938, 4962, 4969; `psp_counters.h` guards `<GL/gl.h>` with `PLATFORM_PSP` (no
  change needed).
- **Main loop contract today:** fixed `dt = 1/60`; `FRAMES <= 0` interactive; PSP parks in
  `while (1) { scePowerTick; sceKernelDelayThread(500000); }`; Vita adds
  `WindowShouldClose()` and `CloseWindow()`/`return 0`; draw blocks wrap screen-space draws in
  `vita_screen_camera()` (zoom 2); `makeCaveCam` Vita branch `offset=(480,272), zoom=ZOOM*2`.

### 5.2 PlayOS SDK surface and API parity

- **Layout (layered SDK):** `toolchain/` (musl cross), `include/playos/` (public API),
  `lib/` + `pkgconfig/playos.pc` (0.7.0, `-lplayos -lcurl`), `desktop/install/` (host shim),
  `frameworks/raylib/{include,lib,desktop,pkgconfig}` (6.0.0; `raylib-playos.pc` ES3,
  `raylib-playos-gl43.pc`), `scripts/{build-device,build-desktop,build-emulator,validate-manifest}.sh`,
  `bin/playos` (unified CLI), `py/playos_cli/`.
- **Build profiles:** `device` = musl cross + `PLATFORM_PLAYOS` + libplayos; `desktop` = host
  gcc + desktop raylib framework + host libplayos shim; `emulator` = device build run in QEMU.
- **Manifest (v1):** required fields `id`, `name`, `version`, `executable`, `api_version`,
  `architecture`; optional `graphics`, `controllers`, `network`, `description`, `icon`;
  validation via `playos validate .` / `validate-manifest.py`. Source mode does not require
  id == directory name; installed dir is `id`.
- **Runtime API used:** `playos_lifecycle_poll`, `playos_storage_get_saves_path`,
  `playos_storage_atomic_write`, `playos_log_*` (optional; `TraceLog` is captured via stdout),
  `playos_system_*` (startup log), `playos_input_*` indirectly through raylib gamepad 0.
- **Raylib 6.0 parity:** see §0.1; `SUPPORT_FILEFORMAT_XM=1`, `jar_xm_*` exported by
  `libraylib.so.600`; `SUPPORT_MODULE_RAUDIO=1` (miniaudio/ALSA). `LoadMusicStreamFromMemory`
  supports `.xm`; `LoadWaveFromMemory` supports `.wav` (16-bit spring + 8-bit coin).
- **Desktop shim behaviour:** lifecycle calls no-op; saves under `$XDG_DATA_HOME/playos`;
  keyboard-as-controller (WASD/arrows/Z/X/C/V/Enter/Backspace) plus host gamepad; host raylib
  GL 3.3 core.

### 5.3 PlayOS raylib backend facts that shape the port

| Fact | Source (vendored raylib in `playos-shell/external/raylib/src`) | Consequence for this sprint |
|---|---|---|
| Fullscreen `xdg_toplevel`; size from first configure, updated on later configure | `platforms/rcore_playos.c:1093-1120`, `platform_set_render_size` | `InitWindow(480,272)` still yields 1920×1080 on Ally; compute scale/letterbox per frame so reconfigure/HDMI changes work |
| `eglSwapInterval(0)` (`:1252`); `EndDrawing` `SwapScreenBuffer` + `WaitTime` pacing (`SetTargetFPS`) + `PollInputEvents` (`:935`) | `rcore.c:905-946`, `rcore_playos.c:1252` | Use `SetTargetFPS(60)` for 60 Hz pacing; read input after the previous frame's poll; backend pacing hook `platform_playos_set_frame_pacing` (`rcore_playos.c:680`) is shell-only |
| Gamepad from `playos_input_get_controller_state`: `SOUTH`→`RIGHT_FACE_DOWN`, `WEST`→`RIGHT_FACE_LEFT`, `EAST`→`RIGHT_FACE_RIGHT`, `START`→`MIDDLE_RIGHT`, `SELECT`→`MIDDLE_LEFT`, D-pad, left stick; keyboard/mouse ignored | `rcore_playos.c:803-886` | `readInput()` works unchanged (`X`/South jump, Square/West shoot, Circle/East back, Start/Select next) |
| `BeginTextureMode` / `EndTextureMode` single-level; `EndTextureMode` restores window viewport/FBO; no FBO stack | `rcore.c:1026-1077` | No scene canvas RT while lightmap RT is used → camera-scaling approach, not canvas |
| `BeginMode2D`/`EndMode2D` load identity + camera matrix (no push/pop) | `rcore.c:950-968` | Light2D shim can re-apply the screen camera with `BeginMode2D()` after `EndTextureMode()` |
| `BLEND_ADDITIVE = (SRC_ALPHA, ONE)`, `BLEND_MULTIPLIED = (DST_COLOR, ONE_MINUS_SRC_ALPHA)` | `rlgl.h:2158-2159` | Falloff texture (white RGB, alpha `(1-d)^2`) works additive; multiply needs opaque RT (ambient alpha 255) |
| `GetFrameTime()` = previous frame time including `WaitTime` | `rcore.c:1655` | `STAT`/`SPLIT` read ~16.67 ms; `SPLIT swap=0` and `work=frameAvg` (accepted PlayOS difference) |
| `TraceLog` → stdout; init redirects stdout+stderr to `/data/log/game-<id>-stderr.log` | `rcore.c:1886`, `playos-init/src/supervisor.c:76-77,3005` | Existing `TraceLog` evidence lines are captured on device; no logging rewrite needed |
| Keyboard/mouse ignored; `SetExitKey` only affects desktop/GLFW | `rcore_playos.c:1-30,933` | Desktop: `SetExitKey(KEY_NULL)` (optional); device exits via lifecycle `TERMINATE` |
| Render target texture is bottom-up | `rtextures.c:4251`, sample present code uses `-height` | Lightmap composite must draw the RT with a negative-height source rect; verify by screenshot |
| Default font is loaded in `InitWindow` | `rcore.c:718` | `hudInit()`'s `GetFontDefault()` has a valid texture on PlayOS; the text-cache shim renders with the built-in bitmap font under the screen camera |
| Backgrounded game: keep `EndDrawing()` (Wayland pump); init `SIGSTOP` fallback after 500 ms | `playos-raylib` skill §3; `invaders/src/main.c` | Background path must draw/swap, skip sim/audio, not advance `frame` |
| Session/audio ADR-0007: one PCM owner; pause/mute when backgrounded | `playos-raylib` skill §7; `invaders/src/main.c` | Lifecycle handlers pause/mute audio; resume on foreground without changing OPTIONS prefs |

### 5.4 ROG Ally / PlayOS runtime facts

- **Device:** ASUS ROG Ally (2023) RC71L, AMD Ryzen Z1 Extreme, AMDGPU (Radeon 780M), 1920×1080
  panel; PlayOS device profile `rog-ally`; controller mapped through `libplayos` (xpad/ASUS HID;
  reserved `SYSTEM`/`QUICK_MENU`/`POWER` stripped from games).
- **Image:** dev image `0.3.49` (slot b), kernel 7.4.0, Mesa 26.3.2, wlroots 0.20.2, libplayos
  0.7.0 (`PLAYOS_API_VERSION 1`), raylib 6.0 ES3/GL43 libraries present (S54–S58, S84), `GFX`
  probe green; dev image carries `playos-devd` (dev only; production does not).
- **Sandbox:** game runs uid 1001 `playos-game`, `NoNewPrivs`, Landlock default-deny allowlist
  (game dir read-only, profile saves/cache writable, `/dev/snd`, `/dev/input`, `/dev/dri`,
  `/dev/shm`, `/sys`, ALSA config), seccomp deny-list, no network. This game needs no extra
  paths (all art is generated; only `assets/icon.png` is read by the shell, not the game).
- **Save path:** `playos_storage_get_saves_path()` =
  `/data/profiles/<profile>/saves/com.playos.sample-jungle-cave/`; profile-scoped; persisted
  across restarts and slot updates; other profiles denied by Landlock.
- **Logs:** `/data/log/game-com.playos.sample-jungle-cave-stderr.log` (both streams) via
  init's redirect; `playos logs <id> --profile device --host $ALLY` (S94 devd) or
  `playos-dev logs game:<id>`.
- **Display:** compositor output 1920×1080 (4K/720p possible on hotplug); no letterbox policy in
  the shell, the game fills the surface itself.
- **Launch path:** shell library scans `/data/games/<id>/manifest.json` (+
  `assets/icon.png` for the grid icon, hardcoded in `playos-shell/src/screen_library.c:181-184,
  254-256`); `playos-init` validates manifest, spawns with `PLAYOS_LIFECYCLE_FD`, sets env, cwd =
  game dir; `WindowShouldClose()` never fed; lifecycle `TERMINATE` only via shell Quit/overlay.

### 5.5 Scaling math (480×272 → fullscreen)

The logical frame is 480×272 (30:17 ≈ 16:9). PlayOS uses a **full-bleed** mapping on near-16:9
surfaces and falls back to a centred **letterbox** on other aspect ratios:

```
sx = W/480, sy = H/272, fit = min(sx, sy), fill = max(sx, sy)
fill if (480 - W/fill <= 3) and (272 - H/fill <= 3) else fit   # crop <= ~3 logical px per axis
lx = (W - 480*scale)/2, ly = (H - 272*scale)/2
```

| Output | mode | scale | dst | bars / crop |
|---|---|---|---|---|
| 1920×1080 (Ally) | fill | 4.0 (integer) | 1920 × 1088 | 1 logical px cropped top + bottom, no bars |
| 1280×720 | fill | 2.666667 | 1280 × 725.33 | 1 logical px cropped top + bottom, no bars |
| 3840×2160 | fill | 8.0 (integer) | 3840 × 2176 | 1 logical px cropped top + bottom, no bars |
| 2560×1080 (21:9) | fit | 3.970588 | 1905.88 × 1080 | 7.06 px left/right (letterbox) |
| 1024×768 (4:3) | fit | 2.133333 | 1024 × 580.27 | 93.87 px top/bottom (letterbox) |

- Why full-bleed: with letterbox on 16:9, the ~7 px side margins showed the parallax layers'
  adjacent pixel-art texel (the layers are stretched 2×: 256 texels over 512 logical px), so a
  thin vertical strip at each edge differed from the neighbouring scene column — reported on the
  Ally as bright vertical lines blending with the parallax. Filling with exact 4× integer scale
  removes the margins and gives uniform 4×4 art pixels.
- **Screen camera** (all screen-space draws: backdrop, title/credits, HUD, lightmap composite,
  glow): `{ offset = (lx, ly), target = (0,0), zoom = scale }` → logical (0,0)..(480,272) maps
  to the visible rectangle (cropped 1 logical px top/bottom at 16:9).
- **World camera** (`makeCaveCam`): `{ offset = (lx + 240*scale, ly + 136*scale), target =
  (camTX, camTY), zoom = ZOOM * scale }` → exact logical projection scaled by `scale`.
- `buildFrameLights` stays in logical screen coords (`(lx-camTX)*ZOOM + 240`, etc.), unaffected;
  the 240×136 lightmap is composited over `cave_playos_screen_bounds()` (`y0..y1` = 1..271 on
  16:9) with the source rect starting at logical row `y1` (`(272 - y1)*th/272`, negative height).
- Full-bleed on 16:9 changes the visible logical range to `x 0..480, y 1..271`; the backdrop,
  world tiles, title ceiling/floor and HUD all stay inside it (HUD panel starts at y=6). Cropping
  1 logical px top/bottom changes no gameplay/simulation math. Desktop testing can set
  `CAVE_WINDOW=1920x1080` (e.g. under Xvfb) to reproduce the device surface; the PlayOS backend
  ignores the requested window size and uses the fullscreen compositor surface.

### 5.6 Lightmap feasibility

- The game already uses `platforms/rlpsp_light2d.h`: `rlpspLoadLight2DTarget(downscale)` →
  `PspLight2DTarget` (render target + 64×64 falloff + size + ready flag);
  `rlpspBeginLight2D(target, ambient)` → bind RT, clear ambient, additive;
  `rlpspDrawLight2D(target, lights, count)` → additive falloff quads scaled by downscale;
  `rlpspEndLight2D(target)` → unbind, multiply RT over the screen; `rlpspUnloadLight2DTarget`.
- PlayOS implementation: `LoadRenderTexture(240,136)`, 64×64 falloff texture (white RGB, alpha
  `(1-d)^2`, bilinear, clamp), `BLEND_ADDITIVE`/`BLEND_MULTIPLIED` (see §5.3), re-apply
  `cave_playos_screen_camera()` after `EndTextureMode()`, draw the RT with `{0,0,w,-h}` source rect
  (vertical flip), log `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; additive-only
  fallback if the RT is invalid (same as Vita shim). The title screen interleaves light passes
  inside `drawTitleScreen()` (`rlpspBegin/EndLight2D` at lines 4335-4337, 4436-4438) and must
  keep the screen camera active for the subsequent glow/HUD/menu draws.
- PlayOS `BLEND_MULTIPLIED` requires RT alpha = 1: `ClearBackground(ambient)` with ambient alpha
  255 keeps it opaque; additive writes alpha with `GL_ONE` (clamped). Verify by pixel probe
  (lamp pool vs dark, title torch glow vs dark) — threshold failure means fix blend/alpha.

### 5.7 Audio feasibility

- **SFX:** `audio_spring_wav` (16-bit mono 22.05 kHz), `audio_coin_wav` (8-bit mono) through
  `LoadWaveFromMemory(".wav", …)` + `LoadSoundFromWave` (miniaudio/dr_wav) — same code path as
  Vita's v2d; volumes identical.
- **Music:** `audio_creepy_cavern_xm` (8-channel XM, 180,963 B) via
  `LoadMusicStreamFromMemory(".xm", …)`. PlayOS raylib 6.0 sets `SUPPORT_FILEFORMAT_XM 1`
  (`config.h:347-348`) and the exported `libraylib.so.600` contains `jar_xm_*` symbols; XM
  streaming uses raylib's `jar_xm` module path (not miniaudio's MOD parser), so the PSP
  "8-channel XM" asset should load as-is. **Fallback if measured broken on device:** switch the
  PlayOS branch to the existing `vita/audio/creepy_cavern_crawl.ogg` (same 45.05 s track,
  `LoadMusicStreamFromMemory(".ogg", …)` via embedded blob or an `assets/` file); record the
  measured failure first.
- **Options/lifecycle:** sound off by default; OPTIONS music/SFX toggles call
  `applyAudioSettings()`; lifecycle `BACKGROUND`/`SUSPEND` must mute SFX and pause/stop music
  without changing `musicEnabled`/`sfxEnabled`; `FOREGROUND`/`RESUME` restores playback only if
  the user pref is on; `audioClose()` on exit (`TERMINATE`/test end). `IsAudioDeviceReady()`
  must be true on device; if ALSA is busy, record the owner conflict (ADR-0007).

### 5.8 Staging, manifest, icon, logs, saves

- `playos deploy . --host $ALLY --build-dir build-playos-device` (S94 devd) stages a payload
  from the device build (without `--build-dir` the CLI uses `build-device`):
  `manifest.json`, `bin/game`, `assets/`, `resources/` (`run.py:29-53`), packs a deterministic
  uncompressed ustar, uploads kind `game_tar`, devd `games_deploy` validates
  manifest/id/executable/arch/API, swaps `<id>.new`/`<id>.old` atomically, sets `0755`, never
  touches saves/cache. `playos run . --profile device` builds (unless `--no-build`), deploys,
  launches and tails `game:<id>` logs for `--timeout`.
- **Library icon:** the shell loads `<game>/assets/icon.png` specifically
  (`playos-shell/src/screen_library.c:181-184,254-256`); the manifest `icon` field is optional
  but points at `assets/icon.png`. Create `assets/icon.png` (the only added subfolder) by
  copying the existing `vita/sce_sys/icon0.png` (128×128) — or a 256×256 render — so the game
  shows in the shell library; without it the shell falls back to its procedural icon.
- **Build dirs:** repo `.gitignore` ignores `build/` and `build-*/` (lines 123-124), covering
  `build-playos-device`, `build-playos-desktop`, `build-playos-capture`, etc.
- **Log capture:** both `TraceLog` (stdout) and stderr land in
  `/data/log/game-com.playos.sample-jungle-cave-stderr.log` (verified §0.1).
- **Screenshots on device:** `playos-dev shot --out <png>` (devd `screenshot` op) signals the
  shell (`SIGUSR1`); `shell_take_screenshot()` uses the compositor's `wlr-screencopy` manager
  and lands in the active profile's `screenshots/` dir, so the PNG contains a foreground game
  (`playos-shell/src/main.c:583-585`, devd `playos-refdistro/src/playos-devd/main.c:2556-2590`).
  Raylib's `TakeScreenshot(fileName)` prefixes `CORE.Storage.basePath` (the game cwd, read-only
  under Landlock; `playos-shell/external/raylib/src/rcore.c:1852`) — use `ExportImage` with an
  absolute cache path if a game-side capture is ever needed; do not call `TakeScreenshot()` on
  device for evidence.

### 5.9 Device deploy path on 0.3.49 (old devd)

- STATUS row 94: `playos deploy --no-build --host 192.168.0.115` against 0.3.49 returned
  `not_a_dev_device` because that devd predates `games_deploy`/`game_tar` (S94); the CLI checks
  capabilities before staging.
- **Option A (preferred, proper):** install a dev image rebuilt from the current workspace
  (`make ally-build` + update bundle/OTA or USB per the `playos-build-release` / `ally-images`
  skills) — then `playos deploy/run/logs` work end to end. A full image install/flash requires
  owner authorization; record image version.
- **Option B (no OS change, works today):** manual ustar staging into
  `/data/games/com.playos.sample-jungle-cave` (commands in §0), `chmod -R a+rX`, then
  `playos-dev games launch com.playos.sample-jungle-cave`, `playos-dev logs game:<id>` and
  `playos-dev shot` / `perf` / `status`; terminate with `playos-dev games terminate <id>` (or
  shell Quit). This is the fallback documented in the `playos-raylib` / `rogallydeveloper`
  skills for dev images without `games_deploy`. Verified on the pre-S94 devd protocol surface
  (`playos-refdistro/src/playos-devd/main.c`): `games`/`games_launch`/`games_terminate`,
  `input`, `screenshot` (SIGUSR1 → shell wlr-screencopy), `logs`, `perf`, `status` exist;
  only the S94 `games_deploy`/`game_tar` upload path is missing on `0.3.49`.
- The sprint accepts Option B evidence if the dev image is not rebuilt, and marks the S94 CLI
  path as verified only when Option A is available. Record which path produced each device row.

## 6. Layout and pinned decisions

### 6.1 Files (same directory, no new source base/folder)

| Path (relative to the sample dir) | Role | Added/Changed |
|---|---|---|
| `main.c` | shared game; add `CAVE_PLAYOS` guarded branches (guard table §6.4) | changed |
| `CMakeLists.txt` | PlayOS SDK CMake project at the sample root (compiles `main.c` + PlayOS shims; never used by PSP/Vita) | added |
| `manifest.json` | PlayOS game manifest (`com.playos.sample-jungle-cave`, `bin/game`) | added |
| `playos_compat.h/.c` | PSP→PlayOS shims (`PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR`, `PSP_TEXTURE_*`, `PSP_SetTextureFormat`, `PSP_SetVsync`, `PSP_TextCacheCreate/Replay`), dynamic `cave_playos_screen_camera()`/`cave_playos_world_camera()`/`cave_playos_screen_bounds()`, `cave_playos_save_path()`, lifecycle state + `SIGTERM` | added |
| `rlpsp_light2d_playos.c` | PlayOS implementation of `platforms/rlpsp_light2d.h` (240×136 RT, falloff, additive, multiply, flip, screen camera) | added |
| `psp_counters_playos.c` | `PspCountersReset/Dump/SwapSeconds/SwapCalls` + `pspCounters` for PlayOS (stubs + `COUNT` log) | added |
| `assets/icon.png` | library icon payload (copy of `vita/sce_sys/icon0.png`, 128×128; 256×256 optional) — the only added subfolder | added |
| `vita/include/platforms/rlpsp_light2d.h` | shared API shadow header reused via CMake include path (no new header folder) | reused |
| `../../../profile/psp_selfreport.h` | `PSP_PROFILE_SELF_REPORT` no-op (`PSP_PROFILE_SELF` undefined) via include path | reused |
| `docs/sprint-002-rog-ally-playos.md` | this sprint | added |
| `docs/index.md`, `docs/memory-map.md`, `mkdocs.yml` | three-target contract, anchors, reading order, nav (T14) | changed |
| `Makefile`, `psp_counters.c`, `psp_counters.h`, `audio_data.h`, `vita/` | unchanged PSP/Vita inputs | untouched |
| `build-playos-*` | generated build trees / payloads (ignored via `build-*/`) | generated |

No new folder other than `assets/` (one PNG payload file) and `docs/` (existing). No changes to
the repository root files, `vita/`, or the PSP `Makefile`.

### 6.2 Build commands and CMake contract

The sample-root `CMakeLists.txt` follows `playos-tools/templates/raylib-game/CMakeLists.txt`
with these additions:

- `project(psp_2d_jungle_cave C)`; C99, no extensions; `PLAYOS_PROFILE` (`device`/`desktop`)
  and `PLAYOS_RAYLIB_VARIANT` (`es3`/`gl43`, default `es3`) cache variables, same validation and
  raylib selection as the template (device: `pkg_check_modules(raylib-playos[-gl43])`;
  desktop: `${PLAYOS_SDK}/frameworks/raylib/desktop` via `RAYLIB_DIR`).
- `libplayos` discovery identical to the template (`PLAYOS_PLATFORM_API_DIR`, default
  `$ENV{PLAYOS_SDK}`).
- `add_executable(game main.c playos_compat.c rlpsp_light2d_playos.c psp_counters_playos.c)`.
- Include dirs: `${PLAYOS_INCLUDE_DIR}`, `${CMAKE_CURRENT_SOURCE_DIR}`,
  `${CMAKE_CURRENT_SOURCE_DIR}/vita/include` (for `platforms/rlpsp_light2d.h`),
  `${CMAKE_CURRENT_SOURCE_DIR}/../../../profile` (for `psp_selfreport.h`).
- Target definitions: `CAVE_PLAYOS=1`, `FRAMES=${CAVE_FRAMES}`, `VSYNC=${CAVE_VSYNC}`,
  `CAVE_LIGHTS=${CAVE_LIGHTS}`, `CAVE_LIGHT_DOWNSCALE=${CAVE_LIGHT_DOWNSCALE}`, plus
  conditionals `CAVE_TEST`, `TITLE_TEST`, `CAVE_FIXED_SEED=<value>`. Normalise boolean options
  (`CAVE_LIGHTS`, `CAVE_VSYNC`, `CAVE_TEST`, `TITLE_TEST`) to numeric `1`/`0` before passing them
  as compile definitions (`#if CAVE_LIGHTS` in `main.c` expects a number, not `OFF`).
- Options: `PLAYOS_PROFILE` (device/desktop), `PLAYOS_RAYLIB_VARIANT` (es3/gl43),
  `CAVE_FRAMES` (default `0`), `CAVE_VSYNC` (default `1`), `CAVE_LIGHTS` (default `1`),
  `CAVE_LIGHT_DOWNSCALE` (default `2`), `CAVE_TEST` (OFF), `TITLE_TEST` (OFF),
  `CAVE_FIXED_SEED` (empty).
- `target_compile_options(game PRIVATE -Wall -Wextra)`; link
  `${PLAYOS_LIB} ${RAYLIB_LINK} m`; output `${CMAKE_BINARY_DIR}/bin/game`.

| Option | Default | Meaning |
|---|---|---|
| `PLAYOS_PROFILE` | `device` | set by `build-device.sh`/`build-desktop.sh`; selects toolchain, libplayos and raylib backend |
| `PLAYOS_RAYLIB_VARIANT` | `es3` | `es3` (primary, `raylib-playos.pc`) or `gl43` (`raylib-playos-gl43.pc`) |
| `CAVE_FRAMES` | `0` | `-DFRAMES=`; interactive when ≤ 0; capture/soak/test when > 0 |
| `CAVE_VSYNC` | `1` | `-DVSYNC=`; device uses `platform_playos_set_frame_pacing(VSYNC, 60)` + `SetTargetFPS(0)`; desktop `SetTargetFPS(VSYNC ? 60 : 0)` |
| `CAVE_LIGHTS` / `CAVE_LIGHT_DOWNSCALE` | `1` / `2` | light pass on/off + 240×136 RT (3 = 160×91 control) |
| `CAVE_TEST` | OFF | scripted 600-frame gameplay (`GS_PLAY` at boot, saves off) |
| `TITLE_TEST` | OFF | scripted menu flow (saves stay on) |
| `CAVE_FIXED_SEED` | empty | fixed boot seed (`0x5EED1234u`) for cross-device log diffs |

Build commands are in §0; `playos build . --profile device` (or `build-device.sh . build-playos-device`)
produces `build-playos-device/bin/game` (musl). `playos validate .` must pass.

### 6.3 Compat shim layer

`playos_compat.h` (included from `main.c` under `CAVE_PLAYOS`, before the module macros; it
includes `"raylib.h"`/`<playos/playos.h>` so the compat unit and `main.c` see the PlayOS API):

```c
#define PSP_TEXTURE_5650 0
#define PSP_TEXTURE_5551 1
#define PSP_TEXTURE_4444 2
#define PSP_TEXTURE_8888 3
#define PSP_TEXTURE_AUTO 4

#define PSP_MODULE_INFO(name, attr, major, minor) extern int cave_playos_psp_module_info_dummy
#define PSP_MAIN_THREAD_ATTR(attr) extern int cave_playos_psp_main_thread_attr_dummy

void PSP_SetTextureFormat(int format);                    /* no-op */
void PSP_SetVsync(int enable);                            /* no-op (pacing in main) */
int  PSP_TextCacheCreate(Font font, const char *text, Vector2 position,
                         float fontSize, float spacing, Color tint);  /* 8-slot table */
int  PSP_TextCacheReplay(int id);                         /* DrawTextEx */
void cave_playos_save_path(char *buf, int size);               /* saves_path()/intothecaves.sav */

Camera2D cave_playos_screen_camera(void);                      /* offset=(lx,ly), zoom=scale */
Camera2D cave_playos_world_camera(Vector2 target, float zoom); /* center + offset, zoom*scale */
void cave_playos_screen_bounds(float *x0, float *y0, float *x1, float *y1); /* visible logical rect */
float cave_playos_video_scale(void);
float cave_playos_video_x(void), cave_playos_video_y(void);

void cave_playos_log_startup(void);                         /* CAVE playos api=… os=… device=… window=… */
void cave_playos_set_pacing(int vsync);                    /* device: backend pacing 60 Hz + SetTargetFPS(0); desktop: SetTargetFPS */
int  cave_playos_quit_requested(void);                     /* SIGTERM/SIGINT flag */
void cave_playos_install_signals(void);                    /* SIGTERM/SIGINT -> quit */
```

Compat functions use a `cave_playos_` prefix so they never collide with libplayos's
`playos_*` API symbols.

- `playos_compat.c`: screen/world camera math (§5.5); `cave_playos_save_path()` via
  `playos_storage_get_saves_path()` (snprintf `"%s/intothecaves.sav"`; if NULL/empty return an
  empty string + warning, and the load/save branches skip file I/O when `path[0] == '\0'`);
  `PSP_TextCacheCreate/Replay` same 8-slot static table as
  `vita/vita_compat.c` (calls `DrawTextEx` — works under the screen camera);
  `cave_playos_log_startup()` logs `CAVE playos api=%u os=%s device=%s window=%dx%d` from
  `playos_system_api_version()`, `playos_system_os_version()`,
  `playos_system_device_model()` and `GetScreenWidth()/GetScreenHeight()`;
  `cave_playos_install_signals()` installs a `SIGTERM`/`SIGINT` handler that sets a
  `volatile sig_atomic_t` quit flag (lifecycle `TERMINATE` is primary), read via
  `cave_playos_quit_requested()`.
- **Lifecycle handling lives in `main.c`** under `#if defined(CAVE_PLAYOS)` because it needs
  the file-static audio/save state: a static `playos_handle_lifecycle()` drains
  `playos_lifecycle_poll(&ev)`, logs `CAVE lifecycle event=…` (FOREGROUND/BACKGROUND/SUSPEND/
  RESUME/TERMINATE), calls `saveHighScore()` on `SUSPEND` (compiled out in `CAVE_TEST`), pauses/
  mutes audio on `BACKGROUND`/`SUSPEND`, resumes on `FOREGROUND`/`RESUME`, and sets the quit
  flag on `TERMINATE`; a static `playos_audio_set_active(int)` wraps `SetMasterVolume(1/0)` +
  `PauseMusicStream(bgm)`/`ResumeMusicStream(bgm)` (only if `musicOk`/`musicEnabled`) without
  touching the OPTIONS flags. This keeps all cross-module state in one translation unit.
- `rlpsp_light2d_playos.c`: implements `platforms/rlpsp_light2d.h` exactly as §5.6; includes
  `"platforms/rlpsp_light2d.h"` (resolved from `vita/include`) and `"playos_compat.h"`;
  allocates the falloff via `GenImageColor`/`LoadTextureFromImage`; logs the same
  `LIGHT2D target %dx%d downscale=%d ready=%d fallback=%d` line; tracks active target; guards
  NULL; additive-only fallback if RT/falloff invalid; unload frees RT and texture.
- `psp_counters_playos.c`: `PspCounters pspCounters = {0};`, `PspCountersReset()` memsets;
  `PspCountersSwapSeconds()/SwapCalls()` return 0; `PspCountersDump(tag, frames)` logs
  `COUNT <tag> frames=<n> playos=1` (raylib has no public draw-counter API; `STATS`/`STAT`/
  `SPLIT` lines stay shared).
- Main.c-only PlayOS audio pause/resume helper (needs file-static `musicOk`, `bgm`,
  `musicEnabled`, `sfxEnabled`): on background `SetMasterVolume(0.0f)` / `PauseMusicStream(bgm)`
  if playing; on foreground `SetMasterVolume(1.0f)` and `ResumeMusicStream(bgm)` only if
  `musicEnabled`; does not mutate the OPTIONS flags. `UpdateMusicStream` skipped while
  backgrounded.

### 6.4 Guarded `main.c` changes inventory (pre-implementation anchors, 4980-line tree, 2026-12-26)

These are the planning anchors from the reviewed pre-implementation WIP tree. The implemented
tree is 5478 lines and the final guard map/anchors are in `docs/memory-map.md` §4.10 (re-grep
before editing).

Every shared-file PlayOS branch is `#if defined(CAVE_PLAYOS)` or `#elif defined(CAVE_PLAYOS)`;
PSP-only code gets `#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)`.

| Concern | `main.c` anchor | PSP / Vita today | PlayOS branch |
|---|---|---|---|
| Build note (comment) | 87–104 (Vita block 97–104) | PSP `make` / Vita `cmake` notes | add PlayOS SDK build note after the Vita block (`playos build`, 480×272→fullscreen full-bleed scaling note) |
| PSP-only headers | 143–146 (`#if !defined(CAVE_VITA)` 144) | `<pspkernel.h>`, `<psppower.h>` | add `&& !defined(CAVE_PLAYOS)` |
| Vita-only headers | 159–162 (`#if defined(CAVE_VITA)` 159) | `"vita_compat.h"`, `"audio_data_vita.h"` | `#elif defined(CAVE_PLAYOS)` → `#include "playos_compat.h"` (before module macros at 164–165) |
| Module macros | 164–165 | PSP macros / Vita empty `extern` | empty `extern` declarations from `playos_compat.h` |
| Save load | 2786–2822 (`CAVE_VITA` 2789) | PSP path pair / Vita `vita_save_path()` | `#elif defined(CAVE_PLAYOS)` → `cave_playos_save_path()`, `fopen`, same 2-int validation, `CAVE highscore loaded score=%d cave=%d path=%s` |
| Save store | 2823–2851 (`CAVE_VITA` 2826) | same paths, 2 ints | `#elif defined(CAVE_PLAYOS)` → `cave_playos_save_path()`, `playos_storage_atomic_write(path, v, sizeof(v))`, `CAVE highscore saved score=%d cave=%d path=%s` |
| `applyAudioSettings` | 2774–2785 | toggles volume/Play/Stop by prefs | shared; PlayOS lifecycle pause/resume keeps prefs (separate helper) |
| Camera `makeCaveCam` | 3165–3178 (`CAVE_VITA` 3169) | PSP `(240,136)`, zoom `ZOOM`; Vita `(480,272)`, zoom `ZOOM*2` | `#elif defined(CAVE_PLAYOS)`: `return cave_playos_world_camera((Vector2){camTX,camTY}, ZOOM);` |
| Texture format | 3415/3437, 4208/4210 (`PSP_SetTextureFormat`) | PSP 5551/8888 switch | no `main.c` change; `playos_compat` no-op |
| Static HUD text cache | 4022–4028 create; 4035–4038 replay | PSP cached labels / Vita table | no `main.c` change; `playos_compat` table + `DrawTextEx` |
| Audio init / music | 3960–4005 (`CAVE_VITA` 3986/3997) | PSP XM / Vita OGG | keep the non-Vita XM path; `#elif defined(CAVE_PLAYOS)` `cave_playos_log_startup()` after the init block; log stays `CAVE audio … xmBytes=%d` |
| Title quit | 4219–4341 (`CAVE_VITA` 4235) | Vita Circle/Select on title → `v2d_request_close()` | no bind; PlayOS exits on lifecycle `TERMINATE`/shell Quit; `back` stays sub-screen-only |
| `main()` init | 4756–4814 (`CAVE_VITA` 4760; `PSP_CLOCK_MHZ` 4765; `PSP_SetVsync` 4768; `!CAVE_VITA` 4769; `SetTargetFPS(0)` 4770; light load 4774) | PSP `SetTargetFPS(0)`; Vita `SetExitKey(KEY_NULL)` + deadzone 0 + log | `#elif defined(CAVE_PLAYOS)` after `InitWindow`: `SetExitKey(KEY_NULL)` (desktop), `SetTargetFPS(VSYNC ? 60 : 0)`, `cave_playos_install_signals()`, `cave_playos_log_startup()`; extend 4769 to `&& !defined(CAVE_PLAYOS)` so `SetTargetFPS(0)` is not applied |
| Lifecycle poll + background frame | new static helpers before `main()` (~4750) + top of loop ~4821 | none | `#if defined(CAVE_PLAYOS)` static `playos_handle_lifecycle()`/`playos_audio_set_active()` in `main.c` (§6.3): poll `playos_lifecycle_poll`, log `CAVE lifecycle event=…`, SUSPEND saves + pauses, BACKGROUND pauses, FOREGROUND/RESUME resumes, TERMINATE sets quit; if quit → break; if backgrounded → `BeginDrawing(); ClearBackground(...); EndDrawing(); WaitTime(0.05f); frame--; continue;` (freezes sim/`t`, pumps Wayland, audio paused) |
| Loop condition | 4815–4819 (`CAVE_VITA` 4815/4816) | `(FRAMES<=0\|\|frame<FRAMES)`; Vita adds `!WindowShouldClose()` | `#elif defined(CAVE_PLAYOS)`: `(FRAMES<=0\|\|frame<FRAMES) && !cave_playos_quit_requested() && !playos_quit_flag && !WindowShouldClose()` (signal flag via compat, TERMINATE via local flag) |
| Input poll | 4833–4836 (`CAVE_VITA` 4833; `PollInputEvents` 4835) | Vita `PollInputEvents()` before `readInput()` | none (PlayOS raylib polls inside `EndDrawing()`; no mid-frame poll) |
| Draw blocks | 4855 (CAVE_TEST), 4873 (gameplay), 4891 (title/credits) | plain / Vita screen-camera wrapping | `#elif defined(CAVE_PLAYOS)` identical wrapping with `cave_playos_screen_camera()` around `drawBackdrop`, `drawLighting`+`drawHud`, `drawTitleScreen`; `drawWorld(t)` uses `makeCaveCam` |
| Screenshot hook | 4902–4933 (`CAVE_VITA_SHOTS`) | Vita `v2d_screenshot()` pinned frames | Vita-only; PlayOS evidence via `playos-dev shot`/`stream` (shell wlr-screencopy, captures a running game) or desktop capture; raylib `TakeScreenshot()` prefixes the read-only cwd — do not use it on device |
| Power tick | 4938–4940 (`!CAVE_VITA`) | `scePowerTick` every 60 f | add `&& !defined(CAVE_PLAYOS)` |
| Atlas unload | 4962–4964 (`CAVE_VITA`) | Vita unloads atlas for live=0 | `#if defined(CAVE_VITA) \|\| defined(CAVE_PLAYOS)` |
| Shutdown | 4969–4978 (`CAVE_VITA` 4969) | Vita `CloseWindow(); return 0;`; PSP park loop | `#if defined(CAVE_VITA) \|\| defined(CAVE_PLAYOS)`: unloads/save/`audioClose`/`DONE`, `TraceLog` `CAVE shutdown complete`, `CloseWindow(); return 0;`; park loop PSP-only |
| On-screen hints/credits | 4065, 4433, 4626, 4642, 4665 | PSP/Vita labels (`X`/`CIRCLE`, `RAYLIB-PSP`) | `#if defined(CAVE_PLAYOS)` labels (`A` select, `X` shoot, `B` back, `START` next; `"BUILT ON RAYLIB 6.0 - PLAYOS SDK"`), PSP/Vita text unchanged |
| Input mapping | 4675–4706 (`readInput`) | shared raylib gamepad calls | unchanged (PlayOS backend maps the same enums; deadzone 0.30 shared) |
| Test scripts | 4697–4750 (`testInput`, `titleTestInput` 4731; toggle comment 4737) | `CAVE_TEST` 600 f, `TITLE_TEST` 200 f | unchanged; `TITLE_TEST` expected `music=0 sfx=1` after frame 40 (sound-off default); optionally fix the stale "toggle SOUND FX OFF" comment at 4737 |

Nothing else in `main.c` changes: physics, generation, draw code, HUD, title, audio, tests
stay shared.

### 6.5 Task list

Status vocabulary (exact words, single-grep auditable): `todo` · `doing` · `done` · `blocked` ·
`dropped`.

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline snapshot, SDK and device preconditions | `done` | HEAD `36ee30ffb`, `main.c` 5112-line WIP baseline sha `85b67f2c…`; SDK doctor ok (raylib 6.0.0, libplayos 0.7.0, API 1.7); Ally `192.168.0.115` dev image, devd ready, old devd (`games_deploy` missing) | §8 rows, task log |
| T1 | PlayOS build scaffold at the sample root (`CMakeLists.txt`, `manifest.json`, `assets/icon.png`) | `done` | `playos validate .` ok; `validate --installed` payload ok; device build musl `bin/game` 0 warnings; desktop build 0 warnings; PSP/Vita files untouched | build logs, `playos_compat.*` |
| T2 | PlayOS compat shims + guarded shared-source pass | `done` | PSP default/CAVE_TEST/TITLE_TEST 0 warnings; PSP-preprocessed `main.c` 1,307,139 B (current 5478-line tree; 1,304,298 on the 5394-line tree) with 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens; desktop/device PlayOS builds 0 warnings | `playos_compat.*`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c` |
| T3 | Lifecycle, frame loop, fullscreen init and clean exit | `done` | boot → title 1920×1080; overlay `BACKGROUND`/`FOREGROUND`; SIGTERM clean exit (`DONE` + `CAVE shutdown complete`, rc 0); desktop SIGTERM 202 f; `FRAME … fps 60`; overlay Quit/`TERMINATE` event parked (not navigated) | `logs/ally-interactive-full.log`, `logs/desktop-sigterm.log` |
| T4 | 480×272 → fullscreen scaling (screen + world cameras) | `done` | 1920×1080 screenshots; full-bleed 4× integer scale (no side margins, 1 logical px cropped top/bottom); lightmap composite over visible bounds; HUD 1-px border = 4 physical px; world/title framing correct | screenshots, `probes.txt` |
| T5 | Lightmap shim on PlayOS render target + blends | `done` | `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; lamp 240.3 vs dark 19.6 (12.2×), title torch 102.6 vs dark 20.8 (4.9×); no flip, screen camera re-applied; `CAVE_LIGHTS=0` arm 16.659 ms / 60.03 fps | logs, `probes.txt` |
| T6 | Audio (XM + WAV + OPTIONS + lifecycle mute) | `done` | Ally: `CAVE audio jump=1 coin=1 music=1 thunder=0 xmBytes=180963`; ALSA 48000 stereo, STREAM 2158986 frames; `TITLE_TEST` toggle `music=0 sfx=1`; lifecycle mute/resume helper; audio cleaned on exit; audible check human/parked | `logs/ally-interactive-full.log`, `logs/desktop-title-test.log` |
| T7 | High-score save/load on PlayOS profile path | `done` | seeded `(1234,7)` loaded from `/data/profiles/default/saves/com.playos.sample-jungle-cave/intothecaves.sav`; HIGH SCORE screen `001234 / BEST CAVE 07`; resaved `(1234,7)` at exit; `CAVE_TEST` skips saves | logs, `screenshots/jc-s-highscore.png` |
| T8 | Counters/reporting shim + STATS/COUNT lines | `done` | `STATS`/`STAT`/`SPLIT swap=0`/`COUNT CAVE frames=N playos=1`; `DONE frames N`; wall-clock `FRAME … fps 60`; no per-frame allocation added; `STATS` includes background wall time | logs |
| T9 | Input, controller mapping, OPTIONS and label parity | `done` | virtual pad `SOUTH` start, `DPAD_Y`/`DPAD_X` axes navigate/move, `WEST` shoot; overlay via KEY_PROG1 → BACKGROUND/FOREGROUND; PlayOS hint (`A / START: NEXT CAVE`) and credits label; `BTN_DPAD` virtual-pad quirk noted; physical pad restored | logs, screenshots, `probes.txt` |
| T10 | Deterministic fixed-seed `CAVE_TEST`/`TITLE_TEST` parity | `done` | device vs desktop `CAVE_TEST` shared lines identical (16 lines: seed 5eed1234, score=450, level=2 seed=195b7aa6, frame 599 pos=(208.2,168.0) score=800, DONE 600); device `TITLE_TEST` states 0→3→0→2→0→4, `music=0 sfx=1` from frame 40; saves 1234/7 | `logs/ally-cave-test.log`, `logs/desktop-cave-test.log`, `logs/ally-title-test.log` |
| T11 | Visual/pixel parity screenshots + probes | `done` | 1920×1080 shots: title (incl. final-tree `jc-final-title.png`), options, credits, HIGH SCORE (001234), gameplay, overlay, new title/gameplay (`jc-new-*`); completion overlay/desktop set not captured — logs cover score/completion; probes/acceptance notes archived | `screenshots/`, `probes.txt` |
| T12 | Performance, pacing and soak on ROG Ally | `done` | `FRAME … fps 60`; `CAVE_TEST` 16.672 ms/59.98 (16.669 final tree); `TITLE_TEST` 16.691/59.91; interactive clean run 16.668/59.99; `playos-dev perf` game fps_avg 60, p50 16 ms, p95 20 ms, CPU 4%, RSS 39.7 MB; 18,000-frame soak `16.667 ms / 60.00 fps`, `DONE frames 18000`, clean exit | `probes.txt`, `logs/ally-soak.log` |
| T13 | PSP + Vita regression and single-checkout verification | `blocked` | PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings; PSP preprocess 0 PlayOS tokens; one checkout builds PSP/desktop/device. Vita rerun blocked: `/home/psvita/vitasdk` + v2d checkout permission-denied for this account (Vita sources untouched) | `logs/jc-psp-*.log` |
| T14 | Docs, evidence archive, sprint close | `done` | `docs/index.md`/`docs/memory-map.md` §4.9–4.11/`mkdocs.yml`/`main.c` header note updated; §8/§12 filled; evidence archived at `/home/nikmes/playos-evidence/jungle-cave-playos/`; `mkdocs build --strict` clean | docs, archive |
| T15 | Learnings write-back (PlayOS memory map + skills) | `done` | `playos-memorymap` G-### entries (`08-gotchas.md`/`INTENTS.md`) + `RECIPES/23-port-psp-sample-to-playos.md`; `check-map.sh` green; `playos-raylib` skill note synced | memory map, skill |
| T16 | Ally device install path (S94 devd or manual staging) and launch | `done` | Option B manual ustar staging on `0.3.49` (`not_a_dev_device` on S94 deploy CLI): payload `manifest.json` + `bin/game` + `assets/icon.png` at `/data/games/com.playos.sample-jungle-cave`, validate --installed ok, `games list` shows "Creepy Cavern Crawl", launch/terminate/logs recorded; S94 deploy path parked | `probes.txt`, logs |

### Task log (append-only)

- 2026-12-26 — sprint drafted from the feasibility investigation; all tasks `todo`.
- 2026-12-26 — implementation: created root `CMakeLists.txt`, `manifest.json`, `assets/icon.png`,
  `playos_compat.{h,c}`, `rlpsp_light2d_playos.c`, `psp_counters_playos.c`; added `CAVE_PLAYOS`
  guards in `main.c` (headers, save load/store via storage API + atomic_write, `makeCaveCam`,
  lifecycle helpers + audio mute/resume, init/pacing, loop/background frame, draw blocks, hints/
  credits, exit); `CAVE_PLAYOS_DEVICE` pacing via `platform_playos_set_frame_pacing(1,60)` +
  `SetTargetFPS(0)`; wall-clock `FRAME` fps; fixed `(void)frame` warning; CMake defines
  `CAVE_TEST`/`TITLE_TEST` only when ON.
- 2026-12-26 — verification: desktop build + xvfb runs (`CAVE_TEST` 16.662 ms/60.02 fps,
  `TITLE_TEST` save roundtrip 1234/7, SIGTERM clean, `CAVE_LIGHTS=0` 16.659/60.03); device build
  musl; emulator `build-emulator.sh` PASSED; Ally `192.168.0.115` manual ustar staging
  (devd 0.3.49 `not_a_dev_device` for S94 deploy) — boot/title 1920×1080, XM audio 180963 B,
  LIGHT2D ready, saves 1234/7, screenshots + probes, overlay BACKGROUND/FOREGROUND via KEY_PROG1,
  `CAVE_TEST` device vs desktop shared lines identical, `TITLE_TEST` `music=0 sfx=1` state=4,
  clean SIGTERM (`DONE` + `CAVE shutdown complete`), 60 fps (`STATS` 16.668/59.99, perf p95 20 ms,
  CPU 4%, RSS 39.7 MB), PSP default/`CAVE_TEST`/`TITLE_TEST` 0 warnings + preprocess 0 PlayOS
  tokens; Vita regression not rerun (permission denied); device restored (interactive build, xpad
  rebound, virtual pad destroyed).
- 2026-12-26 — docs/evidence: `docs/index.md`, `docs/memory-map.md` (§4.9–§4.11), sprint close;
  evidence archive `/home/nikmes/playos-evidence/jungle-cave-playos/`; PlayOS memorymap/skill
  write-back.
- 2026-12-26 — readiness review against `raylib-psp` HEAD `d56ebcdbc` (`main.c` 4892 lines,
  sha256 `853a9122…`) and the exported PlayOS SDK (raylib 6.0.0, libplayos 0.7.0, API 1.7):
  raylib API parity checked against `raylib.h`/`libraylib.so.600`; backend facts pinned
  (`rcore_playos.c`, `rcore.c`, `rlgl.h`, `config.h`); Ally `0.3.49` devd limitation recorded
  (§5.9); layout pinned to the sample directory root (no separate source base/folder);
  decisions §0.1; status **ready for implementation**, all tasks `todo`.
- 2026-12-26 — drift note: an owner WIP hero-sprite edit appeared in the working tree after
  drafting (`main.c` 4980 lines, sha256 `dbb636cb…`, uncommitted); preserved.
- 2026-12-26 — implementation-readiness review: §6.4 anchors re-grepped on the 4980-line WIP
  tree; vendored raylib citations corrected (`rcore_playos.c:1252` eglSwapInterval(0),
  `PlayOSPollGamepad` `:803-886`, `EndDrawing` `rcore.c:905-946` / `PollInputEvents` `:935`);
  CLI commands pinned to `--build-dir build-playos-device` (deploy/run default to
  `build-device` otherwise) and the manual-staging fallback now builds the payload dir and
  packs it with `playos_cli.deploy.make_ustar`; devd surface on `0.3.49` confirmed for
  `games`/`games_launch`/`games_terminate`/`input`/`shot`/`logs`/`perf` (only S94
  `games_deploy` missing); screenshot path pinned to `playos-dev shot` (shell SIGUSR1 +
  wlr-screencopy, includes running game; raylib `TakeScreenshot()` prefixes the read-only cwd);
  added `cave_playos_log_startup()`, save-on-`SUSPEND`, exact `playos-dev input` code names,
  `make -n` preprocess-token check hint, and payload `--installed` validation. All tasks
  remain `todo`; status **ready for implementation**.

## 7. Detailed task specifications

### T0 — Baseline snapshot and preconditions

- Record: `git -C /home/psp/raylib-psp -c safe.directory=… status --short`, HEAD, `main.c`
  line count + sha256; PSP `make clean && make` artifact sizes/hashes (default, `CAVE_TEST`,
  `TITLE_TEST`) and 0-warning status; Vita `build-vita` state (`check_vpk.py`,
  `check_no_gl.sh` if toolchain available).
- Record PlayOS SDK: `PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk`; `playos --version`,
  `playos sdk info`, `playos doctor`, `playos validate` on the template; `file` of toolchain
  and desktop shim; raylib 6.0.0 ES3/GL43/desktop files present.
- Record host/emulator: `DISPLAY`/`WAYLAND_DISPLAY` (currently empty), xvfb availability,
  `playos-refdistro/output/emulator` image, `PLAYOS_REFDISTRO` variable.
- Record Ally: IP, `ssh root@$ALLY 'cat /etc/playos/build-info; cat /run/playos/devd.ready; pidof playos-devd'`;
  image version + slot (`playos-dev slots`/status); devd capability check
  (`playos deploy --no-build --host $ALLY` result — expected `not_a_dev_device` on 0.3.49);
  choose Option A (S94 devd image, needs owner approval) or Option B (manual staging).
- Evidence: §8 baseline rows; archive README in `/home/nikmes/playos-evidence/jungle-cave-playos/`.

### T1 — PlayOS build scaffold at the sample root

- Add `CMakeLists.txt` at the sample root per §6.2 (template-derived; sources `main.c` +
  `playos_compat.c` + `rlpsp_light2d_playos.c` + `psp_counters_playos.c`; include paths incl.
  `vita/include` and `../../../profile`). Do not edit `Makefile`/`vita/`.
- Add `manifest.json`:

```json
{
  "id": "com.playos.sample-jungle-cave",
  "name": "Creepy Cavern Crawl",
  "version": "1.0.0",
  "executable": "bin/game",
  "api_version": 1,
  "graphics": "gles3",
  "architecture": "x86_64",
  "controllers": true,
  "network": false,
  "description": "Spelunky-style procedural cave explorer: ropes, ladders, pistol, pots and chicks, generated in code. A jump, X shoot, B back.",
  "icon": "assets/icon.png"
}
```

- Create `assets/icon.png` (copy `vita/sce_sys/icon0.png`, 128×128; optionally render 256×256)
  — the shell's library grid loads `<game>/assets/icon.png` (`playos-shell/src/screen_library.c`).
- Verify: `playos validate .` → ok; `playos build . --profile device --variant es3 --build-dir
  build-playos-device` → `build-playos-device/bin/game`, `file` shows musl
  `ld-musl-x86_64.so.1`, 0 warnings from our sources (raylib headers excluded); desktop build
  with `--profile desktop --build-dir build-playos-desktop` links the SDK desktop shim; the
  staged payload (`build-playos-device/game-payload` after `playos deploy`/`stage_payload`)
  has `manifest.json`, `bin/game`, `assets/icon.png` only; `git status` shows no generated
  build dirs (ignored by `build-*/`).
- Evidence: build logs, `file` output, manifest validation output.

### T2 — PlayOS compat shims + guarded shared-source pass

- Implement `playos_compat.h/.c` per §6.3 and `rlpsp_light2d_playos.c` (§5.6/T5) and
  `psp_counters_playos.c` (§6.3/T8).
- Apply the `main.c` guard pass (§6.4): header include guard, `#elif defined(CAVE_PLAYOS)`
  include of `playos_compat.h`, save load/store, `makeCaveCam`, draw blocks, main init/loop/
  lifecycle/exit, guards on PSP-only blocks, PlayOS hint/credit strings, build-note comment.
  Keep `psp_counters.h` untouched; `PLATFORM_PSP` is not defined on PlayOS.
- Verify:
  - PSP build compiles with 0 warnings; preprocessed PSP `main.c` contains 0 occurrences of
    `CAVE_PLAYOS`/`playos_` (use the PSP `Makefile.inc` CFLAGS with `psp-gcc -E`).
  - Vita build still compiles with 0 warnings (if `VITASDK`/`V2D_DIR` available); preprocessed
    Vita source contains 0 `CAVE_PLAYOS` tokens.
  - PlayOS desktop and device builds compile with 0 warnings from our sources; no new
    dependencies; `nm -D build-playos-device/bin/game | grep playos_` shows the expected
    libplayos calls (`playos_lifecycle_poll`, `playos_storage_get_saves_path`,
    `playos_storage_atomic_write`, optional logging).
- Evidence: build logs, preprocess token counts, symbol dump.

### T3 — Lifecycle, frame loop, fullscreen init and clean exit

- `main()` PlayOS init: `SetExitKey(KEY_NULL)` (desktop), `SetTargetFPS(VSYNC ? 60 : 0)`,
  `cave_playos_install_signals()` (after `InitWindow`), `cave_playos_log_startup()`
  (`CAVE playos api=%u os=%s device=%s window=%dx%d`); `PSP_PROFILE_SELF_REPORT` no-op;
  `PSP_SetVsync` no-op; exclude the PSP `SetTargetFPS(0)` branch.
- Loop: `playos_handle_lifecycle()` (static helper in `main.c`, §6.3) drains
  `playos_lifecycle_poll(&ev)` at the top; `TERMINATE` → local quit flag → break; `SUSPEND` →
  `saveHighScore()` (lifecycle contract: save state immediately; `CAVE_TEST` compiles it out)
  then set backgrounded + pause/mute audio; `BACKGROUND` → set backgrounded + pause/mute
  audio; `FOREGROUND`/`RESUME` → clear backgrounded + resume audio if the user's pref is on.
  While backgrounded emit a cheap frame (`BeginDrawing(); ClearBackground((Color){5,7,12,255});
  EndDrawing(); WaitTime(0.05f); frame--; continue;`) so Wayland is pumped and `frame`/`t` do
  not advance (the for-loop increment restores `frame`). Loop condition includes `FRAMES`
  (tests), the signal flag (`cave_playos_quit_requested()`), the local `TERMINATE` flag and
  `!WindowShouldClose()`. No mid-frame `PollInputEvents`.
- Exit: unload textures including atlas, `saveHighScore()` (non-test), `audioClose()`,
  `PspCountersDump`, `DONE frames %d`, `TraceLog(LOG_INFO, "CAVE shutdown complete")`,
  `CloseWindow()`, `return 0` (no PSP park loop). Exit must happen within 2 s of `TERMINATE`.
- Verify: desktop (with display/Xvfb) FRAMES=0 boot → title, SIGTERM → clean exit;
  `CAVE_TEST` 600 f exits with `DONE frames 600`; `TITLE_TEST` 150/200 f exits; emulator run
  passes (surface/log); on Ally (T16 path): launch from shell/devd, overlay open →
  `CAVE lifecycle event=BACKGROUND`, close → `FOREGROUND`, Quit Game → `TERMINATE` →
  `DONE`/`shutdown complete`, process gone, shell regains focus; no "game crashed" log.
  Backgrounded frame count must stay frozen (`CAVE TEST`/`TITLE TEST` frame numbers unaffected
  if a lifecycle event occurs during a test run).
- Evidence: lifecycle logs, exit codes, `playos-dev status` after quit.

### T4 — 480×272 → fullscreen scaling (screen + world cameras)

- Implement `cave_playos_video_scale/x/y`, `cave_playos_screen_camera()`, `cave_playos_world_camera()`,
  `cave_playos_screen_bounds()` in `playos_compat.c` (§5.5); `makeCaveCam` PlayOS branch returns
  `cave_playos_world_camera(target, ZOOM)`; wrap `drawBackdrop`, `drawLighting`+`drawHud`,
  `drawTitleScreen` in `cave_playos_screen_camera()` in the three draw blocks; keep `drawWorld` on
  `makeCaveCam`; keep `buildFrameLights` logical.
- Handle runtime size changes: compute cameras per frame from `GetScreenWidth/Height` (and the
  light2d composite uses the same helper), so HDMI/display reconfigure works.
- Verify: 1920×1080 screenshots: full-bleed 4× integer scale, screen filled edge-to-edge (no
  letterbox bars; 1 logical px cropped top/bottom), no edge strips, no clipping; logical 1 px
  border = 4 physical px; tiles 12 logical → 48 physical; title logo/hero/menu scaled
  consistently; world framing matches the PSP/Vita proportions; desktop window resize or xvfb
  at another size scales (letterbox fallback outside near-16:9); no culling artifacts from
  `camTX/camTY` (those stay logical).
- Evidence: screenshots + probe measurements.

### T5 — Lightmap shim on PlayOS render target + blends

- Implement `rlpsp_light2d_playos.c` per §5.6: 240×136 `LoadRenderTexture`; 64×64 falloff
  (white RGB, alpha `(1-d)^2`, bilinear, clamp); `rlpspLoadLight2DTarget(downscale)` log
  `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; begin → `BeginTextureMode` +
  `ClearBackground(ambient)` + `BLEND_ADDITIVE`; draw lights scaled by `1/downscale` with
  culling; end → `EndBlendMode` + `EndTextureMode` + `BeginMode2D(cave_playos_screen_camera())` +
  `BLEND_MULTIPLIED` + `DrawTexturePro(rt.texture, {0,0,w,-h}, {0,0,480,272}, {0,0}, 0, WHITE)`
  + `EndBlendMode` (leaves the screen camera active for the caller's following glow/HUD/menu
  draws); unload frees both.
- Verify: logs show ready=1 fallback=0; Title torch glow and gameplay lamp pool visibly lit,
  dark ambient; probes: lamp pool luminance vs dark (Vita reference: 237 vs 19), title torch
  glow vs dark (97 vs 25), target frame cover ~99%; `CAVE_LIGHTS=0` control arm runs (no
  `LIGHT2D` log, fewer textures); `CAVE_LIGHT_DOWNSCALE=3` optional arm; no flipped lightmap
  (compare a lamp's bright spot position against the torch sprite), menu/hero/HUD after the
  light pass are still scaled and positioned correctly (screen camera re-applied).
- Evidence: `CAVE lights ready=…` log, `LIGHT2D` log, probes, screenshots.

### T6 — Audio (XM + WAV + OPTIONS + lifecycle mute)

- Keep `audioInit()` non-Vita path: WAVs via `LoadWaveFromMemory`, music
  `LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, sizeof)`; log
  `CAVE audio jump=1 coin=1 music=1 thunder=0 xmBytes=180963`; `IsAudioDeviceReady()` failure logged
  `CAVE audio device unavailable`.
- Keep sound-off default (`musicEnabled=sfxEnabled=0`); OPTIONS toggles call
  `applyAudioSettings()`; `UpdateMusicStream` gated on `musicOk && musicEnabled` (shared).
- PlayOS lifecycle: `playos_audio_set_active(int)` in `main.c` mutes SFX (`SetMasterVolume(0)`)
  and pauses music (`PauseMusicStream(bgm)` if `musicOk`); foreground restores
  (`SetMasterVolume(1)`, `ResumeMusicStream(bgm)` only if `musicEnabled`); it does not change
  `musicEnabled`/`sfxEnabled`; `audioClose()` on exit.
- Verify: desktop/Ally logs show `CAVE audio jump=1 coin=1 music=1 thunder=0 xmBytes=180963`; `TITLE_TEST`
  shows `music=0 sfx=1` from frame 40 and `CAVE start run seed=…` at 130; toggling MUSIC ON in
  OPTIONS plays the XM loop and OFF stops it; background (overlay) → no audio while hidden,
  foreground resumes; no ALSA/device-busy warnings; clean unload on exit (`CloseAudioDevice`).
  If XM fails on device: record the log, then switch to the existing OGG (embedded or
  `assets/`) and re-verify. Lifecycle mute uses `PauseMusicStream`/`ResumeMusicStream` +
  `SetMasterVolume(0/1)` (API confirmed in the SDK's `raylib.h`), never mutates
  `musicEnabled`/`sfxEnabled`, and skips `UpdateMusicStream` while backgrounded.
- Evidence: audio logs, options toggle evidence.

### T7 — High-score save/load on PlayOS profile path

- Add PlayOS branches to `loadHighScore`/`saveHighScore`: path from `cave_playos_save_path()`
  (`/data/profiles/<profile>/saves/com.playos.sample-jungle-cave/intothecaves.sav`), same 2-int
  format/validation (`v[1] < 1000`), load via `fopen`/`fread`, save via
  `playos_storage_atomic_write(path, v, sizeof(v))` (or temp+rename equivalent); skip file I/O
  and warn when the path is empty (storage path unavailable); logs
  `CAVE highscore loaded score=%d cave=%d path=%s` / `CAVE highscore saved … path=%s`);
  `CAVE_TEST` keeps both compiled out, `TITLE_TEST` keeps saves enabled.
- Verify: seed the file (e.g. 1234,7) in the active profile's saves dir, launch (TITLE_TEST or
  interactive): log line + title `BEST 001234` + HIGH SCORE screen `001234 / BEST CAVE 07`;
  resave at exit; reset to (0,0); second profile has a separate file (Landlock denies the
  other profile's path); saves survive relaunch and slot updates.
- Evidence: save/load logs, path listing, `TITLE_TEST`/screenshot.

### T8 — Counters/reporting shim + STATS/COUNT lines

- Implement `psp_counters_playos.c` per §6.3 (`PspCounters` struct defined in `psp_counters.h`;
  `pspCounters` variable defined; Reset/Dump/Swap*; `COUNT <tag> frames=<n> playos=1`).
- Document on-device reporting differences: `STATS`/`STAT`/`SPLIT` lines use `GetTime`/
  `GetFrameTime`; on PlayOS `SPLIT swap=0` and `work≈frameAvg` because `GetFrameTime` includes
  the `SetTargetFPS` wait; `COUNT` has no raylib draw counters (no PSP/Vita-style fields);
  `STATS avg_ms` uses wall elapsed (`GetTime() - startTime`) so if an interactive run is
  backgrounded the average includes background time (tests and foreground-only runs are
  unaffected). Document this in the sprint result, not as a defect.
- Verify: `CAVE_TEST` 600 f log prints `STATS frames=600 vsync=1 avg_ms≈16.7 fps≈60`,
  `STAT n=600 …`, `SPLIT n=600 work=… swap=0.000`, `COUNT CAVE frames=600 playos=1`;
  `FRAME 60 fps 60` in FRAMES=0 play build; no per-frame allocations added.
- Evidence: capture log.

### T9 — Input, controller mapping, OPTIONS and label parity

- Keep `readInput()` shared (D-pad, `RIGHT_FACE_DOWN` jump, `RIGHT_FACE_LEFT` shoot,
  `MIDDLE_RIGHT`/`MIDDLE_LEFT` next, `RIGHT_FACE_RIGHT`/`MIDDLE_LEFT` back, left stick with
  0.30 deadzone). Confirm PlayOS backend mapping (§5.3) and that no extra `PollInputEvents`
  is added.
- PlayOS strings: guarded control hints (title `A SELECT`, highscore `A / B BACK`, options
  `A TOGGLE / SELECT   B BACK`, completion `X / START: NEXT CAVE` → `A / START: NEXT CAVE` or
  equivalent) and credits line (`BUILT ON RAYLIB-PSP - NATIVE PSPGU` → `BUILT ON RAYLIB 6.0 -
  PLAYOS SDK`); PSP/Vita unchanged.
- Verify on Ally with the devd virtual pad or a physical controller. Exact devd input syntax
  (`playos_dev.py --host $ALLY`): `input attach`, then
  `input button SOUTH 1 --kind gamepad` / `input button SOUTH 0 --kind gamepad` (A jump/select),
  `WEST` (X shoot), `EAST` (B back), `START`/`SELECT`, `DPAD_UP/DOWN/LEFT/RIGHT`,
  `input axis LEFT_X <value>` (e.g. `32767`/`-32768`/`0`), `--hold-ms N` for holds, and
  `input destroy` when done. Note the devd uinput DB-index shift (`MODE` shows as button 8/R3;
  G-051/Recipe 20) — use the documented button names.
- Check: title navigation, OPTIONS toggle (MUSIC/SOUND FX), start run, move/jump/shoot, rope
  climb, next cave on completion, back in menus; reserved buttons (SYSTEM/QUICK_MENU) never
  reach the game (they drive the overlay/shell); overlay open/close → BACKGROUND/FOREGROUND;
  desktop keyboard-as-controller (WASD/arrows/Z/X/C/V/Enter/Backspace) works.
- Evidence: input logs/screenshots, `CAVE TEST`/`TITLE_TEST` result.

### T10 — Deterministic fixed-seed `CAVE_TEST`/`TITLE_TEST` parity

- Build PlayOS variants: `CAVE_TEST=ON CAVE_FRAMES=600 CAVE_FIXED_SEED=0x5EED1234u` and
  `TITLE_TEST=ON CAVE_FRAMES=150 CAVE_FIXED_SEED=0x5EED1234u` (device for Ally/emulator,
  desktop for host; separate build dirs).
- Expected shared-simulation lines (compare with PSP/Vita `capture_run.log`/`title_run.log`):
  `CAVE level=1 seed=5eed1234`, `CAVE TEST frame=0 pos=(18.0,72.0) …`, `CAVE complete level=1 …
  score=450`, `CAVE level=2 …`, `CAVE next level …`, `DONE frames 600`; `TITLE TEST frame=…
  state=… menu=… opt=… music=0 sfx=1 level=… score=…` with final `state=4` at frame 130, start
  run at 130. Wall-clock `STATS`/frame lines are platform-specific, expected ~16.67 ms at 60
  fps on Ally/host, slower under TCG (emulator).
- Verify: no `PANIC`/crashes; exit code 0; `CAVE_TEST` does not write saves; `TITLE_TEST`
  writes saves only through the storage path. The concurrent hero-sprite WIP changes art only
  — the shared simulation lines must be identical to the PSP/Vita reference; if they differ,
  stop and check that the tree has no gameplay edit and that `CAVE_FIXED_SEED`/`FRAMES` are
  passed to the PlayOS CMake build.
- Evidence: capture/title logs, diff vs Vita log (identical fields).

### T11 — Visual/pixel parity screenshots + probes

- **Screenshot mechanism pinned:** `playos-dev shot --out <png>` (devd `screenshot` op →
  `SIGUSR1` to shell → `shell_take_screenshot()` via compositor `wlr-screencopy`; includes a
  running foreground game; PNG lands in the active profile's `screenshots/`). A `--burst N
  --interval S` variant exists for sequential frames. Do **not** use raylib
  `TakeScreenshot()` on device: it prefixes `CORE.Storage.basePath` (the read-only game cwd,
  `raylib/src/rcore.c:1852`); `ExportImage` with an absolute cache path is the only game-side
  alternative if a pixel-exact in-game capture is ever needed.
- Capture on Ally at 1920×1080: title, options, credits, high score, gameplay, completion
  overlay (14 shots per Vita parity list, at least: title, options, credits, highscore, play,
  5 gameplay frames, completion/next cave, saved-save variants). Drive the UI with
  `playos-dev input …` (T9) and take shots after each transition; for scripted frames run the
  `TITLE_TEST`/`CAVE_TEST` device builds with `CAVE_FRAMES` long enough for the script (e.g.
  `TITLE_TEST=ON CAVE_FRAMES=300`) and take timed bursts / a short `playos-dev stream`; record
  the method per shot. Desktop/xvfb builds may be used for deterministic frame timing, but
  the Ally compositor shots are the parity evidence.
- Probes (measure pixels, not eyeball): non-clear coverage ~100% (full-bleed, no side bars;
  edge column averages smooth to the last pixel), lamp pool vs dark luminance, title torch
  glow vs dark, HUD 1-logical-px border = 4 physical px, text legibility (bitmap font scaled),
  lightmap not flipped, no clipped title logo/hero/menu, PlayOS hint/credit strings visible.
- Compare with PSP/Vita screenshots; record accepted differences (integer 4× pixel scaling,
  bitmap font scaling, no 5551 palette).
- Evidence: `screenshots/`, `probes.txt`, notes in §12.

### T12 — Performance, pacing and soak on ROG Ally

- Run interactive build (FRAMES=0) on Ally; collect `STATS` from a 600-frame `CAVE_TEST` build,
  `FRAME n fps` lines, and `playos-dev perf` (fps p50/p95/max, CPU/RSS per service, GPU sysfs)
  during title and gameplay; verify 60 fps steady with `SetTargetFPS(60)` pacing.
- Control arms: `CAVE_LIGHTS=0` (lightmap cost delta), `CAVE_LIGHT_DOWNSCALE=3` (optional),
  `VSYNC=0` (uncapped, `FRAME` fps).
- Soak: `CAVE_TEST` 18,000 frames (300 s) on Ally: build variant `CAVE_FRAMES=18000
  CAVE_FIXED_SEED=0x5EED1234u`; expect stable RSS, no errors in log, clean exit; compare with
  Vita soak (59.6 fps) — on Ally expect ~60 fps unless pacing drops (record `STATS`). Confirm
  the panel/display idle policy does not blank the screen mid-soak (periodic virtual-pad input
  or a foreground game should keep it awake; record what was done); if the display sleeps, note
  it and still read the log/RSS.
- Verify: no frame drops/tearing reports; `playos-dev perf` p50/p95; log shows no ALSA/other
  errors; game exits cleanly after the frame limit.
- Evidence: perf logs, soak log, RSS samples.

### T13 — PSP + Vita regression and single-checkout verification

- PSP: `make clean && make` default, `CAVE_TEST` 600 f, `TITLE_TEST` 200 f → 0 warnings.
  Token check: capture the PSP `main.c` compile command with `make -n` (after
  `make clean`), rerun it with `-c` replaced by `-E`, and assert
  `grep -cE 'CAVE_PLAYOS|playos_'` = 0. Record artifact sizes/hashes (identical to the
  current WIP baseline unless shared code changed; it must not).
- Vita: if `VITASDK`/`V2D_DIR` available, `cmake --build build-vita` (fresh configure or
  existing), `check_vpk.py`, `check_no_gl.sh`; run the `CAVE_VITA=1` compile with `-E` →
  `grep -c CAVE_PLAYOS` = 0; 0 warnings. If toolchain unavailable, record as not rerun.
- Verify single checkout: PSP `Makefile`, `vita/CMakeLists.txt` and root `CMakeLists.txt` all
  build from the same tree; only sample-root files changed; `git status` shows only intended
  files (generated `build-*/` ignored, existing `build-vita*` untouched).
- Evidence: regression logs, token counts, status.

### T14 — Docs, evidence archive, sprint close

- Update `docs/index.md`: target line includes PlayOS/ROG Ally (closed), source line notes
  the PlayOS shims, reading order links sprint-002, machine summary adds
  `playos_target`/`playos_id`/`playos_build`/`playos_music`/`playos_save`/`playos_tests`/
  `budgets_playos`; routing table adds PlayOS rows; update line counts to the then-current
  tree (4884/4892 in the old text; the reviewed 4980-line WIP tree includes the hero art).
- Update `docs/memory-map.md`: header/§4 wording to three targets (PSP `make`, `vita/` CMake,
  sample-root PlayOS CMake); add the `CAVE_PLAYOS` guard table rows, CMake options, shims,
  verification and traps (single-level RT, flip, screen camera re-apply, lifecycle/background,
  scaling); refresh stale line anchors/line counts from the then-current tree.
- Update `mkdocs.yml` nav (sprint-002 already added at review); update `main.c` header comment
  build note (PlayOS SDK commands, 480×272→fullscreen scaling).
- Fill §8 measurements, §9 budgets, §10 exit criteria, §12 Result in this file; archive all
  logs/probes/screenshots in `/home/nikmes/playos-evidence/jungle-cave-playos/` with a README
  mapping evidence to tasks; close the task log.
- Verify: `mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs-$$` (fresh output dir; a
  shared `/tmp/jc-mkdocs` may be owned by another account).

### T15 — Learnings write-back (PlayOS memory map + skills)

- Add reusable facts to `playos-memorymap` in the same session:
  - `08-gotchas.md` new `G-###` entries (+ index row + `INTENTS.md` mapping) for PlayOS raylib
    porting traps discovered: single-level `BeginTextureMode`/no nested RT; render-target
    vertical flip; `BeginMode2D`/`EndMode2D` no stack; lifecycle background requires
    `EndDrawing`; `SetTargetFPS` pacing + `PollInputEvents` in `EndDrawing` (don't poll
    mid-frame); sound-off/OPTIONS state; `playos deploy` needs S94 devd.
  - `RECIPES/` new recipe (e.g. `23-port-psp-sample-to-playos.md`) or extend `17-sdk-build.md`:
    same-repo single-source PlayOS port pattern (sample-root CMake, compat shims, camera
    scaling, lightmap shim, manifest/icon, lifecycle, device staging).
  - Update `playos-memorymap/MODULES/sdk.md` / `STATUS.md` if the raylib framework surface
    changed (it should not); run `tools/check-map.sh`.
- Update the canonical `playos-raylib` skill + user shim if new generic guidance emerged
  (render-target flip, lifecycle background frame, XM support, sample-root `/playos` layout);
  keep `check-sdk-docs.sh` green if docs/skills under `playos-tools` change.
- Evidence: memorymap commit + `check-map.sh`, skill diff.

### T16 — Ally device install path and launch

- Choose and record the path (§5.9): **A** dev image with S94 `playos-devd` (owner approval for
  rebuild/update) so `playos deploy . --host $ALLY --build-dir build-playos-device --json` /
  `playos run . --profile device --host $ALLY --build-dir build-playos-device --no-build` /
  `playos logs` work; or **B** manual ustar staging on the existing `0.3.49` dev image
  (`/data/games/com.playos.sample-jungle-cave` + `.new`/`.old` swap, `chmod -R a+rX`, payload
  packed with `playos_cli.deploy.make_ustar`) and `playos-dev games launch`/`logs`.
- Validate the payload locally before staging: copy the payload dir to
  `<tmp>/com.playos.sample-jungle-cave/` and run
  `"$PLAYOS_SDK/bin/playos" validate --installed <tmp>/com.playos.sample-jungle-cave`
  (checks id == directory name, executable present + executable, icon exists).
- Verify: `/data/games/com.playos.sample-jungle-cave/{manifest.json,bin/game,assets/icon.png}`
  present, executable 0755, manifest valid; the shell library lists "Creepy Cavern Crawl" with
  the icon (refresh/restart shell or reboot if the library scan is cached); launch from shell
  or devd; game log `/data/log/game-com.playos.sample-jungle-cave-stderr.log` shows boot lines
  and runs at 1920×1080; quit via shell/overlay → process exits 0, log `DONE` + `shutdown
  complete`; on relaunch saves persist; `--replace-running`/terminate policy observed; no
  manual PID kills.
- Evidence: deploy commands/output, `ls -l` of game dir, shell screenshot, logs.

## 8. Measurements

Protocol: real runs only; label host/desktop/emulator/Ally; every device row carries image
version, profile and build id; control → change → control for draw changes. PSP/Vita reference
values from sprint-001 are shown for comparison; PlayOS rows are filled during implementation.

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| PSP regression | PSP `EBOOT.PBP` (working tree + `CAVE_PLAYOS` guards) | default / `CAVE_TEST` / `TITLE_TEST` | warnings / prepared tokens | 0 warnings each; preprocess 1,307,139 B (current tree; 1,304,298 on 5394 tree), 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens | T13 done |
| Vita regression | `build-vita` v2d 2.2.0 | `check_vpk.py` / `check_no_gl.sh` / build warnings | — | not rerun: `/home/psvita/vitasdk` + v2d permission-denied; Vita sources untouched | T13 blocked |
| Host API/compile | desktop profile, SDK raylib 6.0.0 | `playos build --profile desktop` | errors/warnings | ok, 0 warnings (glibc, `build-playos-desktop/bin/game`) | T1/T2 |
| Device build | musl `build-playos-device/bin/game` | `file`, `playos validate .` / `--installed` | ABI / manifest | `ld-musl-x86_64.so.1`, musl; manifest ok, payload `--installed` ok | T1/T16 |
| Desktop boot | `build-playos-desktop` | FRAMES=0 under Xvfb 1920×1080 | boot + exit | title 480×272 window; SIGTERM → rc 0, `DONE frames 202`, `CAVE shutdown complete`; `FRAME 60..180 fps 60` | T3 |
| Emulator | `build-playos-emulator` (QEMU/TCG) | autostart | surface/log | PASSED: autostart honoured, manifest/exec/sandbox checks, compositor rendered (1 commits/s TCG) | T3/T10 |
| Ally boot/title | interactive device build, manual ustar on `0.3.49` | FRAMES=0 title | log lines / window | `CAVE playos api=1 os=unknown device=ROG Ally RC71L_RC71L window=1920x1080`; `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; `lights=44 glow=5`; audio XM 180963 B | T3/T16 |
| Ally `CAVE_TEST` | `CAVE_TEST=ON FRAMES=600 CAVE_FIXED_SEED=0x5EED1234u` | 600 f | `CAVE` lines, `STATS`, `DONE` | `CAVE complete level=1 … score=450`; `STATS avg_ms=16.672 fps=59.98`; `COUNT CAVE frames=600 playos=1`; `DONE frames 600`; shared lines identical to desktop (16/16) | T10 |
| Ally `TITLE_TEST` | `TITLE_TEST=ON FRAMES=150` seed | 150 f | states + `music=0 sfx=1` | states 0→3→0→2→0→4; `music=0 sfx=1` from frame 40; `CAVE start run seed=e5785043`; `STATS 16.691 / 59.91`; saves 1234/7 | T10 |
| Ally light probes | screenshots | title/gameplay | lamp/torch lum vs dark | lamp 240.3 vs 19.6 (12.2×); title torch 102.6 vs 20.8 (4.9×); (Vita ref 237/19, 97/25) | T5/T11 |
| Lights-off arm | desktop `-DCAVE_LIGHTS=0` | `CAVE_TEST` 600 f | avg_ms/fps | 16.659 ms / 60.03 fps; no `LIGHT2D`; `l0=0/0,0`; `DONE frames 600` | T5/T12 |
| Ally perf | interactive + `CAVE_TEST` | title/gameplay | fps p50/p95, CPU/RSS | `playos-dev perf` game: fps_avg 60, frame avg 16.67 ms, p50 16, p95 20, p99 20, max 21, 300 f/5001 ms; CPU 4%, RSS 39,668 KB; clean interactive run `STATS 16.668 / 59.99` | T12 |
| Ally soak | `CAVE_FRAMES=18000` seed | 18,000 f (~300 s) | fps/RSS/errors/exit | `STATS frames=18000 vsync=1 avg_ms=16.667 fps=60.00`; `COUNT CAVE frames=18000 playos=1`; `DONE frames 18000`; `CAVE shutdown complete`; process exited; no errors/PANIC | T12 |
| Saves | device interactive + desktop `TITLE_TEST` with seeded `(1234,7)` | save roundtrip | log/path/BEST | loaded 1234/7 → HIGH SCORE `001234 / BEST CAVE 07`; resaved `(1234,7)` under `/data/profiles/default/saves/<id>/intothecaves.sav` (8 B); `CAVE_TEST` skips saves | T7 |
| Parity diff | desktop vs Ally PlayOS | fixed-seed `CAVE TEST`/`TITLE TEST` | identical shared lines | desktop vs Ally `CAVE_TEST` 16/16 shared lines identical; `TITLE_TEST` states/music/sfx identical | T10 |

## 9. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| Frame pacing | steady 60 fps (16.67 ms avg) title + gameplay on Ally | `FRAME n fps 60`; `CAVE_TEST` 16.672/59.98; `TITLE_TEST` 16.691/59.91; clean interactive 16.668/59.99; perf game fps_avg 60 | final |
| `CAVE_TEST` 600 f | `STATS avg_ms` ≈ 16.7, `fps` ≈ 60.0 (Ally); TCG slower accepted | 16.672 ms / 59.98 fps (Ally), 16.662 / 60.02 (desktop) | final |
| Frame time p95 | no sustained drops; `playos-dev perf` p50/p95 recorded | p50 16 ms, p95 20 ms, p99 20 ms, max 21 ms (300 f / 5 s) | final |
| Per-frame allocations | 0 added by the game (all arrays static; raylib internal only) | no allocation added in PlayOS code (#if guards, static helpers/arrays) | final |
| Audio | `jump=1 coin=1 music=1 xmBytes=180963`; no ALSA/device-busy warnings; 0 audible glitches in manual check | XM/WAV loaded, ALSA 48000 stereo, STREAM 2158986 frames, no ALSA warnings on Ally; audible quality human check parked | final (device load), human listen parked |
| Memory | RSS stable across 18,000 f soak; no texture leaks (unloads all) | RSS 39.7 MB during perf; soak results in §8; atlas/RT/textures unloaded at exit, clean `CAVE shutdown complete` | final |
| Shutdown | `DONE frames N` + `shutdown complete`; exit 0 within 2 s of TERMINATE; no crash log | SIGTERM exit 0, `DONE frames N` + `CAVE shutdown complete` on desktop/Ally; overlay `TERMINATE` event path parked (SIGTERM path verified) | final |
| Display | 1920×1080 full-bleed; no bars or edge strips; coverage ~100% | 4× integer scale (480×272→1920×1088, 1 logical px cropped top/bottom); edge columns smooth to x=0/1919; lightmap over visible bounds; HUD 1-px border = 4 physical px | final |
| Save roundtrip | seeded (1234,7) loaded, displayed, resaved under profile saves path | loaded 1234/7, HIGH SCORE 001234/BEST CAVE 07, resaved (1234,7) 8 B file on device | final |
| Source footprint | 0 new folders except `assets/` (1 PNG); 0 changes to `Makefile`/`vita/`/repo root | root `CMakeLists.txt`/`manifest.json`/3 shim sources/`assets/icon.png`; `Makefile`, `vita/`, `psp_counters.c`, `audio_data.h`, repo root untouched | final |

## 10. Exit criteria

- [x] Objective (§1) met: PlayOS SDK builds `main.c` from the same sample directory (no
      separate source base/folder), fullscreen 1920×1080 60 fps on the ROG Ally with lightmap,
      audio (XM), save, controller input and PlayOS lifecycle; PSP build unchanged (0 warnings,
      0 PlayOS tokens in prepared source); Vita sources untouched (regression rerun blocked).
- [~] T0–T12, T14–T16 `done` with evidence; T13 `blocked` (PSP clean; Vita toolchain
      permission-denied); T16 used manual ustar staging on `0.3.49` (S94 `playos deploy` path
      parked).
- [x] Fixed-seed `CAVE_TEST` 600 f and `TITLE_TEST` 150 f produce the same shared-simulation
      lines on desktop PlayOS and the Ally (`seed=5eed1234`, `score=450`, `DONE frames 600`,
      `music=0 sfx=1`, `state=4`); PSP/Vita logs not re-captured this session.
- [~] 1920×1080 screenshots + probes archived (title/options/credits/highscore/gameplay/overlay;
      completion-overlay and full 14-shot set not captured; logs cover completion/score).
      Letterbox/backdrop, lightmap not flipped, glow, HUD scale and PlayOS labels verified.
- [x] `playos validate .` / `--installed`, `playos build --profile device` (musl) and
      `--profile desktop` pass with 0 warnings from our sources; `playos doctor` ok (sdk_manifest
      optional fail on workspace export).
- [~] Lifecycle verified on Ally: overlay open/close → BACKGROUND/FOREGROUND (audio pause/resume
      helper), background frame pumps Wayland; SIGTERM → save + `DONE` + `CAVE shutdown complete`,
      rc 0; overlay "Quit Game" lifecycle TERMINATE event path not navigated (parked).
- [x] Saves verified under `/data/profiles/default/saves/com.playos.sample-jungle-cave/`,
      loaded/resaved and persisted across relaunches; `CAVE_TEST` skips saves; second-profile
      isolation not separately exercised.
- [x] Docs updated (`docs/index.md`, `docs/memory-map.md` §4.9–§4.11, `mkdocs.yml`, `main.c`
      build note, this sprint §8/§12) and `mkdocs build --strict` clean.
- [x] Learnings written back to `playos-memorymap` (`G-###`/`INTENTS.md`/recipe; `check-map.sh`
      green) and `playos-raylib` skill note synced.

## 11. Risks, unknowns and mitigations

- **No nested render targets on PlayOS raylib.** `BeginTextureMode`/`EndTextureMode` are
  single-level; a 480×272 canvas RT would conflict with the 240×136 lightmap pass and the title
  interleaving. Mitigation: camera-scaling approach (§5.5) with no canvas RT; the lightmap is
  the only RT switch per frame. If the camera approach fails, restructure the title/light passes
  into sequential RT passes and record the reason.
- **Re-applying the screen camera after `EndTextureMode`.** PlayOS `EndMode2D`/`BeginMode2D`
  reset the modelview to identity + matrix (no stack); the light2d shim must call
  `BeginMode2D(cave_playos_screen_camera())` after `EndTextureMode` and the caller's subsequent
  glow/HUD/menu draws must stay under that camera. Verify in T4/T5/T11 screenshots (menu/hero/
  HUD/glow not mis-scaled, light spots aligned with torches/lanterns).
- **Render-target vertical flip.** PlayOS raylib FBO textures sample bottom-up; drawing the
  lightmap with `{0,0,w,h}` would flip lighting vertically. Mitigation: negative-height source
  rect in the composite; verify with lamp/torch position probes and a direct screenshot.
- **Blend exactness.** `BLEND_MULTIPLIED = (DST_COLOR, ONE_MINUS_SRC_ALPHA)` multiplies only if
  the lightmap alpha stays 1 (ambient alpha 255); additive falloff uses `(SRC_ALPHA, ONE)` with
  white RGB + alpha `(1-d)^2`. Verify with probes vs the Vita reference; the additive-only
  fallback is not equivalent — treat as failure if measured wrong.
- **XM playback under PlayOS raylib/miniaudio.** Compiled in (`SUPPORT_FILEFORMAT_XM 1`,
  `jar_xm_*` exported) but not yet measured on device. Mitigation: T6 verifies `CAVE audio …
  xmBytes=180963` and playback/loop; if broken, switch the PlayOS branch to the existing Vita
  OGG (`vita/audio/creepy_cavern_crawl.ogg`, embedded or staged under `assets/`) and re-verify.
- **`playos deploy` on 0.3.49 devd.** Old `playos-devd` lacks `games_deploy` (`not_a_dev_device`);
  the S94 CLI loop needs a rebuilt dev image (owner approval for image update/flash).
  Mitigation: manual ustar staging + old devd `games launch`/`logs` (documented §0/§5.9) for
  device evidence, with the CLI path marked verified only when the S94 image is available.
- **Audio/pacing on real hardware.** `eglSwapInterval(0)` + `SetTargetFPS(60)` pacing is
  sleep-based, not compositor-vsync; measure p50/p95 and frame drops with `playos-dev perf`.
  If pacing drifts or tearing is visible, evaluate the PlayOS backend pacing hook (shell uses
  `platform_playos_set_frame_pacing`; not part of the public SDK surface) as a recorded
  follow-up rather than hacking around it.
- **Fractional scaling (3.97× at 1080p).** Point-sampled pixel art gets an uneven 3/4-row texel
  pattern; this matches a blitted 480×272 canvas at 3.97× and existing PlayOS samples (800×450
  → 1080p). If review calls it out, document the alternative (integer 3× with larger bars, or
  bilinear final blit) as a follow-up; do not change `ZOOM`/logical layout.
- **Bitmap font scaling.** PlayOS raylib default font is the built-in bitmap font, drawn under
  the screen camera at ~4×; check legibility of tiny 7–8 px HUD labels in T11. Accept
  PSP-style pixel text; a TTF/UI font is a follow-up, not scope.
- **Lifecycle/background edge cases.** `TERMINATE` must exit within 2 s and save; backgrounded
  games must keep calling `EndDrawing()` or the compositor kills them; init's 500 ms SIGSTOP
  fallback must resume cleanly; `frame--` on background must not leak into test frame counts or
  `t`-driven animation. Verify overlay open/close, suspend/resume (`SUSPEND` event), shell Quit,
  and `SIGTERM` on desktop.
- **Display reconfigure.** `InitPlatform` uses the compositor size at boot and
  `platform_set_render_size` on later configure; computing camera scale/letterbox per frame
  handles HDMI hotplug/720p/4K. Verify on desktop resize and, if available, on Ally display
  change.
- **Baseline/working tree drift.** HEAD `d56ebcdbc` (sound off default) changes `TITLE_TEST`
  expected `music=0 sfx=1`; docs still quote 4884 lines/pre-sound-off behavior. Re-grep anchors
  at task start; preserve newer WIP; do not revert sound-off.
- **Repository/permissions.** Sample directory writable by implementer; `/home/psp/evidence`
  is not writable (`evidence-not-writable`) — use `/home/nikmes/playos-evidence/jungle-cave-playos/`.
  Avoid modifying `raylib-psp` root files; generated `build-*/` dirs are ignored.
- **Toolchain/host limits.** No `DISPLAY` on this host → desktop run needs xvfb/graphical
  session, or rely on emulator/Ally; QEMU/TCG cannot prove 60 fps; Vita/PSP toolchains may be
  unavailable — record build-level regressions honestly.
- **Sandbox/Landlock.** No new paths needed (art generated; save via storage API; audio
  `/dev/snd`; input via libplayos; Wayland via compositor). If the game fails to launch, read
  `playos-init`/game logs for denial lines instead of adding allowlist entries without a spec
  update + test.

## 12. Result

**Status (2026-12-26): implemented and verified on the ROG Ally dev image; sprint closed**
(T0–T12, T14–T16 `done`; T13 `blocked` on Vita toolchain permissions; T15 `done`).

**Shipped (same directory, same `main.c`, no separate source base/folder)**
- `CMakeLists.txt`, `manifest.json` (`com.playos.sample-jungle-cave`, `bin/game`, `gles3`,
  `x86_64`, api 1), `assets/icon.png` (copy of `vita/sce_sys/icon0.png`).
- `playos_compat.{h,c}`: PSP→PlayOS shims (`PSP_MODULE_INFO`/`PSP_MAIN_THREAD_ATTR`,
  `PSP_TEXTURE_*`, `PSP_SetTextureFormat`/`PSP_SetVsync` no-ops, `PSP_TextCacheCreate/Replay`),
  `cave_playos_screen_camera()`/`cave_playos_world_camera()`/`cave_playos_screen_bounds()`
  (full-bleed on near-16:9: `4.0×` at 1920×1080 cropping 1 logical px top/bottom; letterbox
  `min(w/480,h/272)` fallback for other aspects), `cave_playos_save_path()`,
  `cave_playos_log_startup()`, `cave_playos_set_pacing()`, SIGTERM/SIGINT quit flag.
- `rlpsp_light2d_playos.c`: 240×136 `LoadRenderTexture` lightmap, 64×64 falloff, additive RT +
  `BLEND_MULTIPLIED` composite over `cave_playos_screen_bounds()` with negative-height source
  rect anchored at logical row `y1` (unflip; `(272-y1)*th/272`), screen camera re-applied after
  `EndTextureMode`, additive fallback, `LIGHT2D … ready=1 fallback=0` log.
- `psp_counters_playos.c`: `PspCountersReset/Dump/Swap*` + `COUNT <tag> frames=N playos=1`.
- `main.c` `CAVE_PLAYOS` guards (final anchors in memory-map §4.10, current tree 5478 lines):
  headers/includes, save load/store via `playos_storage_get_saves_path()` +
  `playos_storage_atomic_write()`, `makeCaveCam` world camera, static lifecycle/audio helpers
  in main.c (`playos_handle_lifecycle`, `playos_audio_set_active`), init (`SetExitKey(KEY_NULL)`,
  signals, device pacing, startup log), loop condition + background cheap frame (freezes
  `frame`/`t`), draw-block screen-camera wrapping, PlayOS hint/credit labels, atlas unload +
  `CloseWindow(); return 0` + `CAVE shutdown complete`; shared `(void)frame` warning fix in
  `drawTitleScreen`.
- Device install: manual deterministic ustar (`manifest.json`, `bin/game`, `assets/icon.png`) into
  `/data/games/com.playos.sample-jungle-cave` on the `0.3.49` dev image (old devd lacks
  `games_deploy`; `playos deploy` → `not_a_dev_device`); `validate --installed` ok; library lists
  "Creepy Cavern Crawl". Device restored to the interactive build, physical xpad rebound,
  virtual pad destroyed.

**Verified on the Ally (dev image `0.3.49`, profile `default`)**
- `CAVE playos api=1 os=unknown device=ROG Ally RC71L_RC71L window=1920x1080`;
  `LIGHT2D target 240x136 downscale=2 ready=1 fallback=0`; `CAVE lights ready=1 … lights=44 glow=5`;
  `CAVE audio jump=1 coin=1 music=1 thunder=0 xmBytes=180963` (ALSA 48000 stereo, STREAM 2158986 frames).
- 60 fps: device pacing via `platform_playos_set_frame_pacing(VSYNC, 60)` + `SetTargetFPS(0)`;
  `FRAME n fps 60`; `CAVE_TEST` 600 f `16.672 ms / 59.98 fps`; `TITLE_TEST` 150 f
  `16.691 / 59.91`; clean interactive run `16.668 / 59.99`; `playos-dev perf` game fps_avg 60,
  p50 16 ms, p95 20 ms, p99 20 ms, max 21 ms, CPU 4%, RSS 39.7 MB; `CAVE_LIGHTS=0` arm
  `16.659 / 60.03` and no `LIGHT2D` log.
- Fixed-seed parity (`0x5EED1234u`): device vs desktop `CAVE_TEST` shared lines identical;
  device `TITLE_TEST` states 0→3→0→2→0→4, `music=0 sfx=1` from frame 40, `CAVE start run seed=…`.
- Saves: seeded `(1234,7)` loaded (`CAVE highscore loaded score=1234 cave=7 path=…`), HIGH SCORE
  screen `001234 / BEST CAVE 07`, resaved `(1234,7)` at exit under the profile saves path;
  `CAVE_TEST` skips saves.
- Lifecycle/input: virtual pad `SOUTH` start, `DPAD_Y`/`DPAD_X` axes navigate/move, `WEST`
  shoot; `KEY_PROG1` uinput keyboard toggles the PlayOS overlay (`reserved button 0x94 action=1`,
  `CAVE lifecycle event=BACKGROUND`/`FOREGROUND`); `playos-dev games terminate` (SIGTERM) exits
  cleanly (`DONE` + `CAVE shutdown complete`, rc 0); desktop SIGTERM clean.
- Screenshots (`playos-dev shot`, 1920×1080): title, options (MUSIC OFF/SOUND FX OFF), credits,
  HIGH SCORE (001234/BEST CAVE 07), gameplay, overlay; probes: lamp 240.3 vs dark 19.6 (12.2×),
  title torch 102.6 vs dark 20.8 (4.9×); full-bleed 4× scale with smooth edge columns to
  x=0/1919 (follow-up fix 2026-12-27); HUD border = 4 px.
- Emulator: `build-emulator.sh` PASSED (autostart, manifest/exec/sandbox checks, compositor
  rendered; QEMU/TCG boot/schema only).
- PSP regression: default / `CAVE_TEST` / `TITLE_TEST` 0 warnings; PSP-preprocessed `main.c`
  1,307,139 B (current 5478-line tree; 1,304,298 on the 5394-line tree) with 0 `CAVE_PLAYOS`/`playos_`/`cave_playos_` tokens. Vita regression not rerun
  (`/home/psvita/vitasdk` + v2d permission-denied); no Vita sources changed.

**Implementation deviations from the plan (recorded)**
- Pacing uses the exported PlayOS backend hook `platform_playos_set_frame_pacing(VSYNC, 60)` with
  `SetTargetFPS(0)` on device (`cave_playos_set_pacing`); `SetTargetFPS(60)` measured ~55.6 fps
  from nanosleep overshoot on the Ally. Desktop keeps `SetTargetFPS(60)`.
- `FRAME n fps` on PlayOS uses a wall-clock 60-frame window instead of raylib `GetFPS` (which reads
  low when sampled once per 60 frames); the HUD uses the same wall-clock 60-frame rate
  (`playos_hud_fps`) and shows `60 FPS` (follow-up fix; earlier screenshots showed 57–58 from
  `GetFPS` despite a 60.0 fps average).
- Lifecycle polling/audio-state helpers live in `main.c` (`playos_handle_lifecycle`,
  `playos_audio_set_active`) because they need file-static save/audio state; compat provides
  signals, cameras, pacing, save path, startup log and text cache.
- `CMakeLists.txt` defines `CAVE_PLAYOS_DEVICE` when the profile is not desktop (selects the
  backend pacing path in `cave_playos_set_pacing`) and defines `CAVE_TEST`/`TITLE_TEST` only when
  ON (main.c tests use `#if defined(...)`, so `=0` would have enabled them).
- `drawTitleScreen` gained `(void)frame;` (pre-existing WIP warning after hint lines were removed);
  shared codegen otherwise unchanged.
- Edge artifact follow-up (2026-12-27): the initial build letterboxed 1920×1080 at scale 3.9706
  with ~7 px side margins; the 512-logical-wide parallax layers put an adjacent pixel-art texel
  into each margin (a bright/dark vertical strip blending with the parallax, reported on the
  Ally). Fixed by full-bleed scaling on near-16:9 (§5.5: 4× integer at 1080p, no margins) and
  by compositing the 240×136 lightmap over `cave_playos_screen_bounds()` with the source rect
  anchored at logical row `y1`; the backdrop gradient also covers the visible bounds. Desktop
  repro via `CAVE_WINDOW=1920x1080` under Xvfb; Ally title and gameplay shots show smooth
  columns to the screen edge (no step at logical x=0/480).

**Concurrent WIP note (2026-12-26, after the sprint build was validated)** — the owner committed/continued title-screen
and procedural-thunder work while this sprint ran (HEAD `8f339028c` and an uncommitted title/thunder
WIP; `main.c` moved 5391 → 5478 lines). All `CAVE_PLAYOS` guards survived; the PlayOS port was
rebuilt on the 5478-line tree (0 warnings; device binary sha256 `440076df…`), desktop `CAVE_TEST`
16.662 ms / 60.02 fps, Ally launch `thunder=0 xmBytes=180963`, `STATS 16.668 / 60.00`, clean exit.
The owner WIP compiles its procedural thunder SFX out on PlayOS (`!defined(CAVE_PLAYOS)`); evidence
logs before that WIP show `xmBytes=180963` without the `thunder` field. `assets/icon.png` is ignored by
the repo `psp-tests/**/*.png` rule — commit it with `git add -f`.

**Parked / accepted differences**
- Vita regression rerun blocked on `/home/psvita` toolchain permissions (PSP clean; Vita code
  paths untouched by the PlayOS guards).
- Overlay "Quit Game" lifecycle `TERMINATE` event not navigated (overlay started before the
  virtual pad existed); SIGTERM clean exit verified. `SUSPEND`/`RESUME` event path implemented but
  not exercised on hardware; overlay `BACKGROUND`/`FOREGROUND` verified.
- S94 `playos deploy/run/logs` CLI path not verified on `0.3.49` old devd (manual ustar staging
  used); needs a dev image rebuilt with the current `playos-devd`.
- Screenshot set: 6 Ally shots (title/options/credits/highscore/gameplay/overlay); completion
  overlay and the full 14-shot/desktop set not captured (completion verified via logs).
- Human checks parked: audible XM/WAV quality, physical-controller feel, tone/motion, second
  profile save isolation, HDMI/720p/4K display reconfigure on hardware, optional
  `CAVE_LIGHT_DOWNSCALE=3` arm, gl43 device variant, production image rebuild.
- Evidence archive: `/home/nikmes/playos-evidence/jungle-cave-playos/` (logs, screenshots,
  `probes.txt`, README).

## 13. Follow-ups

- Rerun the Vita regression (`cmake --build build-vita`, `check_vpk.py`, `check_no_gl.sh`) with
  `VITASDK`/`V2D_DIR` readable; confirm 0 warnings and 0 `CAVE_PLAYOS` tokens in the Vita-preprocessed
  source.
- Verify the S94 `playos deploy/run/logs` end-to-end path on a dev image rebuilt with the new
  `playos-devd`, then re-stage the game through the CLI.
- Exercise the overlay "Quit Game" lifecycle `TERMINATE` and `SUSPEND`/`RESUME` paths with a
  physical controller/Armoury CTA; confirm audio mute/resume audibly.
- Human checks: XM/WAV audio quality, physical-controller feel, display modes (720p/4K/HDMI
  hotplug), second-profile save isolation, `CAVE_LIGHT_DOWNSCALE=3` arm, `gl43` variant.
- Ship the game as a first-boot PlayOS library title (Buildroot package or `playos-samples`
  entry copying `bin/game`, `manifest.json`, `assets/icon.png` to
  `/usr/share/playos/games/<id>/`) once the SDK build is stable; optional production image rebuild.
- `.gpk` packaging/signing and store publication (PlayOS S93/S24) for release distribution.
- Cloud services (leaderboards/achievements via `playos_cloud.h` + manifest definitions) if
  wanted later.
- Optional UI font (TTF) / hint-glyph polish and 2× native art (same open item as Vita).
- `CAVE_PROFILE`/`playos_perf.h` frame telemetry integration if per-scene metrics are wanted.
- PSP/Vita sprint-001 T10 PSP hardware parity log (unchanged dependency).
