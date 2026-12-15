# Sprint 132 (P10-S57) — External reference instruments

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S57 |
| Branch / base commit | `master` @ `43a86256e` (work started on `bbba377de`); driver pspgu `b60` (`01e4d472…`); library `9590269c…`; recipe `docs/psp/recipes/external-instruments.md` |
| Started / closed | 2026-12-15 (written), reviewed 2026-12-15 / 2026-12-15 |
| Build number(s) | no driver/library change; driver `b60` verified; external tool versions/SHAs recorded (`/home/psp/evidence/p10s57/register/tools.md`) |
| Tasks | 5/5 done |

## 0. Handover

**Situation.** Sprint 130/131 cover the in-repo profiling and optimisation loop.
This sprint validates the external reference tools documented in
[the recipe](../recipes/external-instruments.md): PSPBench, ElectroBench-ports,
Framerater, missyhud and PSP-HUD. They are reference/diagnostic instruments
only — the repo harness remains the decision gate. Nothing from these tools is
vendored into the repository.

**Read before acting:**

1. [External instruments recipe](../recipes/external-instruments.md) — setup,
   source facts, safety notes, traps and the result record template.
2. [Measurement protocol](../memory-map.md#6-measurement-protocol) and
   [Benchmarking the port](../recipes/benchmarking.md) — the repo's own protocol
   (lane lock, reset, no plugin on gates, `work` vs `avg`, two runs).
3. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md#8-result) — baseline
   clocks (Lane B 333/166 MHz, Lane A 222/111 MHz) and current workload numbers.

**Hard rules.**

- **Reference only.** External FPS/score rows are never mixed with raylib
  `STAT`/`SPLIT work` or used to accept/reject a library/driver change.
- **No plugins on lane runs or captures.** Plugin sessions use a separate
  Memory Stick/profile; never add `SEPLUGINS` entries to the lane roots while
  measuring or capturing.
- **Safety first.** PSPBench's kernel/ME benches (MEBENCH, PROFK1/PROFK2A,
  PROFV2, CMPBENCH flag modes) require explicit user approval and reading their
  safety notes; start with user-mode GEBENCH/GESAMPV/PROFGE. PSP-HUD's clock
  changer must be disabled.
- **No redistribution without a licence check.** PSPBench is MIT;
  ElectroBench-ports, Framerater and missyhud showed no licence in the checked
  pages and PSP-HUD is mixed — record the licence status before copying
  anything into shared storage.
- **One lane/session; external benchmarks follow the launch route chosen in T1.**
  Record the measured clock (timed loop/`clock_probe`), not only the ARK getter.
  If no separate Memory Stick/profile is available, build the user-mode source
  PRX with the active lane toolchain and launch it from the locked lane's
  `host0:`; never copy EBOOT-only or kernel/ME benches this way. Plugin checks
  require a separate stick/profile (T4).

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P10-S57"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
EV=/home/psp/evidence/p10s57
mkdir -p "$EV/src" "$EV/logs" "$EV/shots" "$EV/register"

# optional repo control; --keep-driver preserves installed pspgu b60:
HOSTFS=/home/psp/psp-lanes/street PSP_DEVICE_APPROVED=1 ./tools/psp-bench.sh \
    --driver pspgu --keep-driver --port 10000 --vsync 1 --label p10s57-control
$L --lane b unlock

# Source-build route when no separate Memory Stick/profile is available:
# clone PSPBench / ElectroBench into $EV/src, build user-mode PRXs with this
# $PSPDEV, copy the PRX into the locked lane root, run over pspsh, archive logs
# and screenshots under $EV/{logs,shots}. No source or binary enters the repo.
```

**Do not touch.** `src/`, `tools/pspgu/`, `tools/psp-profile.sh`,
`psp-tests/` gate references; audio files; any lane lock while an external
console session is active.

**Done means** §8 below with recorded external reference rows and no changes to
repo gates.

## 1. Objective

Validate the external-tool recipe on our hardware, record a small set of
reproducible reference rows (raw GE/clock and HUD observation), and document
which tools are safe/useful for what. No repo code or default changes.

## 2. Scope

**In:** source/licence verification, separate-stick installation, user-mode
PSPBench (GEBENCH/GESAMPV and optionally PROFGE), ElectroBench scenes 2/4,
plugin sanity checks (Framerater/missyhud; PSP-HUD only if needed), measured
clock checks and result tables.

**Out:** kernel/ME benchmark runs without approval, redistributing unlicensed
PRXs/EBOOTs into the repo, using external FPS in repo gates, and any audio/3D
optimisation work (Sprint 131 / follow-ups).

## 3. Preconditions

- [x] Branch at `master` @ `43a86256e` (work started on `bbba377de`); repo
  worktree clean; driver `b60` (`01e4d472…`) installed; library `9590269c…`;
  recipe present.
- [x] Lane B (Street 333/166 MHz) and Lane A (PSP-1000 222/111 MHz) free
  (`PSP_LANE_OWNER=studio-1`); bridges on ports 10000 and 11000; no plugin
  enabled on either lane root/profile. Clocks recorded with GEBENCH's
  `cpu_loop_us` timed loop, not only the ARK getter.
- [x] **Memory stick status checked:** `/home/psp/psp-stick` is empty and no
  `ms0:` is host-mounted, so a spare stick/profile is **not available**. T2/T3
  used the source-build PRX route over a locked lane. For T4 the user
  explicitly chose the backed-up temporary plugin profile on Lane B's shared
  stick (`option 2`), with backup/restore and a 0-diff clean capture.
- [x] Sources/releases obtained from the recipe links into
  `/home/psp/evidence/p10s57/src`; SHA-256, release/tag and licence status
  recorded (`register/tools.md`); ARK plugin registration format confirmed from
  the installed ARK-5 checkout (`ms0:/SEPLUGINS/PLUGINS.TXT`); PSP-HUD source
  facts verified from GameBrew, not installed.
- [x] User/device approval for the session; AC power. No kernel/ME tool was
  run.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Source/licence/SHA register and build prep: clone/fetch PSPBench, ElectroBench-ports, Framerater, missyhud and PSP-HUD sources/releases into `/home/psp/evidence/p10s57/src`; record release/tag/commit, SHA-256 and licence status; build PSPBench GEBENCH and ElectroBench PSP user-mode PRXs with the active lane `$PSPDEV` (or record exact build failure); confirm GEBENCH launch/output/log/exit behaviour and build a timed-loop `clock_probe` if absent; stage nothing unlicensed in the repo | `done` | URLs/commits/SHA-256/licences in `register/tools.md` + `register/sha256sums.txt`; GEBENCH.prx (`18b3f547…`) and ElectroBench.prx (`c4af4d0b…`) built with Lane B `$PSPDEV` (`BUILD_PRX=1`, `PSPSDK=$(psp-config --pspsdk-path)`); ElectroBench GPL-3.0 correction; GEBENCH writes `gebench_log.txt` in cwd and has built-in `cpu_loop_us`; nothing vendored; ARK config path `ms0:/SEPLUGINS/PLUGINS.TXT` verified | `/home/psp/evidence/p10s57/register/tools.md` |
| T2 | PSPBench user-mode GE reference: run GEBENCH main table (~2.5 min per run) on Lane B/Street at 333/166 MHz and Lane A/PSP-1000 at 222/111 MHz using the T1 launch route; optionally GESAMPV/PROFGE if time; record measured clock, GEBENCH triangles/fill/texture-format rows, logs and screenshots; do not run MEBENCH/PROFK/PROFV2/CMPBENCH flag modes without explicit approval | `done` | two runs per console (`laneB_run{1,2}_gebench.log`, `laneA_run{1,2}_gebench.log`, screenshots archived); measured loop `boot_cpu_loop_us` 30232/30233 Lane B and 30287/30286 Lane A (both 333/166 because GEBENCH raises clock; R cannot be held via pspsh); Lane A row I at 222/111 (`cpu_loop_us` 45471/45468, 14.763 Mtri/s) labelled separately; Lane B row I stayed 333/166; no kernel/ME benches; lane locks/timeouts honored | `/home/psp/evidence/p10s57/register/tools.md` §T2, `logs/`, `shots/` |
| T3 | ElectroBench reference: build/run scenes 2 and 4 at the same stock clocks on Lane B and Lane A using the T1 launch route; record scene scores/fps and runs; note SDK `libpspgu`/`-ffast-math` and non-redistribution status | `done` | two runs per console identical (Lane B 333/166: scene 2 387f/8.6 fps/worst 116.8 ms, scene 4 1812f/40.3 fps/worst 33.4 ms; Lane A 222/111: scene 2 271f/6.0 fps/worst 176.4–176.3 ms, scene 4 1350f/30.0 fps/worst 33.4 ms); logs `lane*_run*_electro.txt`; SDK libpspgu/`-ffast-math`/GPL-3.0 recorded; external-only | `/home/psp/evidence/p10s57/register/tools.md` §T3, `logs/` |
| T4 | Plugin HUD sanity check on a separate stick/profile: verify Framerater (`fps.ini`, NOTE toggle, logging path) and missyhud (ARK `SEPLUGINS.TXT`, L+R+Start, config, FPS flip vs `(ge)` tag); optionally PSP-HUD only with clock changer disabled; backup/restore any existing seplugins files; remove plugins afterwards. **If no separate stick/profile is available, mark this task `blocked` with the host check and do only source/config-syntax verification — never install plugins on a lane root or shared console stick.** | `done` (user-approved temporary backed-up profile on Lane B shared stick) | No spare stick existed; user selected option 2 (backed-up temporary install). missyhud HUD 4,342 px diff bbox (0,240)-(224,271), Framerater 1,837 px bbox (407,202)-(478,269); Framerater log `SEPLUGINS/framerater/UNK1234/test_0001.txt` 539 lines ending 59 FPS; ARK config path `ms0:/SEPLUGINS/PLUGINS.TXT`; PSP-HUD not installed; button toggles/L+R+Start not exercisable via pspsh; plugin files/config removed, clean capture 0 diff vs `gl_bs.raw`; only empty `ms0:/seplugins/...` dirs remain (`rmdir` unsupported) | `/home/psp/evidence/p10s57/register/tools.md` §T4, `logs/restore_clean_check3.log` |
| T5 | Close: fold verified notes/corrections into the recipe, add external reference table or pointer in memory-map §7, strict docs, commit/push, unlock lanes | `done` | recipe corrected (ARK `ms0:/SEPLUGINS/PLUGINS.TXT`, `test_0001.txt` log path, GPL-3.0, build workarounds, clock/cwd/rmdir traps); memory-map §7 updated and Sprint 132 §8 pointer; `mkdocs build --strict` clean; no repo gate changes; lanes unlocked; `git status` clean after commit | this commit |

### Task log (append-only)

- 2026-12-15 — sprint written with the external instruments recipe; all tasks `todo`
- 2026-12-15 — implementation-readiness review folded in: base/hash refreshed to `bbba377de`/driver `b60`/library `9590269c`; repo baseline command fixed (`--keep-driver`, `HOSTFS`, lane vars); host check noted no spare stick mounted (`/home/psp/psp-stick` empty) so T2/T3 use source-built PRXs over locked lanes and T4 plugin device check is conditional/blocked without a separate profile; Lane A 222/111 separated from PSPBench's 333 MHz report comparison; source/build/evidence paths and GEBENCH run/log expectations made concrete.
- 2026-12-15 — T1 done: PSPBench v1.6 (`9cf24a02…`, MIT), ElectroBench-ports (`7f8bd7b6…`, **GPL-3.0**), missyhud v0.7 (`9e71a403…`), Framerater `2026-JAN-16` zip and PSP-HUD page facts registered with SHA-256; GEBENCH.prx built with `make BUILD_PRX=1`, ElectroBench.prx with `make -C psp PSPSDK="$(psp-config --pspsdk-path)" ElectroBench.prx` (default make fails: unset `PSPSDK`, missing `../buildtools/make_icons.py`). ARK plugin config confirmed as `ms0:/SEPLUGINS/PLUGINS.TXT`.
- 2026-12-15 — T2 done: GEBENCH build 12 two runs on each console, logs/screenshots archived; Lane B 333/166 (`boot_cpu_loop_us` 30232/30233), Lane A raised by GEBENCH to 333/166 (`30287/30286`), Lane A row I actually drops to 222/111 (14.763 Mtri/s) while Lane B row I stays 333/166; no kernel/ME benches.
- 2026-12-15 — T3 done: ElectroBench two runs per console identical (Lane B scene 2 8.6 fps / scene 4 40.3 fps at 333/166; Lane A scene 2 6.0 fps / scene 4 30.0 fps at 222/111); reports archived, `ms0:/ElectroBench-psp.txt` removed afterwards.
- 2026-12-15 — T4 done via user-approved option 2: backed-up temporary install on Lane B shared stick; missyhud and Framerater HUDs verified by capture diff, Framerater log path/contents observed, PSP-HUD skipped; all plugin files/config removed and clean capture is 0 diff vs `gl_bs.raw`; only empty `ms0:/seplugins/{framerater/UNK1234}` dirs remain.
- 2026-12-15 — T5 done: recipe corrections, memory-map §7 and this §8, Phase 10 row, strict docs, commit/push, lanes unlocked.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| repo gate impact | zero: no library/driver/gate changes | — | `[practice]` |
| external reference rows | tool + build/SHA + measured clock + 2 runs, logs/screenshots saved | GEBENCH/ElectroBench 2 runs each lane; plugin HUD captures + logs twice | `[practice]` |
| GEBENCH runtime | ~2.5 min main table per run; two runs per console; lane lock held throughout | main table completed within each 185 s wait; lock held per run | `[measured]` |
| plugin isolation | no plugin on lane runs/captures; separate stick/profile or blocked; removed/restored after | user-approved temporary profile on Lane B; restored, clean capture 0 diff | `[practice]` |
| kernel/ME tools | only with explicit approval + safety notes | — | `[practice]` |
| timing source | real device only; no PPSSPP timing | — | `[practice]` |

## 6. Measurements

Record per external run: console model, firmware/CFW, power source, tool
version/SHA, scene/mode, measured CPU/BUS clock, plugin on/off and config, run
1/run 2, result metric, log/screenshot path. Keep these rows separate from repo
`STAT`/`SPLIT`/hotpath tables.

## 7. Exit criteria

- [x] T1 source/licence/SHA register complete; no unlicensed binaries in repo
- [x] T2 PSPBench GEBENCH reference recorded for both consoles with measured clocks and 2 runs
- [x] T3 ElectroBench scenes recorded (both scenes, both consoles, 2 runs)
- [x] T4 Framerater and missyhud verified/removed on user-approved temporary backed-up profile (no plugin left on lane roots/captures; empty dirs inert)
- [x] T5 recipe updated with measurements/corrections; memory-map §7 pointer; strict docs; commit/push; lanes unlocked

## 8. Result

**Closed 2026-12-15 (5/5).** Base `43a86256e`, driver `b60`
(`01e4d47282465c2a…`), library `9590269c481d1277…`; no library/driver/gate
change. Full source register, commands and evidence index:
`/home/psp/evidence/p10s57/register/tools.md` (hashes in
`register/sha256sums.txt`).

### T1 — sources, licences, artefacts

| tool | commit/release | artefact SHA-256 | licence |
|---|---|---|---|
| PSPBench (`v1.6`, `9cf24a02…`) | `gebench/GEBENCH.prx` built with Lane B `$PSPDEV` (`make BUILD_PRX=1`) | `18b3f547053e5d29…` | MIT |
| ElectroBench-ports (`7f8bd7b6…`) | `psp/ElectroBench.prx` built with Lane B `$PSPDEV` (`make -C psp PSPSDK="$(psp-config --pspsdk-path)" ElectroBench.prx`) | `c4af4d0b2bfa7240…` | **GPL-3.0** (`LICENSE` present; earlier page check missed it) |
| missyhud.prx (`v0.7`, `9e71a403…`) | `missyhud.prx` built with Lane B `$PSPDEV` | `7c1e9559146c69f2…` | no root `LICENSE` (only `include/LICENSE.pspsdk`) |
| Framerater (`Framerater-2026-JAN-16.zip`) | prebuilt `SEPLUGINS/framerater.prx` + `fps.ini` | zip `faa192d05345c233…`, PRX `60ae04ad28d463f7…` | no licence/source in zip/page |
| PSP-HUD (`v2.75 FINAL`, 2012-10-06) | not downloaded/installed | — | mixed (GameBrew) |

ARK plugin registration is `ms0:/SEPLUGINS/PLUGINS.TXT` (file inside the
`SEPLUGINS` directory, not at the stick root). Build failures/workarounds:
GEBENCH's default make emits only `EBOOT.PBP`/ELF (`BUILD_PRX=1` needed for
PRX); ElectroBench's Makefile does not set `PSPSDK` and the EBOOT icon target
needs missing `../buildtools/make_icons.py` (build the `.prx` target with
`PSPSDK` set). GEBENCH has a built-in timed `cpu_loop_us`, so no separate
`clock_probe` was needed. GEBENCH writes `gebench_log.txt` into the shell cwd
(`host0:/`) and returns to the prompt; nothing unlicensed was staged in the repo.

### T2 — GEBENCH (build 12, user mode)

Two runs per console; logs `logs/laneB_run{1,2}_gebench.log`,
`logs/laneA_run{1,2}_gebench.log`; screenshots
`shots/laneB_run{1,2}_gebench.raw`, `shots/laneA_run{1,2}_gebench.raw`.

Measured clocks (timed loop `boot_cpu_loop_us`): Lane B 30232 / 30233 (333/166),
Lane A 30287 / 30286 (333/166 — GEBENCH raises the clock from the PSP-1000
default unless R is held; pspsh cannot hold R). GEBENCH row I requests
222/222/111: Lane A actually dropped to 222/111 (`cpu_loop_us` 45471 / 45468,
**14.763 Mtri/s**), while Lane B reported 333/166 (`cpu_loop_us` 30250 / 30255,
22.675 Mtri/s — the reduction was ignored).

| row | meaning | Lane B run1 / run2 (Mtri/s) | Lane A run1 / run2 (Mtri/s) |
|---|---|---|---|
| A | geometry only, all culled | 32.717 / 32.717 | 32.724 / 32.723 |
| B | MAIN: visible 2px tris | 22.676 / 22.674 | 22.667 / 22.670 |
| B1 | 0.5 px tris | 29.253 / 29.252 | 29.253 / 29.252 |
| C | 8 B vertex + T8 texture | 16.794 / 16.796 | 16.794 / 16.796 |
| D | SPP 10 B + texture | 15.704 / 15.703 | 15.704 / 15.703 |
| D8 | SPP 10 B, fb8888 + depth | 15.300 / 15.299 | 15.300 / 15.299 |
| E | float 36 B + texture | 10.459 / 10.459 | 10.459 / 10.459 |
| F | float 36 B + GE light | 10.621 / 10.621 | 10.621 / 10.621 |
| G | SPP 10 B indexed u16 | 7.916 / 7.917 | 7.916 / 7.917 |
| H | SPP 10 B from main RAM | 20.455 / 20.455 | 20.455 / 20.455 |
| I | B at bus 111 MHz | 22.675 at 333/166 | **14.763 at 222/111** |
| J4 / J8 / J16 | 8 / 32 / 128 px tris | 16.026 / 6.780 / 2.728 | 16.026–16.027 / 6.779 / 2.728 |
| AR / BR / B1R | A / B / B1, verts in RAM | 32.726 / 32.726 / 32.726 | 32.726 / 32.726 / 32.726 |
| T1–T4 | SPP10 tex256 VRAM/RAM × verts VRAM/RAM | 10.495 / 14.565 / 10.154 / 9.224 | 10.495 / 14.564–14.565 / 10.154 / 9.225–9.224 |

Lane A's 222/111 row is row I only and is labelled separately from PSPBench's
333 MHz PSP-1000 comparison. No kernel/ME benches run; GESAMPV/PROFGE not run
(optional).

### T3 — ElectroBench (SDK `libpspgu`, `-O3 -ffast-math`, GPL-3.0)

Two runs per console identical within resolution; logs
`logs/lane{B,A}_run{1,2}_electro.txt` (reports copied from
`ms0:/ElectroBench-psp.txt`). Report clocks are the firmware getter (Lane B
333/166, Lane A default 222/111 restored after reset).

| console | scene | frames (r1 / r2) | avg fps | run | worst frame | frames > 100 ms |
|---|---|---|---|---|---|---|
| Lane B (Street) | 2 (dusk ocean) | 387 / 387 | 8.6 / 8.6 | 45.1 s | 116.8 ms | 386 / 386 |
| Lane B (Street) | 4 (power lines) | 1812 / 1812 | 40.3 / 40.3 | 45.0 s | 33.4 ms | 0 / 0 |
| Lane A (PSP-1000) | 2 (dusk ocean) | 271 / 271 | 6.0 / 6.0 | 45.1 s | 176.4 / 176.3 ms | 270 / 270 |
| Lane A (PSP-1000) | 4 (power lines) | 1350 / 1350 | 30.0 / 30.0 | 45.0 s | 33.4 ms | 0 / 0 |

External-only rows; never compared with raylib `STAT`/`SPLIT work`.
`ms0:/ElectroBench-psp.txt` was removed after archiving.

### T4 — plugin HUD sanity (user-approved backed-up profile, Lane B)

No separate stick/profile was available; the user explicitly approved option 2
(temporary install on the shared Lane B stick with backup/restore). Before:
`ms0:/` had no plugin files/`PLUGINS.TXT` (`logs/ms0_backup_before.txt`).

- **missyhud** (`logs/missyhud_test2_console.log`): HUD overlay differs from
  `gl_bs.raw` by **4,342 px**, bbox x=0..224, y=240..271 (bottom-left on
  480×272 RGB24 after the 54-byte BMP header); capture
  `shots/missyhud_basic_shapes2.raw`.
- **Framerater** (`logs/framerater_test_console.log`): HUD overlay differs from
  `gl_bs.raw` by **1,837 px**, bbox x=407..478, y=202..269 (bottom-right);
  capture `shots/framerater_basic_shapes.raw`; `position=2`. Log written to
  `ms0:/seplugins/framerater/UNK1234/test_0001.txt` (539 lines: startup 52×
  `0 FPS`, then 10×`58 FPS`, 468×`59 FPS`, 9×`60 FPS`), archived
  `logs/framerater_test_0001.txt`; `fps.seen` created and removed.
- **PSP-HUD** not installed (optional; clock-changer hazard; GameBrew page
  facts verified only).
- Button toggles (NOTE, L+R+Start) were not exercised because psplink cannot
  inject buttons.
- **Restore:** all plugin PRXs/configs/`PLUGINS.TXT`/`fps.seen`/logs removed;
  reset; clean `basic_shapes` capture `p10s57_clean_check3.raw` is **0 px diff**
  vs `gl_bs.raw` (`logs/restore_clean_check3.log`), and `ms0:/seplugins`
  contains only empty `framerater/UNK1234` directories (`rmdir` unsupported in
  psplink; inert with no `PLUGINS.TXT`). Final listing: `logs/ms0_after.txt`,
  `logs/ms0_final.txt`.

### T5 — close

Recipe corrected (ARK config path, Framerater log path, ElectroBench GPL-3.0,
build workarounds, clock/cwd/rmdir/overlay traps); memory-map §7 updated and
Sprint 132 §8 linked; Phase 10 row updated; `mkdocs build --strict` clean; no
repo gate or library/driver changes; lanes unlocked; temporary files removed
from lane roots (`/home/psp/evidence/p10s57` keeps the evidence).
