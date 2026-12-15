# Sprint 132 (P10-S57) — External reference instruments

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S57 |
| Branch / base commit | `master` @ `bbba377de`; driver pspgu `b60` (`01e4d472…`); library `9590269c…`; recipe `docs/psp/recipes/external-instruments.md` |
| Started / closed | 2026-12-15 (written), reviewed 2026-12-15 / — |
| Build number(s) | no driver/library change expected; driver `b60` verified; external tool versions/SHAs recorded |
| Tasks | 0/5 done |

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

- [ ] Branch at `master` @ `bbba377de` or later; repo worktree clean; driver
  `b60` (`01e4d472…`) `./tools/pspgu-build.sh --verify-install` clean; installed
  library `9590269c…`; recipe present.
- [ ] Lane B (Street 333/166 MHz) and Lane A (PSP-1000 222/111 MHz) free
  (`PSP_LANE_OWNER=studio-1`); bridges on ports 10000 and 11000; no plugin
  enabled on either lane root/profile. Clocks recorded with a timed
  loop/`clock_probe`, not only the ARK getter.
- [ ] **Memory stick status checked:** `/home/psp/psp-stick` is currently empty
  and no `ms0:` is host-mounted, so a spare stick/profile is **not available
  now**. T2/T3 therefore use the source-build PRX route over a locked lane;
  T4 device plugin validation is blocked until a separate stick/profile exists.
  Do not install plugins on a lane root or the shared console stick.
- [ ] Sources/releases obtained from the recipe links into
  `/home/psp/evidence/p10s57/src`; SHA-256, release/tag and licence status
  recorded; ARK plugin registration format confirmed from the installed ARK
  version (if T4 is unblocked).
- [ ] User/device approval for the session; AC power; battery/charge state
  recorded. User approval for any kernel/ME tool run — none is planned for
  this sprint.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Source/licence/SHA register and build prep: clone/fetch PSPBench, ElectroBench-ports, Framerater, missyhud and PSP-HUD sources/releases into `/home/psp/evidence/p10s57/src`; record release/tag/commit, SHA-256 and licence status; build PSPBench GEBENCH and ElectroBench PSP user-mode PRXs with the active lane `$PSPDEV` (or record exact build failure); confirm GEBENCH launch/output/log/exit behaviour and build a timed-loop `clock_probe` if absent; stage nothing unlicensed in the repo | `todo` | each tool has URL, release/tag/commit, SHA-256, licence status and source/build path in §7; GEBENCH/ElectroBench PRXs (or recorded build failure) exist under `/home/psp/evidence/p10s57`; launch route recorded; no unlicensed binary in repo; ARK/CFW registration verified if T4 is unblocked | — |
| T2 | PSPBench user-mode GE reference: run GEBENCH main table (~2.5 min per run) on Lane B/Street at 333/166 MHz and Lane A/PSP-1000 at 222/111 MHz using the T1 launch route; optionally GESAMPV/PROFGE if time; record measured clock, GEBENCH triangles/fill/texture-format rows, logs and screenshots; do not run MEBENCH/PROFK/PROFV2/CMPBENCH flag modes without explicit approval | `todo` | two runs per console; measured clock recorded (timed loop/`clock_probe`); logs/screenshots archived under `/home/psp/evidence/p10s57`; Lane A 222/111 row is labelled separately from PSPBench report's 333 MHz PSP-1000 comparison; no kernel/ME benches run; lane lock/timeout handling recorded | — |
| T3 | ElectroBench reference: build/run scenes 2 and 4 at the same stock clocks on Lane B and Lane A using the T1 launch route; record scene scores/fps and runs; note SDK `libpspgu`/`-ffast-math` and non-redistribution status | `todo` | two runs per scene/clock; clock and scene recorded; result labelled external-only, never compared to raylib `work`; build/availability negative recorded if it cannot run | — |
| T4 | Plugin HUD sanity check on a separate stick/profile: verify Framerater (`fps.ini`, NOTE toggle, logging path) and missyhud (ARK `SEPLUGINS.TXT`, L+R+Start, config, FPS flip vs `(ge)` tag); optionally PSP-HUD only with clock changer disabled; backup/restore any existing seplugins files; remove plugins afterwards. **If no separate stick/profile is available, mark this task `blocked` with the host check and do only source/config-syntax verification — never install plugins on a lane root or shared console stick.** | `todo` | plugin on/off works; no plugin present on lane roots or capture runs; observed FPS source tag/clock readout recorded; overlay/pixel/capture interference documented; uninstall/restore confirmed; or `blocked` + environment evidence recorded | — |
| T5 | Close: fold verified notes/corrections into the recipe, add external reference table or pointer in memory-map §7, strict docs, commit/push, unlock lanes | `todo` | recipe corrections applied (including source-build fallback and any T4 block); memory-map updated; `mkdocs build --strict`; no repo gate changes; lanes unlocked; `git status` clean | — |

### Task log (append-only)

- 2026-12-15 — sprint written with the external instruments recipe; all tasks `todo`
- 2026-12-15 — implementation-readiness review folded in: base/hash refreshed to `bbba377de`/driver `b60`/library `9590269c`; repo baseline command fixed (`--keep-driver`, `HOSTFS`, lane vars); host check noted no spare stick mounted (`/home/psp/psp-stick` empty) so T2/T3 use source-built PRXs over locked lanes and T4 plugin device check is conditional/blocked without a separate profile; Lane A 222/111 separated from PSPBench's 333 MHz report comparison; source/build/evidence paths and GEBENCH run/log expectations made concrete.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| repo gate impact | zero: no library/driver/gate changes | — | `[practice]` |
| external reference rows | tool + build/SHA + measured clock + 2 runs, logs/screenshots saved | — | `[practice]` |
| GEBENCH runtime | ~2.5 min main table per run; two runs per console; lane lock held throughout | — | `[public: PSPBench README]` |
| plugin isolation | no plugin on lane runs/captures; separate stick/profile or blocked; removed/restored after | — | `[practice]` |
| kernel/ME tools | only with explicit approval + safety notes | — | `[practice]` |
| timing source | real device only; no PPSSPP timing | — | `[practice]` |

## 6. Measurements

Record per external run: console model, firmware/CFW, power source, tool
version/SHA, scene/mode, measured CPU/BUS clock, plugin on/off and config, run
1/run 2, result metric, log/screenshot path. Keep these rows separate from repo
`STAT`/`SPLIT`/hotpath tables.

## 7. Exit criteria

- [ ] T1 source/licence/SHA register complete; no unlicensed binaries in repo
- [ ] T2 PSPBench GEBENCH reference recorded for both consoles with measured clocks and 2 runs
- [ ] T3 ElectroBench scenes recorded or a documented build/availability negative
- [ ] T4 Framerater and missyhud installed/verified/removed on a separate profile, **or** `blocked` with the host stick/profile check recorded (no plugins on lanes)
- [ ] T5 recipe updated with measurements/corrections; memory-map §7 pointer; strict docs; commit/push; lanes unlocked

## 8. Result

_To be written on close._
