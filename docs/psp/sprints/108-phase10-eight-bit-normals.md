# Sprint 108 (P10-S34) — 20-byte world vertices with 8-bit normals

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S34 |
| Branch / base commit | `master` @ `ae481762`; driver pspgu `b42` |
| Started / closed | 2026-12-06 (started) / — |
| Build number(s) | driver bumped by this sprint; library `libraylib.a` rebuilt |
| Tasks | 2/7 — T0 and T1 done; T2-T6 open |

## 0. Handover

**What the references do.** Both PSP renderers we are borrowing from pack a world vertex into 20 bytes and
give the GE an 8-bit normal:

- Portal64 — `src/graphics/psp/psp_vertex.h`: `PSP_VERTEX_FORMAT_* = GU_TEXTURE_32BITF | GU_COLOR_8888 |
  GU_NORMAL_8BIT | GU_VERTEX_16BIT | GU_INDEX_16BIT | GU_TRANSFORM_3D`, positions s16 scaled by 32768.
  `src/system/psp/display_psp.c` notes the GE is happiest with a 16-byte-multiple stride.
- OpenStrike — `ports/pocket3d/domain/crates/pocket3d-gu/src/world.rs`: `WORLD_VTYPE = TEXTURE_32BITF |
  COLOR_8888 | VERTEX_16BIT | INDEX_16BIT | TRANSFORM_3D`; `world.rs:253` records the GE's own rule,
  "The GE normalizes 16-bit positions to [-1,1) in 3D mode (÷32768)", which is why both bake a unit-scale
  model matrix.

`GU_NORMAL_8BIT` exists in our toolchain (`/home/psp/pspdev/psp/sdk/include/pspgu.h:85`); nothing is invented.

**What we do.** `src/platforms/rlpsp_mesh.c:750` `pspGePack()` bakes an object-space mesh at **stride 28**:

| field | offset | bytes |
|---|---|---|
| texcoord f32×2 | 0 | 8 |
| normal f32×3 | 8 | 12 |
| position s16×3 | 20 | 6 (+2 pad to 28) |

The normals are written as **f32 multiplied by `S = 32768/K`** (`rlpsp_mesh.c:797-800`), and the baked buffer
is drawn through the ordinary client-state path in `src/rmodels.c:1584-1595`:
`glVertexPointer(3, GL_SHORT, pg->stride, pg->verts + 20)`, `glTexCoordPointer(..., +0)`,
`glNormalPointer(GL_FLOAT, pg->stride, pg->verts + 8)`. The driver's layout (`tools/pspgu/gl_draw.c:68-80`)
reserves 12 bytes for any normal and `guVertexFormat()` emits only `GU_NORMAL_32BITF` (`gl_draw.c:1312`).

It is worse than "unsupported": `arraysSupported()` (`gl_draw.c:44-60`) requires
`arrNormal.type == GL_FLOAT` and **skips the draw** on anything else, so a `GL_BYTE` normal is rejected at
classification, not merely mis-encoded. There is no baked-mesh draw entry of its own; the buffer is consumed
by `glDrawArrays`/`glDrawElements` and the direct-layout check (`isDirectLayout`, `gl_draw.c:90+`) hands the
pointer to the GE without repacking.

**The mechanism — and a stale comment in our own code.** Our bake pre-multiplies the normal by `S` because the
comment at `rlpsp_mesh.c:794-796` says "the GE's normal transform is the inverse-transpose, so a unit normal
would come out divided by S". That is not what the GE does. It transforms normals by the **WORLD matrix itself,
with no inverse transpose, and never renormalises**; the lighting dots are then **divided by |N|**, so a
uniform scale in WORLD is harmless (`ge-arithmetic.md:142-144` `[measured by the PPSSPP team on a PSP]`;
also `rendering.md:104-106`). Two consequences:

1. The existing pre-multiply is **redundant for lighting** — it is cancelled by the |N| division — and harmless.
2. An 8-bit **unit** normal is safe. The bake scale and the s8 decode scale both cancel in |N|, so the byte can
   hold the plain unit normal (`round(n·127)`); the only thing that needs proving is that the lit result is
   unchanged, not how the GE scales it.

The stale comment is a real defect (it states a false mechanism and justifies code that no longer needs it);
this sprint corrects the comment and leaves the multiply alone, since removing it is a separate, unmeasured
change.

**Why it matters.** On a lit mesh the 12-byte normal is 43 % of the vertex. Ten bytes saved per vertex is a
36 % smaller vertex stream; P10-S15 T2 measured 0.171 ms for an s8-position arm, so the frame-time ceiling here
is small — but the memory and the cache footprint on a 32 MB PSP-1000 are not.

**Read before acting**, in this order:

1. `src/platforms/rlpsp_mesh.c` — `pspGePack()` (:750-830), `pspGe`/`PspGeMesh`, `pspGeKey`, `pspGeRemove`,
   and the `model` matrix it stores.
2. `src/rmodels.c:1490-1600` — the baked-mesh branch: the `pg` lookup, the matrix composition, and the four
   `gl*Pointer` calls that define the layout.
3. `tools/pspgu/gl_draw.c` — `arraysSupported()` (:44-60), `vertexLayout()` (:68-80), `isDirectLayout()`
   (:90-130), `guVertexFormat()` (:1300-1320), and the converting path that packs a normal.
4. `tools/pspgu/pspgu_internal.h` — the client-array struct, `PSPGU_CS_NORMAL`, and `pspguWriteback`'s
   `>= 0x40000000` skip (T6a, :336).
5. `docs/psp/sprints/092-phase10-baked-mesh-path.md` — why the bake exists at 28 B and what it measured.
6. `.kimi-code/skills/psp-developer/references/ge-arithmetic.md:138-148` and `rendering.md:96-106` — the
   lighting rule this sprint relies on.

**Hard rules.**

- **The baked buffer is GE-read by pointer.** It is written once, `sceKernelDcacheWritebackRange`'d, then only
  read until the mesh is freed. A rebuild allocates a new buffer; never rewrite one a queued list can still see.
- **Do not change the public raylib API.** The 8-bit normal is an internal representation behind the bake; the
  lit result must be indistinguishable at the gate, and the generic float path must keep working.
- **The classification changes with the type, or the draw silently disappears.** `arraysSupported()` and
  `isDirectLayout()` must both accept `GL_BYTE` before `rmodels.c` asks for it — otherwise the symptom is a
  missing mesh, not a wrong colour.
- **Prove the parity, do not reason about it.** The lighting argument above is from a measured reference; the
  sprint still captures both arms and compares.
- **Keep the f32 path reachable.** One build must be able to fall back (`PSP_BAKE_NORMAL8=0`).
- **Every arm is captured.** A pixel difference outside the 103 bound is a reject, not a note.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S34 8-bit normals"
./tools/psp-lane.sh --lane a up

# driver + library
./tools/pspgu-build.sh && ./tools/pspgu-build.sh --check
( cd src && make clean >/dev/null && make -j4 >/tmp/raylib-build.log 2>&1 )

# the two benchmarks and the 3D gate
( cd psp-tests/basic_shapes && find . -name '*.o' -delete && make >/tmp/bs.log 2>&1 )
( cd psp-tests/scene_3d     && find . -name '*.o' -delete && make >/tmp/s3d.log 2>&1 )
```

**Do not touch.** The 2D batcher, the texture path, the submission model (two rotating lists), the merge path,
the arena, and the audio backend. This sprint changes the baked vertex layout and the places that describe it.

**Done means** §8: baked stride 20, the 3D work time measured against a matched control, lighting captured
within the 103 colour bound, and the driver hash recorded.

## 1. Objective

Make the object-space baked mesh 20 bytes per vertex (uv 8, normal 4, position 6, pad 2) with
`GU_NORMAL_8BIT`, so the GE reads 29 % fewer vertex bytes per lit draw, and prove the lit image is unchanged.

## 2. Scope

- In: `GL_BYTE` normals in the driver's classification, layout, format and direct-layout check; the 8-bit
  encoder in the bake; the `glNormalPointer` call site in `rmodels.c`; a switch to force the old path; the
  capture and the timing A/B; the corrected comment.
- Out: the generic float draw path (stays 32-bit), s8 positions (P10-S15 T2 dropped them: 0.171 ms for
  59,538/130,560 differing pixels), removing the now-redundant `S` multiply, and any change to lighting.

## 3. Preconditions

- Clean worktree at `ae481762`; driver builds and `--check` passes; the 3D benchmark reproduces P10-S12's
  numbers inside ±0.5 ms on a quiet lane-a console.
- `psp-tests/scene_3d` has a lit scene with a fixed camera and an on-screen checksum (the one 092 used).
- The lane-a console is on AC (the PSP-1000 has no usable battery) and no sibling agent holds it.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: stride, 3D work, lit capture, gates | todo | `stride=28` logged; work ±0.5 ms of 26.6 (`psp_showcase`); 284 / 613; capture | §6 row 0 |
| T1 | Driver: accept `GL_BYTE` normals end to end | todo | a hand-built s8-normal draw is not skipped; stride computes 20 | §4.1 |
| T2 | Probe: s8 vs f32 lighting at three axes and two model scales | todo | three face colours match the f32 arm; scale 1 and 2 identical | §4.2 |
| T3 | Bake + draw site: encode s8, stride 20, `glNormalPointer(GL_BYTE)` | todo | `stride=20` logged; `PSP_BAKE_NORMAL8=0` still 28 | §4.3 |
| T4 | A/B the 3D benchmark, matched, one variable | todo | work and vertex bytes per arm | §6 |
| T5 | Gates: `basic_shapes` 284, `batch_check` 613, lit capture | todo | exact / max channel Δ8 on <1 % | §6 |
| T6 | Correction + close: fix the stale inverse-transpose comment, record the hash | todo | the comment matches the measured mechanism | §8 |

### 4.1 The driver, end to end

Five places must agree, or the symptom is a vanished mesh:

1. `arraysSupported()` — `(arrNormal.type == GL_FLOAT) || (arrNormal.type == GL_BYTE)`.
2. `vertexLayout()` — `off += (fmt & GU_NORMAL_8BIT) ? 4 : 12`.
3. `guVertexFormat()` — request `GU_NORMAL_8BIT` for `PSPGU_CS_NORMAL` when `arrNormal.type == GL_BYTE`.
4. `isDirectLayout()` — the type check must accept `GL_BYTE` at `offNrm` with a 4-byte field.
5. The converting path — an s8 normal expands to floats without dividing by anything (|N| cancels).

`glNormalPointer()` (`gl_draw.c:1353`) already computes the right default stride for `GL_BYTE`
(`3*((type == GL_BYTE)? 1 : sizeof(float))`), which is evidence this path was anticipated and never finished.

### 4.2 The probe

Draw three quads, each with one axis normal (0,0,1), (0,1,0), (1,0,0), lit from a known direction, at model
scale 1 and 2, once with `GU_NORMAL_32BITF` and once with `GU_NORMAL_8BIT`. Compare the six face colours and
the two scales. Expected from `ge-arithmetic.md:142-144`: identical, because the dots divide by |N| and the
bake scale cancels. Record the actual numbers; if s8 is uniformly darker the premise is wrong and the sprint
stops at T2 with the measurement rather than shipping a wrong encoding.

The probe is `psp-tests/normal8_probe` (`make` = float control, `make NORMAL8=1` = s8), but it is a weak
lighting instrument: its quads render black because `rlpspLight` delivers no diffuse term with the setup it
uses, so its captures cannot decide parity. T2's acceptance capture should be the `CHECKSUM=1` frame-indexed
`psp_showcase` (stable to ±0.005 ms across runs); the probe stays as the T1 acceptance test, where "the draw
happened at all" is the claim.

### 4.3 The bake and the draw site

In `pspGePack()`, replace the three float stores with a signed-byte encode (`lrintf(n*127.0f)` per component,
clamped to ±127), move the position field from offset 20 to 12, and set `stride = 20`. In `rmodels.c:1590`,
`glNormalPointer(GL_FLOAT, ...)` becomes a compile-time choice: `GL_BYTE` when the bake is 20-byte,
`GL_FLOAT` otherwise, so one macro (`PSP_BAKE_NORMAL8`) drives the bake, the pointer and the log line. The
matrix composition does not change: `pgModel` still carries `Scale(32768/K) * Translate(centre)`, and the
|N| division makes the surviving `S` on the normal unnecessary but harmless.

## 5. Budgets

- Work time: target **−2 % to −6 %** on the 3D benchmark; 0 % is acceptable if the frame is CPU-bound
  (P10-S15 measured 3D CPU 30.1 vs GE 13.1 ms at 400 cubes).
- Vertex bytes: **28 → 20 B/vertex** guaranteed.
- RAM: the bake shrinks by 8 B × vertexCount; the ledger records it.
- Device time: two arms × three runs, one console, one session.

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). The sprint has one
structural question (does the GE read the 20-byte layout?) and one timing
question (is the smaller stream worth anything?); the profiler answers the first
and cross-checks the second.

- **Plain arm decides timing.** Two plain builds (`PSP_BAKE_NORMAL8=1/0`), work
  time from the app clock, three runs each, interleaved. Counters are not
  needed for the A/B and their +7–15 % draw cost would contaminate it.
- **Instrumented arm checks structure.** Draws, vertices and texture images must
  be *identical* across the two arms — the counters cannot see bytes, so a
  difference would mean the draw path changed, which is a reject.
- **GE lists show the format word.** Word count per list identical; the
  `GU_NORMAL_8BIT` bit appears in the format word where `GU_NORMAL_32BITF` was.
  Anything else (new list, extra sync) is a regression.
- **Memory is exact.** The bake shrinks by `8 × vertexCount`; read it from the
  ledger, not from a profiler estimate.
- **`hotpaths` should not move.** If the s8 encode shows up in CPU samples, the
  encode is too expensive (it is 3 converts per vertex, once per bake).

**Signal:** stride 20, counters equal, list words equal, bake bytes down by the
exact amount, work inside the run spread. A work gain of −2..−6 % is plausible;
**0 % is acceptable** because P10-S15 measured this scene as CPU-bound — the
adoption then rests on the memory and stream bytes, and §8 must say so.

**Not visible here:** vertex bytes fetched, cache hit rate. Do not claim either.

**Implementability note (2026-12-06).** T0/T1 are recorded in §8: baseline
work 26.99 ms at stride 28, and driver `b43` accepting `GL_BYTE`/`GU_NORMAL_8BIT`
(`nbyte`, `packVertex`, `fetchClipVertex`, `clipFormat()`). The task rows above
still read todo for T0/T1; §8 is the record. Remaining: the bake
(`rlpsp_mesh.c:776`, stride 28) and the pointer (`rmodels.c:1588`, `GL_FLOAT`).

**A counter already earned its place.** The first `b43` build tested the normal
width with `fmt & GU_NORMAL_8BIT`, which is also true for `GU_NORMAL_32BITF`
(`3<<5` contains `1<<5`): every normal became 4 bytes, the 32-byte merge contract
was missed, and 4 draws became 379. That is a structure-arm symptom — keep the
instrumented build in the loop through T3, and read the draw count before the
work time.

## 6. Measurements

| # | Arm | Build | Stride | 3D work ms | Vertex B | basic_shapes | batch_check | Capture |
|---|---|---|---|---|---|---|---|---|
| 0 | baseline f32 (bench, vsync 1) | b41 | 28 | 26.99 (avg 33.44) | | 284 | 613 | reference |
| 1 | control, CHECKSUM, vsync 1 | b41 | 28 | 28.42 + swap 5.15 = 33.57 | | | | |
| 2 | T1 driver, CHECKSUM, vsync 1 | b43 | 28 | 31.77 + swap 1.84 = 33.57 | | | | |
| 3 | T1 driver, CHECKSUM, vsync 0 | b43 | 28 | 32.65 (avg 32.85, 30.4 fps) | | | | |
| 4 | control, CHECKSUM, vsync 0 | b41 | 28 | not run | | | | |
| 5 | normal8 bake | | 20 | | | | | |
| 6 | forced f32 (`PSP_BAKE_NORMAL8=0`) | | 28 | | | | | |

**Reading the first four rows.** With vsync on, both drivers total the same 33.57 ms/frame; the work/swap
split moves because the driver's own wait lands on the other side of the swap call. The split is therefore an
attribution figure, not a cost — and rows 3/4, the only comparison that binds, are half done. Do not compare
a `GetTime()`-driven `psp_showcase` across builds: the 400 frames start at a different scene phase, which is
what made an earlier pair read 26.99 vs 30.08. Use `make CHECKSUM=1` (frame-indexed) for every A/B here.

Capture rule: the 103 bound — max channel Δ8 on <1 % of pixels; a larger difference means the encoding is
wrong, not that the gate is strict.

## 7. Exit criteria

- Baked stride logged as 20 on the adopted arm; the RAM ledger records the reduction.
- Lighting within the bound on both the probe and the textured lit scene.
- `PSP_BAKE_NORMAL8=0` reproduces the pre-sprint image and timing inside ±0.5 ms (the control).
- `arraysSupported()`'s skip is proven not to fire: the mesh count in the log matches the baseline.
- The stale inverse-transpose comment is corrected to the measured rule.
- Driver hash and source sha256 recorded; docs build strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

In progress — 2/7.

- **T0 done.** Clean driver (`b41`) and library: baked `stride=28`, `psp_showcase` work 26.99 ms, gates
  `basic_shapes` 284 and `batch_check` 613 (both exact), result `psp-tests/bench/results/p10s34-t0.json`.
- **T1 done in the driver, `b43`.** `arraysSupported`, `vertexLayout` (new `nbyte`), `isDirectLayout`,
  `guVertexFormat`, `packVertex` and `fetchClipVertex` accept `GL_BYTE`, and a `clipFormat()` helper keeps the
  clipper's float output from advertising 8-bit normals. The `normal8_probe` s8 arm draws with no
  "unsupported array types" skip, and a diagnostic on the merged path reads `fmt=0x1e3 stride=32 nbyte=0
  type=GL_FLOAT`, so the float path is unchanged.
- **A real bug was found by the regression run**: `fmt & GU_NORMAL_8BIT` is true for `GU_NORMAL_32BITF`
  (`3<<5` contains `1<<5`), so the first build made every normal 4 bytes, missed the 32-byte merge contract and
  turned 4 draws into 379. The width test is now `(fmt & GU_NORMAL_BITS) == GU_NORMAL_8BIT`.
- **Not concluded:** whether T1 costs anything. Rows 3/4 of §6 need the vsync-off control. T2-T6 open.

Written 2026-12-06; reviewed against the tree the same day — the mechanism in the original draft
(inverse-transpose) was corrected to the measured one (WORLD matrix, no renormalisation, dots divided by |N|),
the task order was fixed so the driver accepts `GL_BYTE` before a probe needs it, and the function names and
the `scene_3d` path were corrected.

## 9. Follow-ups

- The `S` pre-multiply on the normal is now provably redundant; removing it is a bake-time micro-optimisation
  with no frame effect, so it waits for a sprint that touches the bake anyway.
- The merged path (`PSP_MERGE_STRIDE 32`, `rlpsp_mesh.c:356`) carries an f32 normal and is the same 8-byte
  saving on the merge-first default; measure it after this arm lands.
- A colour field would take the baked vertex from 20 to 24 B; only if a scene needs per-vertex colour.
