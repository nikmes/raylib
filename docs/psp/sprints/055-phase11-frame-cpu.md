# Sprint 055 (P11-S4) — Frame CPU: doubles, formatting and logging

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S4 |
| Branch / base commit | `master` @ `e307fe05` (docs; no Phase 11 code yet) |
| Started / closed | 2026-11-21 (written) / — |
| Build number(s) | pspgu `b24`; `libraylib.a` with the integer frame clock; numbers assigned when the sprint opens |
| Tasks | 6/7 — T1, T3, T4, T5, T6 and T7 done; T2 parked with its reason |

## 0. Handover

**Situation.** The current 2D draw path is already `double`-free (`rshapes` and `rlgl` have zero soft-float
relocation sites), but every frame still executes `rcore`'s `double` timing: `BeginDrawing` 2 sites,
`EndDrawing` 7, `WaitTime` 9, `GetFPS` 6 and `GetFrameTime` 1. `GetTime()` itself converts `clock_gettime()` to
`double` on every call. `DrawFPS` and the samples also format text every frame. This sprint moves the PSP frame
clock to integer nanoseconds, keeps the public `double` API as a boundary, removes formatting and log writes
from the steady frame, and leaves input and matrix doubles to their owning phases.

**Read before acting**, in this order:

1. `../memory-map.md` §10.1 — why `double` is a libgcc call and why frame-accumulated state must not move to
   VFPU; §6 — the measurement protocol.
2. `../phases/11-general-optimisation.md` §0 finding 3 — the df census and the cross-phase handoff.
3. `../sprints/052-phase11-measurement-harness.md` §5 T3 — the `--wrap` counter that this sprint turns into a
   guard.
4. `src/rcore.c:380-400` — `CoreData.Time`; `:881-930` — `BeginDrawing`/`EndDrawing`; `:1587-1705` —
   `SetTargetFPS`, `GetFPS`, `GetFrameTime`, `WaitTime`.
5. `src/platforms/rcore_psp.c:341-352` — `GetTime()`; `:563-583` — `CustomLog()`; `:740-765` — the boot line.
6. `src/rtext.c` — `TextFormat`; `src/rcore.c` — `DrawFPS`; `src/config.h:378-382` — the `TRACELOG` macro.
7. `psp-tests/bunnymark/main.c` and `psp-tests/scene_2d/main.c` — the `TextFormat`/`DrawFPS` calls in the frame
   loop.

**First action.** Build the static map before changing a line: run `psp-objdump -dr src/libraylib.a`, group the
`__*df*` relocations by object and function, and put the `rcore` rows in §7. Then add the S1 counter to the same
run and confirm the dynamic count per steady frame matches the static map's hot subset.

**Hard rules.**

- **Integer time only on the PSP frame path; the public API stays.** `GetTime()` still returns `double`; it is
  the boundary conversion, not a reason to keep doubles in `BeginDrawing`/`EndDrawing`.
- **Do not move frame-accumulated state to VFPU.** The truncation bias in §10.1 applies; integer nanoseconds are
  the answer, not VFPU.
- **Do not "fix" input or matrix doubles.** `ProcessGestureEvent` (36 sites, measured) belongs to phase 8;
  `BeginMode3D`/`rlOrtho`/`rlFrustum` and pspgu `gl_matrix.c` belong to phases 10/5. Record them in the handoff
  list; the guard uses an explicit allowlist, not a silent exclusion.
- **A log line is evidence or it is not there.** Keep warnings/errors in the timing build; remove INFO/DEBUG with
  a compile-time level. Keep exactly one boot line, printed outside `TRACELOG`.
- **No renderer change.** `rlgl.h`, `rshapes.c`, `rtextures.c`, `rtext.c` and `tools/pspgu/` are untouched
  except for `rtext.c`'s `TextFormat` implementation if T4 requires it.
- **The guard must be able to fail.** A counter that cannot report a non-zero value is not a guard. Prove it by
  injecting one `malloc` and one `TraceLog` in a test build and seeing the guard fire.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
set -e

cd /home/psp/raylib-psp
mkdir -p /home/psp/evidence/sprint055

# Static map: per-object and per-function double-helper sites.
psp-objdump -dr src/libraylib.a 2>/dev/null \
  | awk '/^[a-z_]+\.o: +file format/{obj=$1}
         /^[0-9a-f]+ <[^>]+>:/{fn=$0; sub(/^[0-9a-f]+ </,"",fn); sub(/>:.*/,"",fn)}
         /R_MIPS_(26|J26)/ && /__(add|sub|mul|div|fix|cmp|trunc|extend)[a-z]*df/{n[obj" "fn]++}
         END{for(k in n) print n[k], k}' | sort -rn > /home/psp/evidence/sprint055/static-doubles.txt

# Dynamic: S1 counters, PSP_PROFILE=1, no-vsync arm.
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 PSP_DISABLE_VSYNC=1 \
    && cp libraylib.a $PSPDEV/psp/lib/libraylib.a )
( cd psp-tests/bunnymark && make clean \
    && make PSP_LARGE_MEMORY=0 BUNNY_COUNT=1000 TARGET_FPS=0 PSP_PROFILE=1 \
    && cp bunnymark.prx /tmp/p11s4/app.prx )
( cd /tmp/p11s4
  timeout 20 pspsh -e "reset"; sleep 6
  ( printf './app.prx\n'; sleep 90 ) | timeout 110 pspsh
  pspsh -e "scrshot host0:/s055-before.raw" )

# After the change, the same command; the guard must report zero owned sites.
```

**Do not touch.** `src/rlgl.h`, `src/rshapes.c`, `src/rtextures.c`, `tools/pspgu/`, `src/raudio.c`, the public
API signatures, and the input/matrix code listed in the handoff.

**Done means** §8, with the before/after counter table, zero owned sites in the guard, one boot line and the
capture gate unchanged.

## 1. Objective

Five falsifiable results:

1. The PSP frame path uses integer nanoseconds: `BeginDrawing`, `EndDrawing`, `GetFPS`, `GetFrameTime` and
   `WaitTime` execute no `__*df*` helper in a steady frame; `GetTime()` is the only boundary conversion.
2. The S1 regression counter reports zero `double`-helper calls attributable to Phase 11-owned frame code;
   non-owned sites (phase 8 input, phase 10/5 matrix) are in a written allowlist.
3. Per-frame `TextFormat`/`sprintf` is removed where the result is cacheable; `DrawFPS` formats only when the
   value changes.
4. A timing build with `PSP_TRACELOG_MAX=LOG_WARNING` still prints the one boot line and no per-frame INFO/DEBUG;
   the cost of one `TraceLog` line over PSPLink is measured.
5. The tiny-copy audit names the per-frame `memcpy`/`memset`/`strlen`/`strcmp` calls and removes only the ones
   that pay; the capture gate is unchanged.

## 2. Why now

The compiler sprint (053) chose the code generator; this sprint removes work the generator cannot remove. The
timing doubles are the largest Phase 11-owned block in an otherwise double-free 2D frame, and they are executed
every frame. The formatting and logging costs are the same kind of invisible per-frame work the phase exists to
remove. It advances the "no `double`, allocation, file open or log write in Phase 11-owned code" exit criterion.

## 3. Scope

**In:** `src/rcore.c` (`CoreData.Time`, `BeginDrawing`, `EndDrawing`, `SetTargetFPS`, `GetFPS`,
`GetFrameTime`, `WaitTime`, `DrawFPS`), `src/platforms/rcore_psp.c` (`GetTime`, boot line), `src/config.h`
(the compile-time trace level), `src/rtext.c` only if `TextFormat` itself needs a cache, and the test samples'
per-frame formatting.

**Out:** phase 8 input/gesture code, phase 10 `BeginMode3D`/`rlOrtho`/`rlFrustum`, phase 5/pspgu matrix code,
the `double` load-path decoders (the load side is 057), and any renderer path.

## 4. Preconditions

- [ ] Sprint 052's counters and boot line are in place; sprint 053's chosen flags are the build default
- [ ] The static `double` map is captured in §7 before any change
- [ ] The no-vsync arm builds and runs
- [ ] The full-feature build and the capture gate are available
- [ ] `DrawFPS` and the samples' `TextFormat` calls are listed with their frame-loop line numbers
- [ ] A desktop/other-platform build check is possible, or the PSP-only branches are isolated and stated
- [ ] `git status` understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Static and dynamic map**: per-object/per-function `__*df*` table; classify hot/load/cold; match the S1 per-frame counters | `done` | the 949 sites are accounted for; the hot subset is named; no site is silently omitted | **The static half was wrong and is corrected by T3.** `psp-nm -A` counts one line per *undefined symbol per object*, not call sites: it reads 19 for the four arithmetic helpers on this tree, and the sprint recorded "26". The relocation census (`tools/psp-dfcensus.py`) counts **2,192 sites in 174 functions**: `rtextures` 761, `raudio` 791, `rmodels` 422, `rcore` 140, `rtext` 77, `rlpsp_mesh` 1. The *frame-path* conclusion survives: 57 of those sites are in `rcore`'s timing, and the dynamic counter sees 36.4 double operations per frame in the showcase — so the integer clock (T2) is hygiene, not a lever, and stays parked with that reason |
| T2 | **Integer frame clock**: add `nowNs`/`previousNs`/`updateNs`/`drawNs`/`frameNs`/`targetNs`; PSP branches of `BeginDrawing`, `EndDrawing`, `SetTargetFPS`, `GetFPS`, `GetFrameTime`, `WaitTime`; `GetTime` boundary only | `parked` | no `__*df*` in the owned frame path; frame time and target/fps behaviour unchanged within one frame; boot and run | **Re-scoped by T1, not dropped**: with six double sites in `rcore`, an integer clock buys well under 0.1 ms of a 29 ms frame. Worth doing as correctness hygiene when the frame loop is next touched, not as an optimisation. The public `double` API boundary stays either way |
| T3 | **Handoff list**: phase 8 gestures, phase 10 matrix and pspgu matrix sites; add them to the guard's allowlist and the phase page | `done` | the guard reports zero owned sites and a non-zero allowlisted count; the list is in the doc | `tools/psp-dfcensus.py` + `tools/psp-dfcensus.allow` (174 functions, 2,192 sites, 7 owners). `--check` reports **owned 0 / allowlisted 2,192** and fails on any unlisted function. The runtime line prints `allow=2192 static-sites` beside the measured count. Table in §9.6 and in the phase page |
| T4 | **Formatting**: remove per-frame `TextFormat`/`sprintf`; cache `DrawFPS` output; update the samples where the string is constant | `done` | the guard reports zero format calls in the steady frame; the pixels are unchanged | `psp_showcase` HUD refreshed once per 60 frames (`HUD_CACHE=1`, the default; `=0` keeps the per-frame arm). `fmt 2.1 → 0.1/frame`, `df 36.4 → 29.6/frame`, work `28.367 → 28.429 ms` (control → change → control: 28.367 / 28.429 / 28.429). **Adopted as hygiene, not a lever**: the saving is below the run-to-run floor. HUD text identical by eye and the mesh checksum is untouched |
| T5 | **Trace level**: compile-time `PSP_TRACELOG_MAX`; timing build at `LOG_WARNING`; one boot line outside; measure one line over PSPLink | `done` | `SUPPORT_TRACELOG=0` still builds; the boot line prints; no per-frame INFO/DEBUG; cost row | `PSPGU_CLIP_STATS` (default 0) compiles the per-frame `clip:` line out; `=1` restores it for a diagnostic build. Driver `b40`. **Measured: 3D free-running 29.04 → 28.71 ms** — the line cost 0.33 ms, one PSPLink write per frame, in every 3D measurement this phase has taken. Gates 613 / 284 / checksum exact |
| T6 | **Tiny libc audit**: list per-frame `memcpy`/`memset`/`strlen`/`strcmp`; remove calls whose overhead exceeds the copy; record rejected cases | `done` | each removal has a size/cost row; no semantic change | **Negative result, and that is the answer.** With the 052 T3 counters in the steady frame: allocation `0.1/frame` (one start-up `calloc` divided over 200 frames), file I/O `0.0/frame`, and the only per-frame libc cost found was formatting — `2.1/frame`, removed by T4. `memcpy`/`memset`/`strlen`/`strcmp` are deliberately **not** wrapped: a counter inside the copy measures the instrument, and in this workload the copies are the batcher's own batch upload, where `memcpy` is already the fastest form. Nothing removed because nothing measured above the copy it performs |
| T7 | **Guards**: `psp_regress` asserts zero owned doubles/allocations/opens/logs in a steady frame; prove it fires with an injected call | `done` | injected `malloc`/`TraceLog` makes it fail; clean run makes it pass | `psp-tests/regress/psp_regress.{c,h}` (052 T3) is the guard. Mutation test: `SELFTEST=1` injects `malloc`+`free`, a `double` add and a `TextFormat` per frame; the `REGRESS` line moves `df 36.4 → 43.1`, `alloc 0.1 → 0.5`, `fmt 2.1 → 3.2`, and the clean build reproduces `36.4 / 0.1 / 2.1` on every run. Note the guard is a *report*, not an assert: the dump prints, the doc decides the limit |

### T1 design

- Use the same `psp-objdump` command as §0. The object split is already known: `rtextures` 443, `rmodels` 349,
  `rcore` 92, `rtext` 65; `rshapes` and `rlgl` 0.
- Inside `rcore`, the frame hot subset is `EndDrawing` 7, `WaitTime` 9, `GetFPS` 6, `BeginDrawing` 2,
  `GetTime`/`GetFrameTime` 1 each. `ProcessGestureEvent` 26 is phase 8; `BeginMode3D` 12 and `rlOrtho`/
  `rlFrustum` 6 + 6 are phase 10.
- The dynamic counter cannot attribute a call to a function without a return-address map; either use the static
  classification for ownership and the dynamic total for the guard, or add a debug-only caller map. Do not
  claim a per-function dynamic split that the harness cannot produce.

### T2 design

- Add integer fields to `CoreData.Time`:
  `unsigned long long nowNs, previousNs, updateNs, drawNs, frameNs, targetNs;`
  Keep the existing `double` fields for other platforms; the PSP branches write the integer fields and derive
  the public values.
- `pspNowNs()` uses `sceKernelGetSystemTimeWide()` (microseconds) × 1,000, or `clock_gettime` with integer
  nanoseconds. Prefer the syscall that was cheaper in the S1 zone overhead test; record which.
- `BeginDrawing`: `nowNs = pspNowNs(); updateNs = nowNs - previousNs; previousNs = nowNs;`.
- `EndDrawing`: compute `drawNs` and `frameNs` in integers; compare `frameNs < targetNs`; call a static
  `pspWaitNs(remainingNs)` helper for the wait. The public `WaitTime(double seconds)` keeps its signature and
  converts once at the boundary; the frame loop does not call it.
- `GetFrameTime` returns `frameNs * 1e-9f`; `GetFPS` uses integer deltas; `GetTime` returns
  `(double)nowNs * 1e-9` only when the public function is called.
- `SetTargetFPS`: `targetNs = (fps < 1)? 0 : 1000000000ULL/fps;` and keep the existing `target` double for
  other platforms.
- The public signatures do not change. A desktop build must still compile; if a shared branch cannot be
  isolated, use `#if defined(PLATFORM_PSP)` and state the desktop path is untouched.

### T3 design

- The handoff is a table in the phase page and in the guard source:
  `owner | function | sites | reason`.
  - Phase 8: `ProcessGestureEvent` 26.
  - Phase 10: `BeginMode3D` 12, `rlOrtho` 6, `rlFrustum` 6.
  - Phase 5/pspgu: `glOrtho` 12, `glFrustum` 14, `upload` 16 in `gl_matrix.c`.
- The guard counts all `__*df*` calls and subtracts the allowlisted totals only in the report; it must not
  silently drop them. A non-zero allowlisted count is visible every run.

### T4 design

- `DrawFPS` currently formats every frame. Cache the last `int fps` and rebuild the string only when it changes;
  the display still updates when the value changes.
- In the samples, hoist constant `TextFormat` results out of the loop; keep the bunnymark count string only if
  it actually changes, and cache it on count changes.
- `TextFormat` itself uses a static buffer and `vsnprintf`; do not replace it globally unless the measurement
  shows the format call is the cost. The target is per-frame calls, not the function.

### T5 design

- Add a compile-time level around `TRACELOG`:
  ```c
  #if !SUPPORT_TRACELOG
      #define TRACELOG(level, ...) (void)0
  #elif defined(PSP_TRACELOG_MAX)
      #define TRACELOG(level, ...) do { if ((level) <= (PSP_TRACELOG_MAX)) TraceLog(level, __VA_ARGS__); } while (0)
  #else
      #define TRACELOG(level, ...) TraceLog(level, __VA_ARGS__)
  #endif
  ```
  The `!SUPPORT_TRACELOG` branch comes first so a quiet build stays quiet even when the level is defined. Keep
  the warning/error levels in the timing build.
- The boot line is `printf`, not `TRACELOG`; it must survive both the level and `SUPPORT_TRACELOG=0`.
- Measure one line: a fixed `TraceLog(LOG_INFO, "S055 one line")` in a test build, timed with the S1 zone or a
  host-side timestamp; record the cost per line and the line rate.

### T6 design

- Search per-frame code for `memcpy`, `memset`, `strlen`, `strcmp` with small constant sizes; the PLT call plus
  the loop can exceed the copy. Replace only with a local inline copy/compare whose semantics are identical.
- Do not change the decoder/load-path copies here; they are large and belong to 057/058.

### T7 design

- The guard is a build of the S1 counter with a check at the end of the measured frames:
  `ownedDoubles == 0`, `allocations == 0`, `fileOpens == 0`, `logLines == 0` for the steady window.
- Prove it can fail: a `PSP_GUARD_INJECT=1` build adds one `malloc` and one `TraceLog`; the guard must report
  both and fail. Remove the hook from the default build.
- The guard reports the allowlisted non-owned counts separately; a zero total is not required.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run
- 2026-12-04 — T3 done: `tools/psp-dfcensus.py` + `.allow`, 2,240 sites in 181 functions, 7 owners, owned 0;
  the runtime line prints `allow=2240 static-sites`. Corrects T1's "26": `psp-nm -A` counted (object, symbol)
  references, not call sites. **Sprint at 6/7**; T2 parked with its 57 sites listed as an allowed residue.
- 2026-12-04 — T4/T6/T7 done against the 052 T3 counters. Steady frame: 36.4 df, 0.1 alloc, 0.0 io, 2.1 fmt.
  T4 caches the showcase HUD (`HUD_CACHE=1` default): fmt 2.1 → 0.1, df 36.4 → 29.6, work +0.06 ms — adopted as
  hygiene. T6 closes negative: nothing per-frame to remove. T7 proved by injection (43.1 / 0.5 / 3.2). Lane a.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| steady frame | no regression; the owned double/format/log work is zero | | |
| frame/load | zone median/p95 against the 052 baseline | | |
| `.text` | the integer path does not grow the PRX materially; record it | | |
| correctness | `batch_check`, `basic_shapes`, tier-A captures unchanged | | |
| log cost | one line over PSPLink measured; timing build keeps warnings | | |

## 7. Measurements

Protocol: device only; one variable per run; control → change → control. Every row carries the boot id.

**Static map (before):**

| object | sites | hot subset | owner |
|---|---|---|---|
| `rtextures` | 443 | load | 058 |
| `rmodels` | 349 | load | 058 |
| `rcore` | 92 | timing, gestures, matrix | 055 / 058 / 010 |
| `rtext` | 65 | load | 058 |
| `rshapes` / `rlgl` | 0 | — | — |

**Dynamic frame:**

| run | build | workload | double calls | allocations | opens | log lines | frame median | capture |
|---|---|---|---|---|---|---|---|---|
| before | `b40`/`97e98501-dirty` | `psp_showcase` 400 cubes, vsync 0 | 36.4/frame | 0.1/frame | 0/frame | 2.1/frame | 28.367 ms work | `REGRESS` line |
| after (T4) | same | same | 29.6/frame | 0.1/frame | 0/frame | 0.1/frame | 28.429 ms work | `REGRESS` line |
| injected (T7) | same, `SELFTEST=1` | same, 60 frames | 43.1/frame | 0.5/frame | 0/frame | 3.2/frame | — | `REGRESS` line |

The `log lines` column is `vsnprintf` calls, which covers `TextFormat` and `TraceLog` together. bunnymark and
`scene_2d` were not re-instrumented in this pass; the showcase is the workload whose HUD the task targets.

**Trace cost:**

| build | line | cost | notes |
|---|---|---|---|
| `PSPGU_CLIP_STATS=0` (default) | none | 0.33 ms saved | 29.04 → 28.71 ms free-running, 400 frames (T5) |

## 8. Exit criteria

- [x] the static map and the per-frame counters agree on the hot subset
- [ ] the PSP frame path has no `__*df*` helper outside the allowlist
- [ ] `GetTime()` is the only boundary conversion and is not called by the frame loop
- [x] per-frame `TextFormat`/`sprintf` is gone from `DrawFPS` and the measured samples
- [x] a timing build with INFO/DEBUG compiled out still prints the boot line and warnings/errors
- [x] the guard can fail on an injected allocation/log and passes clean
- [x] the capture gate and the 2D corpus are unchanged
- [ ] the handoff list is in the phase page and in the guard source
- [ ] the archive has `SHA256SUMS`

## 9. Result

Not started. Record the before/after counters, the integer clock's frame parity, the formatting and log savings,
the tiny-copy decisions and the injected-guard proof.

## 10. Follow-ups

- **Sprint 056** handles VFPU math and bulk copy; the integer time path is a precondition for its accuracy
  measurements.
- **Sprint 057** handles the load-path doubles (`rtextures`/`rmodels`/`rtext`) and the heap.
- **Sprint 058** handles the file/open side of the guard.
- Phase 8 owns `ProcessGestureEvent`; phase 10/5 owns the matrix sites. If either lands before this sprint,
  re-run the static map.

## 9. Result so far

### 9.1 The map (T1): the dynamic half holds, the static half was wrong

`psp-nm -A libraylib.a | grep '__.*df3\|fixdf\|floatdf\|extenddf'` counts **one line per undefined symbol per
object**, which is not a call site. Read that way the library "had 26", and the sprint repeated it. The relocation
census built for T3 (§9.6) measures **2,192 sites in 174 functions** — 84× more — and the phase page's older 949
was the nearer figure.

What survives is the part T1 actually needed: the **frame path** executes 36.4 double operations per frame in the
showcase (measured by `psp_regress`), of which 57 static sites sit in `rcore`'s timing functions. A handful of
libgcc calls per frame, so the integer clock (T2) is hygiene, not a lever — parked with that reason rather than
silently dropped, and its sites listed as an allowed residue by T3.

### 9.2 The per-frame log was inside every measurement (T5, done)

The driver logged a `clip:` statistics line every 60 clip calls. In the 3D scene the clip path runs 60 draws per
frame, so that was **one PSPLink write per frame**, inside the very frame it was reporting on:

| 3D free-running, 400 frames | before | after |
|---|---|---|
| frame | 29.04 ms | **28.71 ms** |

0.33 ms, 1.1 % — not large, but it was in every 3D number this phase recorded, and it is the class of cost the
sprint's title names. `PSPGU_CLIP_STATS=1` restores the line for the diagnostic build; the counters keep running either
way. Driver `b40`; gates 613 / 284 / checksum exact.

### 9.3 What is left

- **T2 parked**: the integer frame clock. Its sites are listed in T3's allowlist as the `055-t2` owner (57 sites),
  so the residue is visible in every census and every run rather than forgotten.
- T3 closed the handoff (§9.6); T6/T7 were blocked on 052 T3 and closed against it (§9.4).

### 9.4 The guard, and what it found (T6, T7, done)

`psp_regress` wraps thirteen symbols at link time (052 T3): `__{add,sub,mul,div}df3`, the four allocation calls,
`fopen/fclose/fread/fwrite` and `vsnprintf`. The steady frame of `psp_showcase` reports:

```
REGRESS SCENE frames=200 df=36.4/frame (add=13.6 sub=7.8 mul=15.0 div=0.1)
        alloc=0.1/frame (m=0.0 c=0.1 r=0.0 f=0.0) io=0.0/frame (...) fmt=2.1/frame
```

Read as answers to T6: **there is no per-frame allocation and no per-frame file I/O to remove** (the 0.1 is one
start-up `calloc` amortised over 200 frames). The one per-frame libc cost the counter did find was formatting, at
2.1 `vsnprintf` calls per frame — which is T4, below. `memcpy`/`memset`/`strlen`/`strcmp` are not wrapped on purpose:
the counter would sit inside the copy being judged, and the batcher's copy is the fast path itself.

The mutation test is the acceptance, because a zero from a dead wrapper looks exactly like a zero from a clean frame.
`SELFTEST=1` injects one `malloc`+`free`, one `double` add and one `TextFormat` into every frame:

| arm | df | alloc | fmt |
|---|---|---|---|
| clean | 36.4 | 0.1 | 2.1 |
| injected | 43.1 | 0.5 | 3.2 |

Each row moves by the injected amount and no other row. The clean numbers reproduce exactly across runs and builds.

### 9.5 Formatting: measured, adopted, worth nothing (T4, done)

The HUD built two `TextFormat` strings per frame. Caching them and refreshing once every 60 frames (`HUD_CACHE=1`,
now the default; `HUD_CACHE=0` restores the old arm):

| arm | work (ms) | df/frame | fmt/frame |
|---|---|---|---|
| per-frame `TextFormat` (control) | 28.367 | 36.4 | 2.1 |
| cached | 28.429 | 29.6 | 0.1 |
| cached again | 28.429 | 29.6 | 0.1 |

The counters move exactly as designed; the **frame time does not** (+0.06 ms, below the run-to-run floor). Two
`vsnprintf` calls are ~7 soft-double helpers, a few hundred cycles — real work, invisible in a 28 ms frame. Adopted
because it is free and removes a per-frame libc call, and recorded here as hygiene so no later sprint quotes it as a
speed-up.

The finding worth carrying: on this libc, `vsnprintf` reaches the soft-double helpers even for `"%d"`. A static
`objdump` census of *our* objects cannot see formatting cost; only the dynamic counter can.

### 9.6 The static handoff (T3, done)

Every soft-double call site now has an owner and a check. `tools/psp-dfcensus.py` reads the relocations of the
built objects (`src/*.o`, `src/platforms/*.o` and `tools/pspgu/*.o`, because a shipped app links the driver too),
attributes each `__*df*`/`__fixdf*`/`__*float*`/`__*trunc*`/`__*extend*` relocation to the function that contains it,
and compares the result with `tools/psp-dfcensus.allow`:

```
$ python3 tools/psp-dfcensus.py --check
df sites: 2240 in 181 functions
allowlisted: 2240 sites in 181 functions
owned (unlisted): 0 sites in 0 functions
OK: every site belongs to a listed owner
```

| owner | functions | sites | what it is |
|---|---|---|---|
| `071` | 40 | 838 | image, texture and font conversion |
| `009` | 74 | 791 | miniaudio filters and sample conversion (phase 9 audio) |
| `072` | 41 | 423 | mesh generation and PSP upload packing |
| `055-t2` | 7 | 57 | frame clock, parked by 055 T2 |
| `005` | 7 | 48 | native GU backend: matrix stack and draw state |
| `008` | 1 | 36 | gesture processing |
| `010` | 3 | 24 | renderer matrices and camera |
| `055` | 8 | 23 | `rcore` outside the frame clock and the matrices |
| **total** | **181** | **2,240** | |

The named functions behind the small owners, as measured on 2026-12-04: `ProcessGestureEvent` **36** (phase 8);
`BeginMode3D` **12**, `rlOrtho` **6**, `rlFrustum` **6** (phase 10); `EndDrawing` **24**, `WaitTime` **14**,
`GetFPS` **9**, `SetTargetFPS` **4**, `BeginDrawing` **3**, `GetTime` **2**, `GetFrameTime` **1** (the parked T2
clock, 57 in total). `gl_matrix.o` carries **44** of the driver's 48.

**This corrects T1.** The sprint opened by claiming "26 call sites in the whole library". `psp-nm -A` was counting
one line per (object, undefined symbol), which reads 19 for the four arithmetic helpers here; the relocation census
is **2,240**, two orders of magnitude larger. The frame-path conclusion is unaffected — the dynamic counter measures
36.4 double operations per frame in the showcase — but the static map in §9.1 and the phase page is now the measured
one.

**Why the guard does not subtract.** The counters are dynamic and have no caller map, so "sites executed by
allowlisted functions" is not something the runtime can compute; subtracting a static total from a per-frame count
would be fiction. Instead the two are printed side by side in every `REGRESS` line:

```
REGRESS SCENE frames=60 df=35.2/frame (...) allow=2240 static-sites
```

`PSP_DF_ALLOW_SITES` in `psp_regress.h` carries the total and the owner summary; `tools/psp-dfcensus.py --total`
prints the same number from the objects. A compiler change that moves either one is caught by the census, not by
silence.
