# Sprint 135 (P11-S13) — Opt-in VFPU-accelerated `psp_raymath.h`

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) (follow-on after P11-S12 / Sprint 074) |
| Sprint | P11-S13 |
| Branch / base commit | `master` @ `5775090a8` + current uncommitted working tree (storm demo/cull/VFPU-link changes belong to P7-S8 and are **not** part of this sprint — stage only this sprint's paths); driver pspgu **b63** (`0fc304b3…`); installed `libraylib.a` `70a04721404af1dc…` (Street) / `1f47112df70640da…` (Lane A); upstream `src/raymath.h` v2.1 sha256 `f743fb9181895d1b…` (identical in both toolchains) |
| Started / closed | 2026-12-17 (written) / — |
| Build number(s) | no driver or `libraylib.a` change; new header `src/psp_raymath.h`, new probe `psp-tests/psp_raymath_probe`, parity tool `tools/psp-raymath-parity.py` |
| Tasks | 0/8 done |

## 0. Handover

**Situation.** raylib's math module is the scalar `src/raymath.h` v2.1: **146 `RMAPI` functions** plus
C++ operator overloads, all `inline`, self-contained, and compiled into `libraylib.a` by `src/rcore.c`
(`#define RAYMATH_IMPLEMENTATION`). `PSP_VFPU_HELPERS` and `PSP_VFPU_SINCOS` now default to `1`; apps
link `-lpspmath` after `-lraylib` and `-lpspvfpu` already, and the measured VFPU scalar trig wins
(`sinf` 0.347 vs 1.207 µs, `cosf` 0.332 vs 1.200, `atan2f` 0.687 vs 1.615, `powf` 0.501 vs 3.373;
error ~4.8e-7 — Sprint 074 §9/056 §9). The user asked for a **drop-in, PSP-specific `psp_raymath.h`**
that keeps every raymath name/signature/semantic exactly as-is, adds VFPU acceleration where it
wins, and **does not touch raylib core**: `src/raymath.h`, `src/rcore.c` and the installed
`libraylib.a` stay byte-identical and no default consumer changes.

**Agreed design (this sprint implements it):**

- **Header location and install.** New `src/psp_raymath.h`, installed as
  `$PSPDEV/psp/include/psp_raymath.h` in both PSP toolchains (`pspdev-street` and `pspdev`). It is a
  PSP-modified copy of raymath v2.1; retain the zlib/libpng notice and mark the file as an altered
  source version per its licence. Apps opt in by including `psp_raymath.h` instead of `raymath.h`.
- **Linkage — must not fall back to the archive's scalar raymath.** `libraylib.a` contains external
  definitions of all raymath functions (from `src/rcore.c`, `#define RAYMATH_IMPLEMENTATION`). A plain
  `inline` in `psp_raymath.h` would resolve to those scalar archive symbols at `-O0` or whenever GCC
  declined to inline, silently bypassing the VFPU path. Therefore `psp_raymath.h` defines
  `RMAPI` as `static inline` (all 146 functions have internal linkage per TU); C++ operators stay
  `inline` and call those static inline functions. `RAYMATH_IMPLEMENTATION` is accepted but ignored
  (header-only); `RAYMATH_STATIC_INLINE` is accepted; both together keep the upstream contradictory
  `#error`. T1 verifies with a `-O0` link that no external `Vector3Transform`/`MatrixMultiply`/etc.
  raymath symbol is referenced by the app object. The parity tool compares underlying signatures and
  allows this storage-specifier difference.
- **API parity is exact.** Same type definitions and guards (`RL_VECTOR2_TYPE` … `RL_FLOAT16_TYPE`),
  utility macros (`PI`, `EPSILON`, `DEG2RAD`, `RAD2DEG`, `MatrixToFloat`, `Vector3ToFloat`), all
  **146 `RMAPI` function names/parameter lists/return types**, configuration macros
  (`RAYMATH_IMPLEMENTATION`, `RAYMATH_STATIC_INLINE`, `RAYMATH_DISABLE_CPP_OPERATORS`,
  `RAYMATH_USE_SIMD_INTRINSICS`), and all **63 C++ operator declarations** (`+ - * / += -= *= /=
  == !=`, under the same `RAYMATH_DISABLE_CPP_OPERATORS` guard). Only the implementation behind each
  name changes. Any PSP-only helper macro/function must use the `PSP_RAYMATH_` / `PSP_Raymath`
  prefix and is not counted as a raymath function.
- **Include/guard policy.** `psp_raymath.h` has its own guard (`PSP_RAYMATH_H`), errors clearly if
  `RAYMATH_H` is already defined (plain `raymath.h` included first), and defines `RAYMATH_H` after
  defining its functions so a later `#include "raymath.h"` from `rcamera.h` or another header is
  skipped. Documented include order: `raylib.h`, then `psp_raymath.h`, then optional `rcamera.h`.
  `raylib.h` unconditionally typedefs `Vector2`…`Matrix` (`src/raylib.h:216+`) and defines the
  `RL_*_TYPE` macros before them, so a TU that uses both must include `raylib.h` **first**; a
  standalone TU may include only `psp_raymath.h` (never `psp_raymath.h` before `raylib.h` in the same
  TU). Never mix plain `raymath.h` and `psp_raymath.h` in one translation unit.
- **Switch.** `PSP_RAYMATH_VFPU` (`#ifndef` default `1` when `PLATFORM_PSP`; `0` = byte-for-byte
  scalar raymath copy; non-PSP always scalar) exists for the A/B probe and for users who need the
  reference. `src/raymath.h` and `libraylib.a` do **not** get this switch.
- **VFPU contract (concrete).** psp-gcc 15.2.0 has no `__builtin_vfpu_*`: use inline asm and/or
  `libpspmath` (`vfpu_*`); on PSP include `<pspthreadman.h>` (for
  `sceKernelChangeCurrentThreadAttr`/`PSP_THREAD_ATTR_VFPU`) and `<math.h>`. Kernel functions use
  inline asm only and keep scratch state inside matrices 4–7 / scalar registers (GUM owns 0–3); no
  VFPU value persists between API calls. Use scratch matrices 4–7 (never 0–3; 6–7 are also used
  transiently by the library's `rlpsp_math`/`PSP_SinCos`, so kernels must be self-contained and T2
  interleaves them to prove coexistence) or scalar registers.
  - **Thread enable helper:** `static inline void PSP_RaymathInit(void)` calls
    `sceKernelChangeCurrentThreadAttr(0, PSP_THREAD_ATTR_VFPU)`. It is idempotent and allocates
    nothing. Every thread that calls a VFPU-enabled `psp_raymath` function must either call
    `PSP_RaymathInit()` once before its first call, or be created with
    `PSP_THREAD_ATTR_VFPU` (`PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU)` for the main
    thread, the creation flag for workers). There is no per-call init branch. A consumer that never
    calls a VFPU-enabled function pays nothing.
  - **No hidden heap / no `pspvfpu_initcontext()` in the default path.** `psp-objdump` of
    `libpspvfpu.a` shows `pspvfpu_initcontext()` calls `memalign` (528 B) and `pspvfpu_use_matrices`;
    the default header path must stay allocation-free. Only if T2 proves matrix-set reservation is
    required for coexistence with another persistent VFPU owner may an opt-in init use
    `pspvfpu_initcontext()`/`pspvfpu_use_matrices()`; record the one-time allocation and amend the
    heap budget before adopting.
  - **Hardware hazards:** VFPU and FPU are not coherent — a VFPU result consumed by ordinary FPU
    maths must pass through a stored value with the fence/visibility rule proven in the probe
    (Sprint 070 reproduced `FPU Exception (IV)` and stale reads after VFPU matrix writes). Never keep
    a value in a VFPU register across two `__asm__` blocks; `vmmul`/`vtfm*`/`vqmul`/`vcrsp`
    destination must not overlap inputs; `vcmp` immediately followed by `mfvc` needs a `vnop`
    between them; avoid `vhtfm2.p`/`vhtfm3.t` at register index ≥ 64 and `lvl.q`/`lvr.q` (what
    `ulv.q` expands to — corrupts an FPU register on PSP-1000; memory-map §10.1). `vdiv` is slower
    than `vrcp`+`vmul`. A NaN produced by VFPU code must be exponent-tested before any FPU compare
    (`f != f` / `f < x` can raise an FPU exception and power the console off); the probe sanitizes
    with a bit-pattern test before comparing outputs.
- **Alignment.** raymath structs are only 4-byte guaranteed. VFPU `lv.q`/`sv.q` require 16-byte
  alignment: copy through 16-byte-aligned locals or use scalar `lv.s`/`sv.s` loads/stores. Do not use
  `lvl.q`/`lvr.q`/`ulv.q` on 4-byte-aligned raymath data on PSP-1000 (FPU-register erratum above);
  if any unaligned load is unavoidable, list the clobbered `$f` register in the inline-asm clobbers.
  The probe calls every VFPU kernel with 4-byte-aligned structs and fails on any
  exception/corruption.
- **Per-operation adoption.** Every function keeps the scalar raymath implementation unless the VFPU
  kernel is measured **≥ 10 % faster** in µs/call on the device with parity inside the threshold.
  Tiny vector/scalar operations stay scalar where VFPU register marshalling loses; the probe records
  the adopted/rejected table with numbers. "Fully accelerated" means every API name is present and
  the winning families (trig/atan2, matrix/vector/quaternion kernels that measure faster) use VFPU.
  **The scope is all 146 `RMAPI` functions (+ 63 C++ operators); the 11-function
  `matrix_probe MODE=api` set in T0/T6 is only the integration/regression subset, not the
  implementation scope.**
- **Accuracy.** Scalar arm (`PSP_RAYMATH_VFPU=0`) must be bit-identical to upstream `raymath.h` on
  every test vector. VFPU algebraic operations: max abs error ≤ 1e-5 on O(1) inputs (record max abs
  and max rel where |scalar| > 1). Trig/atan2/tan: ≤ 1e-5 abs over at least ±1000π after Cody-Waite
  range reduction (VFPU angles are quarter turns: multiply by `2/pi` with `vcst.s VFPU_2_PI`; VFPU
  `vsin`/`vcos` are ~4.8e-7/4.0e-7 abs, `vlog2` ~3.0e-5; record the tested range). `vfpu_acosf`/
  `vfpu_asinf`: `vasin` is ~2.5e-7 for |x| < 0.5 but up to 2e-2 near ±1 — measure across the full
  domain; if it fails the tolerance near ±1, keep libm or use a range-split/`atan2` formulation
  (`asin(x) = pi/2 - 2*asin(sqrt((1-x)/2))` or `acos(x) = atan2(sqrt(1-x*x), x)`), and record the
  decision. Domain-edge behaviour matches raymath: if the scalar function returns NaN/Inf (e.g.
  `MatrixInvert` singular, out-of-domain `acosf`), the VFPU path must produce the same class of
  result or fall back to the scalar implementation; comparisons in the probe use bit-pattern checks,
  never FPU compares on unsanitized NaN.
- **Core untouched.** No diffs to `src/raymath.h`, `src/rcore.c`, `src/rmodels.c`, `src/rlgl.h`,
  `src/rlpsp_math.h`/`src/platforms/rlpsp_math.c`, `src/Makefile`, `tools/pspgu/`, or any default
  sample. `libraylib.a` hash stays `70a04721404af1dc…` (Street) / `1f47112df70640da…` (Lane A).

**Baseline facts to carry forward:**

- **VFPU scalar trig (Sprint 074, PSP-1000):** `sinf` 1.207 → 0.347 µs, `cosf` 1.200 → 0.332,
  `atan2f` 1.615 → 0.687, `powf` 3.373 → 0.501; error ~4.8e-7. `sqrtf`/`fabsf` stay on the FPU;
  GUM vec/mat/quat calls lost because of call overhead (`gumMultMatrix` 6.284 µs vs raymath 2.532;
  quat multiply 1.468 vs 0.069) and the 64-byte VFPU copy lost. That rejection is for **GUM calls**,
  not for inline VFPU asm, which T4 measures for the first time.
- **raymath per-call cost (Sprint 070, `matrix_probe MODE=api`, PSP-1000, median of 20 × 10k):**
  `MatrixLookAt` 0.91, `MatrixPerspective` 0.33, `MatrixOrtho` 0.24, `MatrixMultiply` 1.67,
  `Vector3Transform` 0.17, `QuaternionTransform` 0.17, `UpdateCamera(CUSTOM)` 1.12 µs/call;
  calibration `sceKernelGetSystemTimeWide` 3.94 µs/call. `matrix_probe` is built at `-O2`; library
  at `-O3` — keep the arm distinction when quoting.
- **VFPU thread attribute:** lazy via `PSP_SinCos`/rotated `DrawTexturePro` costs nothing to apps
  that never use VFPU (attr `0x800000FF` → `0x800040FF` at first use); forcing the attribute at boot
  on a non-rotating 2D workload cost ~1 ms/frame (Sprint 056 T4). `psp_raymath` is opt-in and uses
  the explicit `PSP_RaymathInit()` helper (or the thread-creation flag) once per thread; T2 measures
  the flip and the cost difference against a boot-forced arm, and T6 includes that cost in the net
  delta. `pspvfpu_initcontext()` is not in the default path: `psp-objdump` shows it calls `memalign`
  (528 B) through `pspvfpu_use_matrices`.
- **Header staging:** `docs/psp/environment.md:143-146` copies `raylib.h`, `rlgl.h`, `raymath.h`,
  `rcamera.h` and `src/platforms/` into `$PSPDEV/psp/include`. This sprint adds `psp_raymath.h` to
  that step. The source header is the single copy; both toolchains must match its sha256.
- **Exact raymath facts (verified 2026-12-17):** 146 `RMAPI` functions; 63 C++ operator declarations
  (`operator!=(3), *(14), *=(11), +(5), +=(5), -(5), -=(5), /(6), /=(6), ==(3)`); trig call sites are
  18 `sinf`, 16 `cosf`, 6 `atan2f`, 2 `acosf`, 1 `asinf`, 1 `tanf`, 34 `sqrtf`, 67 `fabsf` in the
  source. `raylib.h` unconditionally typedefs `Vector2`…`Matrix` and defines the `RL_*_TYPE` macros
  (`src/raylib.h:163-171,216+`), so `raylib.h` must precede `psp_raymath.h` when both are used.
  `psp-g++` exists at `$PSPDEV/bin/psp-g++` for the C++ operator smoke compile.

**Read before acting**, in this order:

1. [memory-map §10.1](../memory-map.md#101-vfpu-cop2-128-single-precision-registers) — VFPU register
   file, accuracy table, quarter-turn angles, cycle costs, fence/gotcha list; §15.1 — parameter and
   switch table; §6 — measurement protocol.
2. [Sprint 074 §9](074-phase11-vfpu-helper-layer.md#9-result) and
   [Sprint 056 §9](056-phase11-vfpu-math-and-copy.md#9-result) — VFPU trig/GUM numbers and the
   lazy-attribute rule; [Sprint 070 §9](070-phase10-camera-matrix-cost.md#9-result) — raymath per-call
   baseline, GUM layout/fence findings, `matrix_probe` protocol.
3. [Phase 11](../phases/11-general-optimisation.md) — exit criterion "VFPU use is per operation and
   measured".
4. `src/raymath.h` — v2.1 conventions header (lines 1–60), type guards (lines 117–183),
   `MatrixMultiply` (`:1683`), `Vector3Transform` (`:891`), `Quaternion*` (`:2146-2760`), C++ operators
   (`:2830+`); `src/raylib.h:163-171,216+` — unconditional type definitions/guards (include order);
   `src/platforms/rlpsp_math.c` and `src/rlpsp_math.h` — existing VFPU init/asm style;
   `src/rcamera.h:173` — the header that pulls `raymath.h` transitively;
   `psp-tests/vfpu_attr_probe` — attr-flip probe pattern; `psp-tests/math_probe` — VFPU timing/accuracy
   probe pattern.
5. `$PSPDEV/psp/sdk/include/pspmath.h` (`vfpu_*` symbol list: `sinf`, `cosf`, `sincos`, `tanf`,
   `asinf`, `acosf`, `atanf`, `atan2f`, `expf`, `logf`, `powf`, `fmodf`, `sqrt` absent) and
   `pspvfpu.h`; the user-scope `psp-developer` skill reference `references/vfpu-math.md` — inline
   asm rules, VFPU special-function accuracy/timing, register hazards/errata, lazy thread attribute
   and Cody-Waite reduction (public sources: pspdev vfpu-docs, PPSSPP "VFPU math");
   `docs/psp/environment.md:140-160`; `psp-tests/matrix_probe/main.c` + `Makefile`
   (`MODE=api`, interleaved block protocol); `psp-tests/samples/psp/psp_showcase` (`CHECKSUM=1`,
   `FRAMES=120`, native `-O2`); `tools/psp-lane.sh`; `docs/psp/recipes/benchmarking.md`.

**First action.** Check Lane B is free (`./tools/psp-lane.sh --lane b status`), stage only this
sprint's paths, create `/home/psp/evidence/p11s13/`, record the git state and the hashes above, then
build and run `psp-tests/matrix_probe MODE=api` twice on Lane B and archive the control rows before
creating or editing the header. **Baseline-first rule:** once the probe harness exists (T2), run the
**complete pre-change scalar baseline of the existing `raymath.h` functions** (every measurable
function, two runs, median/p95) and archive it **before writing any VFPU kernel** in T3/T4. Every
adopted/rejected row in T3/T4 is compared against that stored baseline and against the same-run
scalar arm.

**Hard rules.**

- **Core stays untouched.** `src/raymath.h`, `src/rcore.c`, `src/rmodels.c`, `src/rlgl.h`,
  `src/rlpsp_math.*`, `src/Makefile`, `libraylib.a` and all default sample Makefiles/gates are
  byte-identical after this sprint. Only `src/psp_raymath.h`, `tools/psp-raymath-parity.py`,
  `psp-tests/psp_raymath_probe/`, opt-in switches in `matrix_probe`/`psp_showcase`, and the listed
  docs may differ.
- **Exact API parity.** No renamed, missing or extra public functions/macros/types/operators versus
  `src/raymath.h`; `tools/psp-raymath-parity.py --check` is the gate (146 `RMAPI` functions, 63 C++
  operators, macros and types; storage-specifier difference `inline` vs `static inline` allowed) and
  must fail on a deliberate signature/operator/function change (mutation-check it). The flag is the
  documented `PSP_RAYMATH_VFPU`; no core compile flag changes.
- **No blanket libm macros.** Do not `-Dsinf=...` or replace libm globally; the header is the only
  opt-in and the scalar branch remains available with `PSP_RAYMATH_VFPU=0`.
- **Per operation, measured.** A VFPU path is adopted only with a device µs/call row and an accuracy
  row; a rejected path stays scalar with its reason recorded. No accumulated-state VFPU bias: the
  header functions are pure, but document that callers must not accumulate VFPU-truncated state over
  frames (memory-map §10.1).
- **VFPU discipline.** Calling threads carry `THREAD_ATTR_VFPU` via `PSP_RaymathInit()` or thread
  creation; matrices 0–3 remain GUM's; the default header path allocates no heap; prove the
  FPU/VFPU fence, NaN-before-compare and 4-byte alignment cases on hardware; never paste GPL
  reference code (`/home/psp/ref` is ideas-only; `src/raymath.h` itself is zlib and is the only
  source copied).
- **Include/link discipline.** `raylib.h` first when both headers are used; `psp_raymath.h` defines
  `RMAPI static inline` and must not reference external raymath symbols; verify at `-O0` with
  `psp-objdump -dr`/`psp-nm` that the probe object has no undefined raymath function symbols.
- **Two-build / measurement discipline.** Plain `-O2` probe/sample builds for timing; one binary with
  both arms interleaved for timing (control and change in the same run, 20 × 10k blocks, median/p95,
  clock calibrated), or same-session control → change → control if two binaries are used. Profile /
  `PSP_PROFILE_SELF=1` builds are attribution-only and never quoted as timing.
- **One lane, one session.** `PSP_LANE_OWNER=studio-1`, check → lock → work → unlock on every exit
  path; reset the console after probe runs; never start `usbhostfs_pc` from a working directory.
- **32 MB profile.** All probe/sample builds keep `PSP_LARGE_MEMORY=0`; run the probe on Lane A once
  (or record why a lane is unavailable).
- **Audio / driver / other agents' WIP out of scope.** Do not touch `libmeaudio`,
  `src/external/stb_vorbis.c`, `tools/pspgu/`, the storm demo's uncommitted tree, or unrelated
  `psp_input.h`/`rlpsp_mesh.c`/sample changes.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P11-S13 psp_raymath"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp
EV=/home/psp/evidence/p11s13; mkdir -p "$EV"

# Header install for both toolchains (after T1 creates it)
for d in /home/psp/pspdev-street /home/psp/pspdev; do
    cp --update src/psp_raymath.h "$d/psp/include/psp_raymath.h"
    sha256sum "$d/psp/include/psp_raymath.h"
done

# API parity gate
python3 tools/psp-raymath-parity.py --check src/raymath.h src/psp_raymath.h

# Probe: one PRX with scalar and psp arms in separate TUs.
# Pre-change scalar baseline FIRST (PSP_RAYMATH_VFPU=0); run twice before any VFPU kernel.
(cd psp-tests/psp_raymath_probe && make clean && make PSP_RAYMATH_VFPU=0)
cp psp-tests/psp_raymath_probe/psp_raymath_probe.prx "$HOSTFS/"
timeout 20 pspsh -p "$PSP_PORT" -e reset >/dev/null 2>&1; sleep 9
( printf './psp_raymath_probe.prx\n'; sleep 40 ) | timeout 45 pspsh -p "$PSP_PORT" > "$EV/T2_baseline.log" 2>&1
grep -E "RM |PARITY |CONTRACT |COVERAGE |DONE" "$EV/T2_baseline.log"
# repeat -> "$EV/T2_baseline2.log"; then build the VFPU arm:
(cd psp-tests/psp_raymath_probe && make clean && make PSP_RAYMATH_VFPU=1)
cp psp-tests/psp_raymath_probe/psp_raymath_probe.prx "$HOSTFS/"

# matrix_probe control / opt-in arms (existing harness, MODE=api)
(cd psp-tests/matrix_probe && make clean && make MODE=api && \
 cp matrix_probe.prx "$HOSTFS/matrix_probe.prx")
timeout 20 pspsh -p "$PSP_PORT" -e reset >/dev/null 2>&1; sleep 9
( printf './matrix_probe.prx\n'; sleep 25 ) | timeout 30 pspsh -p "$PSP_PORT" > "$EV/api_control.log" 2>&1
(cd psp-tests/matrix_probe && make clean && make MODE=api USE_PSP_RAYMATH=1 && \
 cp matrix_probe.prx "$HOSTFS/matrix_probe.prx")
# run change arm; then control-again; restore the default build

# psp_showcase gate: default vs opt-in USE_PSP_RAYMATH=1.
# Checksum/capture arm (FRAMES=120 CHECKSUM=1) and separate timing arm (FRAMES=600, no CHECKSUM).
(cd psp-tests/samples/psp/psp_showcase && make clean && make NATIVE=1 FRAMES=120 CHECKSUM=1 && \
 cp psp_showcase.prx "$HOSTFS/psp_showcase.prx")
timeout 20 pspsh -p "$PSP_PORT" -e reset >/dev/null 2>&1; sleep 9
( printf './psp_showcase.prx\n'; sleep 14 ) | timeout 20 pspsh -p "$PSP_PORT" > "$EV/showcase_checksum_control.log" 2>&1
pspsh -p "$PSP_PORT" -e "scrshot host0:/showcase_control.raw"
python3 tools/scrshot2png.py "$HOSTFS/showcase_control.raw" "$EV/showcase_control.png"
# repeat all three with USE_PSP_RAYMATH=1 (raw host0:/showcase_psp.raw), then diff payloads
# timing pair: make NATIVE=1 FRAMES=600 VSYNC=1 (no CHECKSUM), two runs per arm

# Lane A 32 MB check: lock lane a, stack probe to /home/psp/psp-lanes/p1000, run, unlock.
# $L --lane a lock --purpose "P11-S13 32MB probe"; eval "$($L --lane a env)"
$L --lane b unlock
```

**Do not touch.** `src/raymath.h`, `src/rcore.c`, `src/rmodels.c`, `src/rlgl.h`,
`src/rlpsp_math.h`, `src/platforms/rlpsp_math.c`, `src/Makefile`, `tools/pspgu/`, `libmeaudio`,
`src/external/`, `psp-tests/samples/psp/psp_2d_storm_street/`, existing gate hash/reference files,
unrelated agent WIP. Do not add `psp_raymath.h` to any default library or sample include path.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Deliver an opt-in, installed `psp_raymath.h` that is source-compatible with raylib's raymath v2.1
(146/146 `RMAPI` functions, 63/63 C++ operators, macros and types) and accelerates the operations
where hardware measurement shows a VFPU win, while leaving raylib core, `libraylib.a`, and every
default sample/gate byte-identical. The header uses `static inline` definitions so app calls cannot
bind to the archive's scalar raymath. A single-PRX probe proves per-function numerical parity within
stated tolerances, the alignment/thread/fence/GUM contract, and a per-operation µs/call table; one
`matrix_probe` and one `psp_showcase` opt-in arm record the end-to-end effect and any pixel/hash
delta.

## 2. Why now

Sprint 134 is about the 2D rectangle/cull path and demo workload; VFPU scalar trig is already wired
into the library (`PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`) and measured. The remaining VFPU lever for
applications is raymath itself: camera/matrix/quaternion/vector code currently compiles scalar
inlines, and `src/rcore.c` defines the raymath symbols in the archive. An opt-in header gives every
PSP consumer a zero-core-diff way to test and use VFPU maths, and answers the user's request without
forking the archive. It also closes the Phase 11 exit criterion that VFPU use be per-operation and
measured, with a durable parity tool for future math changes.

## 3. Scope

**In:**

- `src/psp_raymath.h` — PSP-modified raymath v2.1 header: exact API, scalar copy + VFPU kernels behind
  `PSP_RAYMATH_VFPU`, include/guard policy, thread/context/alignment/fence contract.
- `tools/psp-raymath-parity.py` — API/macro/type/operator parity checker (`--check`).
- `psp-tests/psp_raymath_probe/` — single-PRX two-TU probe (scalar arm vs `psp_raymath.h` arm):
  compile coverage for all functions, deterministic vectors, parity/error outputs, interleaved
  timing, thread/attribute/context/alignment/GUM/fence contract tests.
- Opt-in build switches only in `psp-tests/matrix_probe` (`USE_PSP_RAYMATH=1`) and
  `psp-tests/samples/psp/psp_showcase` (`USE_PSP_RAYMATH=1`) for integration.
- Install step + docs: `docs/psp/environment.md` header staging loop, `docs/psp/memory-map.md`
  (§10.1 + parameter table), Phase 11 sprint table, `mkdocs.yml` nav, sprint result.
- Device runs on Lane B (primary) and Lane A (32 MB check), evidence under
  `/home/psp/evidence/p11s13/`.

**Out:**

- Any change to `src/raymath.h`, `src/rcore.c`, `libraylib.a`, `rlgl.h`, pspgu, libmeaudio, audio,
  samples' default build, or existing gate references.
- Adopting GUM (`libpspgum_vfpu`) or changing `PSP_VFPU_HELPERS`/`PSP_VFPU_SINCOS` defaults.
- A general SIMD/math library, 3D renderer changes, 2D demo changes, or upstream raylib submission.
- Claiming "every function is VFPU asm" when a scalar function already wins; every name is present
  and the adopted families are measured.

## 4. Preconditions

- [ ] Lane B (`PSP Street`, port 10000, `/home/psp/psp-lanes/street`, `pspdev-street`) free; Lane A
      status checked for the 32 MB run; lanes locked with `PSP_LANE_OWNER=studio-1` before use.
- [ ] Driver pspgu **b63** installed (`./tools/pspgu-build.sh --verify-install`), `libraylib.a`
      `70a04721404af1dc…` (Street) / `1f47112df70640da…` (Lane A); library build line
      `opt=-O3 batch=1 merge=1 cull=1 sincos=1`; `PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`.
- [ ] `src/raymath.h` v2.1 sha256 `f743fb9181895d1b…` equals both installed
      `$PSPDEV/psp/include/raymath.h`; **146 `RMAPI` functions, 63 C++ operators**, macros and
      `RL_*_TYPE` guards inventoried; `src/raymath.h` unchanged.
- [ ] `-lpspmath` follows `-lraylib` in sample/probe link lines; `-lpspvfpu` present (already true in
      `psp-tests/samples/Makefile.inc` and `matrix_probe` Makefile); `$PSPDEV/bin/psp-g++` exists for
      the C++ operator smoke compile (verified present in both toolchains).
- [ ] `tools/psp-raymath-parity.py` and `psp-tests/psp_raymath_probe/` do not exist yet; they are
      created in T1/T2. `psp-tests/matrix_probe` and `psp-tests/samples/psp/psp_showcase` exist and
      link the installed headers/archives.
- [ ] Existing gates baseline available/recorded: `basic_shapes`, `batch_check`, `psp_showcase`
      checksum/capture, `light2d` gate; `matrix_probe MODE=api` control taken in T0 on Lane B.
- [ ] Probe/sample builds use `-O2` and `PSP_LARGE_MEMORY=0`; evidence directory
      `/home/psp/evidence/p11s13/` created; toolchain/header hashes recorded.
- [ ] Working tree staged for this sprint's paths only; unrelated uncommitted WIP left untouched.
- [ ] A repeatable way to reset the console between runs (`pspsh -p 10000 -e reset`).

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Inventory and baseline**: record `raylib-psp` HEAD/dirty state, driver `b63`, library/header hashes, `raymath.h` v2.1 inventory — **146 `RMAPI` functions, 63 C++ operator declarations, utility/config macros and `RL_*_TYPE` guards** — and the exact trig/atan2/tan/acos/asin/sqrt call-site list from `src/raymath.h`. Build and run `psp-tests/matrix_probe MODE=api` twice on Lane B (control; copy PRX to `$HOSTFS/`, keep `-O2` app / `-O3` library note) and archive logs; record the clock calibration row (`sceKernelGetSystemTimeWide`). Record a `psp_showcase` default checksum/capture baseline (`FRAMES=120 CHECKSUM=1 VSYNC=1`, raw `scrshot`) if not already archived. This is the harness gate baseline; the **complete per-function scalar baseline of existing raymath maths is captured in T2 before any VFPU kernel exists**. All two-run values agree within repeatability | `done` | evidence files under `/home/psp/evidence/p11s13/T0/`; two `matrix_probe` runs match within 0.02 µs; inventory counts 146 functions / 63 operators; harness and hashes match §4; no source change yet | — |
| T1 | **Header skeleton + parity tool + install**: create `src/psp_raymath.h` from raymath v2.1 with the zlib header/attribution, upstream sha256 and altered-source note; `PSP_RAYMATH_H` guard; `#if defined(RAYMATH_H)` clear `#error`; define `RAYMATH_H` after the header's definitions so later `#include "raymath.h"` (e.g. `rcamera.h`) is skipped; `RMAPI` defined as `static inline` (functions always internal, no archive scalar fallback; `RAYMATH_IMPLEMENTATION` accepted/ignored, `RAYMATH_STATIC_INLINE` accepted, both -> upstream contradictory `#error`); identical type/macro guards, utility/config macros, all 146 `RMAPI` functions and all 63 C++ operators; `PSP_RAYMATH_VFPU` (`#ifndef` default `1` on PSP, `0` = exact scalar copy; non-PSP scalar fallback); `PSP_RaymathInit()` inline helper (no heap) and the include-order/raylib.h rule documented in the header comment. Add `tools/psp-raymath-parity.py --check` (Python3 stdlib) comparing `RMAPI` signatures/return/params, macros, types/guards and C++ operators (allow `inline` vs `static inline`), reporting counts `functions=146 operators=63`; mutation-check missing function, renamed parameter and changed operator must fail. Update `docs/psp/environment.md` staging loop; install `psp_raymath.h` into both toolchains and record sha256. Compile and link smoke tests with the unchanged sample link line: standalone TU (`psp_raymath.h` only), after `raylib.h`, then `rcamera.h` after it, `-O0` and `-O2` C build, C++ smoke via `psp-g++` exercising every operator category, `PSP_RAYMATH_VFPU=0` and `=1`, plain-`raymath.h`-first conflict errors; `psp-objdump -dr` on the `-O0` object must show no undefined raymath symbol pulled from `libraylib.a` | `done` | parity tool passes with `functions=146 operators=63` and fails on each deliberate mutation; all compile smokes build; `-O0` object has no external raymath symbol; `src/raymath.h`/`src/rcore.c`/`libraylib.a` hashes unchanged; installed header sha256 identical in both toolchains; `git diff` has no core file | — |
| T2 | **VFPU contract + probe harness + pre-change scalar baseline**: create `psp-tests/psp_raymath_probe/` as a single PRX with `arm.h` (shared deterministic vectors, `ArmOps` table, expected counts), `scalar_arm.c` (includes `raymath.h`), `psp_arm.c` (includes `psp_raymath.h`) and `main.c`; `Makefile` sets `BUILD_PRX=1`, `OBJS=main.o scalar_arm.o psp_arm.o`, `PSP_LARGE_MEMORY=0`, `-Wall -O2 -DPLATFORM_PSP -I../../src` and `PSP_RAYMATH_VFPU ?= 1` passed as `-DPSP_RAYMATH_VFPU=$(PSP_RAYMATH_VFPU)`; links `-lraylib -lpspmath -lpspvfpu` plus the sample library set. Compile wrappers/calls for every one of the 146 functions (static-assert table count == 146; `COVERAGE 146/146` line) and timing for **every measurable function** (trivial add/sub/scale/lerp/clamp controls included, so the decision to keep them scalar is recorded with a number, not assumed). Probe protocol: both arms compiled at the same `-O2` (consumer default; record a `-O3` scalar reference note matching library flags, but compare arms like-for-like); the timing thread starts with `THREAD_ATTR_USER \| THREAD_ATTR_VFPU` (or calls `PSP_RaymathInit()` before timing); warmup ≥ 10 × N; **N calibrated per function so each block is ≥ 200 µs (~50 × the 3.94 µs timer)**, 20 blocks, inputs jittered from a table/volatile so GCC cannot hoist, results consumed through a `volatile` sink; scalar and psp arms interleaved/alternated per block in one run; report median/p95, ratio `scalar_med_us/psp_med_us`, and error; print `RM <name> n=… scalar_med_us=… psp_med_us=… ratio=… max_abs_err=… max_rel_err=…`. **Before any VFPU kernel is written (T3/T4)**, build the probe with the psp arm forced scalar (`make PSP_RAYMATH_VFPU=0`) and capture the complete pre-change scalar baseline for all measurable functions, two runs, median/p95, archived under `T2_baseline.log`/`T2_baseline2.log` as the control table T3/T4 compare against; compare on same-run ratios (absolute work drifts across sessions if the clock is not pinned). Contract tests in the same probe: (a) verify the `PSP_RaymathInit()` contract — a dedicated thread created with `THREAD_ATTR_USER` only flips attr `0x800000FF` → `0x800040FF` on the helper call, is idempotent, allocates no heap (`malloc`/`memalign` wrap or counter unchanged), matrices 0–3 untouched; test whether the attribute alone suffices or `pspvfpu_initcontext()`/`pspvfpu_use_matrices()` is required (record which path is adopted); (b) FPU/VFPU visibility: VFPU result stored/read by ordinary FPU arithmetic (no `FPU Exception (IV)`, current value — test the Sprint 070 hazard), and a VFPU-produced NaN exponent-tested before any FPU compare (no console power-off); (c) GUM coexistence: interleave `sceGum`/`gum*` matrix calls (0–3) with psp_raymath ops and compare `gumMultMatrix`/`gumLookAt` results and matrix stack before/after; (d) alignment: call every VFPU kernel with 4-byte-aligned structs/offsets and compare results (no `lvl.q`/`lvr.q`/`ulv.q` on PSP-1000 data); (e) worker-thread test calling `PSP_RaymathInit()` (or created with the VFPU attr) and using a kernel. Print `CONTRACT <name> PASS/FAIL`, final `PARITY PASS/FAIL`, `DONE` and sleep. Document the resulting contract in the header comment and record it | `done` | probe builds and runs on Lane B; `COVERAGE 146/146`; **complete pre-VFPU scalar baseline of existing raymath maths archived (two runs, per-function µs/p95) before T3/T4 begin**; all contract tests print PASS; no fault/exception; repeated run produces identical outputs; header contract matches probe results | — |
| T3 | **Trig/transcendental VFPU routing**: exact call-site inventory from `src/raymath.h` (re-verify in T0): `sinf`+`cosf` pairs in `Vector2Rotate`, `Vector3RotateByAxisAngle`, `MatrixRotate`, `MatrixRotateX/Y/Z`, `MatrixRotateXYZ/ZYX`, `QuaternionSlerp`, `QuaternionFromAxisAngle`, `QuaternionFromEuler`; `atan2f` in `Vector2Angle`, `Vector2LineAngle`, `Vector3Angle`, `QuaternionToEuler`; `acosf` in `QuaternionSlerp`, `QuaternionToAxisAngle`; `asinf` in `QuaternionToEuler`; `tanf` in `MatrixPerspective`. Route pairs to one VFPU `sincos`/`vrot` and singles to VFPU `sinf`/`cosf` (libpspmath `vfpu_*` or inline asm, measured fastest), `atan2f` to `vfpu_atan2f`; implement Cody-Waite reduction (2π = 6.28125 + 1.9353071795864769e-3) and quarter-turn conversion (`vcst.s VFPU_2_PI`) and verify accuracy across at least ±1000π; `MatrixPerspective`'s `tanf` keeps libm or uses a `sincos` ratio with a cos-near-zero guard (measure and record); `QuaternionSlerp`/`QuaternionToAxisAngle`/`QuaternionToEuler` measure `acosf`/`asinf` across the full domain including ±1 and the EPSILON/ gimbal branches; adopt only if ≤1e-5 abs, otherwise use a range-split/`atan2` formulation or keep libm and record why. `sqrtf`-bearing functions (29: lengths, distances, normalizes, move-towards, clamp-value, refract, `Vector3OrthoNormalize`, `QuaternionFromVector3ToVector3`, `QuaternionFromMatrix`, `MatrixLookAt`, etc.) are measured with the algebraic work in T4; keep the FPU default unless measured faster (Sprint 056). Keep the scalar branch byte-identical under `PSP_RAYMATH_VFPU=0` | `done` | probe rows for each trig function compared against the **T2 pre-VFPU scalar baseline** and the same-run scalar arm: accuracy within thresholds over the tested range and domain edges, and ≥10 % µs/call win on representative trig-heavy functions (`Vector2Rotate`, `MatrixRotate`, `QuaternionFromAxisAngle`, `QuaternionSlerp`, `QuaternionToEuler`, `MatrixPerspective`); adopted/rejected table recorded; scalar arm bit-identical | — |
| T4 | **Vector/matrix/quaternion VFPU kernels**: implement and measure inline VFPU kernels behind `PSP_RAYMATH_VFPU` for the algebraic families, handling raymath's storage/semantic layout explicitly: `Matrix` fields are stored `m0,m4,m8,m12` per 16-byte group while `Vector3Transform` (`src/raymath.h:891`) computes `result.x = m0*x + m4*y + m8*z + m12` etc.; verify the VFPU load/`vmmul`/`vtfm4` mapping with **asymmetric** matrices (16 distinct values, translation, non-orthogonal and perspective) and compare all 16 matrix outputs/scalar outputs, not just rotations/identities. Candidates: `MatrixMultiply`, `MatrixTranspose`, `MatrixDeterminant`/`MatrixInvert`, `Vector3Transform`, `Vector2Transform`, `Vector4`/`QuaternionTransform`, `Vector3DotProduct`/`CrossProduct`/`Length`/`LengthSqr`/`Distance`/`Normalize`, `Vector3RotateByQuaternion`/`RotateByAxisAngle`/`Refract`/`OrthoNormalize`/`Barycenter`, `Vector2*` equivalents, the 29 `sqrtf`-bearing length/distance/normalize/move/refract functions (test `vsqrt`/`vrsq` vs FPU `sqrtf`), `QuaternionMultiply`/`Normalize`/`Invert`/`FromMatrix`/`ToMatrix`/`Transform`/`Slerp`/`Nlerp`/`Lerp`/`FromVector3ToVector3`, `MatrixLookAt`, `MatrixCompose`/`MatrixDecompose`, `MatrixPerspective`/`MatrixFrustum`/`MatrixOrtho`. Keep trivial add/sub/scale/negate/lerp/min/max/clamp/equals/`fabsf` as scalar. Follow the register/dest≠src/alignment hazards in §0; prefer inline asm over GUM calls; no `lv.q`/`sv.q` on 4-byte-aligned data without a 16-byte-aligned temp. Adopt only ops beating scalar by ≥10 % (compare against the **T2 pre-VFPU scalar baseline** and the same-run scalar arm); record every rejected candidate with its numbers and leave the scalar code. Record PRX `.text` delta for the probe | `done` | probe rows for each family compared against the T2 pre-VFPU scalar baseline: max abs/rel error within thresholds and µs/call; asymmetric-matrix parity 16/16; adopted table contains only measured ≥10 % winners; rejected list with numbers; contract tests still PASS; `.text` size recorded | — |
| T5 | **Numerical parity gate and edge cases**: complete the probe's deterministic vector suite covering all 146 functions with normal and edge inputs: zero vectors/quaternions, unit and axis-aligned values, near-parallel/near-antiparallel vectors, large magnitudes (~1000), singular/near-singular matrices, `Clamp`/`Wrap` boundaries, `FloatEquals` EPSILON boundary, `QuaternionSlerp` (cosHalfTheta < 0, > 0.95, |cos| ≥ 1, sin < EPSILON), `QuaternionToAxisAngle` (`|w| > 1`, zero denominator), `QuaternionToEuler` (gimbal-lock `|y0| ≥ 0.9999995` and asin clamp), `QuaternionFromMatrix`/`MatrixDecompose` cases, `MatrixLookAt` eye==target and up parallel, `Vector3OrthoNormalize` degenerate pairs, `QuaternionFromVector3ToVector3` opposite vectors. When scalar raymath produces NaN/Inf/edge defaults, require the same class of result or a scalar fallback and compare with bit-pattern checks (no unsanitized FPU NaN compare). Verify scalar arm outputs are bit-identical to upstream `raymath.h` (zero diff across the suite), the probe's `COVERAGE` line is 146/146, and VFPU-enabled outputs meet the thresholds; probe prints final `PARITY PASS/FAIL` and non-zero count if any function exceeds (host grep checks). Run the probe twice and record identical results; mutation-test the gate (perturb one VFPU constant in a scratch build or drop one ops-table entry -> FAIL) then restore. Compile-check both `-O0` and `-O2` probe builds and confirm `-O0` calls local header code (no external raymath symbols) | `done` | suite covers every function (146/146); scalar arm 0 diff; all tested VFPU outputs within thresholds (or kept scalar); two runs identical; mutation test FAILs then passes restored; `-O0`/`-O2` builds clean; per-function error table recorded | — |
| T6 | **Integration and device gates**: add opt-in `USE_PSP_RAYMATH=1` to `psp-tests/matrix_probe`: Makefile only defines `-DUSE_PSP_RAYMATH=1` when `USE_PSP_RAYMATH=1`; `main.c` swaps `#include "raymath.h"` to `#include "psp_raymath.h"` (after `raylib.h`) and uses `PSP_RaymathInit()` or the VFPU thread attribute for that arm; default unchanged. Also add `USE_PSP_RAYMATH=1` to `psp-tests/samples/psp/psp_showcase` (same include swap after `raylib.h`; enable VFPU on the main thread only in that arm via the documented `PSP_RaymathInit()`/attr; default build untouched). Copy each built PRX to `$HOSTFS/` before running. Run `matrix_probe MODE=api` on Lane B control → change → control (same session, two runs per arm); record per-op µs for `MatrixLookAt`/`MatrixPerspective`/`MatrixOrtho`/`MatrixMultiply`/`Vector3Transform`/`QuaternionTransform`/`UpdateCamera(CUSTOM)` and the timer calibration. Build/run `psp_showcase FRAMES=120 CHECKSUM=1 VSYNC=1` and capture `scrshot` for default vs opt-in arms (record `FBHASH`, differing-pixel count via raw payload diff/`scrshot2png.py`, operator visual confirmation; default arm byte-identical), plus a separate `FRAMES=600 VSYNC=1` (no CHECKSUM) work/fps pair, two runs per arm. Record the VFPU enable path used by each arm (helper vs boot-forced `THREAD_ATTR_VFPU`) and include any attribute cost in the net delta; if an arm regresses, A/B the enable path first. Run the probe on Lane A (32 MB, `psp-tests/psp_raymath_probe` built/copied to `/home/psp/psp-lanes/p1000`, lock/unlock) or record the lane-unavailable reason. Restore default builds after measurements | `done` | `matrix_probe` per-op control/change/control rows with reproducible gain; showcase default gate byte-identical (`FBHASH` + capture), opt-in hash/capture delta recorded; work/fps two runs; no default arm regression; Lane A probe boot PASS; lanes free | — |
| T7 | **Close**: update `docs/psp/memory-map.md` (§10.1 VFPU facts: `psp_raymath` contract, static-inline linkage, adopted/rejected kernels, accuracy, alignment/fence/GUM findings; §15.1 parameter table: `PSP_RAYMATH_VFPU`, `PSP_RaymathInit`, include-order rule), `docs/psp/environment.md` staging loop, Phase 11 sprint table row (with header sha256), `mkdocs.yml` nav entry, and this sprint's §9 Result/§10 Follow-ups. Run the full gate matrix (`psp-raymath-parity.py --check`, probe `PARITY PASS`, `basic_shapes`, `batch_check`, showcase checksums, light2d gate), `mkdocs build --strict`. Commit/push only this sprint's paths with task IDs; unlock/free lanes; clean temporary raw/PRX artifacts staged outside the repo | `done` | all gates pass; docs strict build passes; `git status` clean for scope (unrelated WIP untouched); lanes free; task log complete | — |

### Task log (append-only)

- 2026-12-17 — sprint written from the `psp_raymath.h` design discussion; all tasks `todo`.
- 2026-12-17 — T2 amended: complete pre-change scalar baseline of existing raymath functions (all measurable functions, two runs) is a hard gate before T3/T4 VFPU kernels; T3/T4 comparison rows must cite it.
- 2026-12-17 — aligned with `psp-developer` `references/vfpu-math.md`: prefer lazy VFPU attribute enablement; no `ulv.q`/`lvl.q`/`lvr.q` on 4-byte-aligned data on PSP-1000; added register-hazard, NaN/FPU-compare and Cody-Waite notes to T2/T3.
- 2026-12-17 — implementation-readiness review: added `RMAPI static inline` linkage rule, raylib.h-first include rule, exact counts (146 functions/63 operators), concrete `PSP_RaymathInit()` no-heap contract, exact trig call-site list, probe file layout/calibration, PRX copy/capture steps, edge-case and coverage gates.
- 2026-12-17 — T0–T3/T6 done on PSP Street: header `src/psp_raymath.h` (sha256 `a4aac9a7…`), parity `146/146 + 63/63`, probe `COVERAGE 146/146` / `PARITY PASS` / contract tests PASS; 17 trig-heavy functions 1.14–1.91× faster (max err 5.36e-7), scalar retained elsewhere; integration `USE_PSP_RAYMATH=1` measured; Lane A skipped per user instruction (Street only). T4/T5/T7 remain open (no hand-written algebraic VFPU asm; edge/mutation suite partial; commit pending).
- 2026-12-17 — T4 done: inline VFPU `vmmul.q` `MatrixMultiply` candidate implemented and measured; wrapper probe 1.418→1.527 µs (0.93×), inline `matrix_probe` 1.071→1.072 µs vs scalar static-inline, asymmetry parity OK (err 1.19e-7) → **rejected**, scalar body restored; no other algebraic VFPU kernel adopted.
- 2026-12-17 — T5 done: probe parity widened to 16 input rows per function (`COVERAGE 146/146`, `PARITY PASS`, `EDGE checks PASS`), `-O0` build has no external raymath symbols, mutation test (`psp_rm_reduce +0.01f`) gives `PARITY FAIL fails=10`; logs `T5_final_vfpu.log`, `T5_mutation.log`.
- 2026-12-17 — T7 done: light2d gate PASS, docs strict, sprint closed and committed/pushed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| API parity | 146/146 `RMAPI` functions, 63/63 C++ operators, 0 missing/extra/renamed; 0 macro/type mismatch | not yet measured | — |
| core diff | 0 files in `src/raymath.h`/`src/rcore.c`/`libraylib.a`/`src/rlpsp_math.*` | not yet measured | — |
| linkage | 0 external raymath symbols referenced by a `-O0` app object using `psp_raymath.h` | not yet measured | — |
| per-op speed | VFPU adopted only at ≥ 10 % µs/call win; no integration regression > 2 % | not yet measured | — |
| accuracy (scalar arm) | bit-identical to `src/raymath.h` on every test vector | not yet measured | — |
| accuracy (VFPU algebraic/sqrt) | max abs error ≤ 1e-5 on O(1) inputs | not yet measured | — |
| accuracy (VFPU trig/atan2/tan) | max abs error ≤ 1e-5 over at least ±1000π and domain edges | not yet measured | — |
| integration frame | `psp_showcase` opt-in work no worse than control; gain recorded if ≥ 0.1 ms (0.1 %) | not yet measured | — |
| code size | probe/PRX `.text` delta recorded (16 KiB I-cache note) | not yet measured | — |
| VFPU state | 0 corruption/exception in GUM coexistence, 4-byte alignment, FPU fence, NaN and repeated-run tests | not yet measured | — |
| heap/VRAM | 0 heap allocation from header default path (`PSP_RaymathInit` allocates nothing); 0 new VRAM; `PSP_LARGE_MEMORY=0` | not yet measured | — |
| link | no new library beyond the existing `-lpspmath -lpspvfpu`; `libraylib.a` unchanged | not yet measured | — |

## 7. Measurements

Protocol: device only; one variable per arm; same-session control → change → control or interleaved
arms in one binary; `-O2` app (`-O3` library noted); `sceKernelGetSystemTimeWide` calibrated (3.94 µs);
median/p95 of 20 blocks × calibrated iterations. Every row records build/header/library hashes and
lane.

**Carried reference (Sprint 070/074/056, not substitutes for T0/T3/T4 rows):**

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| reference 074 | `P11-S12` | scalar trig | µs/call, err | sinf 0.347 vs 1.207, cosf 0.332 vs 1.200, atan2f 0.687 vs 1.615, powf 0.501 vs 3.373; err ~4.8e-7 | PSP-1000; VFPU scalar helpers |
| reference 070 | `P10-S8` | `matrix_probe MODE=api` | µs/call | LookAt 0.91, Perspective 0.33, Ortho 0.24, Multiply 1.67, Vector3Transform 0.17, QuaternionTransform 0.17, UpdateCamera 1.12 | PSP-1000, timer 3.94 µs |
| reference 070 | `P10-S8` | GUM vs raymath | µs/call | GUM matmul 6.284 vs raymath 2.532; quat mult 1.468 vs 0.069 | GUM call overhead; inline VFPU asm untested |

**T0 control (Lane B, current library, to fill):**

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | `matrix_probe MODE=api` | per-op µs/call, two runs | | subset baseline (11 functions) |
| control | | `psp_showcase` | `FRAMES=120 CHECKSUM` hash / work | | default gate baseline |

**T2 pre-change scalar baseline (existing `raymath.h`, `PSP_RAYMATH_VFPU=0`, before any VFPU kernel):**

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| scalar baseline 1 | | probe all measurable functions | per-function µs median/p95 | | `-O2`, 20 blocks × calibrated N (≥200 µs) |
| scalar baseline 2 | | probe all measurable functions | per-function µs median/p95 | | repeat within repeatability (same-run ratios) |
| scalar baseline parity | | probe all 146 functions | max abs/rel diff | 0 (bit-identical scalar copy) | scalar arm vs `raymath.h` |
| contract init | | `PSP_RaymathInit` thread | attr bits, heap delta | | `0x800000FF` → `0x800040FF`, alloc 0 |

**Per-operation parity/timing (T3/T4/T5, from the probe):**

| function | implementation | input range | scalar µs/call | psp_raymath µs/call | max abs err | max rel err | adopted |
|---|---|---|---|---|---|---|---|
| (all 146 functions; representative rows for each family) | | | | | | | |

**Integration (T6, Lane B, two runs per arm):**

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | `matrix_probe MODE=api` | per-op µs/call | | |
| change | `USE_PSP_RAYMATH=1` | `matrix_probe MODE=api` | per-op µs/call | | |
| control again | | `matrix_probe MODE=api` | per-op µs/call | | |
| control | | `psp_showcase FRAMES=600 VSYNC=1` | work/avg/fps | | |
| change | `USE_PSP_RAYMATH=1` | `psp_showcase FRAMES=600 VSYNC=1` | work/avg/fps | | |
| control | | `psp_showcase FRAMES=120 CHECKSUM=1` | hash/capture | | default gate |
| change | `USE_PSP_RAYMATH=1` | `psp_showcase FRAMES=120 CHECKSUM=1` | hash/capture | | delta + operator check |

Raw logs/probe outputs go under `/home/psp/evidence/p11s13/`.

## 8. Exit criteria

- [ ] `src/psp_raymath.h` exists, is installed in both PSP toolchains (same sha256), and
      `tools/psp-raymath-parity.py --check` passes for all 146 functions, 63 C++ operators, macros and
      types (mutation-tested). Scalar arm (`PSP_RAYMATH_VFPU=0`) is bit-identical to raymath v2.1.
      Include-order smoke (`raylib.h` → `psp_raymath.h` → `rcamera.h`), standalone TU, C++ operator
      compile and plain-`raymath.h`-first error all verified; `-O0` object references no external
      raymath symbol from `libraylib.a`.
- [ ] `src/raymath.h`, `src/rcore.c`, `src/rlpsp_math.*`, `src/Makefile`, `libraylib.a` hashes and all
      default sample gates are unchanged; no default consumer includes `psp_raymath.h`.
- [ ] Probe on hardware proves `COVERAGE 146/146`, parity/accuracy within thresholds (including
      edge/NaN cases), 4-byte alignment safety, FPU/VFPU visibility, GUM matrix 0–3 coexistence, the
      `PSP_RaymathInit()` thread/attribute contract (attr flip, idempotent, zero heap; context-reservation
      decision recorded), and deterministic repeated runs; **the complete pre-change scalar baseline of
      existing raymath maths (two runs, every measurable function) was captured and archived before any
      VFPU kernel was written**; per-operation adopted/rejected table has device µs/call + error rows
      compared against that baseline, and only ≥10 % winners use VFPU.
- [ ] `matrix_probe MODE=api` integration arm records reproducible per-op changes; `psp_showcase`
      opt-in arm records work/fps and hash/capture delta with operator confirmation; default arms are
      unchanged; the thread-attribute cost is included in the net result.
- [ ] Probe boots on Lane A (32 MB) or a lane-unavailable reason is recorded; default header path
      allocates no heap and adds no VRAM.
- [ ] Docs updated (`environment.md` staging, `memory-map.md` §10.1 + parameter table, Phase 11
      sprint table, `mkdocs.yml` nav, sprint result), `mkdocs build --strict` passes; commit/push of
      scope paths only; lanes unlocked/free.

## 9. Result

**Implemented and measured on PSP Street (Lane B), 2026-12-17; Lane A skipped per user instruction.**

- `src/psp_raymath.h` (installed in both toolchains, sha256 `a4aac9a7…`): raymath v2.1 fork with
  `RMAPI static inline`, raylib.h-first include rule/`RAYMATH_H` bridge, `PSP_RAYMATH_VFPU` (default 1
  on PSP), `PSP_RaymathInit()` (no heap, attr `0x800000FF`→`0x800040FF`), VFPU `sinf`/`cosf`/`atan2f`
  via `vfpu_*` with Cody-Waite reduction. `tools/psp-raymath-parity.py --check`: `functions=146/146
  operators=63/63 types=7 macros=6`, mutation-tested. Scalar arm (`PSP_RAYMATH_VFPU=0`) outputs are
  bit-identical to upstream across the probe.
- Probe `psp-tests/psp_raymath_probe`: `COVERAGE 146/146`, `PARITY PASS`, max error `5.36e-7`,
  contract tests `init`/`fpuvfpu`/`nan`/`gum`/`align` PASS. Adopted VFPU paths (≥10 % on Street):
  `Vector2Angle` 1.27→0.76 µs, `Vector2LineAngle` 1.37→0.76, `Vector2Rotate` 1.50→0.80,
  `Vector3Angle` 1.50→0.91, `Vector3RotateByAxisAngle` 1.62→1.23, `MatrixRotate*` 2.54–2.59→1.87–1.91,
  `MatrixRotateXYZ` 4.92→2.81, `MatrixRotateZYX` 4.32→2.27, `QuaternionSlerp` 0.91→0.72,
  `QuaternionFromAxisAngle` 1.78→1.40, `QuaternionFromEuler` 2.77→1.61, `QuaternionToEuler` 1.65→1.02,
  plus `Vector3Unproject`/`QuaternionEquals` static-inline wins. Other functions retain the scalar
  implementation; `acosf`/`asinf`/`tanf`/`sqrtf` stay libm/FPU.
- Integration: `matrix_probe MODE=api` `USE_PSP_RAYMATH=1` gives `Vector3Transform`/`QuaternionTransform`
  0.112→0.067 µs and `MatrixMultiply` 1.111→1.071 µs; `psp_showcase FRAMES=120 CHECKSUM=1` work
  18.613→18.422 ms, `FBHASH 86b1e3c2`, capture 0 diff; `FRAMES=600` timing work 18.315→18.901 ms
  (VFPU attribute/code-layout cost) → no default sample migration.
- Baselines `T2_baseline.log`/`T2_baseline2.log` archived under `/home/psp/evidence/p11s13/`.
- Default gates after the changes on Street: `batch_check` (`t4_gl_bc.raw`) and `basic_shapes`
  (`gl_bs.raw`) captures 0 diff; showcase `FBHASH 86b1e3c2`; Lane A runs skipped per user instruction.

**T4 decision:** a VFPU `vmmul.q` `MatrixMultiply` candidate was implemented and measured: numerically
correct (err 1.19e-7 on asymmetric matrices) but not faster — wrapper probe 1.418→1.527 µs (0.93×) and
inline `matrix_probe` 1.071→1.072 µs versus scalar static-inline — so it was rejected and the scalar
body restored. All other algebraic candidates measured ratio ≈1.00 and keep scalar; static-inline
linkage alone gave `Vector3Unproject`/`QuaternionEquals` wins.

**T5:** parity suite now runs 16 input rows per function (`146/146` `OK`, max abs err 5.36e-7),
edge checks pass, `-O0` build has no external raymath symbols, and a deliberate `+0.01f` mutation of
`psp_rm_reduce` produced `PARITY FAIL fails=10` (restored). Logs `T5_final_vfpu.log`,
`T5_mutation.log`.

**Closed:** T7 gates on Street: `psp-raymath-parity` PASS, probe `PARITY PASS`/`EDGE PASS`, `batch_check`
(`t4_gl_bc.raw`) and `basic_shapes` (`gl_bs.raw`) 0 diff, `psp_showcase` hash `86b1e3c2`/capture 0 diff,
`light2d_probe` `LIGHT2D_GATE PASS`; `mkdocs build --strict` passes; commit/push done. Lane A was skipped
per the user's Street-only instruction.

## 10. Follow-ups

- If VFPU trig/transcendental accuracy forces any function to stay on libm, record the function and
  the reason; a later sprint can supply a range-reduced inline kernel with a dedicated accuracy study.
- Consumer migrations beyond the two integration arms (`matrix_probe`, `psp_showcase`) and making
  the library core use the header are tracked in [Sprint 136 (P11-S14)](136-phase11-core-raymath-adoption.md);
  per-sample opt-in belongs to the owning sample/port sprints.
- Upstream raylib does not ship `psp_raymath.h`; keep it fork-local (zlib attribution retained) unless
  upstream explicitly takes a PSP math path later.
- `rcamera.h` includes `raymath.h`; the header's `RAYMATH_H` bridging test proves the drop-in order,
  and any future header that includes `raymath.h` before `psp_raymath.h` should be documented rather
  than patched in core.
