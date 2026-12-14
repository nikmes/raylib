# Sprint 123 (P10-S48) — N2: the native 3D path, merged first

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S48 |
| Branch / base commit | `master` @ `b73ce6fdf`; driver pspgu `b51` (planned: b50 plus the native GU entries) |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | library only: `RLPSP_NATIVE=1` stays opt-in; no default change |
| Tasks | 0/8 |

## 0. Handover

**Why this sprint.** N1 (sprint 122) put the 2D path on the driver's internals: the native archive carries
no `gl*` entry point, matrices live on the GE, and both 2D gates are byte-identical at neutral per-call
cost. N2 is the 3D half: DrawMesh, the merged run, camera projection, lighting, fog and texture
environment, with `scene_3d` as the parity gate.

**What N1 measured.** Lane B, driver `b50`: `basic_shapes` 284 and `batch_check` 613, captures
byte-identical, 4 GE draws/frame in both arms, driver binds 4 = 4, native 0.509 vs GL 0.510 µs per `rl*`
call. The backend removes GL, not CPU work: N1's per-call result was neutral.

**The scoping fact that shapes this sprint.** The shipped 3D default is **merge-first**
(`PSP_MERGE_DRAWS=1`): eligible instances are appended to a run and drawn once through
`pspguDrawMergedArraysPinned`, bypassing the per-object matrix, cull and state path. The per-object thin
path is parked and opt-in (`PSP_MERGE_DRAWS=0`). Therefore:

- **primary arm: the merged run** — the path a default 3D frame actually uses;
- **secondary arm: per-object** (`PSP_MERGE_DRAWS=0`) — the path DrawMesh takes when an instance is not
  merge-eligible;
- no claim from one arm is generalised to the other, and N2 does not re-open 093/094's merge-first
  decision. N4 owns adoption of the whole backend.

**What is still missing in the native 3D path.**

- `rlDrawVertexArray`, `rlDrawVertexArrayElements`, `rlEnableStatePointer`, `rlDisableStatePointer` are
  stubs (`platforms/rl_native.c:310-326`, `:419-421`); a baked DrawMesh therefore submits nothing.
- The `rlpsp*` lighting, fog and texture-environment entries are implemented only inside rlgl's GL
  implementation block (`src/rlgl.h:2104-2200`); under `RLPSP_NATIVE` they are undefined, so a
  `LIGHT=ge`/`FOG=linear`/`TEXENV=*` scene does not link.
- `platforms/rlpsp_mesh.c` reads `glGetFloatv(GL_PROJECTION_MATRIX / GL_MODELVIEW_MATRIX)` at `:240`,
  `:241`, `:493` and `:658`; none is defined in the native build.
- The driver's merged entries upload its CPU matrix stacks (`tools/pspgu/gl_draw.c:1771`, `:1884`) and
  `glDrawElements` does the same (`:1585`). In the native build those stacks are never written, so the
  upload would overwrite the GUM matrices the backend keeps current. Every driver entry the native path
  uses needs a **GU variant** that skips the upload, exactly as `pspguDrawArraysGU` does for 2D.

**What exists to reuse.** `platforms/rlpsp_mesh.c` (bake bounds, merge runs, pinned slots),
`pspguDrawMergedArraysPinned`, the 20-byte `PSP_BAKE_NORMAL8` layout, `rl_native_math.c` (GUM stack,
readback), `pspgu_native.h` and the rename header, and the `scene_3d` corpus with its `SCENE`, `LIGHT`,
`FOG` and `TEXENV` arms.

**Read before acting.** `docs/psp/rl-native-backend.md` (N2 row, decisions D1-D3),
`platforms/rl_native.c`, `platforms/rl_native_math.c`, `platforms/rlpsp_mesh.c:220-730`,
`src/rmodels.c:1490-1640`, `src/rcore.c` (`BeginMode3D`/`EndMode3D`), `src/rlgl.h:2090-2200`,
`tools/pspgu/gl_draw.c:1400-1900`, `psp-tests/scene_3d/`.

**Hard rules.**

- **The GL build stays the control.** Every arm runs on both builds; parity is the acceptance, timing is
  the claim.
- **No default change.** `RLPSP_NATIVE` remains opt-in; N4 decides adoption. No merge-path policy change.
- **Zero GL entry points**, still: a missing function is a link error, and any new driver entry the native
  path uses is a non-`gl*` name.
- **Pixels do not move.** `scene_3d` flat/tex/both and the light/fog/texenv arms byte-identical;
  `basic_shapes` 284 and `batch_check` 613 unchanged.
- **The driver never uploads CPU matrices on the native path.** A source audit or a symbol check must show
  the native path reaches only the GU variants.
- **No texture-format, residency or submission-model change.** N3 owns textures; N4 decides adoption.

## 1. Objective

Make `RLPSP_NATIVE=1` render the 3D corpus byte-identically through the merged path (primary) and the
per-object path (secondary), with lighting, fog and texture environment reaching the driver, the camera on
GUM, and the CPU and submission cost of both arms recorded against the GL build.

## 2. Scope

**In:** native state pointers and vertex-array/element draws; GU variants of the merged, pinned and element
draw entries; native `rlpsp*` light/fog/texenv; GUM perspective for `BeginMode3D`; replacement of the
`glGetFloatv` reads with the native matrix queries; the per-arm gates and numbers.

**Out:** texture format/residency/RTT (N3), default adoption (N4), the batch API, any change to merge
eligibility or the merge-first decision, instancing, and the 2D path already closed by N1.

## 3. Preconditions

- Clean worktree at `b73ce6fdf`; both builds compile today; the 2D gates still pass.
- A lane is free and held for the run; note which lane and record the driver content hash. Lane B unless a
  32 MB profile is needed.
- GL reference captures for `scene_3d SCENE=flat`, `SCENE=tex`, `SCENE=both`, plus `LIGHT=ge`,
  `FOG=linear`, `TEXENV=replace|decal|add`, exist or are taken in T0.
- `basic_shapes` and `batch_check` remain the regression pair: 284 / 613.

## 3b. Realignment (2026-12-14)

- N1 closed neutral on per-call cost. N2 inherits the rule: adoption needs a result outside the run spread;
  a tie is recorded as neutral, not spun.
- Merge-first is the shipped 3D model. The merged run is the primary arm; the per-object arm is measured
  because it is the fallback when merging does not apply, not because it is expected to win.
- The design's "3D baked-mesh draw with no GL state block" is read as: the merged run and the per-object
  baked draw both go through the driver without a GL state block; per-object matrix and cull counts are
  recorded for the arm that still performs them.

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T0 | **Control numbers.** GL build: `scene_3d` flat/tex/both, `LIGHT=ge`, `FOG=linear`, `TEXENV=replace/decal/add`; captures; gates 284/613; GE draws/frame and STAT/SPLIT per arm | M | — | every arm captured and archived; the numbers the native arms must match | §6 row 0 |
| T1 | **Lighting, fog and texture environment.** Implement `rlpspEnableLighting`, `rlpspLight`, `rlpspLightSpot`, `rlpspLightAmbient`, `rlpspMaterial`, `rlpspEnableFog`, `rlpspFog`, `rlpspTexEnv` in `rl_native.c` over the renamed driver entries, preserving `rln3DActive`/request scoping | M | T0 | `scene_3d LIGHT=ge`, `FOG=linear`, `TEXENV=*` native ELFs link; state reaches the driver; no `gl*` symbol | §6 row 1 |
| T2 | **DrawMesh state and draws.** `rlEnableStatePointer`/`rlDisableStatePointer` mirror GL11; `rlDrawVertexArray` flushes the batch then `pspguDrawArraysGU`; `rlDrawVertexArrayElements` flushes then a new `pspguDrawElementsGU` | M | T0 | per-object arm (`PSP_MERGE_DRAWS=0`) renders `scene_3d both` 0 diff; GE draws equal | §6 row 2 |
| T3 | **Merged runs on GUM.** Add `pspguDrawMergedArraysGU` and `pspguDrawMergedArraysPinnedGU` (same bodies, no matrix upload); switch `rlpsp_mesh.c` to them under `RLPSP_NATIVE`; replace the four `glGetFloatv` calls (three reads: P+V, append V, flush V) with `rlGetMatrixModelview`/`rlGetMatrixProjection` | M | T2 | default merged `scene_3d both` 0 diff; `MERGEHZ mismatches=0`; GE draws equal; no upload in the native path | §6 row 3 |
| T4 | **GUM perspective.** A native path for `BeginMode3D`'s perspective projection: `rlpspSetPerspective(fovy, aspect, near, far)` on `sceGumPerspective`, with push/pop preserved; orthographic stays `rlOrtho` | S | T2 | `rlGetMatrixProjection` matches the GL form within float tolerance; `scene_3d` 0 diff | §6 row 4 |
| T5 | **Lighting/fog/texenv parity.** Run the T0 arms on both builds; 0 diff per arm; gates unchanged | S | T1, T3, T4 | every arm byte-identical; 284 / 613 | §6 row 5 |
| T6 | **Gates and numbers.** Both builds: gates and all 3D arms; GE draws/frame per arm; CPU per DrawMesh call and per-frame work; binary delta; link audit | M | T1-T5 | parity exact; submissions equal; CPU outside the spread or recorded neutral | §6 row 6 |
| T7 | **Close.** Decide whether N2 supports adoption at N4; record the numbers, the GU-entry audit and the binary delta; update the design N2 row and the phase index; docs strict; commit and push | S | T6 | decision in §8; docs strict; clean tree | §8 |

### 4.1 The merged path, spelled out

A default `scene_3d` frame draws two cubes through DrawMesh. `pspGeClassifyMesh` marks them clean;
`pspMergeAppend` stores them in a run; `rlpspMergeFlush` builds world-space vertices and calls
`pspguDrawMergedArraysPinned`. The flush already avoids the per-object matrix and cull path. What it still
does today:

- `glGetFloatv(GL_MODELVIEW_MATRIX, mv)` to refuse a run built under another view (`rlpsp_mesh.c:658`);
- `glEnableClientState`/`glVertexPointer`/`glTexCoordPointer`/`glNormalPointer` to describe the run;
- `pspguDrawMergedArraysPinned`, which calls `pspguUploadMatrices()` before emitting.

Under native, the first is undefined, the second is already mapped to the driver, and the third would
replace GUM's matrices with the driver's empty CPU stacks. T3 fixes all three: matrix readback becomes
`rlGetMatrixModelview()` (both arms), and the pinned draw becomes the GU variant. The same treatment
applies to the copying entry used when the slot moves, and to `glDrawElements` for the per-object arm.

### 4.2 What "3D parity" means here

- `SCENE=flat`, `SCENE=tex`, `SCENE=both`: the same 391,734-byte capture on both builds, per arm.
- The lighting/fog/texenv arms are separate captures, not an average: a state that is scoped wrongly shows
  as a pixel diff in one arm.
- `basic_shapes` 284 and `batch_check` 613 must not move; the 2D path is the regression pair.
- A parity pass is necessary but not sufficient for adoption: the CPU and submission numbers decide at N4.

## 5. Budgets

- **Pixels:** every 3D arm byte-identical; gates 284 / 613 unchanged.
- **Submissions:** GE draws per frame equal to the GL arm in the same path (merged vs merged, per-object vs
  per-object).
- **CPU:** per-DrawMesh-call and per-frame work recorded for both arms; native lower beyond the run spread
  is an adoption candidate at N4, a tie is recorded neutral.
- **Link:** zero `gl*` entry points in the native ELF; the GL ELF unchanged.
- **Binary:** archive/ELF delta recorded; the driver archive hash moves because the GU entries are added.
- **Memory:** no new VRAM; no change to arena or list budgets.

## 5b. Profiler plan

- **Submissions:** the `sceGuDrawArray` counter on both builds, per arm; the merged arm must show one draw
  per run, not one per instance.
- **CPU:** `PSP_CALL_PROBE` around DrawMesh on both arms, plus the scene's STAT/SPLIT; report per call and
  per frame, never one as the other.
- **Matrix/cull:** per-object arm records compose and cull counts (the existing probe counters); the merged
  arm should show neither per instance.
- **Driver state:** an audit that the native path calls only `*GU` entries, and that the GL build still
  calls the uploading entries.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| A driver entry still uploads CPU matrices | GUM's matrices are overwritten and the whole 3D frame collapses | every native-reachable draw gets a GU variant; source audit plus a pixel gate | Planned |
| `glGetFloatv` left in `rlpsp_mesh.c` | the native 3D ELF does not link | replace with `rlGetMatrixModelview`/`Projection` in the shared code; both builds gate | Planned |
| Merge eligibility hides the per-object path | numbers from one arm are read as the other's | report merged and per-object separately; no cross-arm claim | Planned |
| Lighting/fog scoping differs | one arm renders lit where the other does not | keep the `rln3DActive`/request semantics identical to the GL block; the light/fog arms are per-arm captures | Planned |
| Baked 20-byte layout mismatched | wrong normals or shifted vertices, not a crash | client arrays use the exact GL11 sizes/strides; `scene_3d` 0-diff gate | Planned |
| GUM perspective differs from `glFrustum` in near/far | depth band shifts; pixels move | compare `rlGetMatrixProjection` and the capture before any timing claim | Planned |
| Stale driver archive on the device | a false A/B | `pspgu-build.sh --verify-install`, record the `b51` content hash | Planned |

## 6. Measurements

| # | Arm | Build | `scene_3d` flat/tex/both | Captures | GE draws/frame | CPU | Binary B |
|---|---|---|---|---|---|---|---|
| 0 | control | GL 1.1 | to fill | reference | to fill | to fill | — |
| 1 | light/fog/texenv | native | — | to fill | — | — | — |
| 2 | per-object | native | to fill | 0 diff | to fill | to fill | — |
| 3 | merged | native | to fill | 0 diff | to fill | — | — |
| 4 | GUM perspective | native | to fill | 0 diff | — | — | — |
| 5 | light/fog/texenv | native | — | 0 diff | — | — | — |
| 6 | final, both builds | GL / native | 284 / 613 + 3D | 0 diff | equal | to fill | to fill |

## 7. Exit criteria

- `RLPSP_NATIVE=1` builds and links with zero `gl*` entry points for the 3D arms; the GL build unchanged.
- `scene_3d` flat/tex/both and the light/fog/texenv arms are byte-identical; 284 / 613 unchanged.
- Both the merged and per-object arms pass; GE draws per frame equal; `MERGEHZ` mismatches 0.
- The native path uses only GU driver entries; no CPU matrix upload is reachable from it.
- CPU per DrawMesh call and per-frame work are recorded, and the adoption question is stated for N4.
- Docs strict; commit and push.

## 7b. Verification

- Build both arms; `psp-nm` audit for `gl*` on the native ELF and the control's non-zero count.
- Lane run: T0 arms, then the native arms; compare captures per arm with `cmp`; gates 284 / 613.
- Inspect the native link map or source for `pspguUploadMatrices` reachability; only `*GU` entries allowed.
- `mkdocs build --strict`; commit and push.

## 8. Result

Not started. The control numbers, the per-arm captures, the GU-entry audit and the adoption statement land
here when T6 closes.

## 9. Follow-ups

- **N3** owns textures: format choice, residency and cooked blobs through the native seam; RTT parity.
- **N4** takes the adoption decision with N1-N3's numbers; a neutral 3D result keeps `RLPSP_NATIVE` opt-in.
- If the merged arm is already at the GL cost, say so and stop: the backend's 3D value is then
  completeness (one renderer, no GL) rather than speed.
- The `glGetFloatv` replacement belongs to the shared merge code, so the GL build benefits from it too; a
  0-diff gate proves it did not change behaviour.
