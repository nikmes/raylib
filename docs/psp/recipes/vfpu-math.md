# VFPU trig and opt-in raymath

PSP has a VFPU with table-driven `vsin`/`vcos`/`vrot`; it removes most libm trig
cost but is not bit-identical to libm. Since P11-S15 (Sprint 145) the library's
default core math uses `psp_raymath.h` with a three-term Cody-Waite range
reduction. Since P18-S4 (Sprint 168) the 2D showcase and storm sample Makefiles
default to `TRIG_VFPU=1` (`PSP_SinCos`); `TRIG_VFPU=0` keeps the libm control,
and gate captures stay exact or the HUD-only delta is recorded.

## Two opt-in surfaces

1. **`psp_raymath.h` (replace-include header).** Include `raylib.h` first, then
   `psp_raymath.h` instead of `raymath.h` (or use `USE_PSP_RAYMATH=1` where the
   Makefile exposes it; currently `matrix_probe` and `psp_showcase`). All 146
   `RMAPI` functions stay source-compatible; 17 trig-heavy functions use VFPU,
   the rest stay scalar. `PSP_RAYMATH_VFPU=0` gives the exact scalar copy.
2. **Library `PSP_SinCos(angle, &sin, &cos)`** (`raylib.h`, `platforms/rlpsp_sincos.o`).
   VFPU vs scalar is the library build switch `PSP_VFPU_SINCOS` (default `1`);
   sample Makefiles expose `TRIG_VFPU` (`PSP_TRIG_VFPU`): `psp_2d_showcase` and
   `psp_2d_storm_street` default to `TRIG_VFPU=1` since P18-S4, `TRIG_VFPU=0`
   restores libm; `psp_showcase` (instanced arm) and launcher benchmarks use it
   opt-in. Shapes already call the combined `PSP_SinCos` path since P18-S1.

`PSP_RAYMATH_CORE` (library build switch, default `1` since P11-S15) compiles
`rcore.c`/`rmodels.c`/`platforms/rlpsp_mesh.c` against `psp_raymath.h`; `0` is
the scalar-core control. It is the measured 3D win below.

## Threads and context

- **Call `PSP_RaymathInit()` once per thread** before the first VFPU-enabled
  `psp_raymath` call, or create the thread with `PSP_THREAD_ATTR_VFPU`
  (`PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU)` for main).
  `PSP_RaymathInit()` sets the attribute (`0x800000FF`→`0x800040FF`) and allocates
  nothing.
- **`PSP_SinCos` has the same thread requirement.** Its one-time lazy setup uses
  `rlpsp_vfpu_init()`/`pspvfpu_initcontext()` (528 B once, reserves matrices
  6–7; `InitWindow` calls `PSP_RaymathInit()` on main when `PSP_RAYMATH_CORE=1`).
  A worker calling `PSP_SinCos` or core math must call `PSP_RaymathInit()` (or
  have the VFPU thread attribute) first; the global context does not set another
  thread's attribute.
- Library `update_thread` and audio decoder/feeder threads are created with the
  VFPU attribute. GUM owns matrices 0–3; VFPU helpers stay in 4–7 and the probe
  checks GUM coexistence plus 4-byte-aligned structs.
- Probe contract (`psp_raymath_probe`): `CONTRACT init/fpuvfpu/nan/gum/align`,
  `CONTRACT worker_math` (USER-only worker + `PSP_RaymathInit` + psp_rm +
  `PSP_SinCos`), and `CONTRACT worker_vfpu_attr` all pass.

## Accuracy and range reduction

Both `psp_raymath.h` and `PSP_SinCos` reduce with three Cody-Waite terms
(`6.28125`, `0.0019353071693331003`, `1.0253131677018246e-11`); finite
`|x| > 100000` falls back to libm, and NaN/Inf returns NaN without an FPU compare.
The PSPSDK `vfpu_atan2f` divides internally and faults on zero denominators, so
zero/non-finite operands use libm. Measured on Lane B (`psp_raymath_probe`,
20 001-sample scratch range probe):

| input range | `psp_rm` sin/cos max abs | `PSP_SinCos` sin/cos max abs |
|---|---:|---:|
| ±2π | 4.77e-7 / 4.77e-7 | 4.77e-7 / 4.77e-7 |
| ±100π | 4.77e-7 / 4.77e-7 | 4.77e-7 / 4.77e-7 |
| ±1000π | 4.77e-7 / 5.36e-7 | 4.77e-7 / 5.36e-7 |
| ±1e5 | 1.26e-6 / 1.14e-6 | 1.26e-6 / 1.14e-6 |
| ±1e6 | 1.07e-6 / 1.01e-6 | 1.07e-6 / 1.01e-6 |
| ±1e7 | 9.54e-7 / 1.13e-6 | 9.54e-7 / 1.13e-6 |
| `atan2f` grid (81 pts) | 4.77e-7 | — |

The scalar `PSP_RAYMATH_VFPU=0` arm is within 5.96e-8 of double reference over
these ranges (libm `sinf`/`cosf`). Multiples of π/2, ±0 sign and NaN/Inf are
covered by `TRIG_EDGE`/`TRIG_ATAN2`; a broken constant mutation makes the probe
report `PARITY FAIL fails=7`.

## Measured arms (Lane B, current default library)

- **Core math (`PSP_RAYMATH_CORE`, 3D showcase `FRAMES=120 VSYNC=1 CHECKSUM=1`):**
  `=0` control work **14.52 ms** (avg 16.93, 59.1 fps, FBHASH `c548ce27`, capture
  `ece770ac…`); `=1` **9.33–9.35 ms** (avg 16.79, 59.6 fps, same FBHASH/capture,
  0 px diff). `matrix_probe MODE=api` camera ops stay flat/slightly slower
  (`GetCameraMatrix2D` 1.402→1.539 µs, `GetWorldToScreen2D` 1.667→1.803); the
  showcase gain is the inlined core/mesh math. Default adopted `=1`; `=0` is the
  control.
- **2D showcase `TRIG_VFPU=0/1` (`FRAMES=300 VSYNC=1`):** P18-S4 baseline
  **6.261→4.909 ms**; final default (`TRIG_VFPU=1`) **4.896 ms** (avg 19.616,
  51.0 fps, gudraws 2100, binds 904), scene diff **0 px** against either arm;
  only the `%d fps` HUD digits can differ between runs. `TRIG_VFPU=0` remains the
  libm control (`6.261 ms`). P11-S15 measured 6.478→5.085 ms on the older
  library.
- **3D showcase instanced `PSP_INSTANCED=1 TRIG_VFPU=0/1` (`FRAMES=120 CHECKSUM=1`):**
  work **3.444→2.905 ms**, FBHASH frame60 `c548ce27` both, frame-119 capture 0 px.
  Default merged 3D showcase does not reference `PSP_TRIG_VFPU`; use
  `PSP_INSTANCED=1` for the trig arm.
- **Storm `FRAMES=120 VSYNC=1`:** P18-S4 baseline TRIG=0/1 **7.456/7.279 ms**;
  final default (`TRIG_VFPU=1`) **7.256 ms** (54.6 fps, ME audio `backend=2`),
  capture `4c091358…` exact (= p7s14 baseline). `TRIG_VFPU=0` is the libm
  control. P11-S15 storm measured 9.132 vs 9.156 ms (neutral) on the older
  library.
- **Opt-in speed cost of reduction:** `Vector2Rotate` 2.104 vs 2.108 µs and
  `MatrixRotateZYX` 3.567 vs 3.570 µs control before/after (within noise) while
  large-angle/edge accuracy and scene parity improve; `PSP_SinCos` is still much
  faster than libm.

## Recipe

```c
#include "raylib.h"
#include "psp_raymath.h"       // instead of raymath.h

int main(void)
{
    PSP_RaymathInit();         // once per thread (or THREAD_ATTR_VFPU at create)
    InitWindow(480, 272, "app");
    // ... use Vector2Rotate/MatrixRotateY/... normally ...
}
```

Sample Makefile switches: `TRIG_VFPU` defaults to `1` in 2D showcase and storm
(`TRIG_VFPU=0` control), opt-in in launcher and 3D showcase `PSP_INSTANCED=1`;
`USE_PSP_RAYMATH=1` (`psp_showcase`, `matrix_probe`).
Use `PSP_RAYMATH_CORE=0` for the scalar-core control, `PSP_RAYMATH_VFPU=0` for
scalar `psp_raymath.h`, `PSP_VFPU_SINCOS=0` for scalar `PSP_SinCos`.
Keep default gates byte-identical; for any opt-in arm record build flags,
hashes and pixel-diff counts/tolerances (scene parity vs HUD FPS text).

## Verify

```sh
python3 tools/psp-raymath-parity.py --check src/raymath.h src/psp_raymath.h
make -C psp-tests/psp_raymath_probe clean && make -C psp-tests/psp_raymath_probe NATIVE=1 PSP_RAYMATH_VFPU=1
# Lane B: run psp_raymath_probe.prx with SLIP 75 (146-function timing + TRIG_RANGE/EDGE/ATAN2)
make -C psp-tests/matrix_probe clean && make -C psp-tests/matrix_probe NATIVE=1 MODE=api USE_PSP_RAYMATH=0
make -C psp-tests/samples/psp/psp_2d_showcase clean && make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1 TRIG_VFPU=1
make -C psp-tests/samples/psp/psp_showcase clean && make -C psp-tests/samples/psp/psp_showcase NATIVE=1 FRAMES=120 VSYNC=1 CHECKSUM=1 PSP_INSTANCED=1 TRIG_VFPU=1
```

See [Sprint 145](../sprints/145-phase11-vfpu-trig-and-math.md) and
`/home/psp/evidence/p11s15/` for the full table. Default library remains
`PSP_RAYMATH_CORE=1`, `PSP_VFPU_SINCOS=1`, sample `TRIG_VFPU=1` in 2D showcase
and storm (`=0` libm control elsewhere), `USE_PSP_RAYMATH=0`; `PSP_RAYMATH_CORE=0`
and scalar switches stay as fallbacks.
