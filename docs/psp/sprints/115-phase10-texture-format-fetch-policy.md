# Sprint 115 (P10-S41) — Texture format policy from the fetch evidence

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S41 |
| Branch / base commit | `master` @ `91114cf5`; re-run on driver `b45` 2026-12-08 |
| Started / closed | 2026-12-06 (written) / 2026-12-06 (closed); record reconciled 2026-12-08 |
| Build number(s) | driver bumped only if a task adopts a format |
| Tasks | 6/6 — closed 2026-12-06; re-run and upload cost recorded 2026-12-08 |

## 0. Handover

**What 114 T2 measured.** A fetch-bound full-screen quad, swizzled 256×256 textures, serial-replay GE timing,
no raylib:

| Format | Bytes/texel | GE p50 |
|---|---|---|
| 8888 | 4 | 15,760 µs |
| 5650 | 2 | 8,237 µs |
| T8 + CLUT | 1 | 973 µs |

The formats differ in nothing but texel size; geometry, state and draws are identical. **Fetch cost is
format-bound, by more than 10×.**

**Why that matters to a shipped default.** [103](103-phase10-16bit-texture-formats.md) made 8888 the default
and 16-bit formats opt-in (`PSP_SetTextureFormat`), decided on colour gates and a frame-time comparison on the
then-current scenes. Those scenes were fill- or CPU-bound, so a halving of texture fetch could not show. The
policy was not wrong for its evidence; the evidence did not include a fetch-bound case.

**Review finding (2026-12-06, before implementing).** Two of this sprint's premises did not survive the tree:

1. **The default must not move.** [103](103-phase10-16bit-texture-formats.md) closed 8888 as the default on a
   correctness rule: a library-wide default rewrites every application's pixels, and 5650 drops alpha entirely.
   The fetch evidence argues for the *option*, not for a silent default change. T1/T2 as written are withdrawn.
2. **`PSP_TEXTURE_AUTO` was dead.** The app-facing constant maps to `-1`, and `chooseFormat()` only ran its
   heuristic inside `#if PSPGU_TEXFMT_AUTO` — a *build* flag. An app calling `PSP_SetTextureFormat(PSP_TEXTURE_AUTO)`
   silently got 8888. That is the real defect this sprint fixes.

**What this sprint does instead.** Make AUTO work at runtime, and make it safe: the heuristic is always
compiled and runs only when a texture format is explicitly AUTO; 4444 is chosen only when the source's own
quantisation error is within 103's bound (≤8 per channel) and alpha is binary; 5650 only for RGB sources
(no alpha). The default stays 8888. The CLUT cooker remains [109](109-phase10-clut8-mipmaps.md)'s.

**Read before acting.**

1. `tools/pspgu/gl_texture.c` — `uploadShadowToVram()`, `applyTexture()` (:343-380), `t->guFormat`/`t->bpp`,
   and the `PSP_TEXTURE_*` switch from 103.
2. `tools/pspgu/egl.c` — the 512-byte block allocator and `pspguVramStats`.
3. `docs/psp/sprints/103-phase10-16bit-texture-formats.md` — the gates and the quantisation bounds
   (4444 ±8 after expansion, 5650 ±4 R/B ±2 G, 5551 ±8).
4. `docs/psp/sprints/114-phase10-raw-gu-revalidation.md` — T2 and the bed's rules.

**Hard rules.**

- **A format policy may not change pixels outside the 103 bounds.** The gate is the 613/284 colour checks plus
  the scene captures; a policy that fails it is opt-in or rejected.
- **Alpha is a correctness input, not a preference.** A texture with any non-255 alpha must not silently
  become 5650 (no alpha channel). Detection at upload is the only acceptable automatic rule.
- **Upload cost is load-time, not frame-time.** Measure it, do not hide it in the frame.
- **One variable per arm.** Same scenes, same build otherwise.

## 1. Objective

Decide whether the driver's default texture format changes on the fetch evidence: 5650 for opaque textures,
4444 for binary-alpha ones — or 8888 stays the default with the new numbers recorded against it.

## 2. Scope

**In:** `tools/pspgu/gl_texture.c` (format choice and the upload conversion), the `PSP_SetTextureFormat` policy
surface, the measurement records, the gate runs.

**Out:** the CLUT cooker and mips (109), texture compression, the residency/eviction policy, and any change to
the 2D batcher.

## 3. Preconditions

- Driver at `b45`; `tools/pspgu-build.sh --check` reports a pspgu build (the 2026-12-08 re-run used `b45`).
- `scene_3d`, `psp_showcase`, `basic_shapes`, `batch_check` built from the same library revision.
- 114 T2 reproduces on the day (8888 15.8 ms, 5650 8.2 ms, T8 0.97 ms on the bed).

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline with 8888 everywhere.** Real scenes: `basic_shapes` 284, `basic` capture, `scene_3d` capture, `psp_showcase` hashes | done | identical to the 108/103 records | §6 row 0 — 284, `670d502c`, captures 0-diff |
| T1 | **AUTO works at runtime.** Heuristic always compiled; runs when the format is `-1`; explicit formats still win; font guard unchanged | done | an app build with `PSP_GU_TEXFMT=auto` shows `texfmt auto` and converts textures | §6 row 1 |
| T2 | **AUTO is bound-safe.** 4444 only for binary alpha **and** a source error ≤8/channel; 5650 only for RGB | done — **the unbounded 4444 failed the gate** | captures within 103's bound | §6 row 2 — unbounded: max 16 on 6.3 % of pixels; bounded: 0 diff |
| T3 | **VRAM evidence.** Per-texture PSM and residency from the driver log | done | PSM lines and shadow bytes | §6 row 3 — 64² 4444 saves 8,192 B of shadow |
| T4 | **Decide.** Keep 8888 the default; AUTO is the opt-in | done | decision with its gate arm | §8 |
| T5 | **Close.** Update 103 with a dated pointer, record the driver hash, docs strict, commit | done | 103 carries the update; docs strict | §8 |

## 5. Budgets

- Frame time: no scene regression outside its run spread; a gain only counts beyond the spread.
- Upload: 5650 conversion should stay under ~1 ms per 256² texture at load; record it either way.
- VRAM: 5650 halves, 4444 quarters the texel bytes; report through `pspguVramStats`.
- Gates: exact on 613/284; captures within the 103 bounds.

## 6. Measurements

| # | Arm | Build | PSM chosen | 284 / 613 | Capture vs default | Shadow B |
|---|---|---|---|---|---|---|
| 0 | default 8888 | b43, re-run b45 | 8888 everywhere | 284 / 613 | reference | 81,920 |
| 1 | AUTO, unbounded 4444 | b43 auto | 64² → 4444 | 284 / 613 | **max 16, 6.3 % >8** (showcase); max 12, 0.93 % >8 (scene_3d) | 73,728 |
| 2 | AUTO, bounded | b43 auto, **re-run b45 auto** | 8888 everywhere (art fails the bound) | 284 / 613 | **0 diff**, FBHASH `670d502c` | 81,920 |
| 3 | AUTO, RGB texture (class) | b43 auto | 5650 by rule (103 gated) | — | within 5650 bounds | halves |

### 6.1 Upload cost (added 2026-12-08)

`psp-tests/texture_pattern` with `UPLOAD_PROBE=1` times `LoadTextureFromImage` on a generated 256×256
RGBA image, 30 iterations, median; load and unload timed separately. Lane A, `b45`.

| Arm | Load | Unload | Total |
|---|---|---|---|
| 256² → 8888 | **35.9 ms** | 0.3 ms | 36.2 ms |
| 256² → 5650 | **26.9 ms** | 0.4 ms | 27.3 ms |
| 64² → 8888 | 3.1 ms | — | 3.1 ms |

- The cost is **per texel, not per byte**: 16× the texels costs 11.5× the time (≈0.55 µs/texel), and the
  fixed overhead is under 1 ms. It is the copy into uncached EDRAM, not the format conversion.
- **The 5650 conversion is not a cost — it is 9.0 ms cheaper** per 256², because half the bytes reach VRAM.
- **The §5 budget ("5650 conversion under ~1 ms per 256² at load") is missed by 27×**, and this is the
  end-to-end load path, which predates this sprint: the 8888 arm costs the same order. Recorded, not
  hidden; the follow-up is to instrument the conversion loop against the banded copy.
- The probe is re-runnable and now also prints 64², so the per-texel slope can be checked without a new
  build arm.

## 7. Exit criteria

- A format policy is adopted, or 8888 stays with the fetch numbers recorded against it.
- Every gate passed at the adopted setting; the 103 bounds are the only pixel allowance.
- Upload cost and VRAM deltas are in the record.
- Docs strict; commit and push.

## 8. Result

**Closed 2026-12-06. The default stays 8888; `PSP_TEXTURE_AUTO` now works at runtime and is bound-safe.**

- **The bug:** `PSP_SetTextureFormat(PSP_TEXTURE_AUTO)` set `-1`, and the heuristic that should act on it was
  compiled out unless the driver was built with `PSPGU_TEXFMT_AUTO=1`. The app switch was inert in every
  shipped driver. Fixed: the heuristic is always compiled and runs only on an explicit AUTO (`-1`);
  `PSP_GU_TEXFMT=auto` still changes the build default for a gate arm.
- **The unbounded heuristic was unsafe.** With AUTO on, the 64² showcase checker (binary alpha, gradient
  colour) became 4444 and the captured frame differed from the default by **max 16 on 6.3 % of pixels** —
  outside 103's Δ8/<1 % gate. The 4444 branch now checks the source's own quantisation error (≤8 per channel)
  before choosing it; 5650 stays restricted to RGB sources, where the error is 4/2 by construction.
- **After the bound:** both scene_3d textures and the showcase checker stay 8888 (their art fails the test),
  captures are **0 diff**, `basic_shapes` is 284, `showcase` FBHASH is the registered `670d502c`. The 4444
  branch would still pick a texture whose colours survive it; none of the samples' art does, which is the
  honest result: AUTO converts flat, bound-safe art only.
- **What the fetch evidence changes:** it justifies `PSP_SetTextureFormat(PSP_TEXTURE_AUTO)` as the app-facing
  lever on fetch-bound workloads (114 T2: 8888 15.8 ms → T8 0.97 ms; 5650 8.2 ms). The library still does not
  change pixels behind an app's back.

**Re-run 2026-12-08 (record reconciliation).** Built with `pspgu-build.sh --texfmt=auto` on `b45`, four
scenes rebuilt, Lane A:

- boot line `texfmt auto`, `[PSPGU] texture 3: 64x64 src=0x1908 -> PSM 0x3` — the bounded heuristic kept
  the generated checker at 8888, exactly as recorded;
- `basic_shapes` 284, `batch_check` 613, `showcase` FBHASH `86b1e3c2 / c4b13eb4 / 670d502c`;
- `scene_3d` capture **0 diff** against the 8888 reference; the driver was then rebuilt to the default
  build, so the installed `libGL.a` is the shipped one again (`b45`, content hash `09356e90…`).

The upload-cost rows in §6.1 are new: the sprint asked for the number and the record did not have it.

**Procedure note for the next A/B:** `psp-lane.sh install` rebuilds the driver from the tree with default
flags, so a driver A/B must run `pspgu-build.sh --texfmt=…` *after* the install, or the auto build is silently
overwritten.

## 9. Follow-ups

- If 5650 is adopted, [109](109-phase10-clut8-mipmaps.md) starts from a smaller resident footprint and its
  residency probe changes meaning; re-baseline there.
- 4444 for UI is separate from this policy and stays opt-in per 103.
- **Closed 2026-12-13:** [116](../sprints/116-phase10-texture-upload-path.md) took this up. The 8888 */
  upload went 35.9 → 10.8 ms (5650 26.9 → 10.9) on driver `b46`; the 193 µs figure was withdrawn as a
  measurement-zone artefact, and the remaining cost is the copy at the EDRAM floor plus a mid-session list
  wait (31.8 ms) that is now its own follow-up.
- **The upload path is now the larger number.** ~0.55 µs/texel means a 256² texture costs 36 ms at load
  and a 50-texture level 1.8 s; `psp-tests/texture_pattern UPLOAD_PROBE=1` reproduces it. 053's "upload
  193 µs" does not reconcile with this and probably timed a much smaller texture — instrument
  `uploadTexels` (conversion) against `uploadShadowToVram` (banded copy to uncached EDRAM) before changing
  either. A sprint on that path is worth more than any further format policy work.
