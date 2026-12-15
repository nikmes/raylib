# External PSP performance instruments — setup and best practice

> **Status:** Validated on this repo's lanes 2026-12-15 (GEBENCH both consoles,
> ElectroBench scenes 2/4, Framerater/missyhud HUD sanity; results and evidence
> in [Sprint 132 §8](../sprints/132-phase10-external-instruments.md#8-result)).
> None of these tools is redistributed in this repository. The repo harness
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
| [ElectroBench-ports](https://github.com/deadbeef7/ElectroBench-ports) | Synthetic 3D GE benchmark port | PSP port of scenes 2 and 4, hand-translated from GE; `make -C psp`; PSP Makefile uses `-lpspgum -lpspgu -lpspvfpu -lpspctrl -lpsppower -lpsprtc`, `-O3 -G0 -Wall -ffast-math -fno-strict-aliasing`; README says it is for measuring overclock efficiency/gain; repo has a `LICENSE` (GPL-3.0) | Compare clock/overclock scaling on the same scene | Links SDK `libpspgu`, not this repo's pspgu driver; **GPL-3.0** — do not redistribute/vendor without compliance; scenes 2/4 only; `-ffast-math` means no pixel/parity guarantees |
| [Framerater](https://www.komstation.com/downloads/framerater-psp-hud-plugin/) | In-game HUD plugin | Shows FPS, frame time ms, live graph, CPU/RAM usage, battery, CPU/BUS clocks, game ID; `fps.ini` config (position, `show_*`, `logging=0`, `onbydefault=1`); NOTE toggles HUD; zip layout `SEPLUGINS/framerater.prx` + `SEPLUGINS/fps.ini`; observed log path `SEPLUGINS/framerater/<GAMEID>/test_0001.txt` (page says `log_0001.txt`); page lists a game-compatibility tracker; compatible with the experimental 444 MHz overclock plugin; page shows config version `2026-01-16` | Quick live HUD and per-game frame-time logging on retail games | Overlay adds pixels and hook overhead; zip/page has no licence or source — verify before redistributing; `fps.ini` is generated next to the plugin; position `2` rendered bottom-right in our test; not for capture or gate runs |
| [missyhud.prx](https://github.com/pebeto/missyhud.prx) | In-game HUD plugin | HUD with FPS, CPU usage/clocks, BUS clock, RAM/power/battery/time; exact FPS from buffer flips, `(ge)` estimate from GE display lists for games that never flip (e.g. GTA: LCS); L+R+Start toggles for 1 s; config `missyhud.config` (`FG_COLOR`, `BG_COLOR`, `CPU_INDICATORS`, `POWER_INDICATORS`, `RAM_INDICATORS`, `FPS_INDICATOR`, optional `POS_X`/`POS_Y`). Install to `ms0:/seplugins/` (PSP Go `ef0:/seplugins/`); ARK config file is `ms0:/seplugins/PLUGINS.TXT` (directory `SEPLUGINS`, FAT case-insensitive) with lines like `game, ms0:/seplugins/missyhud.prx, on`; non-ARK uses `game.txt`/`vsh.txt`/`pops.txt` with `ms0:/seplugins/missyhud.prx 1` | Lightweight HUD when buffer flips are countable; good for spotting flip vs GE-estimate behaviour | `(ge)` can read high if an engine submits multiple GE lists per frame; HUD can flicker in games that never flip (drawn into the visible buffer); no root `LICENSE` (only `include/LICENSE.pspsdk`) — verify before redistribution; default sample config drew bottom-left; overlay only |
| [PSP-HUD](https://www.gamebrew.org/wiki/PSP_Hud) | In-game HUD plugin (legacy) | v2.75 FINAL (darko79/codestation/Tim2001, 2012, mixed license); FPS/counter refresh, CPU/BUS/usage, battery, time, clock change, screenshot; files `hud.prx`/`hud-go.prx` + cfg + `hud.lang` in `seplugins`; lines in `vsh.txt`/`game.txt`/`pops.txt`; Select+L menu, Select+R HUD on/off, Select+Up screenshot; tested up to 6.60 ME (not ARK) | Historical/comparison HUD only; useful to understand legacy clock/usage display | Old CFW list and separate PSP-Go build; has a **CPU speed monitor that can continuously adjust the clock** — disable it before any measurement; not recommended for new gates |

> Always verify the current release, licence and install/registration paths from
> the tool's own README/release before copying anything to a console. ARK and
> non-ARK firmware loaders differ: ARK uses `ms0:/SEPLUGINS/PLUGINS.TXT` entries
> (file inside the `SEPLUGINS` directory; format shown above for missyhud),
> while classic PRO-style CFW uses `game.txt`/`vsh.txt`/`pops.txt`. Confirm
> against the installed ARK version's documentation rather than assuming across
> firmware.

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
   active lane `$PSPDEV` (`export PSPSDK=$(psp-config --pspsdk-path);
   make -C PSPBench/gebench BUILD_PRX=1` — the default make emits only
   `EBOOT.PBP`/`GEBENCH.elf`), copy the PRX into the locked lane's `host0:`
   root and run it over `pspsh`; use only user-mode benches this way (never
   EBOOT-only or kernel/ME benches). GEBENCH writes `gebench_log.txt` in the
   current directory (`host0:/`), runs its main table in ~2.5 min and returns
   to the shell. It sets 333/166 MHz unless R is held; `pspsh` cannot hold R,
   so both consoles' main tables run at 333/166. Row I requests 222/111: Lane A
   actually dropped, Lane B kept 333/166 — label that row separately.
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
export PSPSDK=$(psp-config --pspsdk-path)
make -C psp PSPSDK="$PSPSDK" ElectroBench.prx
# psp/ElectroBench/EBOOT.PBP (and its assets) can go to the stick
# /PSP/GAME/ElectroBench/ instead, when the stick is host-mounted
```

The Makefile does not set `PSPSDK` itself and the EBOOT target needs the absent
`../buildtools/make_icons.py`; building the `ElectroBench.prx` target with
`PSPSDK` set works. On a PSPLink-only setup copy `ElectroBench.prx` into a
locked lane's `host0:` root and launch it over `pspsh`. It runs scene 2
(45 s) + 6 s results and scene 4 (45 s) + 6 s results, writes
`ms0:/ElectroBench-psp.txt`, then calls `sceKernelExitGame` (~102 s + init).
Reset after exit, copy `ms0:/ElectroBench-psp.txt` to `host0:` and archive it
outside the repo (`ElectroBench-psp.txt` begins `ElectroBench PSP`,
`clock: <cpu>/<bus> MHz`, then per-scene `frames`, `avg fps`, `run`, `worst
frame`, `frames > 100 ms`). The PSP port links SDK `libpspgu`/`libpspgum` with
`-O3 -ffast-math` (GPL-3.0), so it does not exercise `tools/pspgu` or raylib's
batcher; treat a change in its score as a hardware/clock signal.

### Framerater (in-game HUD + per-game log)

- The zip already uses `SEPLUGINS/framerater.prx` + `SEPLUGINS/fps.ini`; copy
  it to `ms0:/` (or `ms0:/seplugins/`) and register it with the CFW loader
  (`ms0:/SEPLUGINS/PLUGINS.TXT` on ARK: `game, ms0:/seplugins/framerater.prx, on`
  and a `vsh` line; `game.txt` etc. on non-ARK). Do this only on a separate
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

- Logs land under `SEPLUGINS/framerater/<GAMEID>/test_0001.txt` in our
  validation (page says `SEPLUGINS/<GAMEID>/log_0001.txt`; the PSPLink-launched
  test app was detected as `UNK1234`; file had startup `0 FPS` lines then
  `59 FPS`). The plugin also creates `seplugins/fps.seen`. Use this for live
  observation of retail games; do not leave it enabled for captures, checksum,
  or lane timing. Position `2` rendered bottom-right (x=407..478, y=202..269 on
  480×272); missyhud's sample config rendered bottom-left (x=0..224, y=240..271).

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

### First validated rows (2026-12-15, Sprint 132)

External-only; evidence in `/home/psp/evidence/p10s57` and
[Sprint 132 §8](../sprints/132-phase10-external-instruments.md#8-result).
Lane B = PSP Street (333/166), Lane A = PSP-1000 (222/111 default).

| date | tool + build/SHA | console / clock | mode / scene | run 1 | run 2 | log / screenshot |
|---|---|---|---|---|---|---|
| 2026-12-15 | PSPBench GEBENCH build 12 `18b3f547…` | Lane B, 333/166 (loop 30232/30233 us) | main table row B | 22.676 Mtri/s | 22.674 Mtri/s | `logs/laneB_run{1,2}_gebench.log`, `shots/` |
| 2026-12-15 | PSPBench GEBENCH build 12 `18b3f547…` | Lane A, GEBENCH-raised 333/166 (loop 30287/30286 us) | main table row B (row I 222/111 = 14.763 Mtri/s) | 22.667 Mtri/s | 22.670 Mtri/s | `logs/laneA_run{1,2}_gebench.log`, `shots/` |
| 2026-12-15 | ElectroBench `c4af4d0b…` | Lane B, 333/166 | scene 2 / scene 4 | 8.6 fps / 40.3 fps | 8.6 fps / 40.3 fps | `logs/laneB_run{1,2}_electro.txt` |
| 2026-12-15 | ElectroBench `c4af4d0b…` | Lane A, 222/111 | scene 2 / scene 4 | 6.0 fps / 30.0 fps | 6.0 fps / 30.0 fps | `logs/laneA_run{1,2}_electro.txt` |
| 2026-12-15 | Framerater `60ae04ad…` / missyhud `7c1e9559…` | Lane B, 333/166 | HUD overlay on `basic_shapes` | 1,837 px diff (Framerater, bottom-right) | 4,342 px diff (missyhud, bottom-left) | `logs/`, `shots/`; restore 0 diff vs `gl_bs.raw` |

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
- **Plugin loader differs by CFW.** ARK uses
  `ms0:/SEPLUGINS/PLUGINS.TXT` (inside the `SEPLUGINS` directory, not the stick
  root) versus classic `game.txt`/`vsh.txt`/`pops.txt`: verify against the
  installed firmware's docs.
- **License gaps.** PSPBench is MIT; ElectroBench-ports is **GPL-3.0**
  (`LICENSE` in its repo); Framerater has no licence in its zip/page; missyhud
  has no root `LICENSE` (only `include/LICENSE.pspsdk`); PSP-HUD is marked
  mixed — do not redistribute/vendor those without checking their sources.
- **psplink shell cwd persists.** `cd` survives across separate `pspsh`
  connections and `reset`; always prefix sessions with `cd host0:/` or use
  absolute paths (`./app.prx` otherwise resolves inside `ms0:/`).
- **`rmdir` is unavailable in psplink.** Cleaning plugin directories leaves
  empty `ms0:/seplugins/...` directories behind; with no `PLUGINS.TXT` they are
  inert.
- **Plugin HUD position differs by plugin/config.** Framerater `position=2`
  drew bottom-right and missyhud's sample config bottom-left; a non-zero
  screenshot diff bounding box is the expected overlay evidence, not a bug.
- **GEBENCH changes clocks.** Main table forces 333/166 unless R is held at
  boot; row I requests 222/111 but may keep 333/166 on some units (Lane B did,
  Lane A dropped). Always read the log's `cpu`/`bus` and `cpu_loop_us`.

## Sources

- [SandstoneDev/PSPBench](https://github.com/SandstoneDev/PSPBench) — README,
  [MIT LICENSE](https://raw.githubusercontent.com/SandstoneDev/PSPBench/main/LICENSE),
  [practical observations](https://raw.githubusercontent.com/SandstoneDev/PSPBench/main/docs/OBSERVATIONS.md)
- [deadbeef7/ElectroBench-ports](https://github.com/deadbeef7/ElectroBench-ports)
  — README, [psp/Makefile](https://raw.githubusercontent.com/deadbeef7/ElectroBench-ports/main/psp/Makefile)
  and [LICENSE (GPL-3.0)](https://raw.githubusercontent.com/deadbeef7/ElectroBench-ports/main/LICENSE)
- [Framerater PSP HUD plugin](https://www.komstation.com/downloads/framerater-psp-hud-plugin/)
- [pebeto/missyhud.prx](https://github.com/pebeto/missyhud.prx) — README and
  [config sample](https://raw.githubusercontent.com/pebeto/missyhud.prx/main/missyhud.config.sample)
- [PSP HUD — GameBrew](https://www.gamebrew.org/wiki/PSP_Hud) (v2.75 FINAL)

## Used by

- [Sprint 132 (P10-S57) — External reference instruments](../sprints/132-phase10-external-instruments.md)
  validates the setup and records the first reference rows.
- Repo measurement rules remain in [Benchmarking the port](benchmarking.md) and
  [Profiling with Studio](../profiling-with-studio.md).
