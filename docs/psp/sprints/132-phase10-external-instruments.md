# Sprint 132 (P10-S57) — External reference instruments

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S57 |
| Branch / base commit | `master` @ `4114b8a79`; driver pspgu `b59`; recipe `docs/psp/recipes/external-instruments.md` |
| Started / closed | 2026-12-15 / — |
| Build number(s) | no driver/library change expected; external tool versions/SHAs recorded |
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
- **One lane/session for repo runs; external benchmarks use their own Memory
  Stick and XMB launch.** Record the measured clock (timed loop/`clock_probe`),
  not only the ARK getter.

**Commands.**

```sh
# repo evidence remains the gate
PSP_DEVICE_APPROVED=1 ./tools/psp-bench.sh --label p10s57-control --driver pspgu
# external instruments: build/fetch per recipe, verify SHA/licence, copy to a
# separate memory stick, launch from XMB, let tools write their logs/screenshots.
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

- [ ] Branch at `master` @ `4114b8a79` or later; repo worktree clean; driver
  `b59` `./tools/pspgu-build.sh --verify-install` clean.
- [ ] Lane B and Lane A free (`PSP_LANE_OWNER=studio-1`); bridges on ports
  10000 and 11000; no plugin enabled on either lane root/profile.
- [ ] A separate Memory Stick/profile available for external tools; AC power;
  battery/charge state recorded.
- [ ] Tool releases/sources obtained from the recipe links; SHA-256 and licence
  status recorded; ARK plugin registration format confirmed on the installed
  ARK version.
- [ ] User approval for any kernel/ME tool run; safety notes read first.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Source/licence/SHA register for PSPBench, ElectroBench-ports, Framerater, missyhud, PSP-HUD; build ElectroBench PSP (`make -C psp`) or record build failure; stage on separate stick without adding files to the repo | `todo` | each tool has source URL, release/build, SHA-256, licence status and install path in §7; no unlicensed binary in repo; ARK/CFW registration verified | — |
| T2 | PSPBench user-mode GE reference: run GEBENCH on Lane B/Street at 333/166 and Lane A/PSP-1000 at 222/111 (or the console configured for the session); optionally GESAMPV/PROFGE; record measured clock, GEBENCH triangles/fill/format rows, logs and screenshots | `todo` | two runs per console; measured clock recorded (timed loop, not getter); logs/screenshots archived outside repo; differences explained (PSPBench notes PSP-1000 ≈ PSP-3008 at 333 within 0.34 % in its report); no kernel/ME benches run without approval | — |
| T3 | ElectroBench reference: run scenes 2 and 4 at the same stock clocks; record scene scores/fps and runs; note SDK libpspgu/`-ffast-math` and non-redistribution status | `todo` | two runs per scene/clock; clock and scene recorded; result labelled external-only, never compared to raylib `work` | — |
| T4 | Plugin HUD sanity check on a separate stick/profile: verify Framerater (`fps.ini`, NOTE toggle, logging path) and missyhud (ARK `SEPLUGINS.TXT`, L+R+Start, config, FPS flip vs `(ge)` tag) on one known workload; optionally PSP-HUD only if needed with clock changer disabled; record overhead/behaviour and remove plugins afterwards | `todo` | plugin on/off works; no plugin present on lane roots or capture runs; observed FPS source tag/clock readout recorded; overlay/pixel/capture interference documented; uninstall confirmed | — |
| T5 | Close: fold verified notes/corrections into the recipe, add external reference table or pointer in memory-map §7, strict docs, commit/push, unlock lanes | `todo` | recipe corrections applied; memory-map updated; `mkdocs build --strict`; no repo gate changes; lanes unlocked; `git status` clean | — |

### Task log (append-only)

- 2026-12-15 — sprint written with the external instruments recipe; all tasks `todo`

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| repo gate impact | zero: no library/driver/gate changes | — | `[practice]` |
| external reference rows | tool + build/SHA + measured clock + 2 runs, logs/screenshots saved | — | `[practice]` |
| plugin isolation | no plugin on lane runs/captures; separate stick; removed after | — | `[practice]` |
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
- [ ] T4 Framerater and missyhud installed/verified/removed on a separate profile; behaviour and limitations recorded
- [ ] T5 recipe updated with measurements/corrections; memory-map §7 pointer; strict docs; commit/push; lanes unlocked

## 8. Result

_To be written on close._
