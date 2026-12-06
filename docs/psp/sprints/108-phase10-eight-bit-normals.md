# Sprint 108 (P10-S34) — 20-byte world vertices with 8-bit normals

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S34 |
| Branch / base commit | `master` @ `ae481762`; driver pspgu `b42` |
| Started / closed | 2026-12-06 (written) / — |
| Build number(s) | driver bumped by this sprint; library `libraylib.a` rebuilt |
| Tasks | 0/6 |

## 0. Handover

**What the references do.** Both PSP renderers we are borrowing from pack a world vertex into 20 bytes and
give the GE an 8-bit normal:

- Portal64 — `src/graphics/psp/psp_vertex.h`: `PSP_VERTEX_FORMAT_* = GU_TEXTURE_32BITF | GU_COLOR_8888 |
  GU_NORMAL_8BIT | GU_VERTEX_16BIT | GU_INDEX_16BIT | GU_TRANSFORM_3D`, positions s16 scaled by 32768.
  `src/system/psp/display_psp.c` notes the GE is happiest with a 16-byte-multiple stride.
- OpenStrike — `ports/pocket3d/domain/crates/pocket3d-gu/src/world.rs`: `WORLD_VTYPE = TEXTURE_32BITF |
  COLOR_8888 | VERTEX_16BIT | INDEX_16BIT | TRANSFORM_3D`; the compact 20-byte colour vertex in
  `src/mesh.rs` is `u32 ABGR + f32 x,y,z` and normals are derived per-face at cook time.

**What we do.** `src/platforms/rlpsp_mesh.c:776` bakes an object-space mesh at **stride 28**:

| field | offset | bytes |
|---|---|---|
| texcoord f32×2 | 0 | 8 |
| normal f32×3 | 8 | 12 |
| position s16×3 | 20 | 6 (+2 pad to 28) |

The normals are written as **f32 multiplied by `S = 32768/K`** (`rlpsp_mesh.c:797-800`) to cancel the GE's
inverse-transpose normal transform, which divides by the position scale. The driver mirrors the layout in
`tools/pspgu/gl_draw.c:75` (`if (fmt & GU_NORMAL_BITS) off += 12;`) and emits only `GU_NORMAL_32BITF`
(`gl_draw.c:1312`). There is **no `GU_NORMAL_8BIT` path in our driver at all**.

**Why it matters.** On a lit mesh the 12-byte normal is 43 % of the vertex. The 3D benchmark sits at 37.3 ms of
work at 196 cubes (P10-S12/S13), and where the GE is the wall the vertex fetch and transform of 12 extra bytes
per vertex is pure cost. Ten bytes saved per vertex is a 36 % smaller vertex stream; the same class of change
bought 0.171 ms in the P10-S15 T2 s8-position test, so the ceiling here is small but the memory win is certain.

**Read before acting**, in this order:

1. `src/platforms/rlpsp_mesh.c` — `pspGeBake()` (~:750-830): the stride, the `S` pre-multiply, the writeback,
   the keyed cache, and `pspGe` consumers.
2. `tools/pspgu/gl_draw.c` — `vertexLayout()` (:60-80), `guVertexFormat()` (:1300-1320),
   `isDirectLayout()`, the merged and baked draw entries (:1680+), and the `PSPGU_CS_NORMAL` classification.
3. `tools/pspgu/pspgu_internal.h` — `PspGuLayout`, the `pspguDrawBakedMesh` contract and `pspguWriteback`
   (the T6a/T7 notes about list-local vertices).
4. `docs/psp/sprints/092-phase10-baked-mesh-path.md` — why the bake exists at 28 B and what it measured.
5. `docs/psp/sprints/103-phase10-16bit-texture-formats.md` — the pixel-gate method used here.

**Hard rules.**

- **The baked buffer is GE-read by pointer.** It is written once, `sceKernelDcacheWritebackRange`'d, then only
  read until the mesh is freed. A rebuild allocates a new buffer; never rewrite one a queued list can still see.
- **Do not change the public raylib API.** The 8-bit normal is an internal representation behind
  `pspGeBake`/`pspguDrawBakedMesh`; the lighting result must be indistinguishable at the gate.
- **Prove the normals, do not assume them.** The 8-bit normal path changes two variables at once (width and the
  `S` pre-multiply). If the GE does not normalise 8-bit normals the same way, lighting shifts; measure it.
- **Keep the f32 path.** The generic `glDrawArrays` path keeps `GU_NORMAL_32BITF`; only the baked object-space
  path moves to 8-bit. One build must be able to switch back (`PSP_BAKE_NORMAL8=0`).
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
( cd psp-tests/scene3d    && find . -name '*.o' -delete && make >/tmp/s3d.log 2>&1 )
```

**Do not touch.** The 2D batcher, the texture path, the submission model (two rotating lists), the arena, and
the audio backend. This sprint changes the baked vertex layout and the single place the driver consumes it.

**Done means** §8: baked stride 20, the 3D work time measured against a matched control, lighting captured
within the 103 colour bound, and the driver hash recorded.

## 1. Objective

Make the object-space baked mesh 20 bytes per vertex (uv 8, normal 4, position 6, pad 2) with
`GU_NORMAL_8BIT`, so the GE reads 29 % fewer vertex bytes per lit draw, and prove the lit image is unchanged.

## 2. Scope

- In: the baked layout, a `GU_NORMAL_8BIT` branch in the driver's layout/format code, an 8-bit normal encoder,
  a switch to force the old path, the pixel gate and the timing A/B.
- Out: the float/generic draw path (stays 32-bit), s8 positions (P10-S15 T2 already dropped them: 0.171 ms
  for 59,538/130,560 differing pixels), lighting math, the cull/merge decisions.

## 3. Preconditions

- Clean worktree at `ae481762`; driver builds and `--check` passes; the 3D benchmark reproduces P10-S12's
  numbers inside ±0.5 ms on a quiet lane-a console.
- `psp-tests/scene3d` has a lit-cube arm with a fixed camera and an on-screen checksum (the same one 092 used).
- The lane-a console is on AC (the PSP-1000 has no usable battery) and no sibling agent holds it.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: stride, GE vertex bytes, work time, lit capture | todo | `stride=28` logged; work ±0.5 ms of 37.3; checksum recorded | §6 row 0 |
| T1 | Does the GE normalise 8-bit normals? | todo | a 3-triangle probe with one normal per axis renders the right shading with `GU_NORMAL_8BIT`; log the decoded value | §4.1 |
| T2 | Driver: `GU_NORMAL_8BIT` in layout + format + a signed-byte encoder | todo | stride computes 20; a `PSP_BAKE_NORMAL8=0` build still emits 12-byte normals | §4.2 |
| T3 | Bake: encode normals to s8, stride 20, keep `S` handling correct | todo | `stride=20` logged; lighting within the gate | §4.3 |
| T4 | A/B the 3D benchmark: 8-bit vs forced-f32, matched | todo | work and GE bytes per arm; one build, one variable | §6 |
| T5 | Gates: `basic_shapes` 284, `batch_check` 613, 3D capture bound | todo | exact counts / max channel Δ8 on <1 % | §6 |
| T6 | Close: adopt or drop, record the driver hash and RAM ledger | todo | decision in §8 | §8 |

### 4.1 Does the GE normalise 8-bit normals?

The GE transforms a normal by the inverse-transpose of the model matrix and normalises the result
[public: PPSSPP GE docs, "Vertex decoding"]. Our f32 path already relies on that normalisation. An s8 normal
carries a scale of 1/127 or 1/128 depending on where the packing convention puts the sign; if the GE does not
renormalise, lighting comes out dim by that factor and the fix is to pre-multiply the byte value.

Write a probe that draws three quads, each with one axis normal (0,0,1), (0,1,0), (1,0,0), under a light at a
known direction, and fill a colour per face. Read the three pixels. If they match the f32 arm's colours the GE
normalises; if they are uniformly darker the scale must be folded in. Record the answer in §6 — every later
step depends on it.

### 4.2 Driver

`vertexLayout()` gains `if (fmt & GU_NORMAL_BITS) off += (fmt & GU_NORMAL_8BIT) ? 4 : 12;` and
`guVertexFormat()` gains `GU_NORMAL_8BIT` for a new `PSPGU_CS_NORMAL8` request. The direct-layout check must
accept the 4-byte normal at its offset so the baked buffer is handed to the GE, not repacked. This is the same
shape as the existing `vshort` branch (`gl_draw.c:77`): one width flag read by both the layout and the fetch.

### 4.3 Bake

The model matrix still carries `S = 32768/K`, so the inverse-transpose still divides by `S`. An 8-bit normal
cannot carry a pre-multiply by `S` (it would clip), so the encoder must decide between:

- **(a)** encode the unit normal and accept the GE normalising after the divide-by-`S` — correct only if §4.1
  proves renormalisation, and even then the quantisation error is applied before the divide;
- **(b)** split the scale: put `S` in the model matrix's normal basis only (the rotation part is already
  orthogonal, so a separate normal matrix is not available in the fixed pipeline) — not possible without a
  second matrix;
- **(c)** keep `S` out of the normal by baking the mesh at unit scale and folding the world scale into the draw
  matrix — the cleanest, but it changes `pspGeBake`'s contract and every caller.

T3 picks (a) or (c) on the §4.1 result and records why. (c) is preferred if the GE renormalises: a unit normal
quantised to 8 bits loses ~0.4° of direction, which the lighting gate cannot see.

## 5. Budgets

- Work time: target **−2 % to −6 %** on the 3D benchmark if the GE is the wall; a floor of 0 % is an acceptable
  outcome if the frame is CPU-bound (P10-S15 measured 3D CPU 30.1 vs GE 13.1 ms at 400 cubes).
- Vertex bytes: **28 → 20 B/vertex** guaranteed, ~−6.3 MB on the benchmark's baked set if it is 800 k vertices.
- RAM: the bake shrinks; the old f32 path stays available and is not counted.
- Device time: two arms × three runs, one console, one session.

## 6. Measurements

| # | Arm | Build | Stride | 3D work ms | GE vertex B | basic_shapes | batch_check | Capture |
|---|---|---|---|---|---|---|---|---|
| 0 | baseline | | 28 | | | 284 | 613 | |
| 1 | normal8 (a) | | 20 | | | | | |
| 2 | normal8 (c) | | 20 | | | | | |
| 3 | forced f32 | | 28 | | | | | |

Capture rule: the 103 bound — max channel Δ8 on <1 % of pixels; a larger difference means the normal encoding
is wrong, not that the gate is strict.

## 7. Exit criteria

- Baked stride logged as 20 on the adopted arm; the RAM ledger records the reduction.
- Lighting identical at the gate on both the lit-cube and the textured lit scene.
- `PSP_BAKE_NORMAL8=0` reproduces the pre-sprint image and timing inside ±0.5 ms (the control).
- Driver hash and source sha256 recorded; docs build strict; commit and push.
- Adopt only if the work time does not regress and the gate is exact; otherwise record the measurement in §8
  and leave the f32 path as default.

## 8. Result

Not started. Written 2026-12-06.

## 9. Follow-ups

- If (c) lands, the merged path (`PSP_MERGE_STRIDE 32`, `rlpsp_mesh.c:356`) is the obvious next 8-bit
  candidate: it carries an f32 normal too and pays the same bytes on the merge-first default.
- A colour field would take the baked vertex from 20 to 24 B; measure only if a scene needs per-vertex colour.
- Index width: `GU_INDEX_16BIT` is already used; s8 indices are not a GE format.
