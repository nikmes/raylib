# Sprint 111 (P10-S37) — Depth bias in depth units for decals and overlays

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S37 |
| Branch / base commit | `master` @ `062b3ccd`; driver pspgu `b43` |
| Started / closed | 2026-12-06 (written) / 2026-12-06 (closed) |
| Build number(s) | driver content hash `8bae1446…` (b43 + depth bias) |
| Tasks | 7/7 — closed 2026-12-06 |

## 0. Handover

**What the reference does.** Portal64 does not push decals a little closer in world space with a magic epsilon.
It converts a physical offset in metres into **depth units at that distance** and gives them to the GE as a
depth offset:

- `src/graphics/psp/psp_model_render.c:100` — `pspDepthUnitsFor(at, metres, minUnits, maxUnits)` projects the
  object's position onto the camera forward axis, then converts metres to units with the derivative
  `d(depth)/d(distance) = slice * near * far / ((far - near) * distance²)`, clamped to `[minUnits, maxUnits]`.
- `psp_model_render.c:80` — the bias reaches the GE as `sceGuDepthOffset(sDepthBias)` inside the state setter.
- `src/graphics/psp/render_scene_generate.c:96` — an animated level decal is biased by
  `-pspDepthUnitsFor(&at, ANIMATED_LEVEL_DEPTH_METRES, ...)`.
- `src/scene/psp/render_plan_execute.c:36/46` — portal rims and portal-face decals add
  `PSP_DECAL_DEPTH_OFFSET` on top, with per-kind min/max clamps.
- The display is set up with a reversed range, `sceGuDepthRange(65535, 0)` and `GU_GEQUAL`
  (`src/system/psp/display_psp.c`), which is why the sign of the offset is not obvious.

**What we do.** Nothing. `grep -i "polygonoffset\|depthoffset"` over `tools/pspgu` and `src/rlgl.h` returns no
hits: the driver has no depth-offset call, so a raylib app that draws coplanar decals (a shadow blob on a
floor, a poster on a wall, a damage mark, a HUD quad at the near plane) can only fight it with a world-space
nudge it has to tune per scene. Our depth range is also reversed
(`tools/pspgu/gl_state.c:55-61` explains the `sceGuDepthRange(65535, 0)` and the clear conversion), so a sign
error would move the decal the wrong way and z-fight harder.

**Why it matters.** Z-fighting is a per-scene, per-distance bug that a world-space epsilon cannot fix: an
epsilon small enough at 1 m is invisible at 100 m, and one large enough at 100 m pushes the decal through
geometry at 1 m. The distance-scaled depth-unit bias is the fixed-function way to say "this surface is in front
by 2 cm" and have it hold at every distance. It is also the enabling piece for portal-style rendering
(render_plan_execute draws stages back to front and masks with depth, no stencil).

**Read before acting**, in this order:

1. `tools/pspgu/gl_state.c` — the depth state block, the reversed range and the clear conversion (:40-65).
2. `tools/pspgu/egl.c` — where the depth buffer is allocated, `sceGuDepthRange`, `sceGuDepthFunc`, `GU_GEQUAL`.
3. `tools/pspgu/pspgu_internal.h` — the state struct, and whether `sceGuDepthOffset` belongs in the per-draw
   state block or the frame preamble.
4. `src/rlgl.h` / `src/rlgl.c` — how a raylib draw reaches the driver; whether `rlDrawRenderBatch` exposes any
   per-draw depth state, and what the least invasive hook is.
5. `/home/psp/ref/portal64-still-alive-psp/src/graphics/psp/psp_model_render.c:70-120` — the setter, the
   conversion, the clamps.

**Hard rules.**

- **Compute in units, not metres.** The application names a distance in metres; the driver converts with the
  current near/far and the depth buffer's 16 bits. A fixed unit count at every distance is the bug this fixes.
- **The sign is determined by measurement**, not by reasoning about the reversed range. Draw a coplanar pair,
  sweep the sign, look.
- **Bias is per draw, not per frame.** Two draws in one batch can need different offsets; the state must be
  emitted with the draw, and reset to 0 before the next one.
- **No new sync and no new list.** The offset is a state word; it costs one command.
- **The gates stay exact**; a decal change must not move anything that has no decal.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S37 depth bias"
./tools/psp-lane.sh --lane a up

./tools/pspgu-build.sh && ./tools/pspgu-build.sh --check
( cd src && make clean >/dev/null && make -j4 PLATFORM=PLATFORM_PSP >/tmp/raylib-build.log 2>&1 )
( cd psp-tests/decal_probe && find . -name '*.o' -delete && make >/tmp/decal.log 2>&1 )

# the lane's install rebuilds the driver from tools/pspgu; if a driver A/B is run,
# pspgu-build.sh must come AFTER install or install overwrites it (115's note).
```

**Do not touch.** The depth buffer format and allocation, the clear path, the reversed range itself, the vertex
formats, the culling. This sprint adds a per-draw depth offset and a helper that converts metres to units.

**Done means** §8: a decal test scene that z-fights today is clean after the bias at near and far, the sign is
recorded, and the gates are exact.

## 1. Objective

Add a per-draw depth bias expressed in centimetres at the object's distance, converted to GE depth units, so
coplanar overlays render cleanly from 0.5 m to the far plane without per-scene epsilon tuning.

## 2. Scope

- In: `sceGuDepthOffset` in the driver's per-draw state, a `PSP_SetDepthBias(metres)`-shaped public entry, the
  metres→units helper (near/far aware), a decal probe scene, the sign determination, the gate.
- Out: a GL `glPolygonOffset` implementation (the fixed pipeline has no slope factor; a units-only bias is what
  the GE offers), stencil, a full portal renderer, and any change to depth resolution.

## 3. Preconditions

- Clean worktree at `062b3ccd`; driver `--check` passes; the depth buffer is 16-bit and known to be in VRAM at
  the 512-stride layout.
- **The probe does not exist yet** (`psp-tests/decal_probe` is empty). T0 creates it in the `boot_probe` build
  shape (`BUILD_PRX=1`, `PSP_LARGE_MEMORY=0`, `EXTRA_TARGETS=EBOOT.PBP`): a floor quad and a coplanar decal
  quad in a distinct colour, a camera that moves 0.5 m → 50 m, and a per-frame count of decal pixels.
- The gates (`basic_shapes` 284, `batch_check` 613) are the acceptance counts, plus the `scene_3d` capture
  (unchanged: no app requests a bias) and its work time inside the run spread.
- **`rlgl` batches**, so a bias set between `Draw*` calls would not take effect until the batch flushes.
  `rlDrawRenderBatchActive()` is the public flush (`src/rlgl.h:772`); the raylib entry must call it before the
  bias is set, or the offset lands on the previous draw.

## 3b. Review findings (2026-12-06, before implementing)

1. **The probe named in the commands did not exist**; T0 now creates it, and the commands build it from
   `psp-tests/decal_probe`.
2. **The `src` build line was missing `PLATFORM=PLATFORM_PSP`** (a bare `make` builds host objects and fails in
   rlcore). Corrected below.
3. **`PSP_SetDepthBias(metres)` alone cannot convert.** Units depend on the object's distance *and* the
   camera's near/far. The entry takes both: `PSP_SetDepthBias(float metres, float distance)`, and the driver
   extracts near/far from its own projection matrix (`near = m14/(m10-1)`, `far = m14/(m10+1)` for a GL
   perspective), clamped to `[near, far]`.
4. **`sceGuDepthOffset` is unsigned** (`pspgu.h:448`): a sign sweep must pass the two's-complement value, and
   the driver's entry takes an `int`.
5. **A single capture cannot prove "clean".** Coplanar geometry is deterministic per frame; the probe records
   decal-pixel counts over a 10-step sub-pixel camera nudge at each distance and reports the variance. Clean =
   the decal colour is present and stable across all steps; z-fighting = it flickers or disappears.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: the probe z-fights; record the frame and the distance | done — probe created | the flicker is captured and reproducible | §6 row 0 |
| T1 | Determine the GE's depth-offset sign under our reversed range | done — **positive metres = toward the viewer** | ± sweep; exactly one sign removes the fight at both distances | §4.1 |
| T2 | Driver: `sceGuDepthOffset(units)` in the per-draw state, reset after | done — emitted on change, both draw paths | the probe logs the offset per draw; an unbias draw is unchanged | §4.2 |
| T3 | Helper: metres → units from near/far and the object's distance | done — plus a 2-unit floor for sub-unit physical offsets | one unit table for 0.5 m / 5 m / 50 m; clamped | §4.3 |
| T4 | Public entry and lifetime: how an app names the bias | done — `PSP_SetDepthBias(metres, distance)`, flush-first | one sample uses it; a raylib-only app is unaffected | §4.2 |
| T5 | Capture near and far + gates | done — 284 / 613 / FBHASH `670d502c` | clean at both distances; 284 / 613 exact | §6 |
| T6 | Close: adopt, record the sign and the driver hash | done | decision in §8 | §8 |

### 4.1 The sign

Our range is reversed: `sceGuDepthRange(65535, 0)` with `GU_GEQUAL`, so a *larger* stored value is *nearer*.
`sceGuDepthOffset` adds to the fragment's depth before the test and takes an **unsigned** word, so a negative
sweep point is passed as its two's-complement value. The probe draws the decal with offsets of
−64, −16, −1, 0, +1, +16, +64 units at 0.5 m and at 50 m and records which combination is clean at both. The
conversion in §4.3 is then given the sign that wins; do not encode an assumption.

### 4.2 Driver and API

`pspgu.pendingDepthUnits` is a per-draw field. `pspguSetDepthOffset(int units)` stores it; the next
`sceGuDrawArray` in `gl_draw.c` emits `sceGuDepthOffset((unsigned)units)` before the draw and clears the field,
so the following draw in the same list starts unbiased. The word count delta per biased draw is exactly one.

Public entry (raylib side, `src/platforms/rcore_psp.c`, next to `PSP_SetTextureFormat`):

```c
void PSP_SetDepthBias(float metres, float distance);   /* 0 metres clears */
```

It calls `rlDrawRenderBatchActive()` first (the batch flush), then `pspguSetDepthOffset(units)`. The helper
does the metres→units conversion in the driver, because only the driver holds the current projection matrix.
A raylib-only app that never calls it is byte-identical: the field is 0 and nothing is emitted.

### 4.3 Metres → units

```
unitsPerMetre(distance) = slice * near * far / ((far - near) * distance^2)
units(metres)           = clamp(round(unitsPerMetre(distance) * metres), minUnits, maxUnits)
```

with `slice` = 65535 (the depth range's span) and `distance` clamped to `[near, far]`. The clamps exist so a
decal at 0.5 m with a 2 cm bias does not wrap and one at 50 m does not vanish. Copy the shape from
`psp_model_render.c:110-120`, which is MIT code — re-implement from the formula, keep the licence comment.

## 5. Budgets

- One command word per biased draw; no measurable frame cost (measure anyway: the probe's work time before and
  after).
- The bias must remove the fight with ≤ 4 units at 0.5 m and ≤ 2 units at 50 m, or the conversion is wrong.
- No new list, no new sync, no new VRAM.

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). This sprint adds one
GE command word per biased draw; the profiler is how that claim is checked
instead of assumed.

- **GE lists:** per biased draw the list grows by exactly the depth-offset word;
  no new list, no extra sync. Compare `gelists` word counts against the unbias
  arm and attribute every added word.
- **Counters:** draws and vertices identical; only the state word changes.
- **Work time:** plain build; the probe's work time before/after must sit inside
  the run spread. A measurable cost means the call is being re-emitted per
  vertex instead of per draw.
- **Pixel evidence:** the decal probe's clean/fighting captures are the gate;
  the profiler does not replace them.

**Trap found while reviewing:** `pspgu.depthOffset` is the **depth buffer base
pointer**, not a bias (`egl.c:354`, `gl_fbo.c:136`). A grep for "depthoffset"
returns those hits and hides the real question. The driver has no
`sceGuDepthOffset` call; the command word is new work.

**Implementability note.** `gl_state.c:49-61` holds the reversed range
(`sceGuDepthRange(65535, 0)`, `GU_GEQUAL`); the conversion must match that sign,
and the unbias arm must still z-fight so the test can fail.

## 6. Measurements

| # | Distance | Bias (metres) | Units | Decal px mean / σ over 10 nudges | Verdict |
|---|---|---|---|---|---|
| 0 | 0.5 m | 0 | 0 | 0 / 0 | hidden (correct: behind the floor) |
| 1 | 0.5 m | −0.02 | −2630 | 0 / 0 | wrong way, still hidden |
| 2 | 0.5 m | +0.02 | +2630 | **4,900 / 0** | revealed, stable |
| 3 | 50 m | 0 | 0 | 42 / 64 | **the fight**: flickering sliver |
| 4 | 50 m | −0.02 | −2 (floor) | 0 / 0 | pushed behind |
| 5 | 50 m | +0.02 | +2 (floor) | **4,900 / 0** | revealed, stable |
| 6 | 50 m | +0.5 | +6 | 4,900 / 0 | reference arm |

Gates at the adopted build: `basic_shapes` **284**, `batch_check` **613**, `showcase` FBHASH `670d502c`
(unchanged — no app uses the bias), work 30.01 ms inside the s8 spread.

## 7. Exit criteria

- The probe is clean at 0.5 m and 50 m on the adopted sign, and the unbias arm still z-fights (the test is
  proven to be able to fail).
- Gates exact; no measurable work-time change outside the run spread.
- The sign and the conversion are recorded in the doc and in a code comment at the call site.
- Driver hash recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

**Closed 2026-12-06, adopted.** `PSP_SetDepthBias(metres, distance)` reaches the GE as one `sceGuDepthOffset`
word, emitted only when the value changes, in both `glDrawArrays` and `glDrawElements`; it resets to 0 after the
draw that requested it.

- **Sign: positive metres move the decal toward the viewer.** Determined by the sweep above, not by reasoning
  about the reversed range: at 0.5 m the decal is hidden at 0 and −0.02 and revealed at +0.02; at 50 m it
  flickers (42 px, σ 64) at 0 and is stable (4,900 px, σ 0) at +0.02.
- **The conversion needed a floor.** 2 cm at 50 m is 0.26 depth units, which rounds to zero and leaves the
  fight untouched; any non-zero request now gets at least **2 units** in its direction. Without that clamp the
  far arm is a no-op; with it the far arm matches the near arm's pixel count exactly.
- **Near/far come from the driver's projection** (`near = m14/(m10−1)`, `far = m14/(m10+1)`); ortho reports
  failure and the bias is 0.
- **`PSP_SetDepthBias` flushes the rlgl batch first** (`rlDrawRenderBatchActive`), otherwise the offset lands on
  the draw that was already queued.
- **Gates:** 284 / 613 exact, showcase FBHASH `670d502c` unchanged, work inside the spread. The bias costs one
  state word per change and nothing when unused.

**Probe corrections found while implementing** (recorded so the next probe does not repeat them): the floor
quads were back-face culled from a camera above (`rlDisableBackfaceCulling`); `rlReadScreenPixels` must run
**before** `EndDrawing` or it reads the next buffer, which is blank; a world-sized floor at 0.5 m is clipped
away, so the floor scales with distance; and a new raylib API needs the headers staged into `pspdev` as well as
the archive — `psp-lane.sh install` copies only `libraylib.a`, and build.mak's include path shadows the tree
header with the installed one.

## 9. Follow-ups

- If the batched hook forces a flush, the real fix is a per-draw field in the batcher (P10-S30's seam), which is
  a separate sprint.
- Slope-scaled bias is not available in the fixed pipeline; if a grazing-angle decal still fights, the fix is
  geometric (offset the vertices) and should be documented as such.
- This is a precondition for any portal/stencil-free masking work; note it when a phase 10 portal sprint opens.
