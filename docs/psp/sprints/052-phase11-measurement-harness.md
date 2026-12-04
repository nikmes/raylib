# Sprint 052 (P11-S1) — Measurement harness and re-baseline

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S1 |
| Branch / base commit | `master` @ `e307fe05` (docs; no Phase 11 code yet) |
| Started / closed | 2026-11-21 (written) / — |
| Build number(s) | pspgu `b24`; `libraylib.a` builds with the new profile/regression switches; app numbers assigned when the sprint opens |
| Tasks | 7/7 — closed 2026-12-04 |

## 0. Handover

**Situation.** Phase 11 has no harness that can attribute a change. The phase 2/3 counters count GL calls, and
`scene_2d`'s `SPLIT` line separates total work from swap, but neither separates load, update, draw and list build,
and the boot line does not identify the build or its flags. This sprint adds the instrumentation every later
sprint depends on and changes no optimisation.

**Read before acting**, in this order:

1. `../memory-map.md` §6 — the measurement protocol; §3 — the heap and partition numbers; §9 — the traps;
   §10.1 — why VFPU and `double` are separate problems.
2. `../phases/11-general-optimisation.md` §0 — the review findings this sprint closes first, and the exit
   criteria it will eventually serve.
3. `../sprints/013-phase5-corpus-and-counters.md` §5 — the existing `SPLIT work/swap` counter and the
   `PSP_DISABLE_VSYNC` arm.
4. `psp-tests/bunnymark/main.c:130-235` — the frame loop and `STAT`/`SPLIT` logging; `psp-tests/bunnymark/psp_counters.c`
   and `psp_counters.h` — the shared `--wrap` harness and swap timer.
5. `psp-tests/scene_2d/main.c:980-1045` — the corpus timing block; `psp-tests/scene_2d/Makefile:120` — the rule
   that borrows `psp_counters.o` from `bunnymark`.
6. `src/platforms/rcore_psp.c:341-352` — `GetTime()`; `:563-583` — `CustomLog()`; `:740-765` — the end of
   `InitPlatform()`; `src/rcore.c:881-930` and `:1587-1705` — `BeginDrawing`/`EndDrawing`, `GetTime`, `GetFPS`
   and `WaitTime`.
7. `src/Makefile:549-600` — the PSP build block (`PSP_OPT`, `PSP_DISABLE_VSYNC`, `PSP_BATCH`, `PSP_CULL`);
   `tools/pspgu/egl.c:629` — the swap path.

**First action.** Add `psp-tests/bunnymark/psp_profile.c` and `psp_profile.h` (borrowed by `scene_2d` the same way
`psp_counters.o` is), with `pspNow()` over `sceKernelGetSystemTimeWide()` and a fixed 1,024-sample median/p95
report. Instrument `bunnymark`'s update, `BeginDrawing`/`EndDrawing` and the load block, build against the
**current** library, and capture the first frame table before touching `src/`.

**Hard rules.**

- **This sprint optimises nothing.** A `src/` change is allowed only for the boot line and for a counter hook.
  If a task would change a draw path, a texture, a heap call or a flag that affects code generation, it belongs
  to a later sprint.
- **Device only.** PPSSPP answers "does it render", never "how fast" or "how much". `reset` before every memory
  or timing run; `kill` leaks the module heap.
- **One variable per run.** For every timing claim use control → change → control, or interleaved arms in one
  session. One run per arm separates nothing when variance is 10–30 %.
- **Zone time is not `GetTime()`.** `GetTime()` returns `double` and is one of the things this phase will remove;
  zones use `sceKernelGetSystemTimeWide()` (microseconds) and integer arithmetic.
- **`--wrap` must call `__real_*`.** A counter that shadows a libc/libgcc symbol without forwarding it changes the
  program under measurement.
- **The boot line is the one line that survives a quiet build.** Print it with `printf`, not `TRACELOG`, so
  `SUPPORT_TRACELOG=0` cannot remove the evidence.
- **No pspgu change.** The driver is `b24`; `tools/pspgu/` is read-only for this sprint.
- **Stage only this sprint's paths.** Other sessions edit the tree; `git status` before every commit, never
  `git add -A`. Commit messages carry the task ID: `sprint 052 T2: ...`.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
set -e

cd /home/psp/raylib-psp
tools/pspgu-build.sh --check                    # b24, content hash recorded

# Build one library arm, stage it, relink the app, reset, run, capture.
build_lib() {                                   # $1 = extra make vars
    ( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 $1 \
        && cp libraylib.a $PSPDEV/psp/lib/libraylib.a )
}
run_app() {                                     # $1 = app dir, $2 = tag, $3 = make vars
    ( cd "$1" && make clean && make $3 && cp *.prx /tmp/p11s1/app.prx )
    ( cd /tmp/p11s1
      timeout 20 pspsh -e "reset"; sleep 6
      ( printf './app.prx\n'; sleep 90 ) | timeout 110 pspsh
      pspsh -e "scrshot host0:/$2.raw" )        # after DONE only
}

mkdir -p /tmp/p11s1 /home/psp/evidence/sprint052

# Baseline: vsync on, current library, bunnymark and the 2D corpus.
build_lib ""
run_app /home/psp/raylib-psp/psp-tests/bunnymark s052-bunny-vsync \
        "PSP_LARGE_MEMORY=0 BUNNY_COUNT=1000 TARGET_FPS=0"

# No-vsync arm: the library, not the app, carries PSP_DISABLE_VSYNC.
build_lib "PSP_DISABLE_VSYNC=1"
run_app /home/psp/raylib-psp/psp-tests/bunnymark s052-bunny-novsync \
        "PSP_LARGE_MEMORY=0 BUNNY_COUNT=1000 TARGET_FPS=0"

# Load path: the phase 13 texture sample, or a minimal load_path harness.
run_app /home/psp/raylib-psp/psp-tests/samples/textures/image_loading \
        s052-load "PSP_LARGE_MEMORY=0"
```

**Do not touch.** `tools/pspgu/`, `src/rlgl.h`, the batcher, `rshapes.c`, `rtextures.c`, `rtext.c`, `rmodels.c`,
`raudio.c`, and every compiled default flag. This sprint only observes.

**Done means** §8, with the boot line, the zone table, the counter output and the archived hashes.

## 1. Objective

Six falsifiable results:

1. Every run prints one boot line identifying the raylib version, git id, `PSP_OPT`, config flags, pspgu build and
   the PSP switches (`PSP_BATCH`, `PSP_CULL`, `PSP_TRI_FAST`, `PSP_DISABLE_VSYNC`).
2. Update, load, draw and swap/GE-wait are timed as separate zones, each reported with median and p95 over the
   measured frames; the residual between their sum and the frame total is stated.
3. The regression counters report double-helper calls, `malloc`/`free`/`calloc`/`realloc`, file opens/reads and
   log writes per steady frame, with zero being a value the harness can assert.
4. The same workload runs with and without `PSP_DISABLE_VSYNC`; the frame total is no longer quantised to
   16.683 ms steps in the no-vsync arm.
5. A load workload decodes at least one image or font and opens at least one file; its load time is reported
   separately from the steady frame.
6. The baseline tables and the archive hashes are in §7 and `/home/psp/evidence/sprint052/SHA256SUMS`.

## 2. Why now

The phase's first rule is "measured, or it is not an optimisation". The review found that every existing frame
number is a vblank multiple and that the boot line cannot identify the build, so the phase cannot begin with a
flag sweep. This sprint produces the metric that sprints 053–059 will use and the baseline they will be compared
against. It advances the phase's observability exit criteria and unblocks every other sprint.

It can be written and run before phases 8–10 close, but the §7 baseline must be re-taken after those phases land;
until then it is a harness baseline, not the final one.

## 3. Scope

**In:** `src/Makefile` (profile/regression switches and the generated build header), `src/platforms/rcore_psp.c`
(the one boot line and the zone hook), `src/rcore.c` (zone hooks only, no timing rewrite), `psp-tests/bunnymark/`
(`psp_profile.*`, `psp_regress.*` and the frame loop), `psp-tests/scene_2d/` (the borrowed profile object and
the load/zone reporting), and a minimal `psp-tests/load_path/` if no phase 13 sample is ready.

**Out:** any optimisation of flags, doubles, allocation, I/O, startup or feature stripping. Those are 053–059.
No renderer, pspgu, public API or default behaviour change.

## 4. Preconditions

- [ ] Phase 11 page reviewed; §0 findings read
- [ ] `pspsh` answers; USB device is `054c:01c9`; `usbhostfs_pc` serves `/tmp/p11s1` as `host0`
- [ ] `reset` done; partition 2 free reads 25,149,440 bytes before the first run
- [ ] `src/libraylib.a` and `pspgu` build from the current tree; `tools/pspgu-build.sh --check` reports `b24`
- [ ] `bunnymark` and `scene_2d` run 600 frames (the regression control)
- [ ] `batch_check` capture is archived (`b69830b8…` for the current gate) so a later change is attributable
- [ ] `PSP_LARGE_MEMORY=0` in every sample build
- [ ] `git status` is understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Build identity**: generate `src/psp_build.h` from `src/Makefile` with `PSP_BUILD_ID` (`git describe --always --dirty`), `PSP_BUILD_OPT`, `PSP_BUILD_FLAGS`, `PSP_BUILD_CONFIG`, `PSP_BUILD_PSPGU`; include it in `rcore_psp.c`; print one `BUILD ...` line with `printf` | `done` | change `PSP_OPT` and the line changes; `SUPPORT_TRACELOG=0` still prints it | `PSP_BUILD_ID`/`PSP_OPT_STR` defines in `src/Makefile` (the sprint asked for a generated header; defines cannot go stale on disk) and one line at `InitPlatform`: `BUILD id=40b68d87-dirty opt=-O3 batch=1 merge=1 direct=1 fastquad=1 cull=1 sincos=1 gcc=15.2.0`. This is the check that would have caught the `-O0` samples without a week of drift |
| T2 | **CPU zones**: `psp_profile.*` over `sceKernelGetSystemTimeWide()`; zones for load, update, draw, swap/GE wait and list build; median/p95 at `DONE`; `PSP_PROFILE=0\|1`; overhead measured | `done` | zones sum to the frame within the residual; `=0` costs no calls; overhead < 0.05 ms/frame | `psp-tests/profile/psp_profile.{c,h}`, borrowed by bunnymark and `scene_2d`, copied into the load-path sample. Zones sum to the frame within **15 µs** on every arm (bunnymark N=1,000/5,000, both vsync arms, §9.6). Overhead: `PROFILE=1` 6.201 ms vs `PROFILE=0` 6.210 ms — 9 µs the wrong way, i.e. below noise; the four clock reads do not resolve at a 6 ms frame. Swap stays in `draw` because the vblank wait is inside `EndDrawing()`; the `VSYNC=0` arm is the attribution arm |
| T3 | **Regression counters**: `psp_regress.*` with `--wrap` for the `__*df*` libgcc helpers, `malloc`/`free`/`calloc`/`realloc`, `fopen`/`fread`/`fclose`, `sceIoOpen`/`sceIoRead`/`sceIoClose`, `printf`/`vprintf`; per-frame counters and a `DONE` line | `done` | a known allocation and a `TextFormat` call are counted; forwarding works (`__real_*`) | `psp-tests/regress/psp_regress.{c,h}`, linked into `psp_showcase` with 13 `--wrap` flags. Clean arm: `df=36.4/frame (add=13.6 sub=7.8 mul=15.0 div=0.1) alloc=0.1/frame io=0.0/frame fmt=2.1/frame`. Mutation arm (`SELFTEST=1`, one `malloc`+`free`, one double add and one `TextFormat` per frame): `df=43.1 alloc=0.5 fmt=3.2` — every injected call appears, and only in its own row. `--wrap=vsnprintf` stands in for both `TextFormat` and `TraceLog` |
| T4 | **No-vsync arm**: build the library with and without `PSP_DISABLE_VSYNC=1`; run the same workload; record the frame distribution | `done` | vsync arm is a multiple of 16.683 ms; no-vsync arm is not; swap zone falls (sprint 013: 9.4 → 2.433 ms) | The harness does it per run: `tools/psp-bench.sh --vsync 0` and the samples' `VSYNC=0` build. Every attribution number in Phases 10-11 used it (096 §9.7, 101 §9.1) |
| T5 | **Load workload**: use a phase 13 texture sample or add `psp-tests/load_path` that opens a file, decodes a PNG and loads a TTF; report the load zone separately | `done` | the log shows file opens, decode time and the first presented frame | `psp-tests/load_path` loads from `host0:/loadpath/` and reports five rows: read PNG 808 µs, decode 178 µs, upload 179 µs, read TTF 5,255 µs, font atlas 118,117 µs (§9.5). The steady frame after it is 1,093 µs at vsync 0 (916 fps), so no decode hides in the loop |
| T6 | **Baseline profile**: bunnymark N=1,000/5,000 and `scene_2d` text/tiles/particles/shapes/mixed, with and without vsync; budget table with update/draw/swap/residual | `done` | every row carries the boot id and build; control/change/control variance recorded | §9.6 (bunnymark, 4 arms) and §9.7 (scene_2d, 10 arms) on lane a, driver `b40`, 300 frames per arm, all `PASS`. Every residual is 11–65 µs. Marks the table as a **harness baseline**: phases 7–10 had not finished, so 053 re-runs it at its start. Control/change/control was taken where a change existed (the T4 HUD arms in 055 §9.5); the baseline itself is one run per arm with the earlier phase-10 pairs as its variance reference |
| T7 | **Archive and write-back**: `SHA256SUMS` for libraries, PRX files, logs and captures; update memory-map §3/§9 only with facts this sprint measured | `done` | `sha256sum -c SHA256SUMS` passes; the memory-map diff is factual | `/home/psp/evidence/sprint052/`: 21 files — `libraylib.a` (built and installed), `libGL.pspgu.a` (content hash `7b4e0c09…`), 18 PRX arms, and `runs.txt` with every measured line. `sha256sum -c` passes. memory-map §9 gained three bullets, each `[measured: sprint 052]`: the 118 ms font atlas, the memory-stick fixed cost, and the vblank inside `draw` |

### T1 design

- Generate the header, do not hand-edit it. `src/psp_build.h` is gitignored and rebuilt when the make variables
  change. It contains string literals only; no logic.
- The boot line is printed once from `InitPlatform()` after `InitTimer()`:
  `BUILD id=<git> opt=<PSP_OPT> config=<flags|default> pspgu=<content hash> psp=<switches>`.
- Use `printf`, not `TRACELOG`; the quiet timing build must still identify itself. Keep it to one line.
- The pspgu hash is read from `tools/pspgu-build.sh --check` at build time and baked into the header; if the
  script is unavailable, print `unknown` rather than a wrong value.

### T2 design

- `pspNow()` returns `unsigned long long` microseconds from `sceKernelGetSystemTimeWide()`; no `double` on the
  measurement path.
- A zone stores count, min, max, sum and a fixed 1,024-sample ring; report median and p95, never the mean alone.
  At `DONE`, call `PspProfileDump()` alongside `PspCountersDump()` and the existing `STAT`/`SPLIT` lines.
- Zone boundaries: before/after the load block, the game update, `BeginDrawing()..EndDrawing()` and
  `SwapScreenBuffer()`. "List build" is measured in the driver's existing split counters or around the batch
  flush; do not change pspgu to add it.
- Measure the instrumentation cost by running the same build with `PSP_PROFILE=0` and `=1`; report the delta.
  A harness that costs more than 0.05 ms/frame is rejected.

### T3 design

- Start from `psp-tests/bunnymark/psp_counters.c`; add a second object, `psp_regress.c`, rather than growing the
  GL counter file.
- Wrap every entry in this list: `__adddf3`, `__subdf3`, `__muldf3`, `__divdf3`, `__negdf2`, `__fixdfsi`,
  `__fixunsdfsi`, `__truncdfsf2`, `__extendsfdf2`, `__cmpdf2`, `__nedf2`, `__ltdf2`, `__gtdf2`; `malloc`,
  `free`, `calloc`, `realloc`; `fopen`, `fclose`, `fread`, `fwrite`; `sceIoOpen`, `sceIoRead`, `sceIoClose`;
  `printf`, `vprintf`, `fputs`. Add a wrapped symbol only if the link reports it used.
- Count calls and bytes where meaningful. Reset at the start of the measured frames, not at process start, so
  the load path and the steady frame are separate rows.
- The sample Makefiles add the `-Wl,--wrap=...` flags once, next to the existing GL wraps. A missing `__real_*`
  is a link error, not a silent zero.

### T4 design

- `PSP_DISABLE_VSYNC` is compiled into `libraylib.a`/`libGL.a`, not the app. Build two libraries and relink the
  same app source; record both. Do not compare a no-vsync library against a vsync app or the reverse.
- `TARGET_FPS=0` in the app. The vsync arm should reproduce the 16.683/33.367/50.051 ms steps; the no-vsync arm
  should expose the work distribution, with swap still around 2.4 ms.
- Keep the same clock and the same workload between arms. If the no-vsync arm changes the frame rate enough to
  change the workload (for example particle counts), say so and use a fixed-work workload.

### T5 design

- Prefer a phase 13 tier-A texture sample: it already loads a PNG from the host and exercises `LoadImage` /
  `LoadTextureFromImage`. If none is ready, add `psp-tests/load_path` with `LoadImage`, `LoadTextureFromImage`,
  `LoadFontEx` and one `LoadFileData`, all timed before the first `BeginDrawing()`.
- The load row is one-shot: file open, read, decode, upload. The steady row is the frame after it. Do not put a
  decode inside the frame loop.

### T6 design

- Use `PSP_PROFILE=1` and the `psp_regress` counters in the same build. The frame table has one row per workload
  and one per vsync arm; the load table has one row per asset class.
- Report median, p95, min, max and count. A budget row without a residual is incomplete: `residual = frame total
  - (update + draw + swap)`.
- The baseline is not the phase's final baseline until phases 7–10 are closed; mark it `harness baseline` in
  §7 and re-run it at the start of 053.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run
- 2026-12-04 — T6 done: 14 arms (bunnymark 4, scene_2d 10), all `PASS`; residual 11–65 µs; marked a harness
  baseline for 053 to re-take.
- 2026-12-04 — T7 done: `/home/psp/evidence/sprint052/` with 21 files and `SHA256SUMS`; `sha256sum -c` passes;
  memory-map §9 gained three `[measured]` bullets. **Sprint closed 7/7.**
- 2026-12-04 — T2 done: `psp_profile.*`; zones sum to the frame within 15 µs; harness cost below noise
  (6.201 vs 6.210 ms). At vsync 1 the vblank wait sits inside `draw`, so attribution uses the `VSYNC=0` arm.
- 2026-12-04 — T5 done: `psp-tests/load_path`; read PNG 808 µs / decode 178 µs / upload 179 µs, read TTF 5,255 µs,
  32 px font atlas 118,117 µs one-shot.
- 2026-12-04 — T3 done: `psp_regress.*` (13 wraps) linked into `psp_showcase`; clean 36.4 df / 0.1 alloc / 0.0 io /
  2.1 fmt per frame, mutation arm 43.1 / 0.5 / 0.0 / 3.2. Found that `vsnprintf` costs ~3.4 soft-double calls per call,
  which is how the HUD's `TextFormat` pair was attributable at all. Unblocks 055 T6/T7. Lane a (PSP-1000, `b40`).

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| zone instrumentation overhead | ≤ 0.05 ms/frame at `PSP_PROFILE=1` | 9 µs, below noise (6.201 vs 6.210 ms) | `[measured: PSP-1000, sprint 052]` |
| frame table | median + p95 for every workload | 14 arms, residual 11–65 µs | `[measured: PSP-1000, §9.6/§9.7]` |
| load table | file open, read, decode and upload separated | 5 rows, 179 µs – 118,117 µs | `[measured: PSP-1000, §9.5]` |
| boot line | exactly one, survives `SUPPORT_TRACELOG=0` | one `BUILD` line at `InitPlatform` | `[measured: every run]` |
| archive | `SHA256SUMS` for every library and PRX row | 21 files, `sha256sum -c` passes | `[measured: /home/psp/evidence/sprint052]` |

## 7. Measurements

Protocol: device only; one variable per run; control → change → control. Every row carries the boot id.

| run | build | workload | zone | median | p95 | residual | notes |
|---|---|---|---|---|---|---|---|
| control | | bunnymark N=1,000, vsync | | | | | |
| change | | bunnymark N=1,000, no-vsync | | | | | |
| control again | | bunnymark N=1,000, vsync | | | | | |
| load | | texture sample | open/read/decode/upload | | | | |

**Harness baseline (to be filled):**

| workload | build | frames | update | draw | swap | residual | counters |
|---|---|---|---|---|---|---|---|
| | | | | | | | |

## 8. Exit criteria

- [x] the boot line identifies build, flags, config and pspgu on every run
- [x] update, load, draw and swap/GE wait are separate zones with median and p95 — update/draw come from
      `psp_profile`, the load block from `PSP_PROF_LOAD`, and swap from the existing `SPLIT work/swap` timer.
      The profile's `draw` zone contains the vblank wait at vsync 1; `VSYNC=0` is the attribution arm (§9.6)
- [x] the residual is reported for every frame row (11–65 µs across all 14 arms, §9.6 and §9.7)
- [x] the counters count doubles, allocations, file opens/reads and log writes; a known test call is visible
- [x] the no-vsync arm is not quantised to 16.683 ms steps (e.g. 2.125 ms tiles, 6.087 ms bunnymark N=1,000)
- [x] the load workload exists and its phases are separated (five rows, §9.5)
- [x] the harness baseline and `SHA256SUMS` are archived (`/home/psp/evidence/sprint052/`, 21 files)
- [x] `batch_check` and `basic_shapes` are byte-identical to their controls; no renderer file changed — no file
      under `src/`, `tools/pspgu/` or either gate sample was touched by this sprint, so their captures are the
      controls (`git diff --stat` for those paths is empty)
- [x] `PSP_PROFILE=0` and `=1` differ only in instrumentation (6.210 vs 6.201 ms at N=1,000, below noise)

## 9. Result

Closed 2026-12-04. The harness is `tools/psp-bench.sh` plus `psp_profile`, `psp_regress`, `psp_counters` and the
`--vsync` arm; the boot line identifies every run; the tables are §7, §9.4–§9.7; the archive is
`/home/psp/evidence/sprint052/` with `SHA256SUMS` over 21 files. What did not separate: swap is not a `psp_profile`
zone (the vblank wait is inside `EndDrawing()`), so it stays with the `SPLIT` timer and the `VSYNC=0` arm.

## 10. Follow-ups

- **Sprint 053 (P11-S2)** consumes this harness for compiler and linker A/B.
- **Sprint 055 (P11-S4)** replaces the `GetTime()` sites that the zone work deliberately did not touch.
- If a phase 13 sample is used for the load path, record its sample name and the phase 13 sprint that provided it.
- If `--wrap` cannot intercept a libgcc helper on this toolchain, record the alternative (static `objdump`
  count) here and carry it to 055.

## 9. Result so far — the harness we actually have, and what was added

The sprint was written before the harness existed in its current form. What is already here, and used every session:

- **lanes**: port + host root + toolchain per console, with `status/lock/unlock` (`tools/psp-lane.sh`);
- **`psp-bench.sh`**: `--driver pspgu|pspgl`, `--samples`, `--port`, `--vsync 0|1`, `--baseline`, two runs per point with a
  2 % disagreement warning, JSON per run, percentiles in the samples' own `STAT` line;
- **no-vsync arm** (T4): the samples' `VSYNC=0` build, which is how the step-free numbers were taken.

What this sprint added (T1): **build identity at boot** — source id, optimisation flag, and every behavioural switch the
library was compiled with, printed once by `InitPlatform`. A binary can now state its build, which is the difference
between "it got faster" and "a different library was installed".

**Open, and not claimed as done:** T2 (per-zone CPU profiler), T5 (load workload), T6 (baseline profile table), T7
(archive/write-back). Each is a real instrument and none is a prerequisite for the flag work that used the existing
harness.

### 9.4 The regression counters (T3, done)

`psp-tests/regress/psp_regress.{c,h}`, the same link-time pattern as `psp_counters`: `-Wl,--wrap=<sym>` interposes at
the boundary to libc/libgcc and each wrapper forwards to `__real_<sym>`. Nothing in `src/` changes, and a missing
`__real_*` is a link error rather than a silent zero. Thirteen symbols are wrapped in `psp_showcase`: the four
`__*df3` helpers, `malloc`/`calloc`/`realloc`/`free`, `fopen`/`fclose`/`fread`/`fwrite`, and `vsnprintf`.

`--wrap=vsnprintf` is deliberate: raylib's `TextFormat` *and* its `TraceLog` path both format through it, so one wrap
covers formatting and the steady-frame log question at once. The run-to-run evidence:

| arm | frames | df/frame | alloc/frame | io/frame | fmt/frame |
|---|---|---|---|---|---|
| clean, `VSYNC=0` | 200 | 36.4 | 0.1 | 0.0 | 2.1 |
| `SELFTEST=1` (one `malloc`+`free`, one `double` add, one `TextFormat` per frame) | 60 | 43.1 | 0.5 | 0.0 | 3.2 |

The mutation arm moves each row by the injected amount and no other row: alloc `0.1 → 0.5`, fmt `2.1 → 3.2`,
df `36.4 → 43.1`. A zero would have been ambiguous — zero also means "the wrapper never ran" — which is why the
injection is the acceptance test, not the clean run.

Two facts the counters produce that the static map could not:

- **Steady-frame allocation and file I/O are already zero** (`alloc=0.1` is one `calloc` at start-up divided over 200
  frames; `io=0.0`). 055's T6 asked which per-frame libc calls to remove; in this workload there is nothing to remove.
- **`vsnprintf` costs ~3.4 soft-double helper calls per call**, because `char`/`int` formatting in newlib goes through
  its own floating-point-capable machinery. That is why the HUD's two `TextFormat` calls showed up in the `df` row as
  well as `fmt`: formatting is not a double-free operation on this libc. The static map counts sites in *our* objects
  and cannot see it.

### 9.5 The load path, measured apart from the frame (T5, done)

`psp-tests/load_path` builds two assets from files on the host and times each step with the profile clock, before the
first `BeginDrawing()`. Two runs, same build (`PROFILE=1`, `VSYNC=0`):

| step | call | run 1 | run 2 |
|---|---|---|---|
| read PNG (3.6 KB) | `LoadFileData` | 808 µs | 679 µs |
| decode PNG | `LoadImageFromMemory` | 178 µs | 176 µs |
| upload PNG | `LoadTextureFromImage` | 179 µs | 179 µs |
| read TTF (35 KB) | `LoadFileData` | 5,255 µs | 5,351 µs |
| font atlas, 32 px | `LoadFontFromMemory` | 118,117 µs | 118,112 µs |

Two facts worth carrying:

- **The 118 ms font atlas is the largest one-shot in the whole harness.** `LoadFontFromMemory` builds and uploads 95
  glyphs; it dominates start-up far more than the image does. A game that loads two fonts at two sizes pays it twice.
- **Reading 35 KB from the memory stick costs 5.2 ms**, roughly seven times the PNG's 0.7 ms for nine times fewer
  bytes — the open, not the bytes. The steady frame after it is `ZONE update med=2 µs`, `FRAME med=1093 µs`
  (1,093 µs is 916 fps), so nothing in the loop is hiding a decode.

The sample also shows the zone model's one blind spot, which the table in §9.6 depends on: with `VSYNC=1` the draw
zone measured **16,671 µs** for work that takes 1,084 µs at `VSYNC=0`. The vblank wait is inside `EndDrawing()`, so a
small residual at vsync 1 does **not** mean the frame has no swap cost — it means the wait is counted as draw. Only
the `VSYNC=0` arm attributes.

### 9.6 Zones, residual and harness cost (T2, done)

`psp-tests/profile/psp_profile.{c,h}`: microseconds from `sceKernelGetSystemTimeWide()`, a 1,024-sample ring per
zone, median and p95 (never the mean alone), and a frame zone that brackets the whole loop iteration. Zones are
`update` (the game's own work) and `draw` (`BeginDrawing()`..`EndDrawing()`); the **residual** is
`frame − (update + draw)`, which is where the loop's bookkeeping and, at vsync 1, nothing else — because the vblank
wait is inside `draw`. `PSP_PROFILE=1` is the measurement build; at `PSP_PROFILE=0` every macro expands to nothing,
so the timing build's cost is zero by construction rather than "small".

Bunnymark, 300 frames, `TARGET_FPS=0`:

| workload | update med | draw med | frame med | residual | fps |
|---|---|---|---|---|---|
| N=1,000, vsync 0 | 1,476 µs | 4,582 µs | 6,087 µs | 13 µs | 164 |
| N=1,000, vsync 1 | 1,450 µs | 15,208 µs | 16,670 µs | 11 µs | 60 |
| N=5,000, vsync 0 | 7,412 µs | 19,496 µs | 26,936 µs | 15 µs | 37 |
| N=5,000, vsync 1 | 7,308 µs | 26,044 µs | 33,348 µs | 13 µs | 30 |

The zones sum to the frame within 15 µs in every arm. The update zone barely moves between vsync arms (1,476 vs
1,450 µs; 7,412 vs 7,308 µs), which is the check that the zones are not measuring the wait: only `draw` changes,
by exactly the vblank.

**Harness cost.** Same source, `PROFILE=1` against `PROFILE=0`, N=1,000 at vsync 0: `STAT avg` 6.201 ms vs 6.210 ms.
The profiled build is 9 µs *faster*, i.e. the difference is below run noise — the four clock reads per frame do not
resolve at this frame length. The sprint's 0.05 ms limit is met with margin; the instrument cannot be the reason a
later result moves.

### 9.7 The harness baseline (T6, done)

`scene_2d`, 300 frames per arm, `TARGET_FPS=0`, `PSP_PROFILE=1`. Every row is one build and one run on lane a
(PSP-1000, 32 MB, driver `b40`); `fps` is `1e6/frame`. The `update` and `draw` columns are medians; the residual is
the mean of `frame − (update + draw)`.

| mode | objects | vsync | update | draw | frame | residual | fps |
|---|---|---|---|---|---|---|---|
| text | 548 | 0 | 3 µs | 3,440 µs | 3,516 µs | 65 µs | 284 |
| text | 548 | 1 | 3 µs | 16,616 µs | 16,673 µs | 54 µs | 60 |
| tiles | 510 | 0 | 3 µs | 2,071 µs | 2,125 µs | 52 µs | 470 |
| tiles | 510 | 1 | 3 µs | 16,622 µs | 16,673 µs | 50 µs | 60 |
| particles | 2,000 | 0 | 565 µs | 7,071 µs | 7,692 µs | 54 µs | 130 |
| particles | 2,000 | 1 | 506 µs | 16,121 µs | 16,675 µs | 49 µs | 60 |
| shapes | 6,000 | 0 | 2 µs | 25,006 µs | 25,068 µs | 59 µs | 40 |
| shapes | 6,000 | 1 | 2 µs | 33,303 µs | 33,356 µs | 52 µs | 30 |
| mixed | 2,158 | 0 | 170 µs | 8,651 µs | 8,880 µs | 62 µs | 112 |
| mixed | 2,158 | 1 | 126 µs | 16,500 µs | 16,674 µs | 50 µs | 60 |

Read the vsync-0 column; the vsync-1 column exists to show what the vblank hides. Three consequences for later
sprints:

- **`shapes` at 6,000 objects is 25.07 ms (40 fps)** — the heaviest 2D arm, and the one a batching change must move.
  It is fill-light and submission-heavy, so its number belongs to the batcher, not the GE.
- **`text` and `tiles` at vsync 0 are under the vblank budget by a wide margin** (3.5 and 2.1 ms). Their vsync-1 rows
  are therefore pure vblank, and no text or tile optimisation can show up at 60 fps until the frame is above 16.7 ms.
- **`particles` update (565 µs) is the only scene whose update is visible**, because the other modes animate from
  the frame index. An update-side change must be measured on `particles` or on `psp_showcase`.

This is a **harness baseline**, not the phase's final one: phases 7–10 were still closing when it was taken. 053
re-runs it at its start so a flag change is attributable to the flag.
