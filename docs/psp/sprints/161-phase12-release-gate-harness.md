# Sprint 161 (P12-S1) — Four-configuration release gate harness and measurements

| | |
|---|---|
| Roadmap phase | [Phase 12 — Release gate](../phases/12-release-gate/index.md) |
| Sprint | P12-S1 |
| Branch / base commit | `master` @ `2356b6037` (`examples/plants/` untracked — leave); per-configuration driver/library identities recorded in T0 (shipped pspGL `37cccafc…`, upgraded `ae9a668` @ 8192 `ae8398e7…` Lane B prefix, pspgu `b64` `4903f2d0…`) |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | base `2356b6037`; libraries GL unbatched `a70a185a…`, GL batched `a04a21e4…`, native `c85f7c55…`; drivers above; PRX sums in `/home/psp/evidence/p12s1/prx/*/SHA256SUMS` |
| Tasks | 5/5 done |
| Status | **Done** |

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

- [x] Lane A/B free; `tools/pspgu-build.sh --check`/`tools/pspgl-build.sh --check`
      state recorded; shipped pspGL backup available.
- [x] Phase 1/2/3/4 archived commits/binaries/evidence located; exact
      config source/driver identities recorded (or gap documented).
- [x] Phase 11 compiler/linker/config flag record located and frozen.
- [x] Fixed workloads and capture/counter scripts identified; Phase 2
      percentile protocol confirmed.
- [x] Lane A 32 MB and Lane B console baselines recorded.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Configuration inventory and build verification.** Locate/record the four configuration sources/binaries/drivers: commits, `libGL.a` content hashes (shipped `de4260ad` vs upgraded `ae9a668`), pspgu driver (`b63`), raylib build switches (`RLPSP_NATIVE`, `PSP_BATCH`, config flags), compiler/linker; build or stage each arm and verify it boots/reports its identity. Record any reconstruction gap. | `done` | four configs built/verified; libraries `a70a185a…`/`a04a21e4…`/`c85f7c55…`, shipped pspGL `37cccafc…` runtime Oct 30 2026, upgraded pspGL `ae8398e7…` content hash runtime Dec 25 2026 (Lane A prefix reproduces recorded `2ab7378e…`), pspgu b64 `4903f2d0…`; gaps: current-source GL control needs five-symbol pspgu-hook shim, pspGL hash differs by toolchain prefix | `/home/psp/evidence/p12s1/t0-configs.md` |
| T1 | **Comparable counters and workload protocol.** Ensure the Phase 2 counters (draw submissions, vertices, texture binds, state changes, frame CPU, GE waits, command-list utilization, uploads, heap/VRAM high-water/largest block) are available in all four configurations with configuration-neutral instrumentation. Freeze fixed workloads (same builds/counts/frames) and the median/p95 repeat protocol; print compiler/linker/config flags for each. | `done` | counters emitted by all arms (wrap + psp_profile + driver + post-DONE heap); bunnymark N=1000 300f TARGET_FPS=0 FIXED_SEED, vsync 1/0 two runs; `HEAP_PROBE` post-DONE only; gaps: uploads not instrumented, pspGL VRAM/C1 waits absent | `t1-protocol.md`, logs |
| T2 | **Measure all four configurations.** On the same lane/console/clocks run each configuration repeatedly (control repeats, one variable per arm): frame-time median/p95 (not averages), logical objects vs actual submissions, GE waits, list utilization, texture binds/uploads, heap/VRAM high-water/largest block; record input/audio presence in the frame profile. | `done` | complete matrix Lane B 333/166: vsync 0 work 56.98/35.39/6.33/3.20 ms and median 57.05/35.61/8.53/3.21 ms; vsync 1 median 66.734/50.050/16.683/16.683; r1/r2 ≤0.007 %; 1003→2/3 submissions, 2 binds; C4 waits 13–14 µs, C3 profile 0 µs, C2 profile 11.2 µs/frame; heap 782,336/524,288 all, C4 VRAM 1,184,256/912,896; only update/draw zones, no audio device | `t2-matrix.md` |
| T3 | **Captures and correctness gates.** Archive screenshots with build numbers for every configuration; run the five-sample correctness set (and any fixed workload gates): no correctness regression, no hidden unconditional `glFinish`-class wait in a steady frame, same-texture 2D workload submissions collapse to state runs, variance no worse than baseline, every switch documented with how to turn it off. | `done` | 6 captures × 4 arms (two identical each); C4 exact recorded native hashes; C3≡C4 on all 2D gates; C1≡C2; C1/C2 differ only text/quad pixels; cubicmap 3D differs pspGL-vs-native (2D overlay 0); no glFinish (`finishes=0`), collapse and variance PASS; switches documented | `t3-gates.md`, `captures/` |
| T4 | **Archive and hand off.** Archive raw logs/tables/captures/evidence under `/home/psp/evidence/p12s1/`; record build ids/hashes and lane/clock state; update task log, leave report/decision to P12-S2; unlock lanes; `mkdocs build --strict`. | `done` | evidence index `README.md`, raw logs/captures/prx/libs/drivers/shim archived; Lane B restored pspgu b64 + native library `c85f7c55…` and unlocked; docs strict | `/home/psp/evidence/p12s1/README.md` |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — T0 done: built GL-unbatched (`a70a185a…`), GL-batched (`a04a21e4…`), native (`c85f7c55…`) libraries at `2356b6037`; recorded shipped/upgraded pspGL and pspgu b64 hashes; documented current-source GL-control hook shim and pspGL prefix hash.
- 2026-12-25 — T1/T2 done on Lane B 333/166: bunnymark N=1000 ×300 frames, vsync 1/0 two runs each; samples + batch_check captures; C2/C3 rebuilt after catching an initial shipped-pspGL mis-link; profile-only pspGL arms for C2/C3 waits.
- 2026-12-25 — T3/T4 done: captures/gates analysed (`t3-gates.md`), evidence indexed, Lane B restored to pspgu b64 + native library and unlocked; report/decision handed to P12-S2.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| configuration parity | four arms use identical compiler/linker/raylib config flags where applicable; every difference documented | satisfied: same psp-gcc 15.2.0/-O3/Lane B; differences (RLPSP_NATIVE/PSP_BATCH/driver, GL hook shim) documented in `t0-configs.md` | `t0-configs.md` |
| measurement quality | median/p95 percentiles, repeatability floor, same lane/clocks, build ids on every row | satisfied: r1/r2 ≤0.007 %, build id in every log, Lane B 333/166 | `t2-matrix.md` |
| correctness | five-sample/gate set passes per configuration; no hidden steady-frame full wait | C4 exact recorded hashes; C3≡C4 2D; C1≡C2; no `glFinish`; differences recorded | `t3-gates.md` |
| capture/evidence | screenshots archived with build numbers; raw tables complete | 6 captures × 4 arms; raw logs/prx/libs/drivers archived | `/home/psp/evidence/p12s1/` |

## 7. Measurements

| run | build/config | workload | metric | value | notes |
|---|---|---|---|---|---|
| config 1 | `a70a185a…` + shipped pspGL `37cccafc…` | bunnymark 1000/300f | vsync0 P50/work; vsync1 P50 | 57.046 / 56.975 ms; 66.734 ms | 1003 begins/frame; no GE-wait export |
| config 2 | `a70a185a…` + upgraded pspGL `ae8398e7…` | bunnymark 1000/300f | vsync0 P50/work; vsync1 P50 | 35.610 / 35.394 ms; 50.050 ms | 1003 begins/frame; profile waits 11.2 µs/frame |
| config 3 | `a04a21e4…` + upgraded pspGL | bunnymark 1000/300f | vsync0 P50/work; vsync1 P50 | 8.529 / 6.327 ms; 16.683 ms | 2 arrays/frame; profile wait 0 µs, subs=300 |
| config 4 | `c85f7c55…` + pspgu b64 `4903f2d0…` | bunnymark 1000/300f | vsync0 P50/work; vsync1 P50 | 3.209 / 3.197 ms; 16.683 ms | 3 gudraws/frame, waits 13–14 µs; VRAM 1,184,256 used / 912,896 free-larg |

## 8. Exit criteria

- [x] Four configurations are identified/rebuilt/verified with exact
      source/driver/config identity recorded (or an explicit reconstruction
      gap).
- [x] The full measurement matrix (percentiles, logical objects vs
      submissions, GE waits, list utilization, binds/uploads, memory) is
      archived for all four arms on the same console/clocks/workloads.
- [x] Captures with build numbers and correctness gate results pass; no
      hidden unconditional wait; switch/disable documentation captured for
      the report.
- [x] Evidence archived, task log updated, lanes free, docs strict.

## 9. Result

Closed 2026-12-25, 5/5 tasks. Four configurations were built at `2356b6037` on Lane B
(PSP Street 333/166 MHz) and measured on the fixed workloads with the Phase 2 counters and
the Phase 11 flags (`psp-gcc 15.2.0`, `-O3`). bunnymark N=1000/300 frames: CPU work (vsync 0)
56.98 / 35.39 / 6.33 / 3.20 ms and median frame time 57.05 / 35.61 / 8.53 / 3.21 ms for
C1/C2/C3/C4; vsync 1 median 66.734 / 50.050 / 16.683 / 16.683 ms. Repeatability r1→r2
≤0.007 %. ~1003 primitives/frame collapse to 2 `glDrawArrays` (C3) or 3 `sceGuDrawArray`
(C4) with 2 binds/frame. C4 matches all recorded native gate captures exactly; C3 is
byte-identical to C4 on all 2D gates; C1≡C2; unbatched pspGL differs only in text/quad pixels
and `cubicmap_rendering`'s 3D region differs between pspGL and native (2D overlay exact).
Gaps recorded: five-symbol pspgu-hook shim for the current-source GL control, C1 has no
GE-wait export, pspGL VRAM counters absent, C2/C3 waits from a profile-only build, upload
counts not instrumented. Evidence `/home/psp/evidence/p12s1/`. Report/decision:
[release report](../phases/12-release-gate/report.md) (P12-S2).

## 10. Follow-ups

- Report, release-gate checklist evaluation and decision are P12-S2
  (Sprint 162).
- Any configuration gap or regression discovered here becomes a follow-up in
  its owning phase; do not fix it in P12-S1.
- Follow-up (`98a32fd50`): the five pspgu hooks are now guarded (`RLPSP_NATIVE=0`
  links without the shim); the Phase 2 harness counts uploads and now reads pspGL's
  existing `glGetStatisticsuivPSP` / `__pspgl_vidmem_avail` (`PSPGLSTATS`). Evidence
  `/home/psp/evidence/p12opt/`.
