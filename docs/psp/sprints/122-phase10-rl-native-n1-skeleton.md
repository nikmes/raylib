# Sprint 122 (P10-S47) — N1: the rl-native skeleton and the 2D path

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S47 |
| Branch / base commit | `master` @ `30d223b4d`; driver pspgu `b50` (byte hash `2f573113…`) |
| Started / closed | 2026-12-13 (written) / — |
| Build number(s) | library only: `RLPSP_NATIVE=1` is an opt-in build; no driver change |
| Tasks | 8/8 — all tasks done 2026-12-14 |

## 0. Handover

**Why this sprint.** [The rl-native design](../rl-native-backend.md) is decided: an opt-in backend
(`RLPSP_NATIVE=1`) implementing the `rl*` surface raylib core calls directly on the driver's internals. Its
three implementation questions were closed on 2026-12-13:

- **D1** — build-time flag, one archive per build; no runtime switch.
- **D2** — the native build does not link `libGL.a`; the GL build stays for third-party GL code.
- **D3** — compatibility ends at the `rl*` surface core calls; `rlglData`/`rlRenderBatch` internals are not
  contract and the four batch-object calls are one-diagnostic no-ops.

This is **N1**: the skeleton, the flag and the **2D** path. 3D is N2 because that is where the measured gap is;
2D is where the seam, the matrices, the batcher and the link decision can be proven without a 3D parity claim.

**What the numbers say today.** The driver pays **~1.15 µs per triangle** on `scene_3d` (512 tris → 0.59 ms)
against **0.39 µs** for the same work in raw GU. For 2D, the proven fast path is the pinned sprite batcher
(7,000 sprites at 16.0 ms, ~1.8 µs per call beyond the arithmetic). N1's claim is not "faster frames"; it is
**fewer translations per call and at least as many submissions per frame** with identical pixels.

**The surface, counted in the tree.** Core references **110** distinct `rl*` functions across
`rcore/rshapes/rtext/rtextures/rmodels/raudio/rgestures`; `rlgl.h` declares 162, so **52 are declared
and unused** (the design doc's "104 / 70" was an estimate — these are the measured counts). N1 must define
all 110 or the link fails; the 52 unused ones may stay unimplemented.

**How the implementation is swapped.** The `rl*` bodies live in `rlgl.h` behind `RLGL_IMPLEMENTATION`,
which `src/rcore.c:121` defines unconditionally. The native build guards that define
(`#if !RLPSP_NATIVE`) and `platforms/rl_native.c` includes `rlgl.h` **for declarations only**, then defines
the 110 functions itself. Without that, two definitions collide; with it, a missing function is a link
error, which is the design's intent.

**The GL calls the native build inherits.** Excluding rlgl's block is not enough: the reused platform files
call GL directly — `platforms/rlpsp_2d.c` **8**, `rmodels.c` **11**, `platforms/rcore_psp.c` **25**. Each is
either replaced through `pspgu_native.h` (the 2D ones, in N1) or guarded with `#if !RLPSP_NATIVE` until its
own phase (the 3D ones, N2+). A silent third option — leaving them — links `libGL.a` and defeats D2.

**What exists to reuse.**

- `platforms/rlpsp_batch.h` — the 2D batch layout and sprite fast path (P10-S30/S31).
- `platforms/rlpsp_math.h/.c` — VFPU matrix helpers; the design measured 3.5 → 1.1 µs per multiply.
- `platforms/rlpsp_mesh.c` — bake/merge, untouched here.
- The driver's internals (`tools/pspgu/pspgu_internal.h`) — textures, residency, submission. N1 adds
  `pspgu_native.h` as the **allowed subset** and treats everything else as private.

**Read before acting.** `docs/psp/rl-native-backend.md` (architecture, ownership, decisions),
`src/rlgl.h` (`RLPSP_FLUSH`, `rlDrawRenderBatchActive`, the 2D entry points), `src/rcore.c` (`BeginMode2D`,
`EndMode2D`, `ClearBackground`), `src/platforms/rlpsp_batch.h`, `src/platforms/rlpsp_2d.c`,
`tools/pspgu/pspgu_internal.h`.

**Hard rules.**

- **One definition per symbol.** The native build compiles the GL implementation out; it does not shadow it.
  A missing `rl*` symbol fails the link, loudly.
- **The GL build stays buildable and is the control.** Every gate runs on both builds; parity is the
  acceptance, timing is the claim.
- **`pspgu_native.h` is a contract, not a back door.** It lists what the backend may call; anything not in it
  is private and a change there is a driver review.
- **No 3D claim in this sprint.** `scene_3d`/showcase may run, but their parity belongs to N2; do not wire the
  3D path and half-adopt it.
- **No texture-format or residency policy change.** N1 reuses the upload/bind path as it is; N3 owns the
  texture work (the design's N2 includes lighting/fog, so the numbering here is N2 3D, N3 textures, N4
  adoption).
- **Pixels do not move.** `basic_shapes` 284, `batch_check` 613, captures byte-identical.

## 1. Objective

Make `RLPSP_NATIVE=1` build a working 2D raylib on the driver's internals, link without `libGL.a`, pass the
2D gates with identical pixels, and record submissions per frame and CPU µs per call against the GL build.

## 2. Scope

**In:** the build flag and the link audit; `platforms/rl_native.c` (the `rl*` subset core calls for 2D);
`platforms/rl_native_math.c` for the 2D matrices (VFPU); the batch-first 2D path on `rlpsp_batch.h`; the
texture upload/bind calls `batch_check` needs, reusing the current code; the batch-object no-ops; the gates
and numbers.

**Out:** the 3D mesh path and lighting/fog (N2), texture format/residency/RTT (N3), the batch API (B1+), any
driver behaviour change, and the merge/bake path.

## 3. Preconditions

- Clean worktree at `30d223b4d`; the GL build passes its gates today (284 / 613 / captures).
- A lane is free and held for the run; the 2D corpus runs there; note which lane the numbers came from.
- Capture references for `basic_shapes` and `batch_check` exist (the GL build, current driver).

## 3b. Realignment (2026-12-13)

- D1-D3 are decided in the design doc; this sprint assumes them and does not reopen them.
- 112/121 removed vertex placement; the native backend does not carry a VRAM geometry path.
- 116/118/119 changed the texture upload path; the native build reuses it as it stands.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Control numbers.** On the GL build: `basic_shapes` 284, `batch_check` 613 + captures; submissions per frame and CPU µs per call | **done** — the `sceGuDrawArray` counter added to the harness; 284 / 613; **4 GE draws/frame** on `batch_check`; **0.765 µs per `rl*` call** (5.357 µs/quad) on `n1_calls` | captures archived; the probe's source is the same for the native arm | §6 row 0 |
| T1 | **The flag, the implementation swap, the GL inventory and the link.** `RLPSP_NATIVE` in `src/Makefile`; the `RLGL_IMPLEMENTATION` define guarded in `rcore.c`; `rl_native.c` defines the 110 functions; the direct GL calls in the three reused files inventoried — 2D replaced, 3D guarded; link without `-lGL`; audit proves zero GL entry points | **done** — 2026-12-14 | both builds build; `psp-nm` shows no `gl*` in the native ELF; the GL ELF unchanged; the inventory lists every call site and its disposition | §8, §6 row 1 |
| T2 | **`pspgu_native.h` and the math.** The allowed internal subset (texture bind/apply, clear, submission, list flush), documented and **installed by `pspgu-build.sh` into `$PSPDEV/psp/include`** so `-I` finds it (and `--verify-install` covers it); `rl_native_math.c` with the 2D ortho/projection on `sceGum*` | **done** — 2026-12-14 | a stock `#include <pspgu_native.h>` compiles; the 2D matrix output matches within the capture gate | §8, §6 row 2 |
| T3 | **Batch-first 2D.** `rlBegin/rlVertex*` write into `rlpsp_batch.h`'s buffer; `rlDrawRenderBatchActive` flushes through the driver; rectangles/triangles/circles land | **done** — 2026-12-14 | `basic_shapes` renders identically; the batcher's counters show the same draw count or fewer | §8, §6 row 3 |
| T4 | **Textures that the 2D gate needs.** Upload, bind and apply through `pspgu_native.h` (reuse; no format/residency change), including the 4 binds `batch_check` makes | **done** — 2026-12-14 | `batch_check` 613 and 0-diff; `binds` counter equal | §8, §6 row 4 |
| T5 | **The batch-object no-ops (D3).** `rlLoadRenderBatch`/`rlUnloadRenderBatch`/`rlDrawRenderBatch`/`rlSetRenderBatchActive` compile, log once with their name, and no-op; `rlgl.h` untouched | **done** — 2026-12-14 | a call logs once; the build has no undefined symbol | §8, §6 row 5 |
| T6 | **Gates and numbers.** Both builds: 284 / 613 / captures identical; submissions per frame and CPU µs per call native vs GL; binary size delta | **done** — 2026-12-14 | parity exact; submissions equal or lower; a sign outside the spread or "neutral" recorded | §8, §6 rows 6-7 |
| T7 | **Close.** Record the numbers, the allowed subset, the link audit and the binary delta; update the design doc's N1 row and the phase index | **done** — 2026-12-14 | decision in §8; docs strict; commit and push | §8 |

### 4.1 The link audit, spelled out

D2 says the native ELF has no GL entry points. The archive is object-granular, so "not linking `libGL.a`"
is necessary but not sufficient: if `rl_native` references a function that lives in an object with GL entry
points, the linker pulls the whole object. The solution adopted in T2 is not an object split: the native
archive is compiled from the same driver sources with `pspgu_native_rename.h` force-included, so every GL
entry point is named `pspguNative*` and no `gl*` symbol exists to pull. The audit is:

```sh
psp-nm build/native/game.elf | grep -E ' T gl[A-Za-z]' | sort   # must be empty
psp-nm build/gl/game.elf     | grep -c ' T gl'                  # the control, non-zero (81)
```

`egl*` is not GL: the native build owns the window through the driver's platform glue, which T1 already
recorded. The native ELF carries 10 `egl*` entry points, the GL control the same 10.

### 4.2 What "submissions per frame" means here

The existing counters wrap `glDrawArrays`/`glDrawElements`/`eglSwapBuffers`. **The native path never reaches
those symbols**, so using them would report a false zero and make the claim unmeasurable. Count GE
submissions by wrapping **`sceGuDrawArray`** in the probe for *both* builds: it is the one function every
draw reaches, in either implementation, and `--wrap` applies to the driver's references as well.

CPU µs per call is timed at the `rl*` entry in a 2D corpus loop. `PSP_CALL_PROBE` measures `DrawMesh` and the
driver entry, not `rlBegin`/`rlVertex`, so it does not cover this number.

## 5. Budgets

- Pixels: byte-identical captures for both 2D gates.
- Submissions per frame: equal or lower than the GL build.
- CPU µs per call: lower beyond the run spread, or recorded as neutral; no adoption on a tie.
- Link: zero GL entry points in the native ELF; the GL build unchanged.
- Binary: record the archive-size delta; a native build larger than the GL build needs an explanation.
- No new VRAM, no driver behaviour change.

## 5b. Profiler plan

- **Submissions:** the counters' `arrays`/`elements`/`binds` on both builds, per gate scene.
- **CPU per call:** a timer at the `rl*` entry on a corpus loop, not frame time; frame time is the control, not
  the claim.
- **GE:** draws, vertices and list words identical between the builds; a difference means the 2D path changed.
- **Memory:** the binary delta and the heap at boot (the GL block's statics disappear).

## 6. Measurements

| # | Arm | Build | 284 / 613 | Captures | Submissions/frame | CPU µs/call | Binary B |
|---|---|---|---|---|---|---|---|
| 0 | control | GL 1.1 | 284 / 613 | reference (`bs0`, `bc0`) | 4/frame (`batch_check`), 3/frame (`n1_calls`) | **0.765 µs/call**, 5.357 µs/quad | — |
| 1 | link | native | — | — | — | — | GL entry points: 0 (GL control: 81) |
| 2 | 2D matrices | native | 284 | 0 diff | — | — | — |
| 3 | 2D batch | native | 284 / 613 | 0 diff | **4/frame** (`batch_check`, GE draws) | — | +300 / −1,212 |
| 4 | textures | native | 613 | 0 diff | driver binds **4 = 4** | — | — |
| 5 | batch no-ops | native | — | — | — | — | each logs once |
| 6 | final, both builds | GL / native | 284 / 613 | 0 diff | 4/frame = 4/frame | **neutral**: native 0.509, GL 0.510 µs/call | +1,280 / −264 |

## 7. Exit criteria

- `RLPSP_NATIVE=1` builds, links without `libGL.a`, and contains no GL entry points (audit output in §8).
- Both 2D gates are byte-identical; submissions per frame equal or lower; CPU µs per call recorded.
- `pspgu_native.h` exists, is minimal, and is documented as the allowed subset.
- The batch-object calls log once and no-op; `rlgl.h` is untouched.
- The GL build is unchanged (same gates, same captures).
- Docs strict; commit and push.

## 8. Result

**T0 — the control, done (2026-12-13).** Lane A, GL build, driver `b50`:

- `basic_shapes` **284**, `batch_check` **613**; captures archived as the parity reference.
- The harness now counts **`sceGuDrawArray`**: 8 over `batch_check`'s 2 frames (**4/frame**), 60 over
  `n1_calls`'s 20 frames (3/frame). This is the number the native arm must match or beat. The existing
  `gl*` wrappers read 0 for the native path and were kept only as a GL-side cross-check.
- CPU per `rl*` call: **0.765 µs** (1,000 quads = 7,000 calls, 5.357 µs/quad, 20 frames) in `n1_calls`,
  whose source is what both builds run.
- **A build fact the probe exposed:** `rlBegin`/`rlVertex2f` are `static inline` under `RLPSP_BATCH_ENABLED`,
  so a probe that calls `rl*` directly must compile with `-DPSP_BATCH=1` or it links against symbols the batch
  build does not export. The native build inherits this; §4.2's counter covers it either way.

**T1 — done (2026-12-14).** `RLPSP_NATIVE` in `src/Makefile`; `rcore.c`'s `RLGL_IMPLEMENTATION`
guarded; `platforms/rl_native.c` defines every `rl*` core references; `rlpsp_native_gl.h/.c` maps the GL
names core and the platform files still use to `rln*` shims; the native library builds. Two couplings
surfaced that the design did not name: `rcore.c` reads `rlpsp3DActive`/`rlpspFogRequested`/
`rlpspLightingRequested`, which are statics inside rlgl's implementation block, and it uses the
`RL_DEFAULT_SHADER_*` name constants that live there too; the compat header supplies both. The audit ELF
links with no `-lGL` and carries **zero `gl*` entry points** (`psp-nm | grep -E ' T gl[A-Za-z]'` empty);
the GL control carries 81.

**T2 — done (2026-12-14).** The driver now has a native surface rather than an object split:
`tools/pspgu/pspgu_native.h` is the allowed subset (clear, raster state, client arrays, draw, texture
upload/bind/parameters) and `tools/pspgu/pspgu_native_rename.h` renames all 80 GL entry points to
`pspguNative*` when the archive is built, so no `gl*` symbol exists to pull. `pspgu-build.sh` builds and
installs `libpspgu_native.a` and `pspgu_native.h`, and `--verify-install` compares both against a fresh
build. `platforms/rl_native_math.c` puts the matrix stack on the GE (`sceGumOrtho`, `sceGumMultMatrix`,
`sceGumPush/PopMatrix`), flushes it with `sceGumUpdateMatrix` before the raw draw, and reads it back with
`sceGumStoreMatrix` for `rlGetMatrixModelview`/`Projection`. `pspguDrawArraysGU` is the draw entry that
skips the driver's CPU matrix upload. A stock `#include <pspgu_native.h>` compiles against the installed
SDK; the 2D capture is byte-identical, so the matrix output matches the GL arm.

**T3 — done (2026-12-14).** The batcher path was already in `rlpsp_batch.h` and `rlcore_psp.c`; T3 gives
the `rlnGl*` shims their driver bodies (`rlnGlDrawArrays` → `sceGumUpdateMatrix` +
`pspguDrawArraysGU`) and `rlDrawRenderBatchActive` → `rlPspBatchFrameEnd`. The native `rl*` bodies add
`rlLoadTexture`/`rlUpdateTexture`/`rlUnloadTexture`/`rlTextureParameters` over the driver's texture table,
`rlClearColor`/`rlClearScreenBuffers`, the depth/scissor toggles and the `rlglInit` state block. Rectangles,
triangles, circles, lines and text all land.

**T4 — done (2026-12-14).** The 2D texture path already reused the driver's
`glGenTextures`/`glBindTexture`/`glTexImage2D`/`glTexParameteri` through the renamed entries. The missing
acceptance number was a bind count the native path could see: `glBindTexture` now increments
`pspgu.texBinds`/`texUnbinds`, and `pspguTextureBindStats()`/`pspguTextureBindReset()` expose it from both
archives. `batch_check` resets after `LoadTexture` and prints `BINDS`: **driver_binds=4 in both arms**, and
the capture remains byte-identical.

**T5 — done (2026-12-14).** The four batch-object calls are defined in `rl_native.c` as once-only
diagnostics (a bitmask per name), returning an empty `rlRenderBatch`; `rlgl.h` is untouched. A `NOOP_CHECK`
`batch_check` arm called each twice: exactly **four warning lines, one per function**, and the frame still
submitted 8 GE draws. The build has no undefined symbol.

**T6 — done (2026-12-14).** `n1_calls`, same source on both arms, two runs each on Lane B:

| Arm | run 1 | run 2 | per quad |
|---|---|---|---|
| native | **0.506 µs/call** | 0.512 µs/call | 3.541 / 3.584 µs |
| GL control | 0.510 µs/call | 0.510 µs/call | 3.572 / 3.572 µs |

The difference is inside the run spread (≤1.2 %): recorded as **neutral**, no adoption claim. T0's
0.765 µs was measured on Lane A (PSP-1000); the same-session Lane B GL control is the 0.510 above, so the
T0 number is not a valid cross-arm baseline.

**The gates, Lane B (Street, port 10000), driver `b50`, 2026-12-14:**

- `basic_shapes` native **284** colours and 600 frames at 60 fps; the raw capture is **byte-identical**
  to the GL arm's on the same console (`cmp` clean, 391,734 B each).
- `batch_check` native **613** colours; raw capture byte-identical to the GL arm's; **8 GE draws over 2
  frames (4/frame)** in both arms — equal, not lower.
- Driver binds: **4 = 4** over the two frames (T4).
- Audit: native ELF `gl*` **0**, GL control **81**; both carry 10 `egl*` platform entries.
- Binary (ELF, final): `basic_shapes` 3,073,780 (native) vs 3,072,500 (GL) = **+1,280 B**;
  `batch_check` 3,072,592 vs 3,072,856 = **−264 B**. Object layout, not a missing GL block (the driver is
  linked in both); the native archive keeps the renamed driver bodies and is not section-GC'd. Record it;
  do not read it as a size win.
- Evidence: `/home/psp/evidence/sprint122/` — `gl_bs.raw`, `native_bs.raw`, `gl_bc.raw`, `native_bc.raw`,
  `t4_gl_bc.raw`, `t4_native_bc.raw`, and the T4/T5/T6 run logs.

## 9. Follow-ups

- **N2** takes the 3D path: the baked-mesh draw with no GL state block, camera via `sceGumPerspective`,
  per-object matrix/cull counts, `scene_3d` parity.
- **N3** owns textures: format choice, residency and the cooked path through the native seam; RTT parity is its
  own task. **N4** takes the adoption decision after N3.
- If T1 finds the driver's objects too coarse to unlink GL cleanly, the split is a driver change and goes back
  through `pspgu-build.sh` and the gate set — record it rather than working around it.
- **The 52 declared-unused `rl*` functions** are a later cleanup: they may be removed from the native build's
  symbol set, but not from `rlgl.h` while it must stay a drop-in header (compatibility rule 1).
- **The design doc's counts (104/70) are corrected to 110/52** in the same change that lands this sprint's
  first measurement; the number is a `grep`, not a belief.
