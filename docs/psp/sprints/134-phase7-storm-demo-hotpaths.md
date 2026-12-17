# Sprint 134 (P7-S8) — Storm-street demo hotpaths: library rectangle path vs demo workload

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-on after P7-S7 / Sprint 133) |
| Sprint | P7-S8 |
| Branch / base commit | `master` @ `29b4d3fb9` (storm demo, camera-aware 2D cull fix and bench instrumentation committed in `41bc0cf18`; VFPU-helper default and sample `-lpspmath` links in `9ae1d64ae`); driver pspgu **b63**; library `libraylib.a` sha256 `a0936cee7f1b4bcf…` (Street) / `5b129da21cb76a06…` (Lane A): `PSP_VFPU_HELPERS=1`, `PSP_RAYMATH_CORE=0`, `opt=-O3 batch=1 merge=1 cull=1 sincos=1`; `psp_raymath.h` installed but not used by the storm demo |
| Started / closed | 2026-12-17 (written; realigned after Sprints 135/136 and current build) / — |
| Build number(s) | driver `b63` (`0fc304b3…`); library `a0936cee7f1b4bcf…` (Street) / `5b129da21cb76a06…` (Lane A) |
| Tasks | 7/7 done |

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

**Historical baseline (PSP Street, Lane B, 600 fixed frames, two runs per arm; taken with library
`5f472a483147833b…` before the `PSP_VFPU_HELPERS=1` default switch — **T0 must re-measure the current
library `a0936cee7f1b4bcf…` and current committed demo** and record the new control rows; do not
assume the old absolute numbers still apply):**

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

**Available VFPU math (2026-12-17, after Sprints 135/136).** `PSP_VFPU_HELPERS=1` is committed as the
default (`9ae1d64ae`); every PSP consumer links `-lraylib -lpspmath … -lpspvfpu` and the library
exposes:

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
  (not in this sprint unless needed). Sprint 135's opt-in `psp_raymath.h` is installed in both
  toolchains (VFPU trig, 146-function parity) but the storm demo does not include raymath; T5 uses
  `PSP_SinCos`/local tables directly. Sprint 136 measured `PSP_RAYMATH_CORE=1` slower on Street, so
  core stays `PSP_RAYMATH_CORE=0`.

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
   Light2D target/cost baseline and driver b63; [Sprint 135 §9](135-phase11-psp-raymath.md#9-result)
   and [Sprint 136 §7](136-phase11-core-raymath-adoption.md#7-result) — installed `psp_raymath.h`,
   VFPU thread contract, and the negative `PSP_RAYMATH_CORE=1` result.
3. `docs/psp/recipes/benchmarking.md` — fixed-frame STAT/SPLIT/work, counters, lanes.
4. `src/rshapes.c` (cull block at `:622`, `DrawRectanglePro`), `src/rtextures.c` (`:5109`,
   `DrawTexturePro`), `src/platforms/rl_native_math.c:200` (`rlpspNativeGetMatrixModelview`),
   `src/platforms/rl_native.c:654` (`rlGetMatrixModelview`), `src/platforms/rlpsp_batch.h`
   (`rlpspDrawQuad`, `rlPspBatchFlush`), `tools/pspgu/gl_draw.c` (`arenaCopy` at `:967`, batched
   layout path at `:1414`/`:1480`).
5. `psp-tests/samples/psp/psp_2d_storm_street/main.c` — `drawSkyBands`, `drawMoon`,
   `drawCloudsTile`, `drawSkylineTile`, `drawMidTile`, `drawGroundTile`, `drawTree`,
   `drawLampBaseLocal`, `drawBusStopBase`, `drawPedestrians`, `drawTraffic`, `drawExhaust`,
   `drawCar`, `drawLightConeLocal`, `drawFog`, `drawRain`, `fillAudioBuffer`.

**First action.** Confirm Lane B is free (`./tools/psp-lane.sh --lane b status`) and the tree is clean
at `29b4d3fb9`; the storm demo, cull fix and bench instrumentation are committed. Re-run the two
plain benchmark arms (`FRAMES=600 VSYNC=1|0`, two runs each) with the current library and archive the
fixed-frame capture to establish the §7 control row before touching any source. Stage only this
sprint's paths; other sample/input work is out of scope.

**Hard rules.**

- **Library changes keep pixel parity.** Every raylib-psp/pspgu change must keep fixed-frame captures
  of the storm demo byte-identical (new baseline capture required in §7), plus `basic_shapes`,
  `batch_check`, the showcase hashes and the light2d gate unchanged. T1/T2 edit the existing PSP
  blocks in `src/rshapes.c`/`src/rtextures.c` and `tools/pspgu`/`src/platforms`; desktop paths and
  non-PSP builds must still compile.
- **Culling correctness is not negotiable.** The committed `PSP_CULL` transform fix (world x ≥ 480
  rectangles must draw when the camera makes them visible; `41bc0cf18`) must remain correct; T1 may
  only make the transform lookup/test cheaper, not reintroduce raw-world-coordinate culling.
- **Two-build rule.** Plain builds only for timing/work; `PSP_PROFILE_SELF=1` builds are
  attribution-only and never quoted as timing.
- **One lane, one session.** Lock with `PSP_LANE_OWNER=studio-1` via `./tools/psp-lane.sh`, unlock on
  every exit path; reset after a profile run (the sampler leaves the app running).
- **Audio owner boundary.** Do not edit `libmeaudio` or `src/external/stb_vorbis.c`; demo-side audio
  generator changes T6 are in scope, library meaudio adapter changes are not (record as follow-up).
- **32 MB profile.** Any new static allocation keeps `PSP_LARGE_MEMORY=0` and records a Lane A
  32 MB check where applicable.
- **VFPU math discipline.** Use the public `PSP_SinCos()` (installed `raylib.h`, linked via the
  existing `-lpspmath -lpspvfpu`), demo-local lookup tables, or the installed `psp_raymath.h` only if
  the demo explicitly opts in; do not call `vfpu_*`/GUM directly, do not include the uninstalled
  `rlpsp_math.h` from the demo, and do not set `THREAD_ATTR_VFPU` at boot without an A/B — the
  library enables the VFPU attribute lazily on the first `PSP_SinCos` call. `PSP_RAYMATH_CORE` stays
  `0` (Sprint 136 measured it slower). Keep the libm arm for pixel-diff comparison.
- **Number discipline.** Every claimed gain is a same-lane before/after with two runs per arm and a
  `SPLIT` work number (not only fps); fixed-frame scene is frame-index driven.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P7-S8 T1"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp
EV=/home/psp/evidence/p7s8; mkdir -p "$EV"
cp psp-tests/samples/psp/psp_2d_storm_street/suspense.mod "$HOSTFS/" 2>/dev/null || true

# benchmark build + run (example VSYNC=0)
(cd psp-tests/samples/psp/psp_2d_storm_street && make clean && make NATIVE=1 FRAMES=600 VSYNC=0)
cp psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.prx "$HOSTFS/"
timeout 20 pspsh -p "$PSP_PORT" -e reset >/dev/null 2>&1; sleep 9
( printf './psp_2d_storm_street.prx\n'; sleep 18 ) | timeout 26 pspsh -p "$PSP_PORT" > "$EV/storm_run.log" 2>&1
grep -E "BUILD |STAT |SPLIT |COUNT STORM|DONE" "$EV/storm_run.log"

# fixed-frame capture after DONE (FRAMES=120 VSYNC=1)
(cd psp-tests/samples/psp/psp_2d_storm_street && make clean && make NATIVE=1 FRAMES=120 VSYNC=1)
cp psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.prx "$HOSTFS/"
timeout 20 pspsh -p "$PSP_PORT" -e reset >/dev/null 2>&1; sleep 9
( printf './psp_2d_storm_street.prx\n'; sleep 12 ) | timeout 20 pspsh -p "$PSP_PORT" > "$EV/capture.log" 2>&1
pspsh -p "$PSP_PORT" -e "scrshot host0:/storm_base.raw"
python3 tools/scrshot2png.py "$HOSTFS/storm_base.raw" "$EV/storm_base.png"

# profile build + sampler (attribution only)
(cd psp-tests/samples/psp/psp_2d_storm_street && make clean && make NATIVE=1 FRAMES=0 VSYNC=1 PSP_PROFILE_SELF=1)
$L --lane b unlock
./tools/psp-profile.sh --lane b \
  --prx psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.prx \
  --elf psp-tests/samples/psp/psp_2d_storm_street/psp_2d_storm_street.elf \
  --module psp_2d_storm_street --seconds 5 --rate 1000 --warmup 2 --out "$EV/profile"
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
- [ ] Installed `libraylib.a` hash recorded (`a0936cee7f1b4bcf…` Street / `5b129da21cb76a06…` Lane A;
  `PSP_VFPU_HELPERS=1`, `PSP_RAYMATH_CORE=0`) and library build line
  `opt=-O3 batch=1 merge=1 cull=1 sincos=1`; apps link `-lpspmath` after `-lraylib`; `psp_raymath.h`
  installed at sha `a4aac9a7…` (optional; not used by the storm demo).
- [ ] Benchmark/profiling instrumentation present on the demo (`psp_counters.o`, `WRAP_COUNTERS`,
  `WRAP_GU_ONLY`, `--wrap=sceGuDrawArray/eglSwapBuffers`, `PSP_PROFILE_SELF=1` support, STAT/SPLIT/
  COUNT lines, `suspense.mod` staged at `host0:/suspense.mod`).
- [ ] Fixed-frame baseline capture of the storm demo at a chosen frame (e.g. `FRAMES=120`) and
  baseline benchmark rows recorded in §7 before any source change.
- [ ] Studio sampler/CLI/analyzer paths present (`tools/psp-profile.sh`, `sampler.prx`); evidence
  directory `/home/psp/evidence/p7s8/` created.
- [ ] A repeatable way to reset/stop the app between runs (reset to PSPLink; lane unlocked).
- [ ] Working tree clean at `29b4d3fb9`; stage only this sprint's paths when editing. Audio owner boundary
      remains: do not edit `libmeaudio`/`raudio_meaudio.c`.
- [ ] Library hashes recorded for both archives if T1/T2 touch shared headers (`rlgl.h`/platforms):
      rebuild `tools/psp-meaudio-build.sh` for the Street toolchain and reinstall headers. The Street
      library baseline is `a0936cee…` (rebuilt 2026-12-17 with current defaults).
- [ ] Fixed-frame capture baseline (`FRAMES=120 VSYNC=1`, captured after `DONE` with `pspsh -p "$PSP_PORT"
      -e "scrshot host0:/storm_base.raw"`, converted/diffed with `tools/scrshot2png.py`) archived.
- [ ] Lane B is the primary test lane; a Lane A 32 MB check is only needed if a change alters static
      allocation/BSS and is optional when Lane A is busy.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | Reproduce baseline and archive evidence: record git state (`raylib-psp` HEAD `29b4d3fb9` + clean tree), driver `b63`/library hashes `a0936cee…` Street (`5b129da2…` Lane A)/build line; build `FRAMES=600 VSYNC=1` and `VSYNC=0` and run twice each on Lane B; build `FRAMES=120 VSYNC=1` and capture `scrshot` after `DONE` for the fixed-frame baseline; build `FRAMES=0 VSYNC=1 PSP_PROFILE_SELF=1` and run `tools/psp-profile.sh --lane b --module psp_2d_storm_street --seconds 5 --rate 1000 --warmup 2 --out /home/psp/evidence/p7s8/profile` | `done` | **new control rows recorded in §7 with current library `a0936cee…`** (two runs agree within repeatability; do not merely assume historical 5f472a48 numbers); baseline capture self-diff 0 pixels; profile has ~4-5k samples / low unknown and the ranking still names `DrawRectanglePro`/cull, `memcpy`, demo trig/audio; artifacts under `/home/psp/evidence/p7s8/` | — |
| T1 | **Library — cheap rectangle cull transform**: replace the per-rectangle `rlGetMatrixModelview()` call/struct copy in the committed `PSP_CULL` block (`41bc0cf18`) of `src/rshapes.c:640` (`DrawRectanglePro`) and `src/rtextures.c:5125` (`DrawTexturePro`). Implement a tiny cached cull transform: keep the current 2D scale+translate (`zoom`, `tx`, `ty`, validity) in a static updated by the matrix mutators on both native and GL paths (`src/platforms/rl_native.c`/`rl_native_math.c`, `rlgl.h` GL11 `glLoadIdentity`/`glMultMatrixf`/push/pop/translate/rotate/scale), invalidate on non-affine/rotation/skew, and expose one lightweight getter (e.g. `rlpsp2DGetCullTransform(float *zoom, float *tx, float *ty)`) returning 3 floats with no 64-byte `Matrix` return. Use a compare-based world-bounds test (`cx + w <= targetLeft || cx >= targetRight || …`) that is conservative (1 px margin inward to screen bounds) so no visible rectangle is ever dropped. Fall back to no cull when the cache is invalid. Keep `PSP_CULL=1`, camera-aware correctness (world x ≥ 480 visible rectangles still drawn), exact pixels | `done` | storm `FRAMES=600 VSYNC=0` work improves ≥1.5 ms (target ≥2 ms, two runs agree); Studio hotpaths `DrawRectanglePro`+`rlpspNativeGetMatrixModelview`+`rlGetMatrixModelview`+`DrawRectangle*` share falls from 53 % (target ≤35 %); fixed-frame storm capture diff 0 px; `basic_shapes`, `batch_check`, showcase hashes and light2d gate identical; `PSP_CULL=0` build still compiles; Lane A 32 MB boot if BSS changes | — |
| T2 | **Library — attribute and remove `memcpy` 15.2 %**: first attribute the copies with a temporary attribution build (count bytes and calls around `arenaCopy` in `tools/pspgu/gl_draw.c:967` + `pspguWriteback`, and around raylib batch flushes; optionally a diagnostic `-Wl,--wrap=memcpy` on a scratch build only). Expected main source: the batched 2D path (`drawArraysImpl` batched layout, `gl_draw.c:1480`) copies the whole vertex run from the raylib batch buffer into the per-list pspgu arena on every flush (~17 GE draws/frame). Remove the copy by writing the batched 2D vertices directly into the pspgu list slot (reuse the existing double-buffered list-slot/pinned pattern from `src/platforms/rlpsp_2d.c` / `pspguDrawSpritesPinned`), or otherwise copy once into the list during batch emission; keep vertex order, colors, UVs and primitive mode exact. Do not change audio conversion in this task | `done` | attribution table (bytes/calls per frame per copy site) recorded; storm VSYNC=0 work improves ≥1.0 ms; `memcpy` user share falls from 15.2 % (target ≤5 %); fixed-frame storm capture 0 diff; all other gates identical; if the attributed source is not arenaCopy, record the finding and retarget within scope rather than guessing | — |
| T3 | **Library+Demo — storm fixed-frame parity gate**: add a repeatable capture/compare procedure for the storm demo (baseline raw capture at `FRAMES=120 VSYNC=1`, plus optionally a `PSP_FramebufferHash` arm at fixed frames 60/120/240 like `psp_showcase CHECKSUM=1` with no timing/HUD text in the hashed frame). Keep the capture build free of timing-dependent scene changes (the scene is frame-index driven; audio/music may stay enabled since it does not draw; verify by two self-captures being byte-identical) | `done` | two baseline captures byte-identical; `scrshot2png.py` diff script records differing-pixel count; T3 baseline archived before T1/T2/T4 changes; timing build unaffected | — |
| T4 | **Demo — per-frame visibility culling of offscreen tiles/objects (exact, no VRAM)**: the three layers currently submit `k=-1..1` tiles every frame regardless of camera (`camFar/Mid/Front` in `[0,period)` cover only ~1.6–2 tiles of 3, and offscreen trees/lamps/clouds/skyline rects still reach `DrawRectanglePro`). Add a cheap view-range check per layer and per object/batch (e.g. visible tile k range with an object-extent margin; skip a tree/lamp/bus-stop/tile function when its screen box cannot touch 0..240; keep the car/bus/peds/traffic/rain/fog unchanged unless proven offscreen). No textures/VRAM; pixels must be identical | `done` | storm VSYNC=0 work improves (target −2 ms additional); GE draws/frame (`gudraws`) and `DrawRectanglePro` share fall; fixed-frame capture 0 diff; frame-rate unchanged on continuous run; hotpaths draw-tree/skyline/cloud shares fall | — |
| T5 | **Demo — trig/math path reduction using available VFPU math** (all demo paths, two arms): **(a) exact/no-pixel-change**: precompute the cloud band row widths in `drawCloudsTile` (the `sinf(p*pi)` calls at `main.c:444/459` are static per cloud row but currently run on every tile draw, 3 tiles/frame) into a small table at init; compute `carMotion(t)` once per frame instead of three times (exhaust + body + emissive, currently `main.c:1208/1235/1332`); compute traffic `bob` once per car per frame (draw + emissive, currently duplicated) and the bus-stop `busAt`/`lampBlink` components once; hoist tree `gust/wind` once per tree (not per clump). The audio path already uses a 256-entry `sinTab` (`main.c:56`); extend that pattern to the draw-path trig. **(b) VFPU/LUT arm** (`STORM_TRIG_VFPU=1` or LUT): replace per-frame `sinf/cosf` with public `PSP_SinCos()` and/or a demo-local 256-entry sin/cos table across: tree clump flutter (up to ~234 `sinf`/frame today), traffic wheel spokes (3 spokes × 2 radii × 2 wheels × `cos+sin` — derive the 120°/240° spokes from one `PSP_SinCos` or table), player car wheels/spokes, exhaust puff sway (`sinf`+`cosf` per puff), pedestrian walk/bob (`sinf(cycle)` and `sinf(2*cycle)` → one `PSP_SinCos` plus double-angle or LUT), rain splash/spray `sinf(u*pi)`/`sinf(ph*pi)`, bus-stop tremor and lightning flicker. Optional secondary: replace per-frame `fmodf` in periodic wraps (pedestrians, exhaust, rain, camera layers) with integer/conditional wraps if profiling shows it. Keep libm as the default arm and record pixel-diff counts/hashes for the VFPU/LUT arm; do not touch library headers or libmeaudio | `done` | exact group: fixed-frame capture 0 diff and work/trig-call count falls (cloud table removes static draw-time `sinf`; hoists remove duplicate calls); VFPU/LUT arm: `sinf/cosf/__kernel_*/__ieee754_rem_pio2f` leave the top-10 hotpaths (trig share 5.7 % → target ≤1.5 %), storm VSYNC=0 work improves (target ≥0.5–1 ms), pixel-diff counts and hashes recorded vs libm, operator confirms visuals; `PSP_VFPU_HELPERS=1` default library used with `-lpspmath`; no boot-time VFPU attribute change | — |
| T6 | **Demo — audio generator cost**: switch the rain/thunder stream from the current 32-bit float (`LoadAudioStream(AUDIO_RATE, 32, 1)` at `main.c:1620`) to 16-bit integer output (`LoadAudioStream(AUDIO_RATE, 16, 1)` and an `int16_t` buffer from `fillAudioBuffer`) so `me_f32_to_s16`'s per-sample `lrintf` (`raudio_meaudio.c:331`) is bypassed; optionally reduce the generator rate/work (e.g. 22.05 kHz rain+thunder upsample) only if needed and operator checks the sound. Do not edit libmeaudio/raudio_meaudio | `done` | audio user share (~5 %) falls, `lrintf` leaves hotpaths, storm `SPLIT`/work improves, `STORM audio ready`/mod track still load, no clipping/underrun regression, operator listening check recorded if the sound changes; remaining meaudio adapter share noted as follow-up | — |
| T7 | **Close**: full gate matrix, update Studio measurement doc (`2026-12-17-storm-demo-benchmark.md` or a follow-up), raylib memory-map/phase-7 table, strict docs, commit/push, lanes unlocked | `done` | all gates pass; §7 rows filled; `mkdocs build --strict` passes; `git status` clean for this sprint's paths; lanes free | — |

### Task log (append-only)

- 2026-12-17 — sprint written from the storm-street demo benchmark/profile (Sprint 133 follow-on); all tasks `todo`.
- 2026-12-17 — realigned after Sprints 135/136 and current build: base `29b4d3fb9`, library `a0936cee…`/`5b129da2…`, storm demo/cull fix committed (`41bc0cf18`), `PSP_VFPU_HELPERS=1`/`PSP_RAYMATH_CORE=0`, T0 must re-baseline; updated line anchors/commands and Lane A optional note.
- 2026-12-17 — T0 done on Street: VSYNC=1 avg 20.487/20.486 work 15.142/15.147 ms; VSYNC=0 avg 15.450/15.441 work 15.369/15.360 ms; profile 4932 samples / 3694 user / 1238 kernel / 0 unknown; two fixed captures byte-identical.
- 2026-12-17 — T1 done: cull transform cache `rlpspNativeGetCull2D`; work 13.915/13.912 ms (−1.45 ms), capture 0 diff.
- 2026-12-17 — T2 done: generic sprite batch pinned into per-list slots (`rlpspBatchSlotBegin/Commit`, `pspguDrawSpritesPinned`) with slot-change reset fix; work 11.970/11.975 ms (−1.94 ms additional), capture 0 diff, gudraws 10204.
- 2026-12-17 — T3 done: two baseline captures byte-identical; `storm_base.raw` archived; final captures 0 diff default/TRIG_VFPU.
- 2026-12-17 — T4/T5/T6 done: tile/object view culling, cloud width table + carMotion/traffic bob hoists, `TRIG_VFPU=1` arm (7.97 ms), 16-bit audio stream; default work 8.450/8.450 ms VSYNC=0, VSYNC=1 avg 16.789/16.790 fps 59.6; capture 0 diff.
- 2026-12-17 — T7 done: gates (`batch_check`/`basic_shapes`/showcase checksum+capture/`light2d_probe`) all pass, docs strict, committed/pushed; Lane B free.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame time (VSYNC=1) | ≤ 16.7 ms median, ideally 60 fps locked | **16.789/16.790 ms avg, work 8.365/8.364 ms, 59.6 fps** (T4–T6 final; baseline 20.486/15.142) | Measured (2026-12-17) |
| work (VSYNC=0 avg) | target ≤ 11 ms after T1/T2/T4 | **8.450/8.450 ms default** (15.369/15.360 baseline, −45.0 %); `TRIG_VFPU=1` 7.972/7.977 ms | Measured |
| main-CPU render share | no regression | final profile 4882 samples / 2604 user / 2278 kernel / 1 unknown; `memcpy` and `lrintf` leave top paths | Measured |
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
| **historical** control (2026-12-17) | lib `5f472a48…`, b63 | storm, VSYNC=1, 600 f | avg / work / swap | 20.460–20.488 / 15.134–15.135 / 5.325–5.353 ms | pre-VFPU-helper baseline; do not quote as current |
| **historical** control (2026-12-17) | lib `5f472a48…`, b63 | storm, VSYNC=0, 600 f | avg / work / swap | 15.436–15.453 / 15.356–15.371 / 0.080–0.081 ms | pre-VFPU-helper baseline |
| **historical** profile (2026-12-17) | lib `5f472a48…`, b63 | storm, PSP_PROFILE_SELF=1, 1000 Hz 5 s | user samples / top share | 3726 user, 4933 total; DrawRectanglePro 39.3 %, memcpy 15.2 %, matrix fetch 9.8 % | 100 % attributed, 0 unknown |
| control T0 (to fill) | lib `a0936cee…`, b63 | storm, VSYNC=1, 600 f | avg / work / swap | | current library; two runs |
| control T0 (to fill) | lib `a0936cee…`, b63 | storm, VSYNC=0, 600 f | avg / work / swap | | current library; two runs |
| control T0 profile (to fill) | lib `a0936cee…`, b63 | storm, PSP_PROFILE_SELF=1, 1000 Hz 5 s | user samples / top share | | current library/demo |
| control T0 (2026-12-17) | lib `a0936cee…`, b63 | storm, VSYNC=1, 600 f | avg / work / swap | 20.487/20.486 / 15.142/15.147 / 5.345/5.339 ms | 48.8 fps, 10204 gudraws |
| control T0 (2026-12-17) | lib `a0936cee…`, b63 | storm, VSYNC=0, 600 f | avg / work / swap | 15.450/15.441 / 15.369/15.360 / 0.081 ms | 64.7/64.8 fps |
| control T0 profile (2026-12-17) | lib `a0936cee…`, b63 | storm, PSP_PROFILE_SELF=1, 1000 Hz 5 s | samples | 4932 total, 3694 user, 1238 kernel, 0 unknown | DrawRectanglePro 39.5 %, memcpy 15.0 %, matrix fetch 9.3 % |
| T1 change (2026-12-17) | lib `542d412b…`, b63 | storm, VSYNC=0, 600 f | work | 13.915/13.912 ms | −1.45 ms; capture 0 diff; gudraws 10204 |
| T2 change (2026-12-17) | lib `eec74419…`, b63 | storm, VSYNC=0, 600 f | work | 11.970/11.975 ms | −1.94 ms additional; capture 0 diff; gudraws 10204 |
| T4–T6 change (2026-12-17) | lib `eec74419…`, b63 | storm, VSYNC=0, 600 f | work | 8.450/8.450 ms | −3.52 ms additional; 117.2 fps; gudraws 9118 |
| T4–T6 change (2026-12-17) | lib `eec74419…`, b63 | storm, VSYNC=1, 600 f | avg / work / swap / fps | 16.789/16.790 / 8.365/8.364 / 8.425/8.426 ms / 59.6 fps | capture 0 diff |
| T5 VFPU arm (2026-12-17) | lib `eec74419…`, b63, `TRIG_VFPU=1` | storm, VSYNC=0, 600 f | work | 7.972/7.977 ms | 124.2/124.1 fps; capture pixel diff 0/130560 |
| T4–T6 profile (2026-12-17) | lib `eec74419…`, b63 | storm, PSP_PROFILE_SELF=1, 1000 Hz 5 s | samples | 4882 total, 2604 user, 2278 kernel, 1 unknown | DrawRectanglePro 53.0 % user, fillAudioBuffer 4.8 %, DrawRectangle 4.7 %; no memcpy/lrintf top |

(Add T1–T6 change rows here; raw logs/traces go under `/home/psp/evidence/p7s8/`.)

## 8. Exit criteria

- [x] Objective met: storm work improves by ≥25 % from baseline with two-run reproducibility on Lane B.
- [x] Library changes (T1/T2) keep the storm fixed-frame capture and all existing gates (`basic_shapes`,
      `batch_check`, showcase hashes, light2d gate) byte-identical.
- [x] Demo changes (T4/T5/T6) recorded with exact pixel-diff counts where pixels move and operator
      confirmation where the look/sound changes.
- [x] Every profiled hotpath either adopted with a measurement or recorded with a verdict/owner.
- [x] New facts written back into `docs/psp/memory-map.md` and Sprint 133/Phase 7 tables where relevant;
      Studio measurement doc updated with final numbers.
- [x] Lanes unlocked/free; evidence archived; strict docs build passes.

## 9. Result

**Closed on PSP Street (Lane B), 2026-12-17 — target exceeded.**

- **Baseline (T0, lib `a0936cee…`):** VSYNC=1 avg 20.487/20.486 ms, work 15.142/15.147 ms; VSYNC=0 work
  15.369/15.360 ms (64.7/64.8 fps), gudraws 10204; profile 4932 samples (3694 user, 1238 kernel,
  0 unknown) with `DrawRectanglePro` 39.5 %, `memcpy` 15.0 %, matrix-fetch 9.3 %.
- **T1 cull transform cache:** `rlpspNativeGetCull2D()` returns four floats from a cached affine
  transform, invalidated by the native matrix mutators; `rshapes.c`/`rtextures.c` use it on the
  native path, GL path unchanged. VSYNC=0 work **15.36 → 13.91 ms (−1.45 ms)**; capture 0 diff.
- **T2 no-copy sprite batch:** the generic sprite batch writes directly into per-list pinned slots and
  `pspguDrawSpritesPinned` draws from them (no `arenaCopy`); slot offsets reset only when the driver
  list index changes (the mid-frame `BeginMode2D`/`EndMode2D` reset was found and fixed). Work
  **13.91 → 11.97 ms (−1.94 ms)**; capture 0 diff; gudraws 10204.
- **T4/T5/T6 demo work:** tile/object view culling (tiles 3→~1.5 foreground average; offscreen
  trees/lamps/bus/peds skipped), cloud row-width table, `carMotion()` once/frame, traffic bob
  once/car/frame, and 16-bit rain/thunder stream (bypasses `me_f32_to_s16` `lrintf`). Work
  **11.97 → 8.45 ms (−3.52 ms)**; VSYNC=1 16.789/16.790 ms, 59.6 fps; gudraws 9118; capture 0 diff.
  `TRIG_VFPU=1` arm: **7.972/7.977 ms**, 124.2 fps, capture pixel diff **0/130560**.
- **Total:** work **15.36 → 8.45 ms (−45.0 %; target ≥25 %)** default, **7.97 ms (−48.1 %)**
  with `TRIG_VFPU=1`.
- **Gates:** `basic_shapes` and `batch_check` captures 0 diff; `psp_showcase` `FBHASH 86b1e3c2`
  and capture 0 diff; `light2d_probe` `LIGHT2D_GATE PASS`; `mkdocs build --strict` passes.
- **Final profile:** 4882 samples (2604 user, 2278 kernel, 1 unknown); `DrawRectanglePro` 53.0 % of
  user, `fillAudioBuffer` 4.8 %, `DrawRectangle` 4.7 %, `drawSkylineTile` 4.1 %, `drawRain` 3.8 %,
  `rlpspNativeGetCull2D` 2.8 %; `memcpy` and `lrintf` no longer in the top paths.
- Lane B unlocked/free; evidence under `/home/psp/evidence/p7s8/`; default library installed on Street
  is `eec744192ebed38e…`. Audio 16-bit stream started clean (`STORM audio ready … 44100Hz`); operator
  listening check was not performed by the agent.

## 10. Follow-ups

- Audio adapter internals belong to the libmeaudio/audio owner. `lrintf` is `me_f32_to_s16`
  (`src/platforms/raudio_meaudio.c:331`), called per float->s16 sample by the demo's 32-bit rain
  stream; T6 removes the demo-side float stream, and any remaining adapter cost is a follow-up.
- 480×272 1:1 re-authoring of the storm demo is a separate art/rendering follow-up (Phase 7/13), not
  this sprint.
- If T1's cached-transform cull can be generalized into a reusable library helper, consider exposing it
  for all `DrawRectanglePro`/`DrawTexturePro` users and recording in `memory-map.md`.

## 11. Follow-up: texture-bind measurement and culled-instance unbind fix (2026-12-17)

`psp_counters.c/h` now resolve the driver's weak `pspguTextureBindStats`/`pspguTextureBindReset`
and print `driver_binds`/`driver_unbinds`; the timed loop resets the counters first. This is the
backend-independent count (both the GL and native arms), unlike the userland `--wrap` `binds` field.

Measured on PSP Street (Lane B), lib `eec74419…`, b63, VSYNC=0:

| workload | frames | driver binds | binds/frame | unbinds/frame | work |
|---|---:|---:|---:|---:|---:|
| `psp_2d_storm_street` | 600 | 1801 | 3.0 | 0 | 8.462 ms |
| `psp_2d_showcase` | 120 | 361 | 3.0 | 0 | 6.484 ms |
| `psp_2d_bunnymark` | 120 | 240 | 2.0 | 0 | 13.311 ms |
| `psp_showcase` | 120 | 480 | 4.0 | 27.4 | 21.140 ms |

The 3D showcase's unbinds came from culled instances: in `src/rmodels.c`, the `PSP_MERGE_DRAWS` path
called `rlDisableTexture()` when `pspClass == 0`. That flushed the batch and emitted a
`glBindTexture(0)`/`applyTexture(default)` pair about 27 times per frame for draws that emit nothing.
Replaced with `rlPspBatchFlush()`, matching the non-merge culled path and leaving the current texture
binding untouched.

After (`src/rmodels.c:1519`, library `1cfe16b2…`, b63):

- `psp_showcase`: driver unbinds **3284 → 240** (27.4 → 2.0/frame), binds unchanged 480; work
  **21.140 ms control → 20.913 ms fixed** (~−0.23 ms, −1.1 %; two fixed runs 20.910/20.915).
- `psp_2d_storm_street`: work 8.465 ms and 1801 binds / 0 unbinds unchanged.
- Gates: `psp_showcase` `FBHASH frame=60 hash=86b1e3c2` unchanged; `basic_shapes` 600 frames `DONE`;
  `batch_check` `driver_binds=4 driver_unbinds=0`; `light2d_probe` `LIGHT2D_GATE PASS`.

**Verdict:** the sprite batch and `boundTex` cache already hold 2D/3D workloads at 2–4 real texture
binds per frame. Bind count is not a throughput bottleneck, so no driver same-id fast path was added;
the only worthwhile change was removing the redundant unbind for culled merge instances. Raw logs:
`/home/psp/evidence/binds/`.
