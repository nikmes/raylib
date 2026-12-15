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
| Where the CPU spends time | `sampler.prx` at 1 kHz + app self-report (`tools/psp-profile.sh`) | `trace-analyzer hotpaths --symbols App=app.elf` |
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

# CPU attribution: one lane, one session, the app first and the sampler after it
PSP_LANE_OWNER=studio-1 tools/psp-profile.sh --lane b \
    --prx psp_2d_showcase.prx --elf psp_2d_showcase.elf --module psp_2d_showcase \
    --seconds 5 --rate 1000 --warmup 2 --out /tmp/profile-run --label baseline
```

`sampler-run.sh` (Studio) resets the console and starts only the sampler; it has no
app self-report, so use `tools/psp-profile.sh` for raylib-psp workloads. The script
uses this repo's `tools/psp-lane.sh`, so the lane lock and lane roots are the same
ones the sprints already use.

## Turnkey app-first workflow: `tools/psp-profile.sh`

The app must be a `PSP_PROFILE_SELF=1` build: it includes
`psp-tests/profile/psp_selfreport.h` and calls `PSP_PROFILE_SELF_REPORT("module")`
after `InitWindow`. That writes `host0:/sampler/app.txt` (`name=`, `base=`, `size=`),
which lets the sampler append the module to its table and lets `hotpaths` resolve
user samples to the ELF. Default builds compile the call out.

```bash
# build: plain timing copy and a sampled copy with the same flags
make FRAMES=600 VSYNC=1                 # plain: timing only
make FRAMES=600 VSYNC=1 PSP_PROFILE_SELF=1   # sampled: attribution only
# profile one run
tools/psp-profile.sh --lane b --prx app.prx --elf app.elf --module psp_2d_showcase \
    --seconds 5 --rate 1000 --warmup 2 --out /tmp/p10s55/run1 [--label "baseline"]
```

Parameters: `--lane a|b`; `--prx`; `--elf`; `--module`; `--seconds` (default 5);
`--rate` Hz (default 1000); `--warmup` s (default 2); `--out` directory; optional
`--label`.

The script validates the Studio binaries and inputs before touching the console,
refuses a foreign lane lock or an attached `pspsh`, takes the lane lock with a trap
and unlocks on every exit path; clears stale `sampler/` files (`app.txt`,
`samples.bin`, `done.txt`), copies `sampler.prx` and the app to `app.prx`, writes
`sampler/request.txt`, resets and sleeps 7 s, launches the app, waits the warm-up,
launches the sampler in the same pspsh session, polls for `done.txt`/`samples.bin`
with a timeout, imports with `psp-studio-cli capture --samples`, runs
`trace-analyzer hotpaths --symbols <module>=<elf> --top 20`, and writes
`meta.txt`, `summary.txt`, `hotpaths.txt`, `samples.bin`, `cpu.psptrace`, `app.txt`
and logs. The analyzer prints an `unknown` line only when unknown > 0; the script
records `unknown=0` when absent and fails loudly if the app ends before the
sampling window or if no user samples attribute.

The Studio sampler now batches hostfs drain writes (256 samples per write) and
enforces the requested duration inside the drain loop; the earlier single-record
writes could fill the ring under load and extend the 5 s window. Keep the sampler
hash in recorded runs (`151fc204…` → `17b039d8…`, 2026-12-15).

## Survey baseline (Sprint 130, 2026-12-15)

Lane B PSP Street (333/166 MHz, driver `b59`, library `-O3`, `libraylib.a`
`a0381b93…`): 12 workload rows, two 1 kHz/5 s runs each, 0 dropped and 0–5 unknown
samples per run (worst user attribution 98.47 %). Top non-rendering findings:
libm trig/soft-float **70.2 %** of `psp_2d_showcase` user samples (`TRIG_VFPU=1`
plain work 9.668 → 3.223 ms) and **38.2 %** of instanced showcase; text/font glyph
path + single-font glyph-cache thrash (39.1 % of `load_path` user samples; font
atlas 51.8 ms of 108.8 ms load); `stb_vorbis` music decode **78.0 %** of
`audio_smoke MODE=music` user samples (~0.64 s CPU per 4.8 s); texture PNG
decode/upload 77.8 % of `texture_stress` user samples. Full tables, candidate
ranking and deep-dives are in [Sprint 130 §8](sprints/130-phase10-whole-library-hotpaths.md#8-result). Follow-up implementation sprint: [Sprint 131 (P10-S56)](sprints/131-phase10-profiling-followups.md).

## Sprint 131 outcomes (2026-12-15)

[Sprint 131 (P10-S56)](sprints/131-phase10-profiling-followups.md#8-result) turned the survey
into exact, pixel-gated library/driver improvements:

| change | measured result |
|---|---|
| 4-entry per-font text glyph cache | `load_path` `textGlyphCacheEnsure` 40.2 % → 0 of user samples; user 199 → 74 samples |
| glyph-index cache + hoisted validation + direct batch glyph quads | `text_stress` VSYNC=0 2.459 → 1.277 ms/frame (−48.1 %); user 729 → 338 samples |
| font-atlas packing/conversion/upload + direct-shadow swizzle + 2-bpp path | `load_path` `font_atlas` 52.026 → 39.632 ms; `main_stall` 109.112 → 88.567 ms |
| exact LZ77 copy + `uploadShadowToVram` direct swizzle + contiguous update copy | `texture_stress` 4.021 → 3.333 ms/frame (−17.1 %); `load_path` decode+upload 16.573 → 13.910 ms |

Driver is `b60` (`01e4d472…`), library `9590269c…`. `TRIG_VFPU` stays opt-in with recorded parity
evidence (2D work 6.368 → 3.166 ms; 3D instanced 1500 8.694 → 4.833 ms; 2D frame-60 42 px diff,
32 outside HUD; 3D inst 400 hashes move 2/3) and the library trig default remains libm. All
default gate captures and showcase hashes are unchanged. The Studio sampler drain fix is
committed in the Studio repo (`6fa25ce`).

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
