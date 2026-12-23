# Sprint 161 (P12-S1) — Four-configuration release gate harness and measurements

| | |
|---|---|
| Roadmap phase | [Phase 12 — Release gate](../phases/12-release-gate/index.md) |
| Sprint | P12-S1 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); per-configuration driver/library commits from phases 1–5 recorded in T0 |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | one build id per configuration/run; record `libraylib.a`/`libGL.a` sha256 and driver content hash per config |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Phase 12 is not started. Its exit criterion is four
configurations measured on the **same console, same workload, same clocks**
with one report and a decision about whether anything still needs the
direct-GU path. The four configurations are fixed by the phase:

1. shipped pspGL (pspdev's 2022 build, `de4260ad`) + unbatched raylib (phase 1 baseline)
2. upgraded pspGL (`TheMrIron2/pspgl` @ `ae9a668`, content hash `2ab7378e…`, `tools/pspgl-build.sh`) + unbatched raylib
3. upgraded pspGL + PSP batcher (phase 4)
4. native GU backend (current default: `RLPSP_NATIVE=1`, pspgu driver `b63`, `PSP_BATCH=1`)

Compiler (`psp-gcc 15.2.0`), linker and raylib config flags are held identical
across configurations and printed with the report; Phase 11 chose them. This
sprint builds/runs the four arms, collects the Phase 2 counters and captures,
and archives the data. The report and decision are P12-S2 (Sprint 162).

**Read before acting**, in this order:

1. [Phase 12](../phases/12-release-gate/index.md) — configurations, task
   checklist, release gates, decision question.
2. [Phase 2 (Sprints 003–004)](../phases/02-instrumentation/index.md) —
   counters, percentile protocol, repeatability floor; [Sprint 003](003-phase2-counters.md)
   / [Sprint 004](004-phase2-baselines.md).
3. [Phase 3](../phases/03-pspgl-upgrade/index.md) (`ae9a668`, pspGL build
   recipe), [Phase 4](../phases/04-rlgl-batcher/index.md) (batcher switch/
   behavior), [Phase 5](../phases/05-native-gu-backend/index.md) (pspgu
   native backend, driver numbers/VRAM), [Phase 11](../phases/11-general-optimisation.md)
   (chosen compiler/linker/config flags).
4. `tools/pspgl-build.sh` (`--check`, restore instructions),
   `tools/pspgu-build.sh` (`--check`, `--restore`), `src/Makefile`
   (`RLPSP_NATIVE`, `PSP_BATCH`, `PSP_BATCH_CAP`, config flags),
   `docs/psp/environment.md`, `docs/psp/memory-map.md` §5/§6/§15.

**First action.** Build the configuration inventory: locate the archived
phase 1/2/3/4 commits, binaries and evidence; record exact commit sha,
`libGL.a` content hash, driver version, `RLPSP_NATIVE`/`PSP_BATCH` and all
other raylib config flags for each of the four configurations. If an exact
historical binary cannot be rebuilt, record the archived artifact and its
provenance rather than silently substituting a current build.

**Hard rules.**

- **Same console, same clocks, same workload, one variable per arm.** Record
  console lane, clock, workload build id/hash and run order; control runs
  repeated (median/p95, not averages) and same compiler/linker/raylib config
  flags printed for every configuration.
- **Configurations are fixed by the phase.** Do not add/drop a configuration
  or change the Phase 11 flags for just one arm; if an arm is impossible to
  reconstruct, record that fact and its evidence and use the closest archived
  build with an explicit note.
- **Counters must be comparable.** Use the Phase 2 draw/vertex/bind/state/
  CPU/GE-wait counters (and list utilization/uploads where available) in all
  four arms; any instrumentation added for comparability must be
  configuration-neutral and not change pixels.
- **Evidence per configuration.** Every run has build number/id, screenshots
  archived with build numbers, capture hash; no chat-only results.
- **No renderer/driver feature changes.** Driver/glue changes belong to
  their owning phases; this sprint only selects/installs the recorded
  configuration drivers and measures.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary (64 MB
  Street), Lane A 32 MB spot-check for boot/memory claims; evidence
  `/home/psp/evidence/p12s1/`; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

# record toolchain/config once:
psp-gcc --version; git rev-parse HEAD; sha256sum src/libraylib.a
./tools/pspgu-build.sh --check           # native config 4: b63 0fc304b3…
./tools/pspgl-build.sh --check           # upgraded pspGL: 2ab7378e…

# per configuration (record the exact commit/flags and restore drivers):
#   1: phase-1 baseline source/binary + shipped pspGL + unbatched raylib
#   2: same raylib source + upgraded pspGL + unbatched
#   3: batcher build (e.g. PSP_BATCH=1, RLPSP_NATIVE=0) + upgraded pspGL
#   4: current native GU default (RLPSP_NATIVE=1, PSP_BATCH=1, pspgu b63)
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p12s1_build.log 2>&1
sha256sum src/libraylib.a

# fixed workloads/captures and phase-2 counters; run each arm with the same
# build ids, repeated control runs, and capture after DONE.
./tools/psp-lane.sh --lane b lock --purpose "P12-S1 four-config release gate"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** Feature work in any phase, `examples/`, `examples/plants/`,
driver source unless a documented config switch/install is required, release
decision/report text (P12-S2 / 162 owns it).

**Done means** §8, with evidence in each task row.

## 1. Objective

Reconstruct and verify the four Phase 12 configurations on the same console/
clocks/workloads with identical compiler, linker and raylib config flags;
collect comparable Phase 2 counters (percentiles, submissions, GE waits,
binds/uploads, list utilization, memory) and screenshots for each arm, and
archive a complete measurement matrix for the release report.

## 2. Why now

The release gate is the only remaining phase that proves the final stack
against its ancestors. Phase 11 fixed the toolchain/config baseline and the
native backend has settled defaults; running the four-arm matrix now gives
an evidence-based answer to whether the direct-GU path justified its
maintenance cost and whether the 227-sample/corpus and hotpath work is
comfortably inside budget.

## 3. Scope

**In:** configuration inventory/driver switching via existing scripts,
temporary source/build checkouts or archived artifacts for phases 1–4,
workload builds/captures, Phase 2 comparable counters, raw measurement
tables/logs, evidence archive.

**Out:** renderer/driver/feature changes, new optimization, report prose/
release decision (P12-S2), other phase sprints, public API changes,
`examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; `tools/pspgu-build.sh --check`/`tools/pspgl-build.sh --check`
      state recorded; shipped pspGL backup available.
- [ ] Phase 1/2/3/4 archived commits/binaries/evidence located; exact
      config source/driver identities recorded (or gap documented).
- [ ] Phase 11 compiler/linker/config flag record located and frozen.
- [ ] Fixed workloads and capture/counter scripts identified; Phase 2
      percentile protocol confirmed.
- [ ] Lane A 32 MB and Lane B console baselines recorded.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Configuration inventory and build verification.** Locate/record the four configuration sources/binaries/drivers: commits, `libGL.a` content hashes (shipped `de4260ad` vs upgraded `ae9a668`), pspgu driver (`b63`), raylib build switches (`RLPSP_NATIVE`, `PSP_BATCH`, config flags), compiler/linker; build or stage each arm and verify it boots/reports its identity. Record any reconstruction gap. | `todo` | four configs identified/built/verified; exact sha/content hashes/flags printed; gap noted if any | `/home/psp/evidence/p12s1/t0-configs.md` |
| T1 | **Comparable counters and workload protocol.** Ensure the Phase 2 counters (draw submissions, vertices, texture binds, state changes, frame CPU, GE waits, command-list utilization, uploads, heap/VRAM high-water/largest block) are available in all four configurations with configuration-neutral instrumentation. Freeze fixed workloads (same builds/counts/frames) and the median/p95 repeat protocol; print compiler/linker/config flags for each. | `todo` | counters emitted by each arm; protocol/flag table recorded; no pixel-affecting instrumentation | protocol/counter logs |
| T2 | **Measure all four configurations.** On the same lane/console/clocks run each configuration repeatedly (control repeats, one variable per arm): frame-time median/p95 (not averages), logical objects vs actual submissions, GE waits, list utilization, texture binds/uploads, heap/VRAM high-water/largest block; record input/audio presence in the frame profile. | `todo` | complete measurement matrix per workload/config/run; repeatability recorded; input/audio absence verified | raw logs/tables |
| T3 | **Captures and correctness gates.** Archive screenshots with build numbers for every configuration; run the five-sample correctness set (and any fixed workload gates): no correctness regression, no hidden unconditional `glFinish`-class wait in a steady frame, same-texture 2D workload submissions collapse to state runs, variance no worse than baseline, every switch documented with how to turn it off. | `todo` | five samples/configured gates pass; captures/build ids archived; release-gate checklist filled with evidence | captures, gate table |
| T4 | **Archive and hand off.** Archive raw logs/tables/captures/evidence under `/home/psp/evidence/p12s1/`; record build ids/hashes and lane/clock state; update task log, leave report/decision to P12-S2; unlock lanes; `mkdocs build --strict`. | `todo` | evidence index complete; task log updated; lanes free | evidence index |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| configuration parity | four arms use identical compiler/linker/raylib config flags where applicable; every difference documented | — | — |
| measurement quality | median/p95 percentiles, repeatability floor, same lane/clocks, build ids on every row | — | — |
| correctness | five-sample/gate set passes per configuration; no hidden steady-frame full wait | — | — |
| capture/evidence | screenshots archived with build numbers; raw tables complete | — | — |

## 7. Measurements

| run | build/config | workload | metric | value | notes |
|---|---|---|---|---|---|
| config 1 | | fixed workloads | frame p50/p95, submissions, waits, memory | | shipped pspGL + unbatched |
| config 2 | | fixed workloads | frame p50/p95, submissions, waits, memory | | upgraded pspGL + unbatched |
| config 3 | | fixed workloads | frame p50/p95, submissions, waits, memory | | upgraded pspGL + batcher |
| config 4 | | fixed workloads | frame p50/p95, submissions, waits, memory | | native GU |

## 8. Exit criteria

- [ ] Four configurations are identified/rebuilt/verified with exact
      source/driver/config identity recorded (or an explicit reconstruction
      gap).
- [ ] The full measurement matrix (percentiles, logical objects vs
      submissions, GE waits, list utilization, binds/uploads, memory) is
      archived for all four arms on the same console/clocks/workloads.
- [ ] Captures with build numbers and correctness gate results pass; no
      hidden unconditional wait; switch/disable documentation captured for
      the report.
- [ ] Evidence archived, task log updated, lanes free, docs strict.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Report, release-gate checklist evaluation and decision are P12-S2
  (Sprint 162).
- Any configuration gap or regression discovered here becomes a follow-up in
  its owning phase; do not fix it in P12-S1.
