# Benchmarking the port

> Comparing **pspgu against pspGL** (as opposed to two builds of one backend) has its own procedure and traps:
> see [backend AB: pspgu vs pspGL](backend-ab-pspgu-vs-pspgl.md).

Two demos exist to measure the renderer as a whole, one per pipeline, and one script runs both and records the
numbers so a change can be judged against the build before it.

## The pair

| Demo | Path | What it loads |
|---|---|---|
| `psp_showcase` (3D) | `psp-tests/samples/psp/psp_showcase` | 400 lit cubes in two merged colour runs over a fogged ground: the per-call path, merging, the clip classifier, fixed-function lighting/fog |
| `psp_2d_showcase` (2D) | `psp-tests/samples/psp/psp_2d_showcase` | ~1,566 additive sprites in 4 texture runs: the batcher, fill rate, texture switching |

Both drive their animation from the **frame index**, not from wall time, so frame N draws exactly the same scene on
every build. That is what makes a before/after comparison a measurement rather than a coincidence.

## Build flags are part of the measurement

Two numbers from different compiler flags are two different engines. For every A/B:

- **Same toolchain, same `PSP_OPT` on both sides.** The library build prints `BUILD ... opt=-O<n>`; record that
  line (with the driver `b<n>` and `merge=`) in the result row, not just the label.
- **The comparison engine's flags set ours, not the other way round.** The M3D `20_BENCH_3D` Makefile is `-O2`
  and its shipped `BENCH_3D.prx`/`libM3D.a` are prebuilt (the library's flags are not recorded in that tree), so
  build our side at `-O2` when the row is "ours vs M3D".
- **`-O2` is not a universal winner.** Measured 2026-12-14 (Street, lane B, driver b54, 250 frames, `VSYNC=0`,
  400 cubes; library `opt=` is the only difference between columns):

| arm | `-O2` | `-O3` |
|---|---|---|
| native, merged | **19.762 ms** | 22.317 ms |
| GL, merged | 24.101 ms | **19.826 ms** |
| native, per-object | **27.879 ms** | 37.675 ms |
| GL, per-object | **25.772 ms** | 31.038 ms |

  The flag flips by arm and by backend: `-O3` is 21 % better for merged GL and 11 % worse for merged native.
  On the current default native fast-batch build (driver b57 + `PSPGU_VFPU=1`, 250 frames, `VSYNC=0`), measured
  2026-12-14: `-O3` **6.071 / 9.142 ms** work vs `-O2` 6.872 / 13.152 ms at 400 / 700 cubes — `-O3` wins.
  The library default stays `PSP_OPT=-O3` (`src/Makefile`), and a per-backend default is a build decision that
  must be made on a same-lane A/B, not assumed from one row.
- **Switching the flag relinks everything.** The driver is static inside the PRX, so a flag change means rebuild
  the library, relink the demo, and re-run the checksum gate.


## Running it

```sh
PSP_DEVICE_APPROVED=1 ./tools/psp-bench.sh --label before
# ... make a change, rebuild the library, install it ...
PSP_DEVICE_APPROVED=1 ./tools/psp-bench.sh --label after --baseline psp-tests/bench/results/before.json
```

The script:

1. selects the driver (`--driver pspgu|pspgl`) and restores pspGL at the end unless `--keep-driver`;
2. optionally rebuilds `libraylib.a` with `--rebuild --batch 0|1 --merge 0|1` (without `--rebuild` it uses the
   installed library and records its hash);
3. builds each demo with `FRAMES=` set, copies the PRX to the host filesystem, resets the PSP between runs and
   runs each point **twice**;
4. writes `psp-tests/bench/results/<label>.json` with frames, average frame time, fps, work (frame time minus the
   swap wait), `glDrawArrays`/`glDrawElements` draws, texture binds, submitted vertices and merged runs;
5. prints a table, and with `--baseline` a delta table for average frame time, fps and work.

Repeatability on the current build: two consecutive runs of the same label differ by **0.001–0.005 ms**, so a
change of more than ~0.05 ms in work is real.

**Two consoles on one PC — use two lanes.** A lane is the tuple that must not be shared: the console's port, the
`host0:` root its bridge serves, and the `$PSPDEV` the session installs into. Sharing the first two means two clients
drive one console; sharing the toolchain means one session silently links the other's `libraylib.a`/`libGL.a`.
`tools/psp-lane.sh` pins all three, refuses while a client is attached to that lane's port, and takes an `flock`
around install-and-run:

```sh
./tools/psp-lane.sh --lane a check          # PSP-1000, port 11000, /home/psp/pspdev
eval "$(./tools/psp-lane.sh --lane a env)"
./tools/psp-lane.sh --lane a run foo.prx 20
```

Long work takes the lane explicitly, so two agents cannot interleave: `status` shows who holds it, `lock --purpose
"..."` takes it (owner from `PSP_LANE_OWNER`), `run`/`install` refuse while another owner holds it, `unlock` releases.
A dead holder frees the lane without a timeout.

Measured cost of getting this wrong, on the same binary: work at COUNT=270 read 15.29 ms in one batch and 15.81 in
another while a sibling session shared the console, and the ceilings read 250/570 against 270/610 — a session-level
drift larger than any change the pair was built to detect.

Without the script, each console still has its own `usbhostfs_pc` on its own base port, and `HOSTFS` must be that
instance's root. `pspsh` defaults to port 10000, so name the console explicitly:

```sh
PSP_DEVICE_APPROVED=1 HOSTFS=/path/to/that/instance/root \
  ./tools/psp-bench.sh --port 11000 --keep-driver --label p10s26-close
```

The pre-flight check matches the requested `-b` port, so a missing instance fails loudly instead of benching the
other console. Note that `lib_hash` in the JSON is the hash of the installed archive: `psp-ar` stores member
timestamps, so two builds of identical sources get different hashes. Compare builds by `git` plus `driver_hash`;
`lib_hash` tells apart reinstalls of one session.

## Reading the numbers

- **work** (from the demo's own SPLIT line) is the metric, not the median frame time: the frame is quantised to
  the 16.683 ms vsync period, so a 40 % CPU change can leave the median untouched.
- **draws** are calls at the raylib↔driver boundary. For the 3D demo the merged runs go through
  `pspguDrawMergedArrays`, which is below that boundary, so they appear in **runs** (from `MERGEPROBE`) instead.
- **binds** are `glBindTexture` calls with a non-zero id; a run per texture is what the batcher is built to produce.
- **verts** are vertices that passed through `glDrawArrays`; the 3D demo's meshes go through `glDrawElements`, so
  its number covers only the HUD.

## Captures

The demos print `DONE` and sleep when built with `FRAMES>0`, which is when `scrshot` is safe. The raw format is a
54-byte header followed by 480×272 pixels in **B,G,R** order, **bottom-up**, 5-6-5 quantised. The header length is
derived as `len − 480×272×3`, so another capture size fails loudly instead of being shifted.

`tools/scrshot2png.py <raw> <out.png> [--probe X,Y]` converts and probes it. The tool's header comment and the
sprint 080 T3 note are the single source of truth for the layout; do not read the body as top-down RGB.

## The checksum gate

Capture-at-DONE cannot see scrambled geometry, so `psp_showcase CHECKSUM=1` switches the animation to the frame index
and prints `PSP_FramebufferHash()` at frames 60/120/240; `PSP_FramebufferHash` waits for the list that drew the
buffer, then FNV-1a hashes the visible 480×272. Current baseline:

```
frame 60   86b1e3c2
frame 120  c4b13eb4
frame 240  670d502c
```

Rules that were learned by getting them wrong (092 T4, 096 §9.5):

- **The gate build must not draw a measured number.** The HUD used to print `"%d fps", GetFPS()`; a no-op library
  change moved the digit, which moved 12 glyph pixels and therefore all three hashes. The checksum arm draws
  `"checksum build"` instead. If you add anything to a hashed frame, ask whether it can change without the geometry
  changing.
- **Prove invariance before quoting it.** Build the scene twice with the change absent/present: equal hashes is the
  property that makes the gate usable across builds.
- **The hash is all-or-nothing.** One pixel changes everything it says, so it answers "identical or not", never "how
  much". When it moves, capture both arms at a fixed frame:

```sh
# build with CHECKSUM=1 FRAMES=241, run it, then
pspsh -p 11000 -e "scrshot host0:/arm.raw"
python3 -   # count differing pixels between the two arms, print their x,y
```

## When the pair cannot decide

The 3D demo's frame time sits near a vblank step. The same sources have read **33.44**, **41.24** and **50.00 ms**
across sessions, because the frame lands on 2, 2.5 or 3 periods — and the `work` value only differs by ~1 ms between
those states. A single-session A/B that puts one arm below the step and the other above it will "win" by 8 ms that
no code change explains.

- Interleave the arms inside one session, and report the swap wait for each run. A swap near 2.7 ms means one
  period of wait, 16.3 ms means the frame missed and paid a whole extra one.
- For any change whose expected gain is under one period, decide with a **step-free** metric: the free-running
  frame (`--vsync 0`) for attribution, or the last cube count that holds 30 fps for capacity.
- `work = avg − swap` is a difference of two quantised values; on a step it is not a measurement.
- **Do not compare timing across separately linked binaries for small deltas.** On the PSP a few hundred
  bytes of code shift moves every linked library symbol and changes I-cache/branch alignment: P7-S12 T4 saw
  the same source measure 184 µs in one probe binary and 205 µs in another (11 % drift) while repeating within
  each binary to ±0.5 µs. Measure both arms inside the **same binary** (interleaved or sequential arms with
  identical code) and keep the CPU-block timer around the region of interest; `frame_ms` after a screen
  capture in the first arm is also biased, so compare the timed block, not `GetFrameTime` across arms.


## Ceilings

The pair answers "did it get faster"; the ceiling answers "how much room is there", and it is the only metric that
survives a step. Use `psp-tests/matrix_probe MODE=scene PROBE=0`, the tool 078 and 096 §9.8 used:

```sh
cd psp-tests/matrix_probe
make MODE=scene PROBE=0 COUNT=250 FRAMES=200    # PROBE=0 keeps the instrument out of the build
```

`COUNT` cubes in a 10-wide grid, `STAT` giving min/median/p95/worst and `SPLIT` the work. A point **holds** when the
median is at the period *and* p95 shows no drops; the ceiling is the last passing count with the next integer failing,
both stable across two runs. Current shipped baseline (2026-12-14, **default native** build, driver b57 +
`PSPGU_VFPU=1`, `-O3` merge=1, `psp_showcase FRAMES=1000 VSYNC=1 PSP_INSTANCED=1 COLS=20 ROWS=N`, including
the showcase frustum culling): **~1500 cubes at a clean 60 fps** (20x75; 1000-frame avg 16.697 ms, work
12.398 ms, swap 4.299 ms). 1400/1420/1440/1460/1500 hold clean; 1480/1520 read 16.714–16.715 (borderline,
layout variance); 1540 reads 16.780 and 1560 drops. Without the showcase frustum culling the clean ceiling
was **1040** (20x52; avg 16.697, work 12.544; 1060 GE-bound), and before the app transform-loop optimization
it was 880. The one-time startup PAD-log frame over PSPLink adds ~0.013 ms to a 1000-frame average (clean
locked average 16.696–16.698 ms). The opt-in async queue arm (`PSPGU_QUEUE=1`, §6k) cuts work at 1500 to
9.622 ms and extends the borderline edge from 1520 to ~1560 (1540/1560 avg 16.714, 1600 16.781); the clean
ceiling stays 1500 because the scene is GE/display-bound, and the arm stays opt-in because the merged
non-instanced path is 18 % slower under it. The earlier merged baseline (2026-11-28, after 098) was **290
at 60 fps, 700 at 30 fps** — the copying build before it read 270 / 610.

The **pair** was re-taken the same day on samples built at `-O2`: **33.44 ms (3D, 29.9 fps)** and **29.41 ms (2D,
34.0 fps)**. 2D baselines after the §6l fast-path work: `psp_2d_bunnymark` 7,000 sprites (DrawTexturePro loop,
VSYNC=1, 1000f) **avg 16.749 ms / ~59.7 fps**, uncapped work 13.304 ms; `psp_2d_showcase` 8888 avg 19.622 ms /
51.0 fps, with opt-in `TEXFMT=4444` **avg 16.949 ms / 59.0 fps**. The pinned bulk path (`MODE=6 QB_ARM=1`)
runs 7,000 sprites at 7.112 ms CPU / avg 16.780 ms at VSYNC=1. Numbers recorded before that change (50.08 / 33.58) came from app code compiled at `-O0` and are not
comparable.

**P10-S53 close (2026-12-14, driver b59):** `PSPGU_QUEUE=1` is now the driver default; merged 400-cube
work is at parity with direct (23.594 vs 23.665 ms in one session), 1500 instanced avg 16.697 / work
9.709 ms (1540 avg 16.714). 2D bulk `psp_2d_bunnymark MODE=6 QB_ARM=1` (per-bunny tints) reads
7.801 ms work / `PIN2D draws=200 mismatches=0 fallbacks=0`; MODE=1 work 13.702 ms. The exact RGBA
CLUT8 showcase arm (`CLUT=1` with `gen_assets.py` + `psp-texcook.py`) reads avg 16.730 ms / 59.8 fps
vs 8888 20.176 ms / 49.6 fps, pixel-identical outside the HUD text; runtime default stays 8888.
`rlSetBlendMode` now supports ALPHA/ADDITIVE/ADD_COLORS/ALPHA_PREMULTIPLY (`blend_gate PASS`).

**P10-S54 close (2026-12-15, driver b59):** bulk 2D pinned capacity is **12,288 sprites** (`RLPSP2D_MAX_SPRITES` override; 16,384 opt-in; +384 KiB / +768 KiB BSS, both fit 32 MB). MODE=6 `rlpspDrawTextureQuadsEx` holds 10,000 sprites at 60 fps (avg 17.012, p95 16.745, work 13.410 ms; old 8,192 fallback was 25.089 at 10,000) with 9k–12k parity 0 diff and `PIN2D 200/0/0`. Per-sprite `DrawTexturePro` MODE=1 vs the direct `rlpspDrawQuad` seam MODE=5 at 7,000: work **13.676 vs 11.114 ms**, residual 2.562 ms (API/ABI body; Studio hotpaths: DrawTexturePro 40.1%, main 31.1%, driver memcpy 25.1% in MODE=1). **Threshold: above 8,000 sprites use `rlpspDrawTextureQuadsEx`.** The exact circumsphere radius (`sqrt(3)/2*s`) is the showcase default (hashes unchanged; work −0.01…−0.02 ms over 1400–1600). The exact CLUT8 showcase checker arm (`CLUT_TEX=1`, `gen_checker.py`) is pixel- and hash-identical; 1500 work **7.989 ms** vs 8888 11.211, and 1800 cubes hold clean at avg 16.696 — keep CLUT cooking as the offline-asset recommendation, runtime default 8888. VFPU app trig was dropped from defaults (hashes moved) and is available opt-in as `TRIG_VFPU=1` on `psp_showcase`, `psp_2d_showcase` and the launcher benchmark forks; it calls the library `PSP_SinCos()` helper, whose VFPU-vs-scalar implementation is controlled at library build time by `PSP_VFPU_SINCOS` (default 1; 0 = scalar libm). Follow-up measurements (Lane B, driver b59): 3D 8888+TRIG work at 1500 **11.213→5.619 ms**, 60 fps edge ~1500→~1700 (1700 59.4 fps/1000f, 1800 58.8); CLUT+TRIG holds **1900** clean (1000f 16.696 ms/59.9 fps/work 5.420), 2000 drops (57.7). 2D showcase: 8888 avg 20.905→19.402 ms (47.8→51.5 fps), work 9.674→3.217; CLUT+TRIG stays 59.9 fps with work 3.767 vs CLUT libm 10.073. Fill-loop and GE command compaction were negative.

**P10-S56 follow-up ceiling sweep (2026-12-15, driver `b60` `01e4d472…`, library `9590269c…`, Lane B PSP Street
333/166 MHz, `FRAMES=1000 VSYNC=1`, 20-wide cube grid):** 3D instanced **1580 cubes holds clean** (20×79;
runs avg 16.713 / 16.714 ms, 59.8 fps, work 9.823 / 9.812 ms); **1600** is borderline/drops (avg
16.815 / 16.864 ms, 59.5 / 59.3 fps, work 10.54 / 10.67 ms); 1700+ fails. 2D `psp_2d_bunnymark`
**MODE=1** ceiling bracket **8650–8675 sprites** (8650 median 16.684, p95 16.961, avg 17.348, work 16.262 ms;
8675 p95 33.041, avg 17.614; 8600 is a probe layout dip: p95 33.344 there while 8610–8650 recover). **MODE=6
`QB_ARM=1`** bulk ceiling bracket **10680–10700 sprites** (10680 median 16.685, p95 16.969, avg 17.465, work
11.420 ms; 10700 p95 32.207, avg 17.547; 11500/12000/12288 run at ~20–22 ms average, so the pinned 12,288
capacity is not the limiter). Older 2026-12-14 sweep read ~1500 cubes, ~8,150 MODE=1 and ~9,500 MODE=6.

- One cube at 30 fps is ~57 µs of work, so a change worth less than that cannot be seen here — measure the pair or
  free-running time instead.
- `PROBE=1` (the default) links the matrix probes and shifts the ceiling; it is for attribution, never for a ceiling.
- Quote the count, never an fps derived from `avg`: at the boundary the demo alternates periods, so `avg` reads a
  value that is not a frame time.

## What is not measured

Audio, memory pressure, texture streaming and the Media Engine. Those have their own harnesses (`psp-tests/audio_*`,
`texture_churn`, `texture_residency`). This pair answers one question: did the renderer get faster without changing
a pixel.

## External reference instruments

PSPBench (GEBENCH and related benches), ElectroBench, Framerater, missyhud and PSP-HUD are external
reference/diagnostic tools, not gates. Their setup, safety boundaries, source/licence facts and the
result record template are in the [external instruments recipe](external-instruments.md). Keep their
FPS/scores out of repo `STAT`/`SPLIT` rows and disable plugins for captures and lane timing.
