# External PSP performance instruments — setup and best practice

> **Status:** Source-verified setup guide (2026-12-15) for external tools. None of
> these tools is redistributed in this repository, and they have not yet been
> validated on this repo's lanes — device validation is tracked in
> [Sprint 132](../sprints/132-phase10-external-instruments.md). The repo harness
> (`tools/psp-bench.sh`, `tools/psp-profile.sh`, `STAT`/`SPLIT`, captures and
> checksums) remains the only decision gate.

## Problem

The repo harness measures raylib-psp workloads exactly, but sometimes a
cross-check is useful outside that harness: raw GE limits, clock/overclock
behaviour, a retail game with no source, or a quick live HUD. That is a
different job from a regression gate, and mixing the two produces numbers that
cannot be compared.

## When to use it

Use the external tools for:

- a **hardware/clock sanity check** (PSPBench / ElectroBench) when a console,
  clock profile or firmware change is suspected;
- a **live diagnostic HUD** (Framerater / missyhud / PSP-HUD) on a retail game
  or unmodified homebrew where rebuilding with `PSP_PROFILE_SELF=1` is not an
  option.

Do **not** use them for:

- accepting or rejecting a raylib-psp code change — use the plain-build
  `STAT`/`SPLIT`, `VSYNC=0` attribution, captures/checksums and Studio
  `hotpaths`;
- pixel/capture gates or checksum runs — every overlay draws pixels and changes
  what is on screen, and `scrshot` while rendering freezes/tears;
- committed or CI numbers — plugin versions, CFW loaders, clock settings and
  random game content are not reproducible enough.

## Instrument catalogue

| Tool | Type | Verified source facts | Intended use here | Main limits |
|---|---|---|---|---|
| [PSPBench](https://github.com/SandstoneDev/PSPBench) (GEBENCH, GESAMPV, PROFGE, MSBENCH, MEMBENCH, MEBENCH, POWERBENCH, MEMMAP, CMPBENCH, PROFV2, PROFK1/PROFK2A) | Synthetic benchmarks + profiler validation | MIT (2026 SandstoneDev); one release archive unpacked to Memory Stick root, 12 programs in XMB; results text log + SELECT BMP screenshot next to program. GEBENCH main table ~2.5 min. Tested PSP-3008 and PSP-1000 (fw 6.61 + ARK); user-mode except MEBENCH, PROFK1/PROFK2A and kernel paths of PROFV2/CMPBENCH flags | Raw GE triangles/fill/format/vertex-cost reference and clock/safety checks; GEBENCH is the first safe user-mode bench | Not a raylib workload; different scenes/metrics; MEBENCH/PROFK/PROFV2 take kernel/ARK paths — read safety notes and get approval first; PPSSPP gives flat invalid timings |
| [ElectroBench-ports](https://github.com/deadbeef7/ElectroBench-ports) | Synthetic 3D GE benchmark port | PSP port of scenes 2 and 4, hand-translated from GE; `make -C psp`; PSP Makefile uses `-lpspgum -lpspgu -lpspvfpu -lpspctrl -lpsppower -lpsprtc`, `-O3 -G0 -Wall -ffast-math -fno-strict-aliasing`; README says it is for measuring overclock efficiency/gain | Compare clock/overclock scaling on the same scene | Links SDK `libpspgu`, not this repo's pspgu driver; no LICENSE file/link was visible in the README or PSP tree — verify before redistributing; scenes 2/4 only; `-ffast-math` means no pixel/parity guarantees |
| [Framerater](https://www.komstation.com/downloads/framerater-psp-hud-plugin/) | In-game HUD plugin | Shows FPS, frame time ms, live graph, CPU/RAM usage, battery, CPU/BUS clocks, game ID; `fps.ini` config (position, `show_*`, `logging=0`, `onbydefault=1`); NOTE toggles HUD; optional per-game logs to `SEPLUGINS/<GAMEID>/log_0001.txt`; page lists a game-compatibility tracker; compatible with the experimental 444 MHz overclock plugin; page shows config version `2026-01-16` | Quick live HUD and per-game frame-time logging on retail games | Overlay adds pixels and hook overhead; license/source not stated on the download page — verify before redistributing; `fps.ini` is generated next to the plugin; not for capture or gate runs |
| [missyhud.prx](https://github.com/pebeto/missyhud.prx) | In-game HUD plugin | HUD with FPS, CPU usage/clocks, BUS clock, RAM/power/battery/time; exact FPS from buffer flips, `(ge)` estimate from GE display lists for games that never flip (e.g. GTA: LCS); L+R+Start toggles for 1 s; config `missyhud.config` (`FG_COLOR`, `BG_COLOR`, `CPU_INDICATORS`, `POWER_INDICATORS`, `RAM_INDICATORS`, `FPS_INDICATOR`, optional `POS_X`/`POS_Y`). Install to `ms0:/seplugins/` (PSP Go `ef0:/seplugins/`); ARK uses `SEPLUGINS.TXT` lines like `game, ms0:/seplugins/missyhud.prx, on`; non-ARK uses `game.txt`/`vsh.txt`/`pops.txt` with `ms0:/seplugins/missyhud.prx 1` | Lightweight HUD when buffer flips are countable; good for spotting flip vs GE-estimate behaviour | `(ge)` can read high if an engine submits multiple GE lists per frame; HUD can flicker in games that never flip (drawn into the visible buffer); no license stated on the fetched README — verify before redistribution; overlay only |
| [PSP-HUD](https://www.gamebrew.org/wiki/PSP_Hud) | In-game HUD plugin (legacy) | v2.75 FINAL (darko79/codestation/Tim2001, 2012, mixed license); FPS/counter refresh, CPU/BUS/usage, battery, time, clock change, screenshot; files `hud.prx`/`hud-go.prx` + cfg + `hud.lang` in `seplugins`; lines in `vsh.txt`/`game.txt`/`pops.txt`; Select+L menu, Select+R HUD on/off, Select+Up screenshot; tested up to 6.60 ME (not ARK) | Historical/comparison HUD only; useful to understand legacy clock/usage display | Old CFW list and separate PSP-Go build; has a **CPU speed monitor that can continuously adjust the clock** — disable it before any measurement; not recommended for new gates |

> Always verify the current release, licence and install/registration paths from
> the tool's own README/release before copying anything to a console. ARK and
> non-ARK firmware loaders differ: ARK uses `SEPLUGINS.TXT`-style entries (format
> shown above for missyhud), while classic PRO-style CFW uses
> `game.txt`/`vsh.txt`/`pops.txt`. Confirm against the installed ARK version's
> documentation rather than assuming across firmware.

## Best-practice layering

| Layer | Instrument | Role |
|---|---|---|
| L1 primary gates | Repo plain builds, deterministic frame-indexed scenes, `STAT`/`SPLIT`, `VSYNC=0/1`, captures, `PSP_FramebufferHash` | Accept/reject code changes and measure `work`; no external tool in the loop |
| L2 attribution | `psp_profile` zones, `psp_counters`, Studio `tools/psp-profile.sh` (`PSP_PROFILE_SELF=1`) | Locate CPU/draw/upload/audio costs; record samples/user/kernel/unknown/dropped; never time sampled builds |
| L3 external hardware reference | PSPBench GEBENCH/GESAMPV/PROFGE, ElectroBench | Check raw GE/clock/format sanity outside raylib; compare only within the same external tool |
| L4 live game observation | Framerater / missyhud / PSP-HUD on a separate stick/profile | Qualitative HUD/logging on retail games or unknown homebrew; never a gate |

### Rules that keep the layers honest

- **One lane/session, AC power, reset before runs.** Keep plugin profiles off the
  repo `host0:` lane roots; use a separate Memory Stick or console profile.
- **Measure the real clock.** Under ARK a fixed clock setting (`always,
  cpuclock:333, on`) makes `scePowerSetClockFrequency` a no-op that returns 0,
  and clock getters can still report 333 while an overclock profile such as
  ARK "443" actually runs around 454 MHz. Record a timed-loop/`clock_probe`
  clock (our lanes read 333/166 on Street and 222/111 on PSP-1000), not only the
  getter.
- **No emulator timing.** PPSSPP reports flat/invalid throughput and hides
  crashes; it is only for "does it start".
- **Two runs, report median/best**, and keep the tool's own log/screenshot next
  to the result (PSPBench writes logs and lets SELECT save BMPs; Framerater can
  log per game).
- **Never quote external FPS against raylib `work`.** FPS from buffer flips,
  Framerater frame time, `GetFPS()` and `work = avg − swap` are different
  definitions. `work` is the repo's CPU/render-cost metric.
- **Remove/disable every plugin for captures, checksum runs and lane timing.**
  Overlays change pixels and add frame cost; HUD logging may touch the Memory
  Stick, which also perturbs I/O.

## Setup procedures

### PSPBench (synthetic GE/hardware reference)

1. Download the latest release archive from the PSPBench repository and unzip
   it to the root of a measurement Memory Stick (it places programs under
   `PSP/GAME` / the XMB). Do not vendor it into this repo. **PSPLink-only
   fallback:** when no separate Memory Stick/XMB session is available, clone the
   source and build the user-mode benchmark PRX (e.g. `gebench`) with the
   active lane `$PSPDEV`, copy it into the locked lane's `host0:` root and run
   it over `pspsh`; use only user-mode benches this way (never EBOOT-only or
   kernel/ME benches).
2. Read the README/safety notes for any kernel-mode program. Start with
   **GEBENCH** (user mode) and **GESAMPV**; **PROFGE** is also useful for
   replay-timed GE pass attribution. Skip **MEBENCH**, **CMPBENCH** flag modes
   and **PROFK1/PROFK2A/PROFV2** kernel paths unless the session has explicit
   approval and the safety note has been read.
3. Put ARK on a fixed clock (or record the active profile), remove PSPLink/lane
   clients and plugins, run each selected program from XMB without touching it
   until results appear. Let it write its text log; press SELECT on result pages
   to save `shotNNN.bmp` next to the program.
4. Record `tool`, release/build, SHA-256, console model/CFW, measured
   CPU/BUS clock, profile, run 1/2 rows and log/screenshot paths.
5. Interpret only within PSPBench: its GEBENCH uses baked lists and
   `sceGuSync`-bounded timing; its numbers are raw GE references, not raylib
   `work` or our driver's submission path.

### ElectroBench (clock-scaling scene)

```sh
git clone https://github.com/deadbeef7/ElectroBench-ports
cd ElectroBench-ports
# source the same PSPDEV the lane uses (never both SDKs in one shell)
make -C psp
# copy psp/ElectroBench/EBOOT.PBP (and its assets) to the stick
# /PSP/GAME/ElectroBench/
```

Run scenes 2 and 4 at the recorded clock(s) and compare only the same scene and
clock. The PSP Makefile builds an EBOOT plus PRX; on a PSPLink-only setup launch
the built PRX from a locked lane's `host0:` and archive its log/screenshot
outside the repo. The PSP port links SDK `libpspgu`/`libpspgum`, so it does not exercise
`tools/pspgu` or raylib's batcher; treat a change in its score as a
hardware/clock signal.

### Framerater (in-game HUD + per-game log)

- Install the plugin PRX to `ms0:/seplugins/` (PSP Go: `ef0:/seplugins/`) and
  register it with the CFW loader (`SEPLUGINS.TXT` on ARK; `game.txt` etc. on
  non-ARK) using the format from its archive/README. Do this only on a separate
  Memory Stick/profile (with a backup/restore of any existing seplugins files);
  if none is available, record the plugin device check blocked rather than
  touching a lane or shared console stick.
- Its generated `fps.ini` controls what is displayed; for reference logging set
  `logging=1` and `onbydefault=0` (toggle with NOTE), and choose the position
  and indicators. Example from the published config:

```ini
position=2
show_fps=1
show_ms=1
show_cpu=1
show_ram=1
show_battery=1
show_graph=1
show_gameid=1
raminpercentage=1
show_clk=1
logging=1
onbydefault=0
```

- Logs land under `SEPLUGINS/<GAMEID>/log_0001.txt` (per the page). Use this
  for live observation of retail games; do not leave it enabled for captures,
  checksum or lane timing.

### missyhud (lightweight HUD, flip/GE FPS)

Install for PSP 1000/2000/3000/Street: copy `missyhud.prx` to
`ms0:/seplugins/` (PSP Go: `ef0:/seplugins/`). Register in `SEPLUGINS.TXT`
(ARK) using the format from the README:

```text
game, ms0:/seplugins/missyhud.prx, on
vsh, ms0:/seplugins/missyhud.prx, on
pops, ms0:/seplugins/missyhud.prx, on
```

On non-ARK use `game.txt`/`vsh.txt`/`pops.txt` with
`ms0:/seplugins/missyhud.prx 1`. Optional `missyhud.config`:

```ini
FG_COLOR=0xFFFFFF
BG_COLOR=0x000000
CPU_INDICATORS=1
POWER_INDICATORS=1
RAM_INDICATORS=1
FPS_INDICATOR=1
#POS_X=0
#POS_Y=0
```

Toggle with L+R+Start (hold 1 s). Plain `FPS: 60` is counted from buffer flips;
`FPS: 30 (ge)` is estimated from GE display lists and can read high if a game
submits multiple lists per frame; `n/a (find)` means the hooks were unavailable.

### PSP-HUD (legacy)

Place the matching `hud.prx` (PSP/Vita) or `hud-go.prx` (PSP Go), config and
`hud.lang` in `seplugins` and register with `vsh.txt`/`game.txt`/`pops.txt`
according to the package. Controls: Select+L menu, Select+R HUD on/off,
Select+Up screenshot. **Disable its CPU-speed changer before measuring**; it is
an old plugin (tested up to 6.60 ME, not ARK), so prefer Framerater or missyhud
for new sessions.

## Result record template

Keep external-reference rows separate from repo measurements:

| date | tool + build/SHA | console / FW / CFW | clock CPU/BUS (measured) | mode / scene / plugin | run 1 | run 2 | log / screenshot | notes |
|---|---|---|---|---|---|---|---|---|
| | | | | | | | | |

## Traps

- **Clock getter lies under ARK.** `scePowerSetClockFrequency` returns 0 and
  does nothing when ARK fixes the clock; ARK "443" is ~454 MHz in reality.
  Measure with a timed loop and record the actual result.
- **Kernel-mode benches cost more than a read.** PSPBench MEBENCH/PROFK/PROFV2
  (and CMPBENCH flag modes) take kernel/ARK paths and have explicit safety
  notes; do not run them on a lane lock or without approval.
- **PPSSPP timings are meaningless.** Do not mix emulator output with device
  rows.
- **Overlay FPS is not our work metric.** Missyhud `(ge)` can over-report
  multi-pass engines, and Framerater/PSP-HUD add their own draw work.
- **PSP-HUD can change clocks behind you.** Its CPU-speed monitor is a
  measurement hazard; disable it or avoid the plugin.
- **Battery readings may be fake.** Third-party batteries can report bogus
  capacity/charge; run on AC and record the power source.
- **Plugin loader differs by CFW.** ARK `SEPLUGINS.TXT` syntax versus classic
  `game.txt`/`vsh.txt`/`pops.txt`: verify against the installed firmware's docs.
- **License gaps.** PSPBench is MIT; ElectroBench-ports, Framerater and
  missyhud did not show a license in the checked public pages, and PSP-HUD is
  marked mixed — do not redistribute/vendor those without checking their
  sources.

## Sources

- [SandstoneDev/PSPBench](https://github.com/SandstoneDev/PSPBench) — README,
  [MIT LICENSE](https://raw.githubusercontent.com/SandstoneDev/PSPBench/main/LICENSE),
  [practical observations](https://raw.githubusercontent.com/SandstoneDev/PSPBench/main/docs/OBSERVATIONS.md)
- [deadbeef7/ElectroBench-ports](https://github.com/deadbeef7/ElectroBench-ports)
  — README and [psp/Makefile](https://raw.githubusercontent.com/deadbeef7/ElectroBench-ports/main/psp/Makefile)
- [Framerater PSP HUD plugin](https://www.komstation.com/downloads/framerater-psp-hud-plugin/)
- [pebeto/missyhud.prx](https://github.com/pebeto/missyhud.prx) — README and
  [config sample](https://raw.githubusercontent.com/pebeto/missyhud.prx/main/missyhud.config.sample)
- [PSP HUD — GameBrew](https://www.gamebrew.org/wiki/PSP_Hud) (v2.75 FINAL)

## Used by

- [Sprint 132 (P10-S57) — External reference instruments](../sprints/132-phase10-external-instruments.md)
  validates the setup and records the first reference rows.
- Repo measurement rules remain in [Benchmarking the port](benchmarking.md) and
  [Profiling with Studio](../profiling-with-studio.md).
