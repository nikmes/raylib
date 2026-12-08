# Sprint 114 (P10-S40) — Raw-GU re-validation of the rejected rendering levers

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S40 |
| Branch / base commit | `master` @ `3d650718`; re-run on driver `b45` 2026-12-08 |
| Started / closed | 2026-12-06 (written) / 2026-12-06 (closed); record reconciled 2026-12-08 |
| Build number(s) | driver unchanged unless a task finds a driver defect |
| Tasks | 6/6 — closed 2026-12-06 (T4 folded into T0/T1); bed restored and re-run 2026-12-08 |

## 0. Handover

**Why this sprint.** Sprint 108 showed the cost of a levers decision made on the wrong instrument: the 20-byte
s8 vertex looked like a +6.9 % regression when timed through a raylib scene, and a raw-GU A/B then showed
**−21 % GE time** with identical pixels. The same shape of question was left open in several earlier sprints:
a lever rejected because a raylib-level number (work time, frame average, per-call cost, driver CPU time) could
not see the GE-side effect, or because the scene never exercised the mechanism the lever targets.

This sprint builds **one measurement bed without raylib** and re-tests those levers. It does not re-open
decisions that are already deterministic (pixel gates, byte counts, API cost) or that live above the GE
(compiler flags, I/O, audio).

**The method is 108's.** `psp-tests/normal8_gu` is the seed: one app, raw `sceGu`, fixed camera, arms
alternating every frame, GE time taken with a sync inside the timing, settled frames compared pixel by pixel.
Three additions here:

1. **Serial-replay GE timing** from [085 T1](085-phase10-hardware-optimisation-sweep.md): build the list with
   `GU_SEND`, `sceGuSendList`, then `sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE)`, so CPU submission and GE
   execution are separate numbers.
2. **An arm table**, so one binary runs every candidate (arm = index, CSV out).
3. **A session-stability probe**: the first and last arm are the same control; a drift over the run invalidates
   the block. 108 measured the same f32 build at 28.59 and 32.65 ms in two sessions, so a session is a unit.

**Review record.** Sprints 052–113 were read for rejections that depended on a non-GE instrument. Excluded and
why:

| Excluded | Sprint | Reason |
|---|---|---|
| Compiler and linker flags | 053 | CPU-side by nature; `-Os`/`-G8`/fast-math measured on host work |
| I/O cache, manifest, asset format | 058 | File-system cost, not the GE |
| Audio arms | 104, 105 | Card/mixer cost; no GE question |
| 2D API cost (fast quad) | 100 | Explicitly an API-call cost, zero raylib-core diff |
| Merge-first decision | 096 | Per-call CPU cost (~55 µs vs ~95 µs) is exact and CPU-side |
| Strips and index cache | 085 T3 | **Adopted** with 0 px diff; nothing left open |
| Colour gates (4444/5650/5551, CLUT quantisation) | 103 | Deterministic pixel/format facts |
| Baked mesh, s8 normals | 092, 108 | Adopted; 108 is the method this sprint generalises |

The candidates below are the surviving cases, ordered by how much a raw measurement could change.

## 1. Objective

For each candidate in §4, produce one raw-GU row (GE time, CPU list time, pixel diff) that either confirms the
original rejection or overturns it, and record the verdict next to the original sprint's number.

## 2. Scope

**In:** `psp-tests/gu_bed/` (the bed), one measurement per candidate, the pixel captures, the records in this
file and a one-line pointer added to each original sprint.

**Out:** raylib library changes (a confirmed win is a *finding* first; adopting it is a later sprint); driver
changes except a defect the bed proves (the `GL_BYTE` converting-path defect from 108 stays its own item);
audio and I/O.

## 3. Preconditions

- Lane A (PSP-1000, AC) free; lane B (Street) used only to confirm a session effect.
- The driver installed is `b45` or later; `tools/pspgu-build.sh --check` reports a pspgu build (the
  2026-12-08 re-run used `b45`).
- `psp-tests/normal8_gu` reproduces 108's numbers on the day: f32 1,495 µs, s8 1,184 µs GE p50 (±2 %).
- Pixel readback uses the same VRAM alias and stride rule as `normal8_gu` (5650, 512 stride, BGR BMP).

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **The bed.** Generalise `normal8_gu`: arm table, serial-replay GE timing, per-arm pixel hash and max-diff, CSV, control repeated first and last. Reproduce 108's s8-normal arm as its self-test | done — README with the rules, `host0:/gu_bed.csv`, 12-arm table holding every arm of this sprint | self-test renders a real mesh (non-background pixels), s8/f32 GE ratio within 1 % of 108's 0.792, 0 px diff, control-first vs control-last within 0.2 % | §6 row 0 and §8 re-run — 1,553 vs 1,241 µs, ratio 0.799, hash `e14adaa5`, non-bg 34,052, 0 px, control 1,241 both ends |
| T1 | **R1 — s8 positions, swept extent.** [085 T2](085-phase10-hardware-optimisation-sweep.md) rejected s8 positions on 59,538/130,560 differing pixels, with the GE gain measured through raylib on a screen-wide mesh. Re-test at local extents: quantise about each mesh's own centre at 1×, 4×, 16× the mesh extent; measure GE time and pixels against s16 | done — **rejected, with the mechanism** | GE rows and pixel diff per extent; adopt only where diff is 0 and GE is lower | §6 rows 1–3 — s8+n8 (16 B) renders **nothing**; s8+n32f (24 B) renders and is **slower** than the 20-byte s16 layout |
| T2 | **R2 — texture format fetch.** [085 T4](085-phase10-hardware-optimisation-sweep.md) found "no GE gain" for CLUT8 on one small textured scene. Build a **texture-fetch-bound** scene (full-screen textured quads, 1 vs 8 textures resident) and compare 8888 / 5650 / T8+CLUT / T4+CLUT: GE time, VRAM bytes, pixel diff | done — **overturns 085: fetch time is format-bound** | GE time and VRAM per format; a gain only counts beyond run spread | §6 rows 4–6 — 15,760 / 8,237 / 973 µs for 8888 / 5650 / T8+CLUT, reproducible to the µs |
| T3 | **R3 — submission and dedup.** [085 T6](085-phase10-hardware-optimisation-sweep.md) derived "CALL lists ≤0.27 ms" and [077 T1](077-phase10-pspgu-optimisation.md) "dedup costs 1.2 ms" from raylib-driver numbers. Measure raw: (a) N draws over the same vertices, N = 1/100/1,000; (b) one indexed draw from a shared buffer vs an expanded buffer with an identical triangle list, CPU copy removed | done — **both numbers replaced** | GE and CPU per arm; the GE fetch difference of shared vertices isolated | §6 rows 8–10 — per-draw GE ≈ 0.5 µs; indexed/shared is **3.2× slower** than expanded (1,239 → 3,922 µs), 0 px |
| T4 | **R4 — compact vertex formats on a vertex-bound scene.** [077 T5](077-phase10-pspgu-optimisation.md) rejected compact 2D/s8 formats with "no device experiment spent", because the raylib scene is per-call bound. Draw a vertex-bound scene (≥10k vertices, few calls) with f32, s16 and s8-normal vertex layouts and compare GE time and pixels | done — folded into T0/T1 | GE time per layout; pixels within the 103 bound or 0 | T0/T1: 20-byte s8-normal is the smallest layout that renders and is −20 % GE vs 28 B; 16 B does not render |
| T5 | **R5 — 6-vertex triangles and list-local vertices.** [079 T5](079-phase10-pge-derived-pspgu-experiments.md) never ran the 6-vertex triangle path; [085 T6a](085-phase10-hardware-optimisation-sweep.md) inferred "GE-bound" from an unchanged average. Measure both raw: 6-vertex `GU_TRIANGLES` vs indexed quads, and `sceGuGetMemory` list-local vertices vs a cached arena copy with the same layout | done — **both confirmed** | GE time, CPU time, pixel diff; list-local must show its writeback saving on the CPU side | §6 rows 14–16 — expanded 6-vertex triangles 3.2× faster on the GE; list-local GE-neutral but +2.5 ms CPU |
| T6 | **Close.** Verdict per candidate; a one-line pointer in each original sprint; the bed left in `psp-tests/gu_bed` with a README stating its rules; docs strict; commit | done — README and CSV added 2026-12-08; every arm re-registered so the rows can be re-run | every candidate has a row and a verdict; no open question left ambiguous | §8 — T1 rejected, T2 overturned 085, T3 replaced two numbers, T5 confirmed both; pointers in 077/079/085/109 |

## 5. Budgets

- Bed overhead: CPU list build under 0.1 ms per arm frame; the measurement must not dominate the measured work.
- Frames: ≥ 280 per arm after warm-up, as in 108; control-first and control-last within 1 %.
- Pixel rule: 0 diff for a parity claim; the 103 bound (max channel Δ8, < 1 % of pixels) only where the
  mechanism is quantisation and the sprint says so.
- Sessions: a reproduced sign across two sessions before any **adoption**; a single-session rejection is
  reported as such.

## 6. Measurements

| # | Arm | Build | GE p50 µs | CPU p50 µs | Pixel diff | Verdict |
|---|---|---|---|---|---|---|
| 0 | self-test: s8 normals vs f32 (108) | b43, re-run b45 | 1,241 (1,553 ref) | 47 | 0 px, hash `e14adaa5`, non-bg 34,052 | control; ratio 0.799 |
| 1 | s8 positions 16 B @20 | b43, re-run b45 | 1,153 | 46 | non-bg **0** | blank frame — not a GE format the hardware draws |
| 2 | s8 positions 16 B @40 | b43, re-run b45 | 1,153 | 46 | non-bg **0** | same |
| 3 | s8 positions + n32f 24 B @20 | b43, re-run b45 | 1,396 | 47 | non-bg 8,482, diff 48 | renders; +13 % GE vs 20 B |
| 3b | s8 positions + n32f 24 B @40 | b43, re-run b45 | 1,395 | 46 | non-bg 2,088, diff 0 at this size | renders |
| 4 | texture 8888, full-screen quad | b43 | 15,760 | 46 | 130,500 non-bg | reference |
| 5 | texture 5650 | b43 | 8,237 | 46 | 130,500 non-bg, diff 248 | **−47.7 %** |
| 6 | texture T8 + CLUT (palette load inside the arm) | b43 | 973 | 46 | 128,520 non-bg, diff 252 | **−93.8 %** |
| 7 | texture T4 + CLUT | — | — | — | — | not run: 4-bit palette/TBW risk, and T8 already decides the question |
| 8 | 1 draw / 100 draws / 3,200 draws, same 9,600 verts | b43, re-run b45 (1 draw) | 1,241 / 1,296 / 2,875 | 43 / 75 / 1,099 | 34,052 non-bg, 0 px | per-draw GE ≈ 0.5 µs |
| 9 | indexed, 1,681 shared verts + 9,600 indices | b43, re-run b45 | **3,925** | 47 | 34,052 non-bg, 0 px | **3.16× slower than expanded** |
| 10 | expanded vertices, same triangles | b43, re-run b45 | 1,241 | 47 | reference | — |
| 11 | vertex layout f32 normals + s16 (28 B) | b43, re-run b45 | 1,553 | 46 | reference for rows 0/12 | the self-test reference |
| 12 | vertex layout s16 + n8 (20 B) | b43, re-run b45 | 1,241 | 47 | 0 px vs row 11 | **adopted** |
| 13 | vertex layout s8 normals | b43, re-run b45 | 1,241 | 47 | 0 px vs row 11 | −20 % GE, same pixels |
| 14 | indexed quads, 1,681 shared verts | b43 | 3,923 | 42 | 0 px | 3.2× slower than expanded |
| 15 | 6-vertex triangles, expanded | b43, re-run b45 | 1,238 / 1,241 | 42 | reference | **kept** |
| 16 | list-local vertices (`sceGuGetMemory` copy) | b43, re-run b45 | 1,259 / 1,261 | 2,532 / 2,525 | 0 px | GE-neutral, **CPU +2.5 ms** |

## 7. Exit criteria

- Every candidate has a raw-GU row and a verdict; the original sprint carries a pointer to it.
- A confirmed win states the mechanism and the magnitude; a confirmed rejection states the row that decided it.
- The bed is reproducible: one command builds it, one run prints every arm and writes
  `host0:/gu_bed.csv` (arm, n, GE/CPU p50/min/mean, hash, non-bg, diff). Pixel comparisons are
  in-memory max-channel deltas, not BMP files.
- Docs strict; commit and push.

## 8. Result

T0 done 2026-12-06. `psp-tests/gu_bed` is the bed: arm table, serial-replay GE timing
(`GU_SEND` + `sceGeListEnQueue`/`sceGeListSync`, CPU build timed separately), pixel hash and diff, control run
first and last inside one session.

Self-test, PSP-1000 lane A, 80 samples per arm:

| Arm | GE p50 | GE mean | CPU p50 | Hash | Diff |
|---|---|---|---|---|---|
| f32 normals, stride 28 | 1,549 µs | 1,560 | 47 µs | `975eb5c5` | reference |
| s8 normals, stride 20 | 1,237 µs | 1,246 | 47 µs | `975eb5c5` | 0 px |
| control, last block | 1,549 µs | 1,557 | 47 µs | — | — |

The ratio is **0.799** against 108's 0.792 (within 1 %); the absolute numbers are ~4 % higher than 108's
1,495/1,184 because the bed publishes each arm as a `GU_SEND` list and waits on the queue id, while 108 used a
direct list and `sceGuSync`. The control-first and control-last rows agree to 0 µs, so the session is stable —
the measurement 114 T1–T5 will use is valid.

**Re-run 2026-12-08 (record reconciliation).** The bed's arm table had drifted: T1's extent arms were no
longer registered, so the rows below could not be re-run from the tree, and the bed had no README or CSV.
All twelve arms are back in one table (`s8pos_*` included), the self-test reference (28 B f32 normals) with
them, a README states the rules, and every run writes `host0:/gu_bed.csv`. On driver `b45`, 80 samples per
arm, Lane A:

| arm | GE p50 | CPU p50 | non-bg | diff |
|---|---|---|---|---|
| 28 B f32 normals @10 | 1,553 | 46 | 34,052 | reference |
| 20 B s8 normals @10 (control) | 1,241 | 47 | 34,052 | 0 |
| 20 B @20 / @40 | 1,239 / 1,239 | 47 / 46 | 8,514 / 2,088 | — |
| 16 B s8 positions @20 / @40 | 1,153 / 1,153 | 46 | **0 / 0** | blank |
| 24 B s8 pos + n32f @20 / @40 | 1,396 / 1,395 | 47 / 46 | 8,482 / 2,088 | 48 / **0** |
| indexed shared | 3,925 | 47 | 34,052 | 0 |
| list local | 1,261 | **2,525** | 34,052 | 0 |
| control, last | 1,241 | 54 | 34,052 | 0 |

Ratio 0.799 (108: 0.792); every recorded verdict holds and the control is identical at both ends. The two
T2 rows were not re-run (they belong to `gu_tex_probe`) and their `b43` numbers stand.

**T0 correction (same day).** The first version of the bed used `1/K` as the s16 model scale, so the mesh
collapsed to a point and its "identical hash" was the clear frame. The scale is `32768/K` (the GE divides
integer positions by 32768), the bed now reports non-background pixels, and the self-test renders 34,052 of
them. The GE ratio is unchanged: **1,552 vs 1,240 µs (−20 %)**.

**T1 result — s8 positions rejected, with the mechanism.** The swept-extent arms show why the 16-byte idea
cannot work:

| Arm | Bytes | GE z20 / z40 | Pixels | Verdict |
|---|---|---|---|---|
| s16 + n8 | 20 | 1,238 / 1,238 | 8,514 / 2,088 non-bg | reference |
| s8 + n8 | 16 | 1,151 / 1,151 | **0 / 0** — blank | the GE draws nothing for two 8-bit fields in one vertex |
| s8 + n32f | 24 | 1,395 / 1,394 | 8,494 / 2,088; diff 48 at z20, 0 at z40 | renders, but 24 B is larger than 20 B and **+13 % GE** |

The only s8-position pairing that renders is 24 bytes per vertex — 4 more than today's adopted 20 — so the
candidate has no byte saving to trade the quantisation error for. 085's pixel rejection is confirmed and
replaced by the mechanism: the 16-byte format is not a GE format the hardware draws.

**T2 — first attempt blocked, second attempt decided it (2026-12-06).** The first `gu_tex_probe` version
covered only **970 of 130,560 pixels** (GE 68–75 µs), so its numbers were not texture-fetch cost; the 2D
textured quad, not the formats, was the fault. The fix was to build the quad from the known-good
`GU_SPRITES` 32×32 reference vertices and scale from there. The result below is the second attempt.

**T2 result — 085's "no GE gain" is a fill-bound artefact.** `psp-tests/gu_tex_probe` draws one full-screen
quad (480×272, 3×3 UV repeat) from a 256×256 texture cooked per format, swizzled on the CPU with pspGL's
16-byte block formula, `GU_TFX_REPLACE` unlit, serial-replay timing, two runs:

| Arm | Bytes/texel | GE p50 | vs 8888 |
|---|---|---|---|
| 8888 | 4 | **15,760 µs** | — |
| 5650 | 2 | **8,237 µs** | −47.7 % |
| T8 + CLUT | 1 | **973 µs** | −93.8 % |
| no texture (floor) | — | 41 µs | — |

The three arms differ only in texel size and palette; the geometry, state and draw count are identical. On a
fetch-bound scene the texture format dominates the GE time by more than 10×, and the CLUT arm's own palette
load (1 KB) is inside its number. Pixel diffs (248/252 max channel) are the texel quantisation, reported
separately.

085 T4 measured CLUT on one small texture where fill/raster cost dominated; that rejection was correct for
that scene and does not generalise. [109](../sprints/109-phase10-clut8-mipmaps.md) now has a fetch target as
well as a residency one.

**T3 result — the driver's merge/expand choice is confirmed on the GPU side.** Same 9,600 vertices, split into
1 / 100 / 3,200 draws, plus an indexed twin (1,681 shared vertices, 9,600 indices):

| Arm | GE p50 | CPU p50 | Pixels |
|---|---|---|---|
| 1 draw | 1,239 µs | 43 µs | reference |
| 100 draws (96 verts) | 1,296 µs | 75 µs | 0 px |
| 3,200 draws (3 verts) | 2,875 µs | 1,099 µs | 0 px |
| indexed, shared vertices | **3,922 µs** | 43 µs | 0 px |
| control, last block | 1,239 µs | 44 µs | — |

- **Per-draw GE cost ≈ 0.5 µs** (0.58 at 100 draws, 0.51 at 3,200): 1,000 draws costs ~0.5 ms of GE time, so
  085's "CALL lists could save ≤0.27 ms on 1,000 draws" understates the GE side and, more importantly, the
  batching win is **CPU-side** (43 → 1,099 µs), where 085 was right in kind and wrong in scale.
- **Indexed/shared vertices are 3.2× slower than the expanded list on the GE** with pixel-identical output.
  The GE has no vertex post-transform cache worth sharing through, and the index stream is extra traffic. The
  driver's decision to expand merged runs and bake meshes — and 077 T1's "dedup costs" — are consistent with
  this; the raw number is now on record.

**T5 result — the 6-vertex triangle path is right; list-local vertices are not.** Same mesh, same camera,
pixel-identical output:

| Arm | GE p50 | CPU p50 |
|---|---|---|
| 6-vertex expanded triangles | **1,238 µs** | 42 µs |
| indexed quads (1,681 shared verts + 9,600 indices) | 3,923 µs | 42 µs |
| list-local vertices (`sceGuGetMemory` + memcpy inside the list) | 1,259 µs | **2,532 µs** |
| control, last block | 1,239 µs | 50 µs |

- **079 T5's "6-vertex triangle path stays" is confirmed**: expansion is 3.2× faster on the GE than indexing,
  for the same pixels.
- **085 T6a's list-local idea is GE-neutral and CPU-hostile** at this size: the copy into uncached list
  memory costs 2.5 ms per frame for 9,600 vertices (~76 MB/s) and the GE gains 1.7 % (inside the run spread).
  The driver's cached arena + one writeback stays.

**Record reconciled 2026-12-08.** The table above is the re-run; the bed now holds every arm of the
sprint in one table with a README and a CSV, so no row here depends on a probe that no longer exists.

**Close — what 114 changed.** T1: s8 positions rejected by mechanism (16 B does not render; 24 B is bigger and
slower). T2: 085's "CLUT has no GE gain" was fill-bound — fetch-bound, T8 is 16× faster than 8888, which gives
[109](109-phase10-clut8-mipmaps.md) a fetch target. T3: per-draw GE is 0.5 µs and the batching win is CPU-side;
indexed/shared vertices lose on the GE. T5: expansion wins, list-local loses. T4 was folded into T0/T1. Every
candidate now has a device row and a verdict, and the four original sprints carry dated pointers.

## 9. Follow-ups

- Any adopted lever is a raylib change with its own gates; this sprint only decides whether the question is
  still open.
- The `GL_BYTE` converting-path question from 108 is **closed before this sprint starts**:
  `psp-tests/gu_array_probe` (pspgu-native, no raylib) renders the f32 and `GL_BYTE` client-array arms
  pixel-identically, so the bed can use client arrays where convenient instead of only interleaved buffers.
