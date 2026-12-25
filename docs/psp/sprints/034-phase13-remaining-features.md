# Sprint 034 (P13-S11) — Remaining features and drop list

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S11 |
| Branch / base commit | `master` @ `8870cdac2` (readiness; 033 closed; 032 closed; 031/158/159 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged; 4 PRXs built (`NATIVE=1`) and run 600 frames on Lane B (`sprite_button` rebuilt; `sprite_explosion`, `to_image`, `spectrum_visualizer` new) |
| Tasks | 6/6 done |
| Status | **Closed** — 2026-12-25. 6 feature rows + 12 drops resolved: `textures_sprite_button` re-verified (`2427e1c8…` ×2, identical to 2026-12-17), `textures_sprite_explosion` ported (`2bf3067f…` ×2), `textures_to_image` ported via sample-local readback (`0544df11…` ×2), `audio_spectrum_visualizer` G9 rewrite ported (`e3dd977b…` ×2), `core_clipboard_text` and `textures_clipboard_image` dropped (no PSP clipboard; `G6` closed), 12 drop reasons recorded; ledger 137/227 ported, 10 possible, 45 blocked, 35 drop (textures 32/0/0/1, core 30/0/5/14, audio 10/0/1/0); no library/driver change; evidence `/home/psp/evidence/p13s11/` |

## 0. Handover

**Situation.** The remaining-feature rows are the input/asset/clipboard/
readback tail of the corpus: `textures_sprite_button` (ledger already
records it ported 2026-12-17), `textures_sprite_explosion` (`G1` pointer +
`G3` `explosion.png` asset from P13-S8), `core_clipboard_text` and
`textures_clipboard_image` (`G6` clipboard), `textures_to_image` (`G7`
texture readback), and — assigned here by P13-S16 / the Phase 13 audio table
— `audio_spectrum_visualizer` (G9 closed; CPU FFT + `DrawRectangle` bars
rewrite). The 12 drop rows are touch-only/desktop-only samples (4 touch-only,
8 desktop-only) that need one-line reasons recorded. This sprint finalizes
those verdicts and updates the ledger; the all-corpus close is P13-S18 (160),
not P13-S13.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — gates
   `G1`/`G3`/`G6`/`G7`, wave W4 and the drop list; the relevant rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S8 (031)](031-phase13-oversize-assets.md) (`explosion.png`),
   [P13-S1 (024)](024-phase13-harness-and-tier-a.md)/[P13-S2 (025)](025-phase13-texture-paths.md)
   (harness/capture), [P13-S3 (026)](026-phase13-input-remap-and-core-slice.md)
   (sample-local pad/nub mapping).
3. Current driver/library capability facts for clipboard (`G6`) and texture
   readback (`G7`) from code/probes — do not rely on old Phase 13 notes.
4. `examples/textures/textures_sprite_button.c`, `textures_sprite_explosion.c`,
   `textures_to_image.c`, `examples/core/core_clipboard_text.c`,
   `examples/textures/textures_clipboard_image.c` and resources.

**First action.** Re-verify `textures_sprite_button` (rebuild + run + fresh
captures), then port `textures_sprite_explosion` (staged `explosion.png`,
`boom.wav`, click schedule), `textures_to_image` (sample-local readback),
and `audio_spectrum_visualizer` (6 s excerpt + CPU bars). Then record the two
clipboard drops and the 12 drop reasons, update the ledger and close.

**Readiness audit (2026-12-25).** Verified on `e5c517ddb` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; default libraries unchanged (`libraylib.a`
Lane B `d61e1e8a8c9cf2dd`, Lane A `cf75fa50c0365f39`); lanes A/B free; evidence
`/home/psp/evidence/p13s11/readiness-summary.md`. No device run in the review.

- **Scope:** 6 feature rows (the 5 listed + `audio_spectrum_visualizer`) + 12
  drops. `audio_spectrum_visualizer` was assigned to 034 by P13-S16 and the
  Phase 13 audio table/ledger; without it the sample has no owning sprint.
- **G6 clipboard — unsupported, no PSP backend.** `src/platforms/rcore_psp.c:350`
  `SetClipboardText` logs "not implemented"; `:357` `GetClipboardText` the
  same and returns NULL; `:579` `GetClipboardImage` returns a zeroed `Image`
  ("A PSP has no clipboard"). Both clipboard rows → **drop**.
- **G7 texture readback — API blank, framebuffer readback works.**
  `LoadImageFromTexture` → `rlReadTexturePixels` (`src/platforms/rl_native.c:259`)
  allocates a zeroed buffer and warns "Texture data readback not available on
  this platform, buffer left blank". `glReadPixels` on a bound framebuffer
  works (`pspguNativeReadPixels`; `rtt_probe` MODE=readback PASS; P13-S10
  `mouse_painting` read a 320×180 5650 canvas back into a valid PNG). →
  `textures_to_image` **port** via sample-local readback; raylib API path is a
  follow-up.
- **G1 pointer:** sample-local nub→mouse remap in `psp_input.h` (virtual
  800×450 pointer, rest at (400,225), press schedule); `textures_sprite_button`
  evidence (2026-12-17) logged `BUTTON` state 1→2→1 with `action=1`.
- **G3 asset:** `psp-tests/samples/textures/sprite_explosion/resources/explosion.png`
  is 256×256 RGBA (0.25× premultiplied LANCZOS, sha `7803c9c7…`, alpha 0..255),
  tracked in git; upload 8888 = 262,144 B (free after font 916,992 B).
- **Audio/libmeaudio:** `src/libraylib.a` exports `LoadWave`,
  `LoadWaveFromMemory`, `WaveFormat`, `LoadAudioStream`, `UpdateAudioStream`,
  `PlayAudioStream`, `IsAudioStreamProcessed`,
  `SetAudioStreamBufferSizeDefault` and `drmp3_*`; `src/raudio.o` contains
  "WAVE: Failed to load MP3 data" (MP3 decode compiled in;
  `SUPPORT_FILEFORMAT_MP3=1` default — the `=0` block is the
  `PSP_COOKED_ONLY=1` profile). `WaveFormat` has a PSP_AUDIO_MEAUDIO path
  (16-bit mono supported). `sound_loading.log`: `AUDIO: PSP callbacks=434
  callbacks_per_sec=41 rest_min=960 rest_max=1024 errors=0`, `meaudio stats
  rc=0 backend=2 blocks=735 underruns=0 clips=0`.
- **`audio_spectrum_visualizer` memory fact.** `country.mp3` is 93.60 s,
  44.1 kHz stereo (ffprobe) ≈ 4,127,616 frames; `LoadWave` MP3 decodes to
  stereo float32 (33,020,928 B) and `WaveFormat(..., 44100, 16, 1)` allocates
  the mono s16 result (8,255,232 B) before freeing → **peak ≈ 41.3 MB**.
  Lane A partition 2 free idle is 25.1 MB (Lane B 57.6 MB), and the largest
  declared heap in the corpus is 8192 KB → the full load cannot run on Lane A
  and is out of pattern on Lane B. **Plan:** stage a 6 s excerpt
  `country_6s.mp3` from the start of the same track (same encoding, new
  staged asset + provenance; original untouched) → decoded stereo f32
  2,116,800 B, mono s16 529,200 B, peak ≈ 2.8 MB; heap
  `PSP_HEAP_SIZE_KB(8192)`; fidelity note: 6 s loop rather than 93.6 s.
  Fallback if the excerpt is rejected: `drop` with the memory reason.

**6-row plan** (mechanisms and VRAM/heap math in the evidence file):

| row | plan | expected |
|---|---|---|
| `textures_sprite_button` | already ported 2026-12-17; evidence `p13-ports/sprite_button_{1,2}.raw` 391,734 B IDENTICAL sha `2427e1c8…`, log has BUTTON states + audio stats + `DONE frames 600`; T1 rebuilds and re-runs for fresh `p13s11/` evidence | re-verified, `ported` |
| `textures_sprite_explosion` | port: 480×272 + 800×450 virtual; explosion.png 256×256 RGBA at 8888 (262,144 B); `boom.wav` 22050 Hz 8-bit mono staged; audio device pattern (`sound_loading`); scheduled LEFT clicks at frames 60 and 540 (center 400,225) so frame 599 is mid-explosion; logs `EXPLOSION` + audio stats + `DONE` | **port** |
| `textures_to_image` | port with sample-local readback: `raylib_logo.png` 256×256 RGB → 5650 texture (131,072 B) → draw 1:1 into 256×256 8888 target (401,408 B with depth, free 515,584) → `glReadPixels` while bound + row flip → recreate 5650 texture → draw centred (272,97) + text (300,370,10); Makefile `-DRLPSP_NATIVE=1 -I$(CURDIR)/../../../../src` + `rlpsp_native_gl.h` (P13-S10 pattern); `TOIMAGE ... sum=…` marker | **port** |
| `core_clipboard_text` | no system clipboard; stubs return NULL | **drop** |
| `textures_clipboard_image` | no system clipboard; `GetClipboardImage` returns empty | **drop** |
| `audio_spectrum_visualizer` | G9-policy rewrite: keep CPU FFT/smoothing/history; drop shader + 800×450 `rtBufferA` (cannot fit) + 512×1 FFT texture; draw 512 bins as `DrawRectangle` bars (white bg, black bars from the bottom, 800×450 virtual frame; shader cell/bar widths approximated, fidelity note); audio via `InitAudioDevice`/`LoadWave(country_6s.mp3)`/`WaveFormat(44100,16,1)`/`LoadAudioStream`/`PlayAudioStream`/`UpdateAudioStream` for audible playback; deterministic visuals from a fixed 735 samples/frame wave cursor into a 1024-sample FFT window; `GetTime()`→`frame/60`; heap 8192 KB; audio `callbacks/errors=0` line + listening note | **port** (rewrite) |

**12 drops verified** (status/portability stay `pending | drop`; T5 writes the
specific one-line reason): touch-only `core_input_gestures`,
`core_input_gestures_testbed`, `core_input_multitouch`,
`core_input_virtual_controls` (touch/gesture APIs, no touchscreen);
desktop-only `core_automation_events`, `core_drop_files`, `core_highdpi_demo`,
`core_highdpi_testbed`, `core_monitor_detector`, `core_window_flags`,
`core_window_should_close`, `core_window_web` (automation events, OS file
drop, monitor DPI/monitors, desktop window flags/close event, Emscripten web
sample).

**Expected ledger outcome:** `sprite_explosion` and `to_image` blocked→ported;
both clipboard rows blocked→drop; `audio_spectrum_visualizer` possible→ported;
`sprite_button` re-verified → **137 ported, 10 possible, 45 blocked, 35 drop**
(137+10+45+35 = 227); textures 32/0/0/1; core 30/0/5/14; audio 10/0/1/0.
Gates: `G6` closed by verdict (drops); `G7` resolved for its sample by
sample-local readback (API path remains a follow-up); `G3` asset consumed;
`G1` sample-local remap; `G9` policy applied to the spectrum rewrite.

**Harness corrections.** `run_sample.sh` hardcodes Lane A — use the Lane B
procedure (same as 032/033, Commands block below). `pspgu-build.sh --check`
reports `b64`, not `b63`. Assets: `boom.wav` → `sprite_explosion/resources/` +
hostfs; `raylib_logo.png` → `to_image/resources/` (`git add -f`, `.gitignore:153`)
+ hostfs; `country_6s.mp3` → `audio/spectrum_visualizer/resources/` +
hostfs; `explosion.png` (tracked) → hostfs; `button.png`/`buttonfx.wav` and
`country.mp3` already on hostfs. Audio acceptance needs the `AUDIO:` line and
a listening note. Determinism: fixed 1/60, schedules, fixed FFT cursor, no
`GetTime`/`GetFrameTime`, no `DrawFPS`.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/<category>/<name>/` with provenance notes.
- **No driver/renderer/library change.** Missing platform feature
  (clipboard/readback/input mapping) is recorded `drop`/`blocked` with reason
  and trigger; do not add features or edit `tools/pspgu/`.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s11/`.
- **Audio acceptance.** Audio ports log the backend `AUDIO:` stats line
  (`callbacks=… errors=0`) and record a listening note naming what was heard
  (`audio_spectrum_visualizer`, `textures_sprite_explosion`,
  `textures_sprite_button` re-run).
- **Drop discipline.** Every drop has a one-line reason in Phase 13/ledger;
  no silent removal or renumbering.
- **Ledger discipline.** Update rows/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s11

# after creating a port under psp-tests/samples/<cat>/<name>/:
make -C psp-tests/samples/<cat>/<name> clean
make -C psp-tests/samples/<cat>/<name> NATIVE=1
cp psp-tests/samples/<cat>/<name>/<name>.prx "$HOSTFS/<name>.prx"
# staged assets go flat in "$HOSTFS/resources/" and in the sample resources/ dir
# (png assets need `git add -f`; .gitignore:153)

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S11 remaining features" > /home/psp/evidence/p13s11/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s11/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s11/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the verified
Lane B procedure. Sample pattern: `TARGET = <name>`; `include ../../Makefile.inc`.

**Do not touch.** `examples/`, driver `tools/pspgu/*`, library/input/RTT
core code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve the remaining feature rows and the 12 drop rows: re-verify
`textures_sprite_button`, port `textures_sprite_explosion` (with `G1`/`G3`),
port `textures_to_image` (sample-local readback), port
`audio_spectrum_visualizer` as a G9-policy rewrite (CPU FFT + `DrawRectangle`
bars, 6 s excerpt), record explicit `drop` verdicts for the two clipboard
rows based on verified capability, and document every drop reason with
consistent ledger totals.

## 2. Why now

These are the last non-shader/non-model rows in the corpus. Several are
already done or blocked by genuinely unfixable platform differences; this
sprint prevents stale/incorrect ledger states and gives P13-S18 a clean
exit audit.

## 3. Scope

**In:** `psp-tests/samples/core|textures|audio/**` (new copies/resources/
provenance for the 6 feature samples, including
`psp-tests/samples/audio/spectrum_visualizer/`), sample-local input/harness
fixes, the 6 s `country` excerpt staged for the spectrum visualizer,
ledger/Phase 13 table updates, docs/evidence.

**Out:** `examples/`, driver/renderer/library/platform changes, new
clipboard/readback features, new sample ports outside the listed rows,
`examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` verified; sample harness builds.
- [x] `explosion.png` transformed asset from P13-S8 available (256×256 RGBA,
      tracked in `psp-tests/samples/textures/sprite_explosion/resources/`).
- [x] Current `G6`/`G7` capability and sample-local `G1` remap verified from
      code (`rcore_psp.c` clipboard stubs, `rl_native.c:259`
      `rlReadTexturePixels`, `psp_input.h`).
- [x] Ledger rows and existing `textures_sprite_button` evidence archived
      (`/home/psp/evidence/p13-ports/sprite_button.{log}`, captures 391,734 B
      identical sha `2427e1c8…`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the 6 feature rows and 12 drop rows.** Confirm ledger/evidence state for `textures_sprite_button` (already ported), `textures_sprite_explosion`, `core_clipboard_text`, `textures_clipboard_image`, `textures_to_image`, `audio_spectrum_visualizer`; verify `G1`/`G3`/`G6`/`G7`/audio capability; list the 12 touch/desktop drops with reasons. | `done` | audit table for all 18 rows with current evidence/capability; no code change | `/home/psp/evidence/p13s11/t0-audit.md`; `readiness-summary.md` |
| T1 | **Resolve input/asset rows.** Re-verify or re-capture `textures_sprite_button` (two identical captures/build marker); port `textures_sprite_explosion` using the S8 asset and sample-local pad/nub remap, capturing twice; if blocked, record gate/trigger. | `done` | both ported, each 60 fps, `DONE frames 600`, two identical 391,734 B captures: `textures_sprite_button` `2427e1c862ed977f…` (same hash as 2026-12-17; `BUTTON` state 1→2→1 action=1; meaudio stats blocks=735 underruns=0 clips=0) and `textures_sprite_explosion` `2bf3067f1a7a091b…` (clicks at frames 60/560, mid-explosion frame 3,2 at frame 600; audio blocks=779 underruns=0 clips=0) | `psp-tests/samples/textures/{sprite_button,sprite_explosion}/`; `/home/psp/evidence/p13s11/{sprite_button,sprite_explosion}.log`, `*_1.raw`, `*_2.raw` |
| T2 | **Resolve clipboard rows.** Verify whether `G6` clipboard exists in the current platform/driver; if supported, port `core_clipboard_text`/`textures_clipboard_image`; otherwise mark `drop` (or `blocked` with explicit trigger) and record the reason. | `done` | both **drop**: no system clipboard on PSP; `SetClipboardText`/`GetClipboardText` stubs return NULL, `GetClipboardImage` returns an empty image (`rcore_psp.c:350,357,579`); `G6` closed by verdict; ledger rows updated | `t0-audit.md`, ledger |
| T3 | **Resolve texture readback row.** Verify current `G7` texture-readback capability; if supported, port `textures_to_image` and capture twice; otherwise mark `drop`/`blocked` with the exact missing capability/trigger. | `done` | raylib API blank (`rlReadTexturePixels` zeroed buffer), framebuffer readback works → ported with sample-local readback: `TOIMAGE readback 256x256 nonzero=48226 sum=35735466`, recreated texture upright (logo black thirds match source), 60 fps, two identical captures `0544df11abe21f7c…`; ledger `ported`, `G7` API follow-up recorded | `psp-tests/samples/textures/to_image/`; `/home/psp/evidence/p13s11/to_image.log`, captures |
| T4 | **Port `audio_spectrum_visualizer` (G9 rewrite).** Keep the sample CPU FFT; drop the shader + 800×450 render target; draw the bars with `DrawRectangle`; play the 6 s `country_6s.mp3` excerpt through `AudioStream`; fixed per-frame FFT cursor for a deterministic capture; heap 8192 KB; log FFT + audio stats and a listening note. | `done` | ported: 60 fps, two identical captures `e3dd977b6b724042…`; log shows `WAVE: Data loaded successfully (44100 Hz, 32 bit, 2 channels)`, `SPECTRUM wave 265007 frames 44100 Hz 16 bit 1 ch history 45`, bars 153 columns/14,105 px, `FRAME 60 peak 1.000`, `AUDIO: meaudio stats rc=0 backend=2 blocks=866 underruns=0 clips=0`, `AUDIO: stream writes=434 frames=444416`, `DONE frames 600`; listening: 6 s `country` excerpt played over the stream, backend 0 underruns/0 clips (headless run; not audited by ear beyond the backend stats) | `psp-tests/samples/audio/spectrum_visualizer/`; `/home/psp/evidence/p13s11/spectrum_visualizer.log`, captures |
| T5 | **Drops, ledger and docs close.** Record one-line reasons for all 12 drops (4 touch-only, 8 desktop-only); verify ledger totals/category tables and Phase 13 page; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | all 18 rows resolved; ledger 137+10+45+35 = 227 (core 30/0/5/14, textures 32/0/0/1, audio 10/0/1/0); Phase 13 page updated; `mkdocs build --strict` PASS; no library/driver diff; lanes A/B free; evidence `/home/psp/evidence/p13s11/` | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.
- 2026-12-25 — readiness review on `e5c517ddb` + driver `b64`
  (`4903f2d0…`) + libmeaudio `595b84f`; default libraries unchanged; lanes
  A/B free; scope reconciled to 6 feature rows + 12 drops (added
  `audio_spectrum_visualizer`, assigned to 034 by P13-S16); capability facts
  verified from code (clipboard stubs → 2 drops; `rlReadTexturePixels` blank
  but framebuffer `glReadPixels` works → `textures_to_image` sample-local
  readback; `explosion.png` tracked 256×256 RGBA; MP3 `LoadWave` + stream API
  in the default library; `country.mp3` full decode peaks ~41.3 MB → 6 s
  excerpt plan); expected ledger 137/10/45/35; Lane B harness corrections;
  task added for the spectrum rewrite (T4; close renumbered T5); evidence
  `/home/psp/evidence/p13s11/readiness-summary.md`; preconditions checked;
  Status → ready for implementation; no code change.

- 2026-12-25 — implementation on `8870cdac2` + driver `b64` (`4903f2d0…`)
  + libmeaudio `595b84f`; default libraries unchanged; 4 samples built
  `NATIVE=1` with zero warnings and run 600 frames on Lane B at 60 fps, each
  with two identical 391,734 B captures:
  - `textures_sprite_button` re-verified (no code change): capture
    `2427e1c862ed977f…` ×2 — identical to the 2026-12-17 evidence; log shows
    `BUTTON` hover→press→release (`state=1/2/1`, `action=1` at frame 90) and
    `AUDIO: meaudio stats rc=0 backend=2 blocks=735 underruns=0 clips=0`.
  - `textures_sprite_explosion` ported (new `main.c`/`Makefile`, `boom.wav`
    staged; `explosion.png` 256×256 RGBA at 8888 262,144 B; VRAM free 654,848):
    nub pointer + LEFT clicks at frames 60 and 560, capture at frame 600 shows
    mid-explosion frame 3,2 (411 non-background px at the centre); audio
    `meaudio stats rc=0 backend=2 blocks=779 underruns=0 clips=0`; capture
    `2bf3067f1a7a091b…` ×2.
  - `textures_to_image` ported (new `main.c`/`Makefile` with
    `-DRLPSP_NATIVE=1 -I../../../../src`; `raylib_logo.png` 256×256 RGB staged
    5650 131,072 B; VRAM free 785,920): sample-local readback renders the
    texture 1:1 into a 256×256 8888 target (401,408 B), reads it with
    `glReadPixels` while bound, flips the rows and recreates the 5650 texture;
    `TOIMAGE readback 256x256 nonzero=48226 sum=35735466`; logo orientation
    verified against the source (black-pixel thirds match); capture
    `0544df11abe21f7c…` ×2.
  - `audio_spectrum_visualizer` ported as a G9-policy rewrite (new
    `psp-tests/samples/audio/spectrum_visualizer/`): CPU FFT + 256 one-pixel
    `DrawRectangle` bars (153 bar columns, 14,105 px), shader and 800×450 RT
    dropped; staged `country_6s.mp3` (6.03 s, 97,010 B, sha `0eb74a0c…`,
    excerpt from the start of the unchanged `country.mp3`); heap 8192 KB; FFT
    window advances 735 samples/frame for determinism while the `AudioStream`
    plays (stream writes=434 frames=444416, backend blocks=866 underruns=0
    clips=0, errors=0); VRAM free 916,992; capture `e3dd977b6b724042…` ×2.
  - `core_clipboard_text` and `textures_clipboard_image` recorded **drop**
    (PSP has no system clipboard; stubs return NULL/empty; `G6` closed).
  - 12 drop rows given one-line reasons (4 touch-only, 8 desktop-only).
  Ledger 137/10/45/35; Phase 13 page updated; `mkdocs build --strict` PASS;
  evidence `/home/psp/evidence/p13s11/final-summary.md`; lanes unlocked;
  Status → closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 6 feature rows + 12 drop rows resolved with evidence/reason | 6 resolved (4 ported/re-verified, 2 drop) + 12 drop reasons | T0–T5 |
| parity | no renderer/driver/library change; other gates unaffected | no platform/driver/library diff; only sample dirs + docs (+ staged assets) | T5 |
| docs | ledger/totals consistent; `mkdocs --strict` | 137+10+45+35 = 227; `mkdocs build --strict` PASS | T5 |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 6 feature + 12 drop rows | rows classified | 6 feature + 12 drops (2 clipboard drop) | T0 `t0-audit.md` |
| verify | `NATIVE=1`, b64 | `textures_sprite_button` | capture/hash, fps | 391,734 B ×2, `2427e1c8…`, 60 fps | T1 (same as 2026-12-17) |
| port | `NATIVE=1`, b64 | `textures_sprite_explosion` | capture/hash, fps | 391,734 B ×2, `2bf3067f…`, 60 fps; audio blocks=779 underruns=0 | T1 |
| port | `NATIVE=1`, b64 | `textures_to_image` | capture/hash, fps | 391,734 B ×2, `0544df11…`, 60 fps; readback nonzero=48226 | T3 |
| port | `NATIVE=1`, b64 | `audio_spectrum_visualizer` | capture/hash, fps, audio | 391,734 B ×2, `e3dd977b…`, 60 fps; stream writes=434, blocks=866 errors=0 | T4 |
| close | — | ledger | resolved rows | 137 ported / 10 possible / 45 blocked / 35 drop | T5 |

## 8. Exit criteria

- [x] Every listed feature row (6, including `audio_spectrum_visualizer`) is
      `ported` with build marker + two identical captures or `drop`/`blocked`
      with an explicit gate/feature and trigger; audio rows include the
      `AUDIO:` callbacks/errors line and a listening note.
- [x] All 12 drop rows have one-line reasons recorded; ledger and Phase 13
      totals are consistent (137/10/45/35).
- [x] Existing `textures_sprite_button` evidence is re-verified; no renderer/
      driver/library change; docs strict; evidence archived; lanes free.

## 9. Result

**6 feature rows + 12 drops resolved; 4 samples ported/re-verified (all
60 fps, two identical 391,734 B captures each), 2 clipboard drops, 12 drop
reasons recorded.** `textures_sprite_button` re-verified with the same capture
hash as 2026-12-17 (`2427e1c8…`); `textures_sprite_explosion` ported
(`2bf3067f…`), `textures_to_image` ported via sample-local readback
(`0544df11…`), `audio_spectrum_visualizer` ported as a G9 rewrite
(`e3dd977b…`). Ledger: **137 ported, 10 possible, 45 blocked, 35 drop**
(137+10+45+35 = 227); textures 32/0/0/1, core 30/0/5/14, audio 10/0/1/0.

Gates: `G6` closed by verdict (PSP has no system clipboard — both clipboard
rows dropped); `G7` resolved for its only sample via sample-local framebuffer
readback (`LoadImageFromTexture`/`rlReadTexturePixels` remains blank — Phase 6
follow-up); `G3` `explosion.png` consumed; `G9` policy applied to the spectrum
rewrite (shader + 800×450 RT dropped, CPU FFT + `DrawRectangle` bars, 6 s
`country_6s.mp3` excerpt because the full 93.6 s decode peaks ~41 MB).

Audio evidence: `textures_sprite_button` (buttonfx, blocks=735/underruns=0),
`textures_sprite_explosion` (boom.wav, blocks=779/underruns=0/clips=0),
`audio_spectrum_visualizer` (6 s country excerpt, stream writes=434
frames=444416, blocks=866/underruns=0/clips=0, errors=0). Listening notes:
the boom and the country excerpt are played through the device audio backend;
the headless runs confirm clean backend stats, not an ear check.

Evidence: `/home/psp/evidence/p13s11/` (`t0-audit.md`, `readiness-summary.md`,
`final-summary.md`, per-sample logs and two raw captures).

## 10. Follow-ups

- `G6` is closed by verdict (PSP has no system clipboard); the two clipboard
  rows stay `drop` unless a platform clipboard ever appears.
- `G7` raylib API (`LoadImageFromTexture`/`rlReadTexturePixels`,
  `src/platforms/rl_native.c:259` returns a zeroed buffer) remains a Phase 6
  follow-up; the only sample (`textures_to_image`) is ported with sample-local
  framebuffer readback (`glReadPixels` while bound).
- Audio listening: the three audio runs log clean backend stats
  (`callbacks/underruns/clips`); an ear check of `boom.wav`, `buttonfx.wav`
  and the `country_6s.mp3` excerpt is still worth doing on a device session.
- The all-corpus exit audit and Phase 13 close is P13-S18 (160), not this
  sprint.
