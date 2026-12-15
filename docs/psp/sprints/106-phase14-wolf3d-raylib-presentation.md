# Sprint 106 (P14-S7) — Wolfenstein 3D: build it, then present it through raylib

| | |
|---|---|
| Roadmap phase | [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) |
| Sprint | P14-S7 |
| Branch / base commit | `master` @ `ec073ae0`; driver pspgu `b43` (`09356e90…`) |
| Started / closed | 2026-12-06 (written) / 2026-12-15 (dropped) |
| Build number(s) | port outside the repo: `/home/psp/wolf3d-psp`; no library change expected |
| Tasks | **dropped** — 3/8 completed (T0, T1, T6); T2–T5 and T7 abandoned |

**Status: dropped 2026-12-15.** Sprint 106 (P14-S7) is abandoned at the user's request; do not
resume or spend further work. T0, T1 and T6 remain historical evidence only. The local port at
`/home/psp/wolf3d-psp` stays outside this repository and is not maintained.


## 0. Handover

**Situation.** `DanS2D/Wolfenstein3D-PSP` (Zack / Chilly Willy) is a classic Wolf3D port: the **software
raycaster** in `wl_draw.c` writes palette indices into `gfxbuf`, an 8-bit **512×320** SDL surface allocated in
`VL_Startup()` and mapped through the uncached alias; `VW_UpdateScreen()` is `SDL_Flip()`. Audio is SDL plus the
`fmopl` AdLib emulator; input and timing come from SDL. The shareware data (`Wolf3D_Shareware/`) is in the repo;
the full and Spear-of-Destiny data are not.

**Build state (measured 2026-12-06, pspdev GCC 15.2).** The tree builds after four patches, and `EBOOT.PBP`
(864,077 B) plus `wolf3d.elf` exist in the local copy:

| patch | reason |
|---|---|
| `-std=gnu99` in `CFLAGS` | `id_heads.h` uses `false`/`true` as enum names; C23 makes them keywords |
| `#include <dirent.h>` at the top of `Src/ff_psp.c` | old implicit declaration of `opendir`/`readdir`/`closedir` |
| uncomment `int WriteConfig();` in `Src/include/wl_def.h:1135` | implicit declaration is an error now |
| `-fcommon` in `CFLAGS` | `menuitems` (`wl_menu.h:218`) is a tentative definition in a header included by several TUs |

The Makefile keeps `BUILD_PRX = 0`, `PSP_FW_VERSION = 401`, `PSP_LARGE_MEMORY = 1`; the game's own
`main()` calls `scePowerSetClockFrequency(333,333,166)` and `PSP_HEAP_SIZE_KB(-256);`. The ELF-style EBOOT may
not boot on 6.60/ARK; T0 decides that before anything else.

**What this sprint is.** Option A from the review: **keep the raycaster** and replace the SDL presentation and
input with raylib. The 3D stays the game's software renderer; raylib supplies the window, the texture upload of
the palette framebuffer, the pad, and (optionally, after a decision) audio. Rewriting the raycaster into GE
quads is **Option B** and explicitly out of scope.

**Read before acting**, in this order:

1. `Src/vi_sdl.c` — `VL_Startup` (512×320 8-bit surface, `gfxbuf` through `| 0x40000000`, `vstride`),
   `VW_UpdateScreen` (`SDL_Flip`), `VL_SetPalette` (`SDL_SetColors`), `VL_Shutdown`.
2. `Src/id_vh.c` — the palette framebuffer API (`gfxbuf`, `vstride`, the masked/scale blitters).
3. `Src/vi_comm.c` — keyboard/pad state and `InternalKeyboard`; `Src/sd_sdl.c` — SDL audio and `fmopl`.
4. `Src/wl_main.c` — `WriteConfig`/`ReadConfig` and the game directory; `Src/ff_psp.c` — file finding.
5. This repo's `src/platforms/rcore_psp.c` — `InitWindow`, the display decision and the 480×272 screen;
   `src/rtextures.c` — `UpdateTexture` and the driver's texture upload.

**Hard rules.**

- **Port code stays outside this repo** (`/home/psp/wolf3d-psp`), like galaga; only the docs and evidence are
  committed here.
- **Do not change the raycaster** in this sprint. `wl_draw.c` and the palette effects are the control.
- **The palette conversion is the new cost.** Measure the 512×320 → RGBA LUT pass per frame on the device; it is
  the only CPU work this sprint adds.
- **One owner of the display.** Replace SDL video entirely; do not run SDL video and raylib's window together.
- **Audio is a decision, not a default.** SDL audio stays the control arm; moving to raylib's `AudioStream` is a
  separate measured arm.
- **Licence:** the Wolf3D source is id's 1995 non-commercial release and the in-repo data is shareware; no
  `LICENSE` file exists. Local only; never redistribute the port or the data.
- **Stage only this sprint's paths.** `git status` before every commit.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P14-S7 wolf3d"
./tools/psp-lane.sh --lane a up
mkdir -p /home/psp/evidence/sprint106

# Port tree (outside this repo): the SDL control build already exists.
cd /home/psp/wolf3d-psp
find . -name '*.o' -delete
make VERSION=0 >/tmp/wolf-control-build.log 2>&1
cp EBOOT.PBP /home/psp/psp-lanes/p1000/wolf3d/EBOOT.PBP

# raylib arm: vi_sdl.c replaced, then the same target.
make VERSION=0 >/tmp/wolf-raylib-build.log 2>&1
```

Run through PSPLink (the lane is ours) or from the card; keep `DONE`/stats lines, and use the SDL build as the
control in the same session.

**Do not touch.** `wl_draw.c`, the game logic, the data files' contents, and this repo's library. If the port
needs a library fix, it is a separate task with its own evidence.

**Done means** §8: a booting port, a measured presentation cost, 60 fps on the device, input and audio working,
and the SDL-vs-raylib control/change/control record.

## 1. Objective

Five falsifiable results:

1. The shareware game builds with pspdev and boots on the PSP-1000 (the ELF/FW401 EBOOT is confirmed, or the
   PRX/FW660 form is adopted with the reason).
2. The game renders through raylib: an 8-bit 512×320 palette framebuffer is converted and uploaded to one
   texture per frame and drawn scaled to the 480×272 screen, with the palette changes applied.
3. The conversion has a measured cost per frame (median/p95) and the frame holds 60 fps with the raycaster at its
   shipped resolution.
4. Pad input drives the game (move, fire, strafe, menu select/back) and audio plays; the SDL arm is the control
   for both.
5. The A/B record is a control/change/control on the same console and clock, with no raycaster change between
   arms.

## 2. Scope

**In:** `vi_sdl.c` (video presentation, timing), `vi_comm.c` (input mapping), the Makefile (raylib link, the
build patches), a small presentation shim, data staging, and the measurements.

**Out:** `wl_draw.c` and any 3D-pipeline rewrite (Option B), the game logic, the data files, and any change to
this repo's library unless a separate task justifies it.

## 3. Preconditions

- [ ] The port tree builds with the four patches (it does: EBOOT 864,077 B)
- [ ] The PSP-1000 is on AC power (a missing battery made USB-only sessions drop)
- [ ] Lane a is free and PSPLink answers; `reset` leaves the console clean
- [ ] The shareware data is staged next to the EBOOT (`Wolf3D_Shareware/*` layout)
- [ ] The SDL control build runs and its frame time is recorded

## 3b. Realignment (2026-12-08)

- **The presentation cost is already measured.** [107 T2](107-phase10-texture-update-vram.md) put the Wolf3D
  palette-framebuffer upload at **~31 → 6.3 ms** after the banded conversion fast path (320×200 8888 12.06 ms,
  packed 5650 5.90 ms). Use 5650 or the packed path for the framebuffer texture; do not re-derive the cost.
- The cooked/CLUT path ([109](109-phase10-clut8-mipmaps.md)) does not apply here: the game updates a full
  palette framebuffer every frame, which is a texture *update*, not a palettised sample.
- Build procedure traps now apply to every sample: `PLATFORM=PLATFORM_PSP` on the `src` build, `psp-lane.sh
  install` rebuilds the driver from the tree (a driver A/B must `pspgu-build.sh` after it), and a new raylib API
  needs `raylib.h`/`rlgl.h` staged into `$PSPDEV/psp/include`.
- The port tree is outside this repo; only docs and evidence land here.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Build and EBOOT form**: record the four patches; test the `BUILD_PRX=0`/FW401 EBOOT on the 1000; if it does not boot, switch to `BUILD_PRX=1`, `PSP_FW_VERSION=660` and keep `PSP_LARGE_MEMORY=0` for the 1000 | `done` | the game reaches its title from the card; the chosen form is written | **The ELF/FW401 form fails to load: `0x80020148` (unsupported PRX type) from PSPLink on 6.60/ARK.** Switching to `BUILD_PRX=1`, `PSP_FW_VERSION=660`, `PSP_LARGE_MEMORY=0` builds `wolf3d.prx` (879 KB SDL / 1.49 MB raylib) and loads; the game reaches its drawing loop |
| T1 | **raylib presentation**: replace `vi_sdl.c`'s video with `InitWindow(480,272)`, one 512×320 RGBA texture, a 256-entry palette LUT, `UpdateTexture` + `DrawTexturePro` scaled to the screen (letterbox vs stretch decided), `VW_UpdateScreen` | `done` | the game renders through raylib; a palette change recolours the frame; no SDL video is initialised | `Src/vi_raylib.c` + `Src/sd_null.c` + `RAYLIB=1` build path exist; the game loads (module `wolf3d`), finds its data, and calls `VW_UpdateScreen` (frame 0 with 141 distinct palette indices). **Both blockers fixed and the game renders.** 512×320 RGBA (640 KB) failed VRAM allocation; native **320×200** (256 KB) fits and the screen is real. The palette was not the data: the SDL build re-flips the surface inside `VL_SetPalette` ("Should also do a flip here."), and the raylib version only rebuilt the LUT, so every fade presented the old (black) frame — restoring the re-present makes `VL_FadeIn` visible. The **title screen and the blue menu render through raylib**, and pad input navigates the menu. The SDL control, separately, **hangs inside SDL startup** (our `main` is never reached), so it cannot serve as the control |
| T2 | **Timing**: `VW_WaitVBL`/`Get_TimeCount` on raylib `WaitTime`/`GetTime`; frame pacing at 60 | `dropped` | the game's speed matches the SDL control; no busy-wait | — |
| T3 | **Input**: pad → Wolf keys (`sc_UpArrow`… `sc_Control` fire, `sc_Alt` strafe, `sc_Escape`, `sc_Enter`), edge vs held semantics preserved | `dropped` | every control works in play; the menu accepts select/back | — |
| T4 | **Audio decision**: keep SDL audio (control) or feed `fmopl` into a raylib `AudioStream`; one measured arm, not a rewrite | `dropped` | music/sfx play; the chosen arm is recorded with its cost | — |
| T5 | **Data staging**: shareware files beside the EBOOT on the card and under `host0:`; the file-finding path works from both | `dropped` | the game loads a level from the card and from host0 | — |
| T6 | **Measure**: conversion cost (median/p95), frame time and fps for SDL control and raylib arms, control/change/control | `done` | the conversion is quantified; the frame holds 60 fps; the arms are interleaved | **After P10-S33 (driver `b42`) the presentation is 6.3 ms/frame:** 5650 conversion **2.53 ms** (16-bit LUT, 128 KB) + `UpdateTexture` **3.80 ms** (packed 5650 source, driver fast path) — from **~31 ms** on `b41` (2.96 conv + 28.0 upload). The screen texture is created as `R5G6B6`/`PSP_TEXTURE_5650`; the palette LUT builds 5650 words. Gates exact on the rebuilt driver (**613/284**). **In-game FPS (a `WOLF perf` sample every 120 presented frames): 36–39 fps** in the level; the 7–13 samples are menu/fade transitions where the game redraws only occasionally, not frame rate. The presentation is 6.3 ms of a ~26–28 ms frame; the rest is the game's software raycaster. **60 fps is not met** — it needs a raycaster-side or internal-resolution change (follow-up), not more presentation work. The SDL control remains blocked by its startup hang |
| T7 | **Gates and close**: title and first level captures, input/audio by ear, licence note, evidence archive, sprint close | `dropped` | two identical captures per arm; the archive has `SHA256SUMS` | — |

### T1 design

- `VL_Startup()` currently allocates the SDL surface and points `gfxbuf` at it through the uncached alias. The
  raylib arm instead owns two CPU buffers: the game's **8-bit 512×320** framebuffer `gfxbuf` (unchanged, same
  `vstride`) and a **512×320 RGBA** conversion target.
- Per frame: a 256-entry LUT maps palette index → RGBA (the palette is set rarely; `VL_SetPalette` rebuilds the
  LUT and `SDL_SetColors` disappears); one pass writes the RGBA buffer; `UpdateTexture` uploads it; one
  `DrawTexturePro` covers the screen.
- Scaling: 512×320 is 8:5; the screen is 480×272 (roughly 16:9). Decide letterbox (keep aspect, black bars) or
  stretch (fill, slightly distorted) and record it; the SDL driver's behaviour is the control.
- Do not keep the uncached alias for `gfxbuf` unless the conversion reads through it; the copy is CPU-side, so a
  cached buffer is correct and faster. If the raycaster writes through a cached pointer, keep its existing
  writeback discipline in mind.

### T2 design

- `VW_WaitVBL(n)` and `get_TimeCount` are the game's pacing and clock. Map them to `WaitTime`/`GetTime`; the
  game's `VBL` counter must still advance once per frame.
- `SDL_Init` disappears; `InitWindow` replaces it. The game's `main()` sits in `vi_sdl.c` and sets the clock —
  keep the clock call (the game ships at 333 MHz) and record it in the boot line.

### T6 design

- The conversion pass is the new work: time it with `sceKernelGetSystemTimeWide` around the LUT loop (or a
  dedicated zone) over 300 frames; report median/p95 and bytes.
- The control is the SDL build on the same console and clock, same level, same resolution, same path. Alternate
  control/raylib/control within one session; a single pair does not separate a 2 % change.
- Capture the title and the first level after the game settles; store raw framebuffer hashes and the eye check.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| presentation | conversion ≤ 2 ms/frame at 512×320 | | |
| frame | 60 fps with the raycaster at its shipped resolution | | |
| memory | RGBA target 640 KB + game buffers within the -256 heap | | |
| input | every control works; no lost press | | |
| audio | plays on the chosen arm | | |

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). The port lives outside
this repo (`/home/psp/wolf3d-psp`); build a symbols file from its ELF and feed
`hotpaths` with it.

- **Primary:** the shim's own conversion timer per frame (512×320 → RGBA LUT),
  p50/p95, against the 2 ms budget. That number is measured by the code that
  does the work, not inferred.
- **`hotpaths`:** on a level, the port module's samples should show the
  raycaster and the conversion pass, and the SDL presentation should be gone.
  This is how "SDL video is fully replaced" is proven rather than asserted.
- **GE counts:** one texture image and one draw per frame — the palette
  framebuffer uploaded as one texture. More means the upload path is splitting.
- **Timeline:** frame boundaries for the conversion pass, to show it sits inside
  the frame and not in a worker.
- **Audio:** SDL stays the control arm; if the raylib `AudioStream` arm is
  measured, its underruns are events, not profiler numbers.

**Not visible:** the raycaster's own internals; they are the control and must
not change.

**Implementability note.** `/home/psp/wolf3d-psp/Src/vi_sdl.c` exists, and the
port's `PSP_HEAP_SIZE_KB(-256)` / clock call are recorded in §0.

## 6. Measurements

Protocol: device only; reset before every arm; one variable per arm; the clock and build in every row.

**Presentation:**

| arm | conversion ms (med/p95) | frame ms | fps | notes |
|---|---|---|---|---|
| SDL control | — | | | |
| raylib | | | | |

**Input/audio/data:**

| test | result | notes |
|---|---|---|
| move/fire/strafe | | |
| menu | | |
| audio | | |
| card data | | |
| host0 data | | |

## 7. Exit criteria

Sprint dropped 2026-12-15; all criteria remain unmet.

- [ ] the port builds and boots on the PSP-1000 from the card
- [ ] the game renders through raylib with the palette applied
- [ ] the conversion cost is measured and the frame holds 60 fps
- [ ] input and audio work, with the SDL control recorded
- [ ] the A/B is control/change/control on one console and clock
- [ ] the licence note is written and the port stays outside this repo
- [ ] the archive has `SHA256SUMS`
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

**Dropped 2026-12-15 by user decision.** No close-out was performed. Historical state at drop:
3/8 tasks completed — T0 (PRX/660 build form), T1 (raylib presentation: title and blue menu render,
pad navigates), T6 (presentation after P10-S33 measured 6.3 ms/frame); in-game 36–39 fps with the
software raycaster as the wall (60 fps not met). T2–T5 and T7 were abandoned. The local port at
`/home/psp/wolf3d-psp` is not maintained; no gates/capture archive or licence close was produced.

- 2026-12-06 — sprint started: T0 done (PRX/660 form), T1 partial (raylib video + silent sound; texture VRAM failure and zero palette recorded). Port at `/home/psp/wolf3d-psp`, `RAYLIB=1` build path.

- 2026-12-06 — T1 done, T3 by play, T6 partial: title and menu render through raylib, input works; conversion 2.96 ms, `UpdateTexture` 28 ms (uncached per-texel VRAM writes) — need a driver fast path.

- 2026-12-06 — T6 done after P10-S33: presentation 31 → 6.3 ms (2.53 conv + 3.80 upload) with a 5650 screen texture.
- 2026-12-15 — sprint dropped by user decision; T2–T5 and T7 abandoned.

## 9. Follow-ups

None — Sprint 106 (P14-S7) is dropped; do not reopen without a new explicit request.
