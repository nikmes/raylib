# Sprint 115 (P10-S41) — Texture format policy from the fetch evidence

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S41 |
| Branch / base commit | `master` @ `acee4e59` |
| Started / closed | 2026-12-06 (written) / — |
| Build number(s) | driver bumped only if a task adopts a format |
| Tasks | 0/6 |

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

**What this sprint does.** Re-open the *default* with the fetch-bound case included: measure the real scenes
with 5650 and 4444 against 8888, keep every colour gate, and adopt a policy only where the numbers and the
gates both hold. The CLUT cooker is [109](109-phase10-clut8-mipmaps.md)'s; this sprint does not build it.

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

- Driver at `b43`; `tools/pspgu-build.sh --check` reports a pspgu build.
- `scene_3d`, `psp_showcase`, `basic_shapes`, `batch_check` built from the same library revision.
- 114 T2 reproduces on the day (8888 15.8 ms, 5650 8.2 ms, T8 0.97 ms on the bed).

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline with 8888 everywhere.** Real scenes: `scene_3d` work/GE, `psp_showcase` 400-frame hashes, `basic_shapes` 284, `batch_check` 613, one capture each | todo | hashes and gates differ 0 from the 108/109 records | §6 row 0 |
| T1 | **5650 default for opaque textures.** At upload, choose 5650 when every texel's alpha is 255; keep 8888 otherwise. Re-run the gates and the scenes | todo | 613/284 exact; scene captures inside the 103 bounds; scene work time and the upload cost recorded | §6 rows 1–2 |
| T2 | **4444 for binary-alpha textures.** Choose 4444 when alpha is only 0 or 255 and the texture is small; gate as 103 measured | todo | captures within ±8; no texture above 256² by default | §6 rows 3–4 |
| T3 | **Upload cost and VRAM.** Time the per-texture conversion at load; report VRAM bytes saved by 5650/4444 through `pspguVramStats` | todo | upload ms and VRAM bytes per format; the cost is not in the frame | §6 row 5 |
| T4 | **Decide.** Adopt the automatic policy, keep 8888, or keep 16-bit opt-in only; the number that decides is recorded next to [103](103-phase10-16bit-texture-formats.md)'s original | todo | the decision names its gate arm and its timing arm | §8 |
| T5 | **Close.** Update 103 with a dated pointer, record the driver hash, docs strict, commit | todo | 103 carries the update; docs build strict | §8 |

## 5. Budgets

- Frame time: no scene regression outside its run spread; a gain only counts beyond the spread.
- Upload: 5650 conversion should stay under ~1 ms per 256² texture at load; record it either way.
- VRAM: 5650 halves, 4444 quarters the texel bytes; report through `pspguVramStats`.
- Gates: exact on 613/284; captures within the 103 bounds.

## 6. Measurements

| # | Arm | Build | scene_3d work ms | GE µs | 284 / 613 | Capture | Upload ms |
|---|---|---|---|---|---|---|---|
| 0 | 8888 everywhere | | | | | reference | — |
| 1 | 5650 for opaque | | | | | | |
| 2 | 5650 + gate scenes | | | | | | |
| 3 | 4444 for binary alpha | | | | | | |
| 4 | 4444 + gate scenes | | | | | | |
| 5 | VRAM bytes per format | | | | | | |

## 7. Exit criteria

- A format policy is adopted, or 8888 stays with the fetch numbers recorded against it.
- Every gate passed at the adopted setting; the 103 bounds are the only pixel allowance.
- Upload cost and VRAM deltas are in the record.
- Docs strict; commit and push.

## 8. Result

Not started. Written 2026-12-06 after 114 T2 measured a 16× fetch difference between 8888 and T8+CLUT on a
fetch-bound scene, and a 1.9× difference between 8888 and 5650.

## 9. Follow-ups

- If 5650 is adopted, [109](109-phase10-clut8-mipmaps.md) starts from a smaller resident footprint and its
  residency probe changes meaning; re-baseline there.
- 4444 for UI is separate from this policy and stays opt-in per 103.
