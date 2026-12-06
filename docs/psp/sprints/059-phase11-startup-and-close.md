# Sprint 059 (P11-S8) — Startup, power, teardown and close

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S8 |
| Branch / base commit | `master` @ `b6243926`; driver pspgu `b41`; reviewed 2026-12-06 |
| Started / closed | 2026-11-21 (written) / — |
| Build number(s) | pspgu `b41`; default library (`PSP_LOAD_IO=1`, `PSP_VFPU_SINCOS=1`, no heap declaration) |
| Tasks | 0/9 done |

## 0. Handover

**Situation.** Sprints 052–058 measure and change the steady frame, the load path, the heap and the VFPU. What
is left is the boot path, the clock, teardown, suspend/resume and the phase close. The boot line identifies the
build, but the time from module load to the first presented frame is not split. There are **no `boot_probe` or
`teardown_probe`** harnesses yet (T0 creates them), and **`CloseWindow()` ends in `ClosePlatform()` →
`sceKernelExitGame()` (`rcore_psp.c:1326`)**, so a "close twice" test is only meaningful for `CloseAudioDevice`;
the window close is the exit itself. `scePowerSetClockFrequency(pll,cpu,bus)` exists in `psppower.h:228`; the
library sets no clock, so the default arm is the firmware's. This sprint measures the remaining startup and power
costs, then produces the phase's final profile and exit table.

**Read before acting**, in this order:

1. `../memory-map.md` §5 Phase 11 — the exit criteria; §3 — the partition/heap facts; §6 — the measurement
   protocol; §9 — the `sceKernelExitGame`/PSPink trap and the reset loop.
2. `../phases/11-general-optimisation.md` §0 and §Exit criteria — the full list this sprint closes.
3. `../sprints/052-phase11-measurement-harness.md` §5 — the boot line and zones; `057` §5 — the heap/stacks;
   `058` §5 — the load path.
4. `src/rcore.c` — `InitWindow` (`:591`), `CloseWindow` (`:737`) and the platform init/finalize order;
   `src/platforms/rcore_psp.c` — `InitPlatform` (`:1088`), `ClosePlatform` (`:1323`, `sceKernelExitGame` at
   `:1326`). Cite symbols, not line numbers.
5. `src/rcore.c` — `InitAudioDevice`/`CloseAudioDevice` (phase 9 state), `LoadFontDefault`, the default
   texture; `src/raudio.c` — the audio init path.
6. `$PSPDEV/psp/sdk/include/psppower.h` — `scePowerSetClockFrequency`; the PSP default clock and the 333 MHz
   A/B; `pspthreadman.h` — `sceKernelExitGame`, thread termination.

**First action.** Add the boot split to the sprint 052 boot line: host timestamp at launch, in-app timestamp at
`main`, after `InitPlatform`, after the first asset load, after `InitAudioDevice`, and at the first presented
frame. Run it once with the current build; the split decides which deferral is worth trying.

**Hard rules.**

- **Clock is a reported variable, never a design premise.** A 333 MHz win is reported with the battery/heat cost;
  it does not become the default silently.
- **Do not call `sceKernelExitGame` in a measurement app.** It drops the PSPLink session and the console to the
  XMB. Log `DONE` and sleep; `reset` from the host.
- **Teardown is tested in a separate build.** The normal samples stay resident; a `teardown_probe` may call
  `CloseWindow`/`CloseAudioDevice` twice and then exit, but it is not the measurement build.
- **Suspend/resume is a validity check, not a benchmark.** The goal is that pools, handles and pointers survive;
  no per-frame work is lost or repeated.
- **The final profile uses the chosen arms.** Do not mix flags, heap declarations or VFPU settings between rows.
- **The phase closes only when every exit criterion has a row or a written deferral.** A missing criterion is a
  blocker, not a footnote.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P11-S8 boot/teardown"
./tools/psp-lane.sh --lane a up
mkdir -p /home/psp/evidence/sprint059

HOSTFS=/home/psp/psp-lanes/p1000
PORT=11000

# Boot split: three runs per clock arm, in-app segments printed by the probe.
boot_arm() {                                     # $1 tag, $2 CLOCK_MHZ (empty = firmware default)
    ( cd psp-tests/boot_probe && find . -name '*.o' -delete \
        && make PSP_LARGE_MEMORY=0 CLOCK_MHZ="$2" >/tmp/boot-$1-build.log 2>&1 ) \
        || { tail -20 /tmp/boot-$1-build.log; return 1; }
    cp psp-tests/boot_probe/boot_probe.prx "$HOSTFS/s9-boot.prx"
    echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
    sleep 9
    ( printf './s9-boot.prx\n'; sleep 20 ) | timeout 40 pspsh -p $PORT 2>&1 \
        | tr '\r' '\n' | tee "/home/psp/evidence/sprint059/boot-$1.log"
}

boot_arm default-1 ""
boot_arm default-2 ""
boot_arm default-3 ""
boot_arm clock333-1 "333"
boot_arm clock333-2 "333"
boot_arm clock333-3 "333"

# Teardown: a separate PRX; the window close is the exit, so the host resets afterwards.
( cd psp-tests/teardown_probe && find . -name '*.o' -delete \
    && make PSP_LARGE_MEMORY=0 >/tmp/teardown-build.log 2>&1 )
cp psp-tests/teardown_probe/teardown_probe.prx "$HOSTFS/s9-teardown.prx"
for i in $(seq 1 10); do
    echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
    sleep 9
    ( printf './s9-teardown.prx\n'; sleep 12 ) | timeout 30 pspsh -p $PORT 2>&1 \
        | tr '\r' '\n' | grep -E "TEARDOWN|Exception" | tee -a /home/psp/evidence/sprint059/teardown-10.log
done

./tools/psp-lane.sh --lane a unlock
```

`make clean` is not trusted in this tree — always `find . -name '*.o' -delete` before an arm.

**Do not touch.** The steady-frame optimisations from 053–058, the renderer, pspgu, the audio backend's mixing
or the input mapping. This sprint adds startup/power/teardown instrumentation and closes the phase.

**Done means** §8, with the boot split, the clock table, the teardown/suspend results, the final profile and the
phase exit table.

## 1. Objective

Six falsifiable results:

1. The boot path is split into module load (host timestamp), `main`, `InitPlatform`, asset load, audio init and
   first presented frame; each segment has a time and the sum is reconciled with the total.
2. Deferring an optional subsystem until first use is tested; the boot and first-frame costs are recorded, or the
   deferral is rejected with the reason.
3. 222 MHz and 333 MHz have frame/load rows on the same workload; the battery/heat observation is recorded as a
   reported variable, not a default change.
4. Teardown of the chosen build has no double free or double `Terminate`; a `reset`-driven loop survives repeated
   runs.
5. Suspend/resume leaves pools, handles and pointers valid; no per-frame work is lost.
6. The final full-frame/full-load profile has a named budget table with a residual; every Phase 11 exit criterion
   is either met with a row or explicitly deferred.

## 2. Why now

This is the phase close. Sprints 052–058 produce the frame, load, heap, VFPU and I/O numbers; this sprint
measures the remaining startup/power/teardown costs and assembles the evidence. It advances the phase's final
exit criteria and produces the report that phase 12 will consume.

## 3. Scope

**In:** `src/platforms/rcore_psp.c` (boot split, clock switch, teardown/suspend hooks), `src/rcore.c`
(`InitWindow`/`CloseWindow` ordering only if needed), the boot line, a `psp-tests/boot_probe` and
`psp-tests/teardown_probe`, the final profile tables and the phase close.

**Out:** steady-frame changes, renderer/pspgu, audio mixing, input mapping, new features. If a final profile
finds a regression, it is a follow-up to the owning sprint, not a new optimisation here.

## 4. Preconditions

- [x] Sprints 052–058 are closed (056–058 closed 2026-12-06; 052–055 closed/parked with reasons)
- [x] The default is the chosen one: `PSP_LOAD_IO=1`, `PSP_VFPU_SINCOS=1`, no heap declaration, `-O3`
- [ ] The boot line and zones are in place; the capture gate is archived
- [ ] A 30-minute soak harness exists (057)
- [ ] The phase 13 tier-A corpus (or the five phase 1 samples) is available for parity
- [ ] `pspsh` answers; `reset` leaves partition 2 at 25,149,440 bytes
- [ ] `git status` understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Harnesses**: create `psp-tests/boot_probe` (segments: main, InitWindow, first asset load, InitAudioDevice, first presented frame; `CLOCK_MHZ` switch) and `psp-tests/teardown_probe` (audio double close, then the window close that exits) | `todo` | both build and boot; the boot rows sum inside the host total; the teardown log names the order | — |
| T1 | **Boot split**: host launch timestamp; `main`, `InitPlatform`, asset load, audio init and first presented frame in-app; reconcile the sum | `todo` | each segment has a median over at least three runs; the total matches the host timestamp | — |
| T2 | **Defer optional subsystems**: move font/audio/other optional init to first use; measure boot and first-frame cost | `todo` | the deferred build boots; the first-use cost is recorded; the deferral is kept or rejected | — |
| T3 | **Clock A/B**: 222 vs 333 MHz on the same workload; record frame/load and battery/heat notes | `todo` | both arms run; the clock is in the boot line; the default is unchanged unless explicitly decided | — |
| T4 | **Teardown**: `CloseAudioDevice` twice (idempotent), then the window close that ends in `sceKernelExitGame`; no double free or double `Terminate`; repeated reset loop | `todo` | 10 runs survive; no crash at close; the log names the teardown order | — |
| T5 | **Suspend/resume**: HOME/suspend and resume; pools/handles/pointers valid; no lost per-frame work | `todo` | a resumed run continues and logs the same state; no stale handle | — |
| T6 | **Final profile**: full frame and load with the chosen arms; budget table with update/draw/swap/load/residual | `todo` | every zone row has a source and a residual; counters owned-zero | — |
| T7 | **Corpus parity and soak**: phase 13 tier-A (or five samples) captures; 30-minute soak; guards zero | `todo` | captures identical; free/largest stable; guards pass | — |
| T8 | **Phase close**: write the exit table, update memory-map §3/§5/§9 and the phase page, archive `SHA256SUMS` | `todo` | every exit criterion has a row or a deferral; docs build clean | — |

### T1 design

- The host timestamp covers module load and the PSP loader; the in-app timestamps cover `main`,
  `InitPlatform`, the first asset load, `InitAudioDevice` (if phase 9 is in) and the first `EndDrawing` that
  presents a frame.
- Three runs at least; report median and p95. The sum of the in-app segments must fit inside the host total;
  the loader/boot segment is the difference, named explicitly.
- Use `sceKernelGetSystemTimeWide()` for the in-app segments; do not use `GetTime()` (it is the 055 boundary).

### T2 design

- Candidates: the default font, audio init, a large asset load, optional format registration. Move one at a
  time; a subsystem that is needed on the first frame cannot be deferred.
- The deferral must not change the public API or the first-frame output. If the first `DrawText`/`PlaySound`
  pays the init, record that cost; a boot win that moves the cost into the first frame is not a win unless the
  first frame has slack.
- Keep the default font available for `DrawText`; a deferral that breaks the default font path is a reject.

### T3 design

- The current code does not set the clock; the PSP default is the 222 MHz arm. Add a `CLOCK_MHZ` switch in the
  test/probe and, if adopted, `scePowerSetClockFrequency(333,333,166)` in `InitPlatform()`.
- The 333 arm changes both CPU and bus; record the frame/load and the observation (heat, battery, fan if
  available). Do not make 333 the default without the user's decision, and do not compare a 333 arm against a
  222 control.
- The boot line must report the clock so a later reader can attribute the number.

### T4 design

- `ClosePlatform()` calls `sceKernelExitGame()`, and `CloseWindow()` reaches it — so the window cannot be
  closed twice in one session. The probe calls `CloseAudioDevice()` twice (the idempotent part), logs the order
  and `TEARDOWN`, then calls `CloseWindow()`; the exit is the expected end and the host `reset` starts the next
  run.
- Check the teardown order: audio, assets, window, platform, timer. A double free is a crash or a log; a double
  `Terminate` is a hang. Record both.
- Run the reset loop 10 times; a leak or a failed second run is a result.

### T5 design

- Use the PSP's suspend/resume (HOME) with the app running; on resume, verify the frame counter, the heap map
  and the open handles. A pointer into volatile memory (if 057 implemented it) must be restored or the app must
  fail visibly.
- Do not count the suspend gap in the frame time; record it separately. A resumed frame that repeats work is a
  bug; one that drops it is acceptable if the state is consistent.

### T6 design

- Use the chosen flags/config/heap/VFPU/loader arms. The budget table has rows for update, draw, swap/GE wait,
  load, decode, audio (if in), and the residual. Every row names the counter and the build.
- The counters guard reports owned doubles/allocations/opens/logs; a non-zero value is a blocker or a written
  allowlist from 055.
- The load row is a separate table; do not fold it into the frame total.

### T7 design

- Use the phase 13 tier-A captures, or the five phase 1 samples until 13 is ready. Two captures per sample,
  identical, after `DONE`/sleep, per §6. A noisy capture is neither a bug nor correctness.
- The 30-minute soak uses the chosen heap and the steady workload; log free/largest every 60 s and the frame
  median. A shrinking largest block is a leak even if the frame is stable.
- The guard must pass in the final build; an injected failure is only for proving the guard works.

### T8 design

- The phase page's exit criteria table gets one row per criterion: met with evidence, deferred with owner/date,
  or rejected with reason. The memory map's §3/§5/§9 gets the facts this phase measured; do not paste the sprint
  tables.
- Archive the final library, PRX, logs, captures and `SHA256SUMS`; the phase 12 release gate consumes this.
- Run `mkdocs build --strict` and leave the site directory out of the commit.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run
- 2026-12-06 — readiness review: base/driver refreshed; no probes exist (T0); `CloseWindow` exits through `sceKernelExitGame`, so T4's double close is audio-only; lane-a commands

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| boot | split and reconciled; no unexplained segment | | |
| frame | chosen arms; no regression against 052–058 | | |
| load | separate table; no frame stall | | |
| heap | stable over 30 minutes | | |
| clock | 222 vs 333 reported; default unchanged unless decided | | |
| teardown | 10 reset runs survive | | |
| correctness | tier-A/five captures identical | | |

## 7. Measurements

Protocol: device only; `reset` before every run; one variable per arm. Every row carries the boot id and clock.

**Boot split:**

| segment | run 1 | run 2 | run 3 | median | p95 | notes |
|---|---|---|---|---|---|---|
| host launch → `main` | | | | | | |
| `InitPlatform` | | | | | | |
| first asset load | | | | | | |
| audio init | | | | | | |
| first presented frame | | | | | | |
| total | | | | | | |

**Clock:**

| clock | workload | frame median | load median | battery/heat | notes |
|---|---|---|---|---|---|
| 222 MHz | | | | | |
| 333 MHz | | | | | |

**Final profile:**

| zone | median | p95 | source | notes |
|---|---|---|---|---|
| update | | | | |
| draw | | | | |
| swap/GE wait | | | | |
| load | | | | |
| residual | | | | |

**Teardown/suspend/soak:**

| test | result | notes |
|---|---|---|
| close twice | | |
| 10 reset runs | | |
| suspend/resume | | |
| soak 30 min | | |

## 8. Exit criteria

- [ ] the boot split has at least three runs and a reconciled total
- [ ] the optional-subsystem deferral is kept or rejected with the measured first-use cost
- [ ] the clock A/B is reported and the default is explicit
- [ ] teardown survives double close and 10 reset runs
- [ ] suspend/resume leaves the state valid
- [ ] the final frame/load profile has a budget table and a residual
- [ ] the 30-minute soak has stable free/largest
- [ ] the phase 13 tier-A/five-sample captures are identical
- [ ] every Phase 11 exit criterion is met with evidence or explicitly deferred with an owner
- [ ] memory-map §3/§5/§9 and the phase page are updated
- [ ] the archive has `SHA256SUMS`; `mkdocs build --strict` passes

## 9. Result

Not started. Record the boot split, the clock decision, the teardown/suspend results, the final profile and the
phase exit table. The phase closes only when the last row has a verdict.

## 10. Follow-ups

- **Phase 12** consumes the final build, flags and profile; do not re-tune them there without a new A/B.
- If the clock remains 222 MHz, record the battery/heat observation as the reason, not a guess.
- If a phase 13 sample is used for parity, name the sprint and the capture path; otherwise the five-sample gate
  is the documented fallback.
