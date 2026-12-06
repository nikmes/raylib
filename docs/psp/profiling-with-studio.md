# Profiling a raylib-psp build with PSP Performance Studio

> **Status:** Instrument guide · **Applies to:** phases 10, 11 and 14 ·
> **Host tool:** `/home/psp/psp-performance-studio`
>
> The profiler is an **external consumer** of a raylib-psp build: it links the
> SDK instrumentation, samples the CPU, records GE lists and analyses traces. It
> does not require a raylib core change, and a sprint that cannot use it still
> has its own gates.

## The two-build rule

Every sprint measures two builds, and never mixes their numbers:

| Build | Use | Cost |
|---|---|---|
| plain | **timing** — work time, frame time, p50/p95 | the baseline |
| `INSTRUMENT=1` (+ `GE_CAPTURE=1`) | **structure** — draws, vertices, texture images, GE lists | +7–15 % on draw-heavy frames; +0.4 % on 1-draw frames |

Measured on a PSP Street, 2026-12-06: gu-scene 34 → 39 µs (+14.7 %), B01
464 → 466 µs (+0.43 %), B10 109 → 117 µs (+7.3–8.3 %). The cost scales with
draw calls, so an instrumented arm is never used to decide a timing claim.

## Instruments

| Question | Instrument | Where the number lands |
|---|---|---|
| Work vs swap per frame | inline `pspstudio_instr_frame` split | the app's own log |
| Draws / vertices / texture images | `libpspstudio_instr.a` counters | `count_source=gu_submission` |
| GE list contents per frame | `geCap` (`sceGuStart`/`Finish` wrap) | `lists.bin`, `trace-analyzer timeline` / `gelists` |
| Where the CPU spends time | `sampler.prx` at 1 kHz | `trace-analyzer hotpaths --symbols App=app.elf` |
| Frame distribution | app iteration log → `capture --frame-times` | `trace-analyzer frames` (p50, p95) |
| Heap, VRAM and allocations | driver log + `memmap`/`allocprobe` reports | `trace-analyzer memory` |
| Audio underruns | the app's underrun log | events; not yet imported into a trace |

Build and run:

```bash
# structure arm: link the Studio instrumentation package into the app build.
# pspstudio_instr.mk (in the Studio repo) adds the include path,
# libpspstudio_instr.a and the three --wrap flags. Keep a plain build for
# timing; the geCap list capture is the same package's GE_CAPTURE option.

# frame distribution and GE lists, from the app's own iteration log
psp-studio-cli capture --frame-times frames.txt --ge-lists lists.bin --output run.psptrace
trace-analyzer frames run.psptrace
trace-analyzer timeline run.psptrace
trace-analyzer gelists lists.bin

# CPU attribution: one lane, one session, the sampler starts after the app
PSP_LANE_OWNER=raylib /home/psp/psp-performance-studio/scripts/sampler-run.sh \
    --lane a --rate 1000 --seconds 5 --out /tmp/samples.bin
psp-studio-cli capture --samples /tmp/samples.bin --output cpu.psptrace
trace-analyzer hotpaths cpu.psptrace --symbols App=app.elf --top 10
```

`sampler-run.sh` uses this repo's `tools/psp-lane.sh`, so the lane lock and the
lane roots are the ones the sprints already use.

## Reading the numbers honestly

- Counters count **GE submissions**, not raylib API calls. B10 reads 1 draw per
  frame because raylib batches 100 triangles into one list; that is the right
  number for GE cost and the wrong number for "how many DrawCube calls".
- A GE list is what was submitted, not what was executed: list reuse means a
  static scene appears once and later frames carry only their setup.
- `hotpaths` needs the app's module table entry (the app's own report). Without
  it the samples are kernel-heavy and say nothing about the app.
- A trace is not a substitute for the sprint's pixel gate: colour bounds,
  captures and checksums stay with the sprint.
- PPSSPP runs answer structure questions only. No timing from the emulator.

## What it cannot see

| Not visible | Consequence |
|---|---|
| vertex bytes fetched by the GE | a stride reduction shows as work time and memory, never as a fetch counter |
| cache hit rates | infer from work time and memory, do not claim a hit rate |
| ME internal time | only the CPU-side handshake wait is measurable |
| driver residency internals | read them from `pspguVramStats` and eviction logs |
| per-API-call cost above `rlgl` | counters are at the GU boundary |

If a sprint's claim needs one of these, the sprint must say so and use the
instrument it has, rather than letting the profiler imply a measurement it did
not make.
