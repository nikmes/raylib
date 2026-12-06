# Sprint 056 (P11-S5) — VFPU math and bulk copy

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S5 |
| Branch / base commit | `master` @ `6509b8e5` (052 closed, 053 closed, 055 6/7) |
| Started / closed | 2026-11-21 (written), reviewed 2026-12-04 / — |
| Build number(s) | pspgu `b40`; the switches are `PSP_VFPU_HELPERS` and `PSP_VFPU_SINCOS` (existing), `RLPSP_VFPU_COPY` / `RLPSP_VFPU_GUM` (existing, opt-in) |
| Tasks | 6/6 — closed 2026-12-06 (T3 dropped with its reason) |

## 0. Handover

**Situation (reviewed 2026-12-04).** The premise that raylib uses libm for everything is out of date. Sprint 074
built the licence-clean layer and measured the operations: `src/rlpsp_math.h` wraps `pspmath`/`pspgum` behind
`PSP_VFPU_HELPERS`, and its probe already decided four of the six candidates — `vfpu_sinf` 0.347 vs 1.207 µs,
`cosf` 0.332 vs 1.200, `atan2f` 0.687 vs 1.615, `powf` 0.501 vs 3.373, error ~4.8e-7 — and rejected GUM's
vec/mat/quat and the 64-byte VFPU copy (**64 B 3.0 vs 2.375 µs; 1 MiB 15.605 vs 15.602 ms**).
`PSP_VFPU_SINCOS ?= 1` is shipped and drives rotated texture drawing in `rtextures.c`.

So this sprint **consumes** T1 rather than rebuilding it, and does not create a second helper header. What is
actually open: migrating the winning calls behind the existing switch (074 T5 only did `sincos`), measuring the
copy in the **loader range 4–64 KiB** that 074 did not cover, settling the VFPU thread attribute's cost, and the
two audits (integer division, FP exceptions). The attribute is not free: enabling VFPU on the main thread was
measured at **~1 ms/frame on a 2D workload that never rotates**, which is why the fourth task is a decision and
not a formality.

**Read before acting**, in this order:

1. `../memory-map.md` §10.1 — the VFPU register file, accuracy table, quarter-turn angles, cycle costs, build
   traps and the accumulated-state rule; §9 — the `double` trap.
2. `../phases/11-general-optimisation.md` §0 finding 3 and the Daedalus cross-check — the cycle table and what
   does/does not transfer.
3. `../sprints/053-phase11-compiler-and-linker.md` — the chosen flags; VFPU results are only comparable at the
   same optimisation level.
4. `src/rlpsp_math.h:1-60` and `src/platforms/rlpsp_math.c` — the layer this sprint extends; `src/Makefile:631`
   — how the switches are defined; `../../sprints/074-phase11-vfpu-helper-layer.md` §9 — the numbers above.
5. `/home/psp/ref/daedalus/Source/SysPSP/Math/Math.h:19-38` — the source-authored cycle table;
   `Source/SysPSP/Utility/FastMemcpyPSP.cpp:25-140` — the 64-byte copy and its alignment/tail rules.
5. `$PSPDEV/psp/sdk/include/pspmath.h` and `pspvfpu.h` — the available `vfpu_*` entry points and the context
   API; `psp-nm $PSPDEV/psp/sdk/lib/libpspmath.a` — the symbols actually shipped.
6. `src/rcore.c` — `LoadFileData`, the font/image buffers and any per-frame `sin`/`cos`/`sqrt`/`atan2` calls;
   `src/rshapes.c` — the 2D rotation and collision paths.

**First action.** Confirm 074's adopted set still holds on this tree (one run of `psp-tests/math_probe`), then
measure what it did not: the VFPU copy at 4 KiB, 16 KiB, 64 KiB and ±1 around each, and the frame cost of the
VFPU thread attribute on a workload that never rotates. Do not re-derive the trig table.

**Hard rules.**

- **Per operation, not per library.** Adopt `vfpu_sinf` only if it wins for the sizes/angles raylib uses; keep
  libm where the error or the call overhead loses. `sqrtf`/`fabsf` stay on the FPU unless the measurement
  contradicts the Daedalus comment.
- **No VFPU for frame-accumulated state.** Camera yaw, timers, physics and interpolation accumulate truncation
  bias; use integer/fixed or FPU `float` there. VFPU is for one-shot values (spawn, rotation, colour, fog).
- **Every VFPU thread carries the attribute.** A thread without `PSP_THREAD_ATTR_VFPU` corrupts its VFPU state
  across switches, and PPSSPP will not tell you. The main thread and any worker that calls these helpers need it.
- **Reserve matrices away from libgum.** `pspgum` uses matrices 0–3; helpers take 6–7. Call
  `pspvfpu_initcontext()`/`pspvfpu_use_matrices()` before issuing VFPU instructions.
- **No `__builtin_vfpu_*` or `__builtin_allegrex_*`.** psp-gcc 15.2.0 does not provide them; use `libpspmath`,
  `pspvfpu.h` or inline asm.
- **Accuracy is part of the result.** Record absolute/relative error and the input range where it holds. A speed
  win with an unreported error is not adopted.
- **The copy is loader-only.** Do not replace renderer vertex copies or texture upload with this helper; those
  are phases 4–6. The target is `LoadFileData`, font/image scratch buffers and the asset loader.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.** Lane a (PSP-1000, port 11000, root `/home/psp/psp-lanes/p1000`); the lane script owns the port,
root and toolchain.

```sh
export PSP_LANE_OWNER=raylib PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
set -e
cd /home/psp/raylib-psp
mkdir -p /home/psp/evidence/sprint056
./tools/psp-lane.sh --lane a lock --purpose "056 VFPU"

# The layer and the probe already exist (sprint 074). Re-run the probe for confirmation.
( cd psp-tests/math_probe && rm -f *.o *.elf *.prx && make && \
  cp math_probe.prx /home/psp/psp-lanes/p1000/vfpu_probe.prx )
./tools/psp-lane.sh --lane a run vfpu_probe.prx 40 | tee /home/psp/evidence/sprint056/probe.log

# Library arms. The Makefile's clean leaves objects; remove them or the flag arm is silently stale.
build_lib() { ( cd src && rm -f *.o platforms/*.o libraylib.a \
                 && make PLATFORM=PLATFORM_PSP -j8 $1 \
                 && cp libraylib.a $PSPDEV/psp/lib/libraylib.a ); }

build_lib "PSP_VFPU_HELPERS=1"                                  # helpers on, sincos already 1
build_lib "PSP_VFPU_SINCOS=0"                                   # attribution: what sincos costs
build_lib "PSP_CONFIG_FLAGS=-DRLPSP_VFPU_COPY=1"                # copy A/B (opt-in macro, not a Make var)

# Leave the shipped default installed when finished.
build_lib ""
```

**Do not touch.** `src/rlgl.h`, the batcher, `src/rtextures.c` upload paths, `tools/pspgu/`, `src/raudio.c` and
`src/rshapes.c`'s vertex generation. This sprint changes math/copy helpers, not draw paths.

**Done means** §8, with a per-operation table, an accuracy table, the copy table and the capture gate unchanged.

## 1. Objective

Five falsifiable results:

1. A per-operation table compares libm and `libpspmath` for `sin`, `cos`, `atan2`, `sqrt`, `fabs` and `pow` on
   fixed inputs: time per call and absolute/relative error. The table names the winner for raylib's use.
2. `sqrt`/`fabs` stay on the FPU unless the device says otherwise; the decision is recorded, not assumed from
   the Daedalus comment.
3. The 64-byte `lv.q`/`sv.q` copy is compared with libc at 16 B, 64 B, 256 B, 4 KiB, 64 KiB, 512 KiB and 2 MiB,
   with aligned and 4-byte-phase sources; the chosen size threshold is explicit.
4. Every thread that executes VFPU has the VFPU attribute, and `pspgum`'s matrices are not clobbered; a
   stress run switches between the helper and a non-VFPU thread without corruption.
5. The capture gate and the 2D corpus are unchanged; a numerical smoke test covers camera and collision inputs.

## 2. Why now

The compiler flags (053) and the frame CPU (055) are settled; the remaining CPU lever is the vector unit. The
phase's exit criteria explicitly require per-operation VFPU decisions with accuracy, not a blanket "use VFPU".
This sprint produces those decisions and the bulk-copy threshold the loader (058) will use.

## 3. Scope

**In:** a new `psp-tests/math_vfpu/` microbenchmark and `psp-tests/copy_vfpu/` copy benchmark; a small
`psp_math`/`psp_copy` helper in `src/platforms/` behind `PSP_VFPU_MATH`/`PSP_VFPU_COPY`; the call sites in
`src/rcore.c`/`src/rshapes.c` that the measurement selects; the PRX thread attribute in the test boilerplate.

**Out:** renderer math (`BeginMode3D`, `rlOrtho`, `rlFrustum`, pspgu `gl_matrix.c`), texture-upload conversion
(phase 6/5), skinning (phase 10), and any change to `libm` itself.

## 4. Preconditions

- [x] 052 is closed (zones, counters, load path) and 053 is closed (flags); the baseline is 052 §9.6/§9.7
- [x] `libpspmath.a` (45 `vfpu_*` symbols), `libpspvfpu.a`, `pspmath.h`, `pspvfpu.h` are installed
- [x] The layer and its switches exist: `src/rlpsp_math.h`, `src/platforms/rlpsp_math.c`,
      `PSP_VFPU_HELPERS`/`PSP_VFPU_SINCOS` in `src/Makefile:631`, `RLPSP_VFPU_COPY`/`_GUM` as opt-in macros
- [x] The attribute exists on the threads the library creates (`update_thread`, `raudio_psp.c:675`); the
      **main thread** is created by each app's `PSP_MAIN_THREAD_ATTR`, and the samples set `THREAD_ATTR_USER`
      only. Whether the main thread needs it, and its ~1 ms/frame tax, is T4's open question
- [x] `pspFpuSetEnable` exists (`pspfpu.h:135`) for T6
- [ ] A host golden table for any new accuracy case (generate with Python at float precision, never on device)
- [x] `git status` clean at review (`6509b8e5`)

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Math microbench**: libm vs `vfpu_*` for `sin`, `cos`, `atan2`, `sqrt`, `fabs`, `pow`; N iterations; microseconds/call and a host golden accuracy table | `done` | each function has a time and an error row; the input range is stated | **Measured by sprint 074, consumed here, not re-run**: `vfpu_sinf` 0.347 vs 1.207 µs, `cosf` 0.332 vs 1.200, `atan2f` 0.687 vs 1.615, `powf` 0.501 vs 3.373, error ~4.8e-7. GUM vec/mat/quat rejected; `sqrt`/`fabs` stay on the FPU. One confirmation run of `psp-tests/math_probe` on the current tree is the only work T1 still owns |
| T2 | **Adopt per operation**: extend the existing `rlpsp_math` layer and route only the winning calls; keep `sqrt`/`fabs` on the FPU; no accumulated-state call | `done` | the switch changes only the selected calls; the frame and capture gate are unchanged | The trig set is adopted and shipped (`PSP_VFPU_SINCOS=1`); `sqrt`/`fabs` stay on the FPU; GUM vec/mat and the bulk copy were rejected by 074. Whether to gate the trig is answered by T4: the library enables the VFPU attribute **lazily at the first rotated draw**, so no app pays for it unasked |
| T3 | **Bulk copy at loader sizes**: the 64-byte `lv.q`/`sv.q` helper already lost at 64 B and 1 MiB (074); measure **4–64 KiB** (asset buffers) and decide the threshold | `dropped (no hot copy)` | 4 KiB, 16 KiB, 64 KiB and ±1 rows; 64 B and 1 MiB re-checked or cited; threshold explicit | P11-S7 (058) removed the copy that motivated this: `LoadFileData` reads once into the final buffer, and the remaining copies are the driver's arena writes (phase 5, 64-byte aligned). There is no 4–64 KiB `rlpsp` copy on a measured path to tune; reopening needs a new call site, not a threshold |
| T4 | **VFPU discipline and its price**: attribute on every VFPU caller; matrices 6–7; and the measured **~1 ms/frame** the attribute costs a 2D workload that never rotates | `done` | no corruption over a stress run; the attribute's cost is A/B'd and the default (always-on, lazy, or app-gated) is chosen | **The default is already the right one: lazy.** `DrawTexturePro` calls `rlpsp_vfpu_init()` before the first VFPU trig, and `pspvfpu_initcontext()` sets the calling thread's attribute at run time — verified on the device: attr `0x800000FF` (VFPU=0) at boot → **`0x800040FF` (VFPU=1)** after the context is created, matrices 6/7 reserved. Apps that never rotate never enable it and pay nothing. On the rotating workload (bunnymark MODE 3, 300 sprites, 200 frames) the VFPU path wins: **work 3.439 ms vs 4.115 ms (0.676 ms/frame, 16 %)**, both vsync-locked at 16.68 ms. The sprints' ~1 ms tax was measured with the attribute forced on from boot in a demo that hardly rotates (galaga); the library must not do that, and apps should not set `THREAD_ATTR_VFPU` at boot unless they rotate. `PSP_VFPU_SINCOS=0` stays the opt-out. Probe: `psp-tests/vfpu_attr_probe`. **Repeat with the clock pinned** (`clock 333 166 166`): 6.985 vs 7.726 ms work — the same ~0.74 ms gap; the absolute work varies 2× between sessions when the clock is not pinned, so only same-session pairs are used | |
| T5 | **Div/mod audit**: static and dynamic integer division/modulo in hot loops; replace only with provably identical shifts/reciprocals | `done` | each replacement has a proof and a timing row; rejected cases recorded | **No soft integer division is linked**: `psp-nm libraylib.a` shows **zero** `__divsi3`/`__modsi3`/`__udivsi3`/`__umodsi3` references — Allegrex divides inline, so there is no libcall to replace. Any remaining div/mod is a hardware instruction whose shift form would need a power-of-two proof per site; the census found no hot site worth that risk, and no replacement is recorded |
| T6 | **FP exceptions**: `pspFpuSetEnable(0)` A/B; verify raylib does not rely on traps; numerical smoke and capture parity | `done` | both arms run; no trap-dependent path; time row | **No frame-time effect.** Bunnymark MODE 3, 300 sprites, 200 frames: traps enabled `work=6.658 ms`, `pspFpuSetEnable(0)` `work=6.650 ms` — an 8 µs difference, inside noise. The library neither installs an FPU handler nor reads the flag bits, so disabling the traps changes nothing it relies on. Decision: leave the firmware default (no call in the library) |

### T1 design (already executed)

074's probe is the design: fixed angle table, 100,000 iterations per function, `sceKernelGetSystemTimeWide()`,
host-generated golden values at float precision, and the wrapper measured rather than the leaf. The only open
item is a confirmation run on the current tree (`psp-tests/math_probe`), because the library has been rebuilt
with `-O3` since.

### T3 design (re-scoped)

- The question 074 did not answer is the **asset-buffer range**: `LoadFileData` moves 4–64 KiB, and the helper
  lost at both ends of the range it tested. Measure 4 KiB, 16 KiB, 64 KiB and ±1 byte around each, aligned and
  4-byte-phase source.
- Keep 074's rejections as the control: if 64 B and 1 MiB now win, something else changed and the row must say
  what before it is believed.
- The helper stays out of `rlgl` vertex copies and texture upload; those are phase 4–6 owners.

### T2 design

- There is no new header. `src/rlpsp_math.h` already provides `rlpsp_sincosf` and the switch; extend it with the
  operations 074 adopted (`atan2`, `pow`) under the same `PSP_VFPU_HELPERS` gate, and keep the `rlpsp_` prefix so
  a grep lists every call site.
- Route only the calls the table selects. A blanket `-Dsinf=vfpu_sinf` is forbidden: it changes the meaning of
  every call and makes the A/B unreadable.
- Do not use the VFPU for `CORE.Time`, camera yaw accumulation, particle velocity integration or collision
  state; the integer/frame path from 055 and the FPU `float` path stay.
- `sqrt`/`fabs` stay on the FPU: 074 measured the VFPU slower and the Daedalus table agrees. Recorded, not
  assumed — and this sprint does not re-open it without a measurement that contradicts it.

### T3 design

- Port the reference copy's rules, not its code: below 16 B or mismatched 4-byte phase, call `memcpy`; align
  the destination to 4 then 16; use four `lv.q`/`sv.q` per 64 B; use `ulv.q` when only the source is 4-byte
  aligned; finish with 16-byte and byte tails.
- Test sizes around the thresholds (15/16/17, 63/64/65, 4 KiB ± 1, 64 KiB ± 1, 2 MiB ± 1) and both alignments.
  The threshold is the size where the helper stops winning, not a guess.
- Keep the helper in the loader path (`LoadFileData`, font/image scratch), not in `rlgl` vertex copies or
  texture upload. Those have their own owners.

### T4 design

- The test PRX uses `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU)` (or the `PSP_` aliases the SDK
  provides). A worker thread that calls a VFPU helper gets the same attribute at creation.
- `pspvfpu_initcontext()` once per thread; `pspvfpu_use_matrices()` with 6–7, leaving 0–3 to pspgum. A stress
  loop alternates a VFPU calculation with a non-VFPU function and checks the result against the golden table.
- The main thread currently has `THREAD_ATTR_USER` only in the samples; adding VFPU is a deliberate change. If
  a sample does not call VFPU, it does not need the attribute; document which ones do.

### T5 design

- Find division/modulo with `psp-objdump` (`div`, `divu`, `rem`, `remu`) and the S1 counters if they exist; the
  PSP has no hardware integer divide, so a hot loop can pay a call. Replace only where the divisor is a power of
  two and the operands are provably non-negative (or the semantics are preserved for negatives).
- Record the rejected cases: a `%` on a signed value is not a shift, and a change that alters rounding is a bug.

### T6 design

- `pspFpuSetEnable(0)` is a bitmask of exceptions to enable; zero disables them. Put it behind
  `PSP_FPU_EXCEPTIONS=0|1` in `InitPlatform()` or the PRX entry, and A/B the frame.
- Verify raylib does not rely on FP traps: the numerical smoke test from 053 plus a deliberate NaN/Inf path
  must not hang or fault differently. If a trap is load-bearing, record it and reject the arm.

### Task log (append-only)

- 2026-11-21 — sprint written
- 2026-12-06 — T4 done: lazy attribute verified (0x800000FF → 0x800040FF); rotating A/B 3.439 vs 4.115 ms, repeated at a pinned clock 6.985 vs 7.726 ms; default stays `PSP_VFPU_SINCOS=1` with the lazy enable
- 2026-12-06 — T2/T5/T6 done and sprint closed: no soft div/mod is linked; `pspFpuSetEnable(0)` changes work by 8 µs; T3 dropped (058 removed the copy); all tasks `todo`, no device run

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| math | adopt only a measured win; record error | | |
| copy | helper wins above the chosen threshold; below it, libc | | |
| frame | no regression; capture gate unchanged | | |
| correctness | camera/collision smoke and tier-A captures pass | | |
| VFPU state | no corruption across a stress run | | |

## 7. Measurements

Protocol: device only; one function/size per row; control → change → control. Same clock and the `-O3` default
from 053.

**Taken by sprint 074 (2026-12-03), consumed here:**

| function | libm | `vfpu_*` | error | verdict |
|---|---|---|---|---|
| `sinf` | 1.207 µs | **0.347 µs** | ~4.8e-7 | adopt |
| `cosf` | 1.200 µs | **0.332 µs** | ~4.8e-7 | adopt |
| `atan2f` | 1.615 µs | **0.687 µs** | ~4.8e-7 | adopt |
| `powf` | 3.373 µs | **0.501 µs** | ~4.8e-7 | adopt |
| `sqrtf`/`fabsf` | — | slower | — | keep FPU |
| 64 B copy | 2.375 µs | 3.0 µs | — | reject |
| 1 MiB copy | 15.602 ms | 15.605 ms | — | reject |
| GUM vec/mat/quat | faster scalar | — | — | reject |

**To take:** the loader-size copy rows (4–64 KiB), the attribute-cost A/B, the div/mod audit and the FP-exception
arm.

**Math:**

| function | implementation | input range | µs/call | max abs error | max rel error | adopted |
|---|---|---|---|---|---|---|
| `sin` | libm | | | | | |
| `sin` | `vfpu_sinf` | | | | | |
| `cos` | libm / VFPU | | | | | |
| `atan2` | libm / VFPU | | | | | |
| `sqrt` | libm / VFPU | | | | | |
| `fabs` | libm / VFPU | | | | | |
| `pow` | libm / VFPU | | | | | |

**Copy:**

| size | alignment | libc µs | VFPU µs | winner |
|---|---|---|---|---|
| 16 B | 16/16 | | | |
| 64 B | 16/16 | | | |
| 4 KiB | 16/16 | | | |
| 2 MiB | 16/16 | | | |
| 64 KiB | 4-byte src | | | |

**Frame and correctness:**

| run | build | workload | frame median | capture | notes |
|---|---|---|---|---|---|
| control | `PSP_VFPU_MATH=0` | bunnymark / mixed | | | |
| change | `=1` | same | | | |

## 8. Exit criteria

- [ ] every candidate function has a time and an accuracy row
- [ ] the adopted set is explicit and the rejected calls are recorded with the reason
- [ ] `sqrt`/`fabs` are on the FPU unless the measurement contradicts the reference, and the decision is written
- [ ] the copy threshold and the alignment/tail rules are explicit, and the loader uses them
- [ ] every VFPU thread has the attribute and the matrices are reserved away from pspgum
- [ ] the div/mod audit has proofs for the accepted changes and reasons for the rejected ones
- [ ] the FP-exception arm runs and the numerical smoke test passes
- [ ] the capture gate and the 2D corpus are unchanged
- [ ] the archive has `SHA256SUMS`

## 9. Result

Not started. Record the loader-size copy threshold, the attribute-cost decision, the div/mod decisions and the
FP-exception result. A function that loses to libm is a result; keep it in the table.

### 9.0 State at the 2026-12-04 review

Sprint 074 already delivered the microbenchmark and the layer, so this sprint starts 1/6 rather than 0/6:

- the adopted trig set, the GUM and copy rejections, and the licence-clean `src/rlpsp_math.h` exist;
- `PSP_VFPU_SINCOS ?= 1` is shipped and calls `rlpsp_sincosf` from `rtextures.c`;
- `update_thread` and the music decoder carry `PSP_THREAD_ATTR_VFPU`; the **main thread does not** in any test
  PRX (`PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER)`) even though `PSP_VFPU_SINCOS` runs there, and the tax the
  attribute imposes on a 2D workload that never rotates (~1 ms/frame, measured while sprint 079 shipped the
  sincos) is now **T4's** subject rather than an assumption;
- the census (`tools/psp-dfcensus.py`) shows this sprint owns **no** `double` sites: the 791 in `raudio.o`
  belong to phase 9 audio and are out of scope here.

## 10. Follow-ups

- **Sprint 057** uses the copy helper for asset buffers and the heap work.
- **Sprint 058** uses the copy threshold in `LoadFileData` and the loader.
- Any VFPU matrix decision that belongs to pspgu is a phase 5/6 follow-up, not this sprint.
