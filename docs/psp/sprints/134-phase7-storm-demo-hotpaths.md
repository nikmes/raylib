# Sprint 134 (P7-S8) — Storm-street demo hotpaths: library rectangle path vs demo workload

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-on after P7-S7 / Sprint 133) |
| Sprint | P7-S8 |
| Branch / base commit | `master` @ `5775090a8` + uncommitted storm demo / PSP cull fix / bench instrumentation working tree; driver pspgu **b63**; library `libraylib.a` sha256 `70a04721404af1dc…` (Street) / `1f47112df70640da…` (Lane A) after the 2026-12-17 `PSP_VFPU_HELPERS=1` default switch (`opt=-O3 batch=1 merge=1 cull=1 sincos=1`) |
| Started / closed | 2026-12-17 (written; reviewed and updated for VFPU helpers) / — |
| Build number(s) | driver `b63` (`0fc304b3…`); library `70a04721404af1dc…` (Street) / `1f47112df70640da…` (Lane A) |
| Tasks | 0/7 done |

## 0. Handover

**Situation.** The storm-street demo (`psp-tests/samples/psp/psp_2d_storm_street`) was benchmarked and
profiled on PSP Street (Lane B) on 2026-12-17. Its frame work is ~15.1–15.4 ms against the 16.683 ms
60 Hz period and its CPU profile is dominated by the **raylib-psp rectangle/cull path (~53 %)**; the
next items are `memcpy` (15.2 %) and demo-side trig (~5.7 %) / audio (~5 %). The facts and raw
artifacts are recorded in Studio's `docs/measurements/2026-12-17-storm-demo-benchmark.md`
(`/home/psp/psp-performance-studio/docs/measurements/2026-12-17-storm-demo-benchmark.md`)
and `/home/psp/evidence/storm-bench-20261217/`. This sprint separates the work into the **library
(raylib-psp) changes** that must hold pixel parity and the **demo changes** that may alter visuals or
are demo-only workload trims.

**Baseline (PSP Street, Lane B, 600 fixed frames, two runs per arm; taken with library
`5f472a483147833b…` before the `PSP_VFPU_HELPERS=1` default switch — T0 must re-measure the current
library `70a04721404af1dc…` and record whether the default helper switch moved work):**

| Arm | avg | fps | work | swap | GE draws/frame |
|---|---|---|---|---|---|
| `VSYNC=1` | 20.460 / 20.488 ms | 48.9 / 48.8 | 15.134 / 15.135 ms | 5.325 / 5.353 ms | 17.0 (`gudraws=10204`) |
| `VSYNC=0` | 15.453 / 15.436 ms | 64.7 / 64.8 | 15.371 / 15.356 ms | 0.081 / 0.080 ms | 17.0 |

**Profile (Studio sampler, 1000 Hz, 5 s after 2 s warmup; 4933 samples, 3726 user, 1207 kernel,
100 % user-attributed):**

| Share | Samples | Symbol | Owner |
|---|---|---|---|
| 39.3 % | 1466 | `DrawRectanglePro` | **raylib-psp** (`src/rshapes.c`, cull + quad path) |
| 15.2 % | 567 | `memcpy` | **TBD** — likely raylib-psp/pspgu vertex copies; isolate in T2 |
| 8.6 % + 1.2 % | 320 + 45 | `rlpspNativeGetMatrixModelview` + `rlGetMatrixModelview` | **raylib-psp** (`src/platforms/rl_native_math.c`, `rl_native.c`, `rlgl.h`) — per-rect transform fetch added by the cull fix |
| 3.7 % + 0.7 % | 139 + 25 | `DrawRectangle` + `DrawRectangleRec` | **raylib-psp** (`src/rshapes.c`) |
| 3.4 % | 126 | `main` | demo (`psp_2d_storm_street`) |
| 3.2 % + 0.8 % + 1.0 % | 121 + 30 + 39 | `fillAudioBuffer` + `UpdateAudioStreamInLockedState` + `lrintf` | demo generator + raylib meaudio adapter (audio owner boundary) |
| 2.5 % | 95 | `drawTree` | demo |
| 2.4 % + 1.3 % + 1.2 % + 0.8 % | 89 + 50 + 45 + 30 | `__ieee754_rem_pio2f` + `__kernel_cosf` + `__kernel_sinf` + `sinf` | demo math + libm |
| 2.3 % + 1.5 % | 84 + 56 | `drawSkylineTile` + `drawCloudsTile` | demo |
| 1.6 % | 59 | `drawLightConeLocal` | demo |
| 0.5 % | 19 | `gumMultMatrix` | raylib-psp / pspgu |

**Available VFPU math (2026-12-17).** After the `PSP_VFPU_HELPERS=1` default switch, every PSP
consumer links `-lraylib -lpspmath … -lpspvfpu` and the library exposes:

- **Public, installed:** `PSP_SinCos(angle, *s, *c)` in `raylib.h` — VFPU `vrot.p` sincos
  (`PSP_VFPU_SINCOS=1`, default); lazily initialises the calling thread's VFPU context on first call,
  reserves VFPU matrices 6–7 (GUM keeps 0–3). Do not force `THREAD_ATTR_VFPU` at boot (Sprint 056
  measured the lazy path as the right default; forcing the attribute costs ~1 ms/frame on a
  non-rotating workload).
- **Internal helper layer** (`src/rlpsp_math.h`, now active at `PSP_VFPU_HELPERS=1`, header not
  installed): `rlpsp_sinf/cosf/sincosf`, `rlpsp_atan2f`, `rlpsp_powf`, `rlpsp_expf`, `rlpsp_logf`
  backed by `vfpu_*` from `libpspmath`; scalar wrappers for vec3/vec4/mat4/quat/colour and
  `rlpsp_copy64`. GUM-accelerated vec/mat/quat and the VFPU copy remain opt-in off
  (`RLPSP_VFPU_GUM=0`, `RLPSP_VFPU_COPY=0`: slower at raylib's sizes, Sprint 056/074).
- The demo can use `PSP_SinCos` from `raylib.h` today and/or precomputed demo-local sin/cos tables;
  reaching the internal `rlpsp_*` helpers from the demo would require installing `rlpsp_math.h`
  (not in this sprint unless needed).

**What is the library, what is the demo.** Library work (raylib-psp) is anything in
`src/rshapes.c`, `src/rtextures.c`, `src/rlgl.h`, `src/platforms/rl_native*.c`,
`src/platforms/rlpsp_batch.h` and `tools/pspgu/`: it must be **pixel-identical** and must not change
other workloads' gates. Demo work is `psp-tests/samples/psp/psp_2d_storm_street/`: it may reduce its
own draw-call/rectangle count, use VFPU/table trig as an opt-in with a recorded pixel delta, or trim
audio generation, without changing default library behaviour.

**Read before acting**, in this order:

1. The measurement and profile evidence:
   `docs/measurements/2026-12-17-storm-demo-benchmark.md` in Studio
   (`/home/psp/psp-performance-studio/docs/measurements/2026-12-17-storm-demo-benchmark.md`),
   `/home/psp/evidence/storm-bench-20261217/profile1/hotpaths.txt`.
2. [Sprint 131 §8](131-phase10-profiling-followups.md#8-result) — the two-build rule, pixel-parity
   gate and `TRIG_VFPU` parity precedent; [Sprint 133 §9](133-phase7-2d-light-effects.md#9-result) —
   Light2D target/cost baseline and driver b63.
3. `docs/psp/recipes/benchmarking.md` — fixed-frame STAT/SPLIT/work, counters, lanes.
4. `src/rshapes.c` (`DrawRectanglePro` cull block), `src/rtextures.c` (`DrawTexturePro` cull block),
   `src/platforms/rl_native_math.c` (`rlpspNativeGetMatrixModelview`), `src/platforms/rl_native.c`
   (`rlGetMatrixModelview`), `src/platforms/rlpsp_batch.h` (`rlpspDrawQuad`, `rlPspBatchFlush`),
   `tools/pspgu/gl_draw.c` (`arenaCopy` / batched layout copy path).
5. `psp-tests/samples/psp/psp_2d_storm_street/main.c` — `drawSkyBands`, `drawMoon`,
   `drawCloudsTile`, `drawSkylineTile`, `drawMidTile`, `drawGroundTile`, `drawTree`,
   `drawLampBaseLocal`, `drawBusStopBase`, `drawPedestrians`, `drawTraffic`, `drawExhaust`,
   `drawCar`, `drawLightConeLocal`, `drawFog`, `drawRain`, `fillAudioBuffer`.

**First action.** Confirm Lane B is free (`./tools/psp-lane.sh --lane b status`), stage only this
sprint's paths (the storm demo, the PSP cull blocks in `src/rshapes.c`/`src/rtextures.c`, and the
measurement/instrumentation diff; other agents' uncommitted `psp_input.h`/`rlpsp_mesh.c`/sample
work is out of scope), then re-run the two plain benchmark arms (`FRAMES=600 VSYNC=1|0`, two runs
each) and archive the fixed-frame capture to establish the §7 control row before touching any source.

**Hard rules.**

- **Library changes keep pixel parity.** Every raylib-psp/pspgu change must keep fixed-frame captures
  of the storm demo byte-identical (new baseline capture required in §7), plus `basic_shapes`,
  `batch_check`, the showcase hashes and the light2d gate unchanged. T1/T2 edit the existing PSP
  blocks in `src/rshapes.c`/`src/rtextures.c` and `tools/pspgu`/`src/platforms`; desktop paths and
  non-PSP builds must still compile.
- **Culling correctness is not negotiable.** The `PSP_CULL` transform fix (world x ≥ 480 rectangles
  must draw when the camera makes them visible) must remain correct; T1 may only make the transform
  lookup/test cheaper, not reintroduce raw-world-coordinate culling.
- **Two-build rule.** Plain builds only for timing/work; `PSP_PROFILE_SELF=1` builds are
  attribution-only and never quoted as timing.
- **One lane, one session.** Lock with `PSP_LANE_OWNER=studio-1` via `./tools/psp-lane.sh`, unlock on
  every exit path; reset after a profile run (the sampler leaves the app running).
- **Audio owner boundary.** Do not edit `libmeaudio` or `src/external/stb_vorbis.c`; demo-side audio
  generator changes T6 are in scope, library meaudio adapter changes are not (record as follow-up).
- **32 MB profile.** Any new static allocation keeps `PSP_LARGE_MEMORY=0` and records a Lane A
  32 MB check where applicable.
- **VFPU math discipline.** Use the public `PSP_SinCos()` (installed `raylib.h`, linked via the
  existing `-lpspmath -lpspvfpu`) and/or demo-local lookup tables; do not call `vfpu_*`/GUM
  directly, do not include the uninstalled `rlpsp_math.h` from the demo, and do not set
  `THREAD_ATTR_VFPU` at boot without an A/B — the library enables the VFPU attribute lazily on the
  first `PSP_SinCos` call. Keep the libm arm for pixel-diff comparison.
- **Number discipline.** Every claimed gain is a same-lane before/after with two runs per arm and a
  `SPLIT` work number (not only fps); fixed-frame scene is frame-index driven.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P7-S8 T1"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp

# benchmark build + run (example VSYNC=0)
(cd psp-tests/samples/psp/psp_2d_storm_street && make clean && make NATIVE=1 FRAMES=600 VSYNC=0)
timeout 20 pspsh -p 10000 -e reset; sleep 7
( printf './psp_2d_storm_street.prx\n'; sleep 14 ) | timeout 18 pspsh -p 10000 > /tmp/storm_run.log 2>&1
grep -E "BUILD |STAT |SPLIT |COUNT STORM|DONE" /tmp/storm_run.log

# profile build + sampler (attribution only)
(cd psp-tests/samples/psp/psp_2d_storm_street && make clean && make NATIVE=1 FRAMES=0 VSYNC=1 PSP_PROFILE_SELF=1)
$L --lane b unlock
./tools/psp-profile.sh --lane b \
  --prx psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.prx \
  --elf psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.elf \
  --module psp_2d_storm_street --seconds 5 --rate 1000 --warmup 2 --out /tmp/storm_profile
# after profiling: lock, reset the console, unlock
```

**Do not touch.** `libmeaudio`, `src/external/stb_vorbis.c`, `src/audio` internals; desktop raylib
paths; the storm demo's scene composition/art (except the explicit T4/T5/T6 optimisations); unrelated
samples or Sprint 133 Light2D defaults; `PSP_CULL` default off; existing gate hash files.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Cut the storm-street demo's frame work from **15.1–15.4 ms** (baseline) by at least **25 %** while
keeping the scene visually identical for all library changes, and record/close each profiled hotpath
with either an adopted exact measurement or a recorded negative/out-of-scope verdict. The split of
effort is explicit: raylib-psp owns the rectangle/cull and vertex-copy paths; the demo owns art
batching, trig math and audio generation.

## 2. Why now

Sprint 133 left the storm demo as the reference 2D workload and the Light2D cost residual open; the
2026-12-17 profile found that the transform-aware `PSP_CULL` fix made the per-rectangle cull path the
largest single CPU consumer (~53 % including `DrawRectangle*` and matrix fetch) while the scene's own
draw functions are only ~10 %. Optimising this path benefits every 2D raylib-psp app with many small
rectangles, and the demo provides a realistic multi-layer workload to gate it. It also gives the
phase-7 2D specialisation a measured entry into "remove work before vertices are generated" on top of
the earlier glyph/tile/particle sprints.

## 3. Scope

**In (raylib-psp/library):**

- T1 `src/rshapes.c`, `src/rtextures.c`, `src/rlgl.h`, `src/platforms/rl_native*.c` — cheaper
  rectangle cull transform access/handling (exact pixels).
- T2 `src/platforms/rlpsp_batch.h`, `src/platforms/rlpsp_2d.c`, `tools/pspgu/gl_draw.c` (and any
  raylib copy site the attribution finds) — isolate and reduce `memcpy` cost on the exact path.
- T3 fixed-frame pixel-parity gate for the storm demo and reproduction of the baseline capture.

**In (demo `psp-tests/samples/psp/psp_2d_storm_street`):**

- T4 per-frame visibility culling of offscreen tiles/objects (no VRAM, exact pixels); texture baking
  is only a fallback if T4 alone does not reach the work target and must be gated separately.
- T5 exact trig/static-width hoisting plus opt-in `PSP_SinCos`/table trig across all demo paths
  (trees, clouds, traffic, wheels, exhaust, pedestrians, rain, storm) with recorded pixel diff and
  work gain.
- T6 audio generator cost trim (16-bit stream output first; lower rate only if needed), with sound
  output checked by the operator where needed.
- T7 close: gates, docs/memory-map/phase table, evidence, commit/push, lanes unlocked.

**Out:** libmeaudio/audio backend changes, MOD sequencer internals, new visual features, 480×272
re-authoring of the demo, 3D/merged-path work, Light2D driver changes, temporary diagnostic builds
committed without the two-build rule.

## 4. Preconditions

- [ ] Lane B (`PSP Street`, port 10000, `/home/psp/psp-lanes/street`, `pspdev-street`) free;
  driver pspgu `b63` installed (`./tools/pspgu-build.sh --verify-install`).
- [ ] Installed `libraylib.a` hash recorded (`70a04721404af1dc…` Street / `1f47112df70640da…` Lane A
  after the `PSP_VFPU_HELPERS=1` default switch) and library build line
  `opt=-O3 batch=1 merge=1 cull=1 sincos=1`; apps link `-lpspmath` after `-lraylib`.
- [ ] Benchmark/profiling instrumentation present on the demo (`psp_counters.o`, `WRAP_COUNTERS`,
  `WRAP_GU_ONLY`, `--wrap=sceGuDrawArray/eglSwapBuffers`, `PSP_PROFILE_SELF=1` support, STAT/SPLIT/
  COUNT lines, `suspense.mod` staged at `host0:/suspense.mod`).
- [ ] Fixed-frame baseline capture of the storm demo at a chosen frame (e.g. `FRAMES=120`) and
  baseline benchmark rows recorded in §7 before any source change.
- [ ] Studio sampler/CLI/analyzer paths present (`tools/psp-profile.sh`, `sampler.prx`); evidence
  directory `/home/psp/evidence/p7s8/` created.
- [ ] A repeatable way to reset/stop the app between runs (reset to PSPLink; lane unlocked).
- [ ] Working tree staged for this sprint's paths only; unrelated WIP (`psp_input.h`, `rlpsp_mesh.c`,
      other sample directories) left untouched and not committed.
- [ ] Library hashes recorded for both archives if T1/T2 touch shared headers (`rlgl.h`/platforms):
      rebuild `tools/psp-meaudio-build.sh` for the Street toolchain and reinstall headers.
- [ ] Fixed-frame capture baseline (`FRAMES=120 VSYNC=1`, captured after `DONE` with `pspsh -p 10000
      -e "scrshot host0:/storm_base.raw"`, converted/diffed with `tools/scrshot2png.py`) archived.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | Reproduce baseline and archive evidence: record git state (`raylib-psp` HEAD + dirty files), driver `b63`/library hash/build line; build `FRAMES=600 VSYNC=1` and `VSYNC=0` and run twice each on Lane B; build `FRAMES=120 VSYNC=1` and capture `scrshot` after `DONE` for the fixed-frame baseline; build `FRAMES=0 VSYNC=1 PSP_PROFILE_SELF=1` and run `tools/psp-profile.sh --lane b --module psp_2d_storm_street --seconds 5 --rate 1000 --warmup 2` | `todo` | `STAT`/`SPLIT` match the 2026-12-17 baseline within run tolerance (VSYNC=1 avg ~20.46 ms, work ~15.13 ms; VSYNC=0 work ~15.36 ms); baseline capture differs 0 pixels from itself; profile gives ~4933 samples / ~3726 user / 0 unknown with the top ranking matching §0; artifacts stored under `/home/psp/evidence/p7s8/` | — |
| T1 | **Library — cheap rectangle cull transform**: replace the per-rectangle `rlGetMatrixModelview()` call/struct copy in the `PSP_CULL` block of `src/rshapes.c` (`DrawRectanglePro`) and `src/rtextures.c` (`DrawTexturePro`). Implement a tiny cached cull transform: keep the current 2D scale+translate (`zoom`, `tx`, `ty`, validity) in a static updated by the matrix mutators on both native and GL paths (`src/platforms/rl_native.c`/`rl_native_math.c`, `rlgl.h` GL11 `glLoadIdentity`/`glMultMatrixf`/push/pop/translate/rotate/scale), invalidate on non-affine/rotation/skew, and expose one lightweight getter (e.g. `rlpsp2DGetCullTransform(float *zoom, float *tx, float *ty)`) returning 3 floats with no 64-byte `Matrix` return. Use a compare-based world-bounds test (`cx + w <= targetLeft || cx >= targetRight || …`) that is conservative (1 px margin inward to screen bounds) so no visible rectangle is ever dropped. Fall back to no cull when the cache is invalid. Keep `PSP_CULL=1`, camera-aware correctness (world x ≥ 480 visible rectangles still drawn), exact pixels | `todo` | storm `FRAMES=600 VSYNC=0` work improves ≥1.5 ms (target ≥2 ms, two runs agree); Studio hotpaths `DrawRectanglePro`+`rlpspNativeGetMatrixModelview`+`rlGetMatrixModelview`+`DrawRectangle*` share falls from 53 % (target ≤35 %); fixed-frame storm capture diff 0 px; `basic_shapes`, `batch_check`, showcase hashes and light2d gate identical; `PSP_CULL=0` build still compiles; Lane A 32 MB boot if BSS changes | — |
| T2 | **Library — attribute and remove `memcpy` 15.2 %**: first attribute the copies with a temporary attribution build (count bytes and calls around `arenaCopy` in `tools/pspgu/gl_draw.c:967` + `pspguWriteback`, and around raylib batch flushes; optionally a diagnostic `-Wl,--wrap=memcpy` on a scratch build only). Expected main source: the batched 2D path (`drawArraysImpl` batched layout, `gl_draw.c:1480`) copies the whole vertex run from the raylib batch buffer into the per-list pspgu arena on every flush (~17 GE draws/frame). Remove the copy by writing the batched 2D vertices directly into the pspgu list slot (reuse the existing double-buffered list-slot/pinned pattern from `src/platforms/rlpsp_2d.c` / `pspguDrawSpritesPinned`), or otherwise copy once into the list during batch emission; keep vertex order, colors, UVs and primitive mode exact. Do not change audio conversion in this task | `todo` | attribution table (bytes/calls per frame per copy site) recorded; storm VSYNC=0 work improves ≥1.0 ms; `memcpy` user share falls from 15.2 % (target ≤5 %); fixed-frame storm capture 0 diff; all other gates identical; if the attributed source is not arenaCopy, record the finding and retarget within scope rather than guessing | — |
| T3 | **Library+Demo — storm fixed-frame parity gate**: add a repeatable capture/compare procedure for the storm demo (baseline raw capture at `FRAMES=120 VSYNC=1`, plus optionally a `PSP_FramebufferHash` arm at fixed frames 60/120/240 like `psp_showcase CHECKSUM=1` with no timing/HUD text in the hashed frame). Keep the capture build free of timing-dependent scene changes (the scene is frame-index driven; audio/music may stay enabled since it does not draw; verify by two self-captures being byte-identical) | `todo` | two baseline captures byte-identical; `scrshot2png.py` diff script records differing-pixel count; T3 baseline archived before T1/T2/T4 changes; timing build unaffected | — |
| T4 | **Demo — per-frame visibility culling of offscreen tiles/objects (exact, no VRAM)**: the three layers currently submit `k=-1..1` tiles every frame regardless of camera (`camFar/Mid/Front` in `[0,period)` cover only ~1.6–2 tiles of 3, and offscreen trees/lamps/clouds/skyline rects still reach `DrawRectanglePro`). Add a cheap view-range check per layer and per object/batch (e.g. visible tile k range with an object-extent margin; skip a tree/lamp/bus-stop/tile function when its screen box cannot touch 0..240; keep the car/bus/peds/traffic/rain/fog unchanged unless proven offscreen). No textures/VRAM; pixels must be identical | `todo` | storm VSYNC=0 work improves (target −2 ms additional); GE draws/frame (`gudraws`) and `DrawRectanglePro` share fall; fixed-frame capture 0 diff; frame-rate unchanged on continuous run; hotpaths draw-tree/skyline/cloud shares fall | — |
| T5 | **Demo — trig/math path reduction using available VFPU math** (all demo paths, two arms): **(a) exact/no-pixel-change**: precompute the cloud band row widths in `drawCloudsTile` (the `sinf(p*pi)` calls are static per cloud row but currently run on every tile draw, 3 tiles/frame) into a small table at init; compute `carMotion(t)` once per frame instead of three times (exhaust + body + emissive); compute traffic `bob` once per car per frame (draw + emissive) and the bus-stop `busAt`/`lampBlink` components once; hoist tree `gust/wind` once per tree (not per clump). **(b) VFPU/LUT arm** (`STORM_TRIG_VFPU=1` or LUT): replace per-frame `sinf/cosf` with public `PSP_SinCos()` and/or a demo-local 256-entry sin/cos table across: tree clump flutter (up to ~234 `sinf`/frame today), traffic wheel spokes (3 spokes × 2 radii × 2 wheels × `cos+sin` — derive the 120°/240° spokes from one `PSP_SinCos` or table), player car wheels/spokes, exhaust puff sway (`sinf`+`cosf` per puff), pedestrian walk/bob (`sinf(cycle)` and `sinf(2*cycle)` → one `PSP_SinCos` plus double-angle or LUT), rain splash/spray `sinf(u*pi)`/`sinf(ph*pi)`, bus-stop tremor and lightning flicker. Optional secondary: replace per-frame `fmodf` in periodic wraps (pedestrians, exhaust, rain, camera layers) with integer/conditional wraps if profiling shows it. Keep libm as the default arm and record pixel-diff counts/hashes for the VFPU/LUT arm; do not touch library headers or libmeaudio | `todo` | exact group: fixed-frame capture 0 diff and work/trig-call count falls (cloud table removes static draw-time `sinf`; hoists remove duplicate calls); VFPU/LUT arm: `sinf/cosf/__kernel_*/__ieee754_rem_pio2f` leave the top-10 hotpaths (trig share 5.7 % → target ≤1.5 %), storm VSYNC=0 work improves (target ≥0.5–1 ms), pixel-diff counts and hashes recorded vs libm, operator confirms visuals; `PSP_VFPU_HELPERS=1` default library used with `-lpspmath`; no boot-time VFPU attribute change | — |
| T6 | **Demo — audio generator cost**: switch the rain/thunder stream from 32-bit float to 16-bit integer output (`LoadAudioStream(AUDIO_RATE, 16, 1)` and an `int16_t` buffer from `fillAudioBuffer`) so `me_f32_to_s16`'s per-sample `lrintf` (`raudio_meaudio.c:331`) is bypassed; optionally reduce the generator rate/work (e.g. 22.05 kHz rain+thunder upsample) only if needed and operator checks the sound. Do not edit libmeaudio/raudio_meaudio | `todo` | audio user share (~5 %) falls, `lrintf` leaves hotpaths, storm `SPLIT`/work improves, `STORM audio ready`/mod track still load, no clipping/underrun regression, operator listening check recorded if the sound changes; remaining meaudio adapter share noted as follow-up | — |
| T7 | **Close**: full gate matrix, update Studio measurement doc (`2026-12-17-storm-demo-benchmark.md` or a follow-up), raylib memory-map/phase-7 table, strict docs, commit/push, lanes unlocked | `todo` | all gates pass; §7 rows filled; `mkdocs build --strict` passes; `git status` clean for this sprint's paths; lanes free | — |

### Task log (append-only)

- 2026-12-17 — sprint written from the storm-street demo benchmark/profile (Sprint 133 follow-on); all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame time (VSYNC=1) | ≤ 16.7 ms median, ideally 60 fps locked | 20.46 ms avg / work 15.13 ms at baseline | Measured (2026-12-17) |
| work (VSYNC=0 avg) | target ≤ 11 ms after T1/T2/T4 | 15.36 ms at baseline | Measured |
| main-CPU render share | no regression | `DrawRectanglePro`+cull ≈ 53 % at baseline | Measured |
| heap | PSP 32 MB profile unaffected (`PSP_LARGE_MEMORY=0`) | Lane B 64 MB this baseline | Unavailable on Lane A this run |
| VRAM | ≤ current budget (T4 adds no textures) | Light2D target 240×136 only | Derived |
| VFPU context | lazy via `PSP_SinCos`; no boot-time `THREAD_ATTR_VFPU` | first `PSP_SinCos` sets attribute (lazy) | Derived (Sprint 056) |

## 7. Measurements

Protocol: Lane B (PSP Street, 64 MB), frame-index-driven fixed `FRAMES=600`, two consecutive runs per
arm, `VSYNC=1` (adoption, `STAT`/`SPLIT`) and `VSYNC=0` (free-run/work), one variable per change,
control → change → control again; profile builds (`PSP_PROFILE_SELF=1`) attribution-only. All rows
record build/driver/library hash.

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control (2026-12-17) | lib `5f472a48…`, b63 | storm, VSYNC=1, 600 f | avg / work / swap | 20.460–20.488 / 15.134–15.135 / 5.325–5.353 ms | baseline, 48.8–48.9 fps, 10204 gudraws |
| control (2026-12-17) | lib `5f472a48…`, b63 | storm, VSYNC=0, 600 f | avg / work / swap | 15.436–15.453 / 15.356–15.371 / 0.080–0.081 ms | baseline, 64.7–64.8 fps |
| control profile (2026-12-17) | lib `5f472a48…`, b63 | storm, PSP_PROFILE_SELF=1, 1000 Hz 5 s | user samples / top share | 3726 user, 4933 total; DrawRectanglePro 39.3 %, memcpy 15.2 %, matrix fetch 9.8 % | 100 % attributed, 0 unknown |

(Add T1–T6 change rows here; raw logs/traces go under `/home/psp/evidence/p7s8/`.)

## 8. Exit criteria

- [ ] Objective met: storm work improves by ≥25 % from baseline with two-run reproducibility on Lane B.
- [ ] Library changes (T1/T2) keep the storm fixed-frame capture and all existing gates (`basic_shapes`,
      `batch_check`, showcase hashes, light2d gate) byte-identical.
- [ ] Demo changes (T4/T5/T6) recorded with exact pixel-diff counts where pixels move and operator
      confirmation where the look/sound changes.
- [ ] Every profiled hotpath either adopted with a measurement or recorded with a verdict/owner.
- [ ] New facts written back into `docs/psp/memory-map.md` and Sprint 133/Phase 7 tables where relevant;
      Studio measurement doc updated with final numbers.
- [ ] Lanes unlocked/free; evidence archived; strict docs build passes.

## 9. Result

Pending.

## 10. Follow-ups

- Audio adapter internals belong to the libmeaudio/audio owner. `lrintf` is `me_f32_to_s16`
  (`src/platforms/raudio_meaudio.c:331`), called per float->s16 sample by the demo's 32-bit rain
  stream; T6 removes the demo-side float stream, and any remaining adapter cost is a follow-up.
- 480×272 1:1 re-authoring of the storm demo is a separate art/rendering follow-up (Phase 7/13), not
  this sprint.
- If T1's cached-transform cull can be generalized into a reusable library helper, consider exposing it
  for all `DrawRectanglePro`/`DrawTexturePro` users and recording in `memory-map.md`.
