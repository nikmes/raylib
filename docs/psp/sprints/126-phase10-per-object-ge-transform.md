# Sprint 126 (P10-S51) — the per-object GE-transform path

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S51 |
| Branch / base commit | `master` @ `eded119c5`; driver pspgu `b53` (b54 if T1 adopts the clean-skip default) |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | library/driver only if the per-object arm wins the A/B |
| Tasks | 0/6 |

## 0. Handover

**Why this sprint.** The rl-native backend is at parity with GL, but M3D — a direct-to-GE engine on the same
console — is ~2× faster on the same 400-cube scene. Re-confirmed 2026-12-14 (Street, same binary):

| arm | work | avg | fps |
|---|---|---|---|
| M3D 400 cubes | **9.981 ms** | 16.680 | 60.0 |
| ours GL | 19.575 ms | 33.419 | 29.9 |
| ours native (merged) | 22.406 ms | 33.423 | 29.9 |

The gap is not the GE and not the sync; it is the **per-instance CPU path**. `m3d-lessons.md` already
identified it and wrote the fixes as R1-R3:

- **R1** — the classifier already proves a whole object inside the guard band, but only the merged path
  acts on it. Per-object draws still run the ~47 µs clip scan. The hint exists (`pspguSetCleanHint`);
  the skip is compiled behind `PSPGU_CLEAN_HINT=0`.
- **R2** — the per-call surface: a composed MVP per draw, redundant pointer/texture state, a matrix
  upload/update per draw.
- **R3** — do not CPU-expand what the GE can transform: baked geometry, one GUM model matrix per object,
  `sceGumDrawArray`-shaped submission. Merge stays as a bonus for genuinely uniform runs.

This sprint implements those three on the **per-object arm** (`PSP_MERGE_DRAWS=0`) and decides whether the
3D default moves from merge to per-object.

**What exists to reuse.** `pspGeClassifyMesh` (exact clean/dirty/cull answer, proven in 078), the baked
20-byte mesh (`pspGePack`, `PSP_BAKE_NORMAL8`), GUM matrices and the cached P/V/MVP in
`rl_native_math.c`, the driver's `pspguSetCleanHint`/`pspguCleanSkip`, the native
`pspguDrawElementsGU`, and the N4 swap/phase instruments.

**Read before acting.** `docs/psp/phases/10-3d-advanced/m3d-lessons.md` (§2-§6 and §10),
`src/rmodels.c:1490-1640` (DrawMesh, hint around per-object draws),
`src/platforms/rlpsp_mesh.c` (`pspGeClassifyMesh`, bake, merge),
`tools/pspgu/pspgu_internal.h:186-191,428-440` (`PSPGU_CLEAN_HINT`, `pspguCleanSkip`),
`tools/pspgu/gl_draw.c` (`drawElementsImpl`, clip path), `platforms/rl_native_math.c` (MVP cache).

**Hard rules.**

- **Pixels do not move.** Every per-object arm is compared against the merged/GL captures; the clip skip
  is accepted only at 0 diff, including objects that cross the guard band.
- **The classifier stays the authority.** R1 trusts an existing decision; it does not replace it with a
  heuristic.
- **Merge is not deleted.** It remains the path for uniform runs and the control; the sprint decides the
  default, not the existence.
- **One lane, one session.** Record the lane and driver for every number; compare against M3D on the same
  lane.
- **No new renderer.** The work is in the driver's per-object entry, the raylib call surface and the
  native backend; no second GE layer.

## 1. Objective

Make the per-object 3D path as cheap per instance as a direct-GE engine: skip the clip scan for clean
meshes, thin the per-call state and matrix work, draw baked geometry under one GUM model matrix, and decide
— on a same-lane A/B — whether per-object replaces merge as the 3D default.

## 2. Scope

**In:** the clean-skip default and its A/B; per-call MVP/matrix epoch; per-object state reduction; the
baked per-object draw entry (native and GL); the per-object 400/800-cube A/B; the default decision.

**Out:** new texture/format/residency policy, RTT changes, the 2D batcher, the batch API, and any change
to the classifier's correctness rules. R4/R5 from `m3d-lessons` (arena wall, cheaper cull) are follow-ups
unless a measurement pulls them in.

## 3. Preconditions

- Clean worktree at `eded119c5`; both builds and the full N1-N4 gate set pass.
- A lane is free and held; the M3D reference must be re-run on the same lane (Street numbers in §0 are
  Street; PSP-1000 is ~1.55× slower).
- The prebuilt M3D `20_BENCH_3D` binary and `files/plasmacube.ply` are staged for the reference run.
- Build both `libraylib.a` arms with `PSP_MERGE_DRAWS=0` for the per-object pass and rerun the control with `=1`; the showcase itself needs no source change.

## 3b. Realignment (2026-12-14)

- N4 closed opt-in because the native arm inherited merge-first CPU expansion; this sprint targets that
  path, not the backend seam.
- The N4 instrument is mandatory: work vs swap separated, phase probes available, two runs per point.
- The target is measured: M3D 9.981 ms work at 400 cubes on the Street. "As fast as M3D" is the stretch;
  "beats the merged path and GL on the same lane" is the minimum for a default change.
- **R3 is already true on the per-object arm**: baked 20-byte geometry and a GUM model matrix are in place;
  T3 verifies the shape and removes residual CPU/state work, it does not add a renderer.

## 3c. Files touched

| File | Change |
|---|---|
| `tools/pspgu/pspgu_internal.h` | `PSPGU_CLEAN_HINT` default; version bump to `b54` |
| `tools/pspgu/gl_draw.c` | verify the clean skip in both entries; no new draw path expected |
| `src/rmodels.c` | skip redundant texture/pointer/colour state on the per-object path |
| `src/platforms/rl_native.c`, `rl_native_math.c` | MVP reuse; state/epoch tracking if needed |
| `src/Makefile` | `PSP_MERGE_DRAWS` default if per-object wins |
| `psp-tests/samples/psp/psp_showcase/Makefile` | per-object arm already via `PSP_MERGE_DRAWS=0` |
| `psp-tests/clip_probe/Makefile`, `main.c` | edge-object arm (`MESH3D=1`, `EDGE_X`) |
| `docs/psp/sprints/126-...` | result, per-call table, default decision |

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T0 | **Baseline the per-object arm.** Both builds with `PSP_MERGE_DRAWS=0`: showcase 400/800 cubes work/swap and `PHASE`; `CALLPROBE` per DrawMesh; M3D reference on the same lane. Compare with the merged arm and GL | M | — | baseline table with per-call and per-frame numbers; same-lane M3D row | §6 row 0-1 |
| T1 | **R1 clean-skip default.** Enable `PSPGU_CLEAN_HINT` by default (a driver version bump; the skip is already wired in `drawArraysImpl` and `drawElementsImpl` at `gl_draw.c:1483,1649`), keep `PSPGU_CLEAN_HINT=0` and `PSPGU_NO_CLIP=1` as controls, and verify `clean_skips` increments | M | T0 | clean per-object draws skip the scan (`clean_skips>0`); work cut; 0 diff; `clip_probe MESH3D` edge cases still clipped | §6 row 2 |
| T2 | **R2 thin call surface.** Reuse the cached P×V/MVP; skip the per-object `rlEnableTexture` when the texture is unchanged, the vertex/UV/normal pointer setup when the baked mesh is unchanged, and `glColor4ub` when the material colour is unchanged (`rmodels.c:1515,1578,1586-1606`); keep the matrix epoch only where it avoids a real upload | M | T1 | `CALLPROBE` self/state cost down; 0 diff | §6 row 3 |
| T3 | **R3 baked per-object GE transform.** The per-object path is already baked 20-byte geometry with a GUM model matrix (`rlDrawVertexArrayElements` → `pspguDrawElementsGU`); verify it against `sceGumDrawArray`, remove any residual CPU expansion/state, and keep merge untouched | M | T2 | per-object 400/800 work; 0 diff vs merge/GL | §6 row 4 |
| T4 | **Same-lane A/B and default decision.** Merged vs per-object at 400/800 (work, GE draws, captures); decide whether `src/Makefile`'s `PSP_MERGE_DRAWS` defaults to 0 or stays 1; run the full gate set on the chosen default | M | T3 | one default chosen on numbers; full gates on it; the other remains an arm | §6 row 5 |
| T4 | **Same-lane A/B and default decision.** Merged vs per-object at 400/800 (work, GE draws, captures); decide whether `PSP_MERGE_DRAWS` defaults to 0 or stays 1; run the full gate set on the chosen default | M | T3 | one default chosen on numbers; full gates on it; the other remains an arm | §6 row 5 |
| T5 | **Close.** Record the per-call/per-frame table, the M3D comparison and the default decision; update the design, phase index and sprint index; docs strict; commit and push | S | T4 | decision in §8; docs strict; clean tree | §8 |

### 4.1 The per-object path, spelled out

Today a per-object `DrawMesh` costs: classify (~13-22 µs), clip scan (~47 µs for a submitted draw), matrix
compose + `rlMultMatrixf`/GUM update, pointer and texture state, then the driver draw. M3D's equivalent is
a GUM model matrix and one `sceGumDrawArray` from a baked buffer (~19 µs total).

The sprint removes the avoidable parts in this order:

1. **Clip scan** — when `pspGeClassifyMesh` says clean, `pspguSetCleanHint(1)` must actually skip the
   scan. The skip is already wired in both draw entries (`gl_draw.c:1483` arrays, `:1649` elements); only
   the `PSPGU_CLEAN_HINT` default is off. The scan's output is what the classifier already proved; the
   `clip_probe MESH3D` edge-object arm proves it did not overreach.
2. **State/matrix** — one MVP per object, reused by the draw; a matrix epoch invalidated only by camera
   or model changes; no re-binding of a texture/pointer set that did not change.
3. **Submission shape** — the native per-object entry composes the model matrix on GUM and draws the
   baked buffer; the CPU merge expansion is not used. The GL arm keeps the driver path but benefits from
   R1/R2.

### 4.2 What the A/B decides

- **Merged (current default):** two draws for 400 cubes, CPU expansion ~55 µs/cube, classification per
  instance.
- **Per-object (candidate):** 400 draws, GE transform, ~19 µs/cube target, no clip scan for clean
  objects.

The decision is on work and the frame ceiling, not draw count: GE submission is cheap (0.5 µs/draw from
114), and M3D shows 400 draws at 60 fps. The chosen default must pass the full gate set; the other arm
stays buildable.

## 5. Budgets

- **Pixels:** per-object 400/800 captures byte-identical to the merged/GL references; full gates 0 diff.
- **Work:** per-object 400-cube work at or below the merged arm and, on the Street, within 10 % of M3D's
  9.981 ms; if not, record the residual and do not change the default.
- **Per-call:** target ≤ 30 µs/call, stretch M3D's ~19 µs.
- **Submissions:** 400 draws is acceptable if the GE time stays below the CPU build; record both.
- **Link:** zero `gl*` in the native ELF; GL control unchanged.
- **Memory:** baked geometry only; no new arena or VRAM reservation.

## 5b. Profiler plan

- **Per-call:** `PSP_CALL_PROBE` with `PSP_MATRIX_PROBE` (cull/compose/mult/state/driver) on both builds.
- **Per-frame:** N4 `PHASE` (HUD / begin3d / ground / cubes / end3d / end) at 400 and 800.
- **GE:** the `sceGuDrawArray` counter and the driver list/display waits; work vs swap.
- **Reference:** M3D `20_BENCH_3D` on the same lane, same frame count.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| Clean skip hides a real clip | a triangle at the guard band disappears or distorts | `clip_probe MESH3D` edge arm, `PSPGU_NO_CLIP=1` control, 0-diff gate | Planned |
| Clean skip only affects `GU_TRIANGLES` | lines/points still scan; the win is triangle-only | record the scope; the cube scene is triangles | Accepted |
| Per-object driver overhead is larger than M3D's | 400 draws cost more than the saved CPU | measure GE submission and list bytes; the A/B decides | Planned |
| Matrix epoch misses a change | stale matrices, moving geometry | invalidate on every matrix path; `PSP_MATRIX_PROBE` and 0 diff | Planned |
| Default switch breaks apps that rely on merge | regressions outside the showcase | full gate set on the chosen default; merge stays buildable | Planned |
| Lane mismatch with the M3D reference | a false comparison | re-run M3D on the chosen lane in T0; record lane | Planned |
| R1 adoption changes driver behaviour | a stale driver on a device | version bump, `pspgu-build.sh --verify-install`, record the hash | Planned |

## 6. Measurements

| # | Arm | Per-call µs | 400 work | 800 work | GE draws | Captures |
|---|---|---|---|---|---|---|
| 0 | M3D reference (same lane) | ~19 (reference) | 9.981 (Street) | 15.93 | 400 | — |
| 1 | ours per-object baseline | to fill | to fill | to fill | 400 | reference |
| 2 | + R1 clean skip | to fill | to fill | to fill | 400 | 0 diff |
| 3 | + R2 thin surface | to fill | to fill | to fill | 400 | 0 diff |
| 4 | + R3 GE transform | to fill | to fill | to fill | 400 | 0 diff |
| 5 | merged control | to fill | 19.575 (GL) / 22.406 (native) | to fill | 2 | 0 diff |

## 7. Exit criteria

- Clean per-object draws skip the clip scan with 0 diff, including the edge object.
- Per-object 400/800 work is measured against the merged arm and against M3D on the same lane.
- The 3D default is decided on those numbers; the chosen arm passes the full gate set; the other stays
  buildable.
- Zero `gl*` if the native arm remains in the decision; docs strict; commit and push.

## 7b. Verification

- Both builds, `PSP_MERGE_DRAWS=0` and `=1`; two runs per point; captures compared with `cmp`.
- Edge-object clip arm, `PSPGU_CLEAN_HINT=0` and `PSPGU_NO_CLIP=1` controls.
- M3D reference re-run on the same lane/console; record the lane.
- `mkdocs build --strict`; commit and push.

## 8. Result

Not started. The per-call/per-frame table, the M3D comparison and the merge-vs-per-object decision land
here.

## 9. Follow-ups

- R4 (arena wall) and R5 (cheaper cull) remain available if the per-object arm exposes them.
- If per-object wins, the merged path becomes the uniform-run fast path and is measured, not removed.
- A default change is recorded in the phase index and the design; if not, the measurement is the record.
- psp-forge was checked as an architectural reference only; no code or benchmark data is imported.
