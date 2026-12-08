# Sprint 113 (P10-S39) — Sky gradient and depth-cleared viewmodel recipes

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S39 |
| Branch / base commit | `master` @ `ce5d67c3`; driver pspgu `b45` (`09356e90…` symbol hash) |
| Started / closed | 2026-12-06 (written) / 2026-12-08 (closed) |
| Build number(s) | driver `b45`; library `libraylib.a` `6151b392…` (adds `PSP_ClearDepthRegion`); new sample `psp-tests/sky_viewmodel` |
| Tasks | 8/8 — T0a, T0..T6 done |

## 0. Handover

**What the reference does.** OpenStrike ships two small recipes that cost almost nothing and make a 3D scene
look complete:

- **Sky** — `ports/pocket3d/domain/crates/pocket3d-gu/src/sky.rs`:
  1. `sceGuClearColor(horizon)`, `sceGuClearDepth(0)`, `sceGuClear(COLOR | DEPTH)` (:70-72). With the reversed
     range, **depth 0 is far**, so the clear is "empty depth" and world geometry z-tests over the backdrop.
  2. A **2D s16 gradient quad** (`SKY_VTYPE = COLOR_8888 | VERTEX_16BIT | TRANSFORM_2D`) whose top and bottom
     colours are sampled from the camera pitch and vertical FOV:
     `sample(params, cam.pitch ± cam.fov_y/2)`, a `sin`-and-`pow(t, 0.65)` mix between horizon and zenith.
  3. Drawn **before** the world with depth untouched, so it is a backdrop, not geometry. Sky brush faces are
     skipped at cook time.
- **Viewmodel** — `src/mesh.rs:55-58`: `clear_depth_for_viewmodel()` = `sceGuClearDepth(0);
  sceGuClear(DEPTH_BUFFER_BIT)`. Called between the world and the first-person weapon so the weapon can be
  drawn at any scale near the camera without clipping into walls, and without a second projection.

**What we do.** We have the mechanism but no recipe. `tools/pspgu/gl_state.c:49-58` handles
`GL_DEPTH_BUFFER_BIT` with the reversed-range conversion (`sceGuClearDepth(65535 - depth*65535)`), the clear is
scissor-aware (`tools/pspgu/egl.c:439`), and `glClear` is reachable from raylib as `ClearBackground` /
`rlClearScreenBuffers`. But rlgl's `ClearBackground` clears **colour and depth every frame**
(`rlClearScreenBuffers` asks for `COLOR|DEPTH`), so an app that wants a sky has to draw it as 2D on top of the
cleared colour — and an app that wants a viewmodel has no documented way to clear depth mid-frame without
losing the colour it just drew, because the same call clears both.

**Review 2026-12-08 — one precondition did not hold.** The sprint assumed the scissored clear was
already correct because `glClear` honours the scissor. It does, but the scissor *rectangle* was placed
wrong: raylib converts a user rectangle into GL space (bottom-left origin, `rcore.c`
`BeginScissorMode`: `height - (y + height)`), and `glScissor` passed that y straight to `sceGuScissor`,
whose origin is top-left. A probe on Lane A asked for `BeginScissorMode(100, 40, 200, 60)` and got rows
**172..231** — mirrored. Every existing test scissors the full screen, where a mirror is invisible.

Fixed as driver **`b45`**: `glScissor` now converts with `pspgu.height - (y + height)` (the current draw
target's height, so an FBO works too). The same probe now renders rows **40..99**, and the gates hold:
`basic_shapes` 284, `batch_check` 613, FBHASH `86b1e3c2 / c4b13eb4 / 670d502c`. This is a precondition,
not the sprint's deliverable: the recipes below are the deliverable, and they now sit on a scissor that
places itself where it is asked.

**Why it matters.** These are the two cheapest "does it look like a game" wins in the set:

- A gradient sky costs **one quad and one clear**: no texture, no VRAM, s16 positions so 16 bytes per vertex.
  Every outdoors sample in `examples/` looks flat without it.
- A depth-cleared viewmodel is the difference between a weapon that clips into a wall and one that does not,
  and it is one clear with a scissor — the same command the sky uses.

They are also the two places where our own API shape is the obstacle, not the driver: the recipe must fit
raylib's `EndMode3D` / `BeginMode2D` boundary or it becomes a core edit (P10-S25's rule).

**Read before acting**, in this order:

1. `tools/pspgu/gl_state.c` — `glClear` (mask handling, reversed-range conversion) and `glScissor`
   (the `b45` y conversion; the clear uses whatever rectangle is current).
2. `tools/pspgu/egl.c` — the screen's viewport/scissor setup at init (`sceGuScissor(0, 0, 480, 272)`,
   scissor test enabled), not a per-clear path.
3. `src/rlgl.c` — `rlClearScreenBuffers`, `rlEnableScissorTest`/`rlScissor`, and what `ClearBackground` asks
   for; `src/rcore.c` `ClearBackground` and `EndMode3D`.
4. `src/platforms/rlpsp_2d.c` — the fast 2D path; whether a gradient can be drawn without a texture.
5. `/home/psp/ref/openstrike/ports/pocket3d/domain/crates/pocket3d-gu/src/sky.rs` and `mesh.rs:55-58`.

**Hard rules.**

- **Do not add a core raylib API for this.** If a recipe needs a public function, it is a `PSP_*` entry in the
  platform layer, and the sample calls it. `rlClearScreenBuffers` keeps its current meaning.
- **Depth 0 is far in our range.** A clear-to-near is the bug `gl_state.c:55-61` documents; the recipe must use
  the same conversion, not a literal 0.
- **The sky is drawn with depth writes off and the depth test irrelevant**, in 2D, after the colour+depth clear
  and before the world. Setting `GL_DEPTH_TEST` off for the quad and back on is the whole state dance.
- **The viewmodel clear is scissored.** It must not clear depth outside its rectangle (a HUD or a second
  viewport in the same frame).
- **No new VRAM, no new list.** Both recipes are commands into the current list.
- **Every arm is captured**; the gates are the same counts as every other sprint.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S39 sky and viewmodel"
./tools/psp-lane.sh --lane a up

( cd src && make clean >/dev/null && make -j4 >/tmp/raylib-build.log 2>&1 )
cp src/libraylib.a $PSPDEV/psp/lib/libraylib.a
cp -r src/platforms $PSPDEV/psp/include/            # rlgl.h includes platforms/rlpsp_batch.h
# The sample app is created by this sprint; one binary, three arms:
( cd psp-tests/sky_viewmodel && make SKY=0 VIEWMODEL=0 && cp sky_viewmodel.prx $HOSTFS/arm0.prx \
  && make clean >/dev/null && make SKY=1 VIEWMODEL=0 && cp sky_viewmodel.prx $HOSTFS/arm1.prx \
  && make clean >/dev/null && make SKY=1 VIEWMODEL=1 && cp sky_viewmodel.prx $HOSTFS/arm2.prx )
```

**Do not touch.** The depth buffer allocation, the range itself, the 2D batcher's fast path, the submission
model, and `rlClearScreenBuffers`' contract. This sprint adds a documented recipe and, where raylib's API forces
it, a small platform entry.

**Done means** §8: a sample with a pitch-driven gradient sky and a sample with a depth-cleared viewmodel, both
captured, both gated, and the recipe written where an app author will find it.

## 1. Objective

Ship two documented, copyable recipes — a pitch-driven 2D gradient sky drawn after the colour+depth clear, and a
scissored depth clear before a viewmodel — so a raylib-psp 3D app looks complete without a core raylib change.

## 2. Scope

- In: the sky recipe (clear, colour sampling, 2D quad, depth state), the viewmodel recipe (scissored depth-only
  clear, draw after), two samples, the docs page section, captures, gates.
- Out: a textured skybox, a cubemap, fog math (P10-S12 already scoped lighting/fog), a second viewport, core
  raylib API changes, and any change to the depth buffer format.

## 3. Preconditions

- Clean worktree at `ce5d67c3`; library and driver `b45` build; the sample owns the camera (position, yaw,
  pitch, FOV), so the gradient can follow it — raylib's `Camera` has no pitch field, the sample keeps it.
- `glClear` handles the depth bit independently of colour and uses the current scissor rectangle; the
  scissor's y conversion is fixed in `b45` and verified by the probe below (rows 40..99 for a request at
  `y=40`). An FBO inherits the same conversion through `pspgu.height`.
- A capture path exists (`tools/scrshot2png.py`, P10-S13 T3) and the gates run.

## 3b. Realignment (2026-12-08)

- **111's depth bias is not the viewmodel tool.** The bias shifts a draw within the depth range; the viewmodel
  recipe needs a **depth-only clear** mid-frame. Keep them separate; do not route 113 through
  `PSP_SetDepthBias`.
- The clear path is scissor-aware (`tools/pspgu/egl.c:439`), but `rlClearScreenBuffers` asks for
  `COLOR|DEPTH` (`src/rlgl.h:2361`), so a depth-only clear needs either a documented `PSP_*` entry or a scissor
  recipe that clears only the viewmodel region after the world pass.
- The sky is a 2D gradient quad drawn **before** the world with depth untouched, after the colour+depth clear —
  no new command beyond one quad and one clear.
- Gates: 284/613 exact, `scene_3d` capture unchanged when no app uses the recipe, and work time inside the
  spread. Build traps: `PLATFORM=PLATFORM_PSP`, lane install ordering, header staging (`src/platforms/`).
- **T4 is already decided by the code, not by taste.** The sky needs no new entry: `ClearBackground` +
  `DrawRectangleGradientV` + `rlDisableDepthTest`/`rlEnableDepthTest` are all public. The viewmodel does:
  `ClearBackground` clears colour **and** depth (`rlgl.h:2361`) and there is no depth-only clear in raylib.
  The entry is `PSP_ClearDepthRegion(int x, int y, int width, int height)`, declared in `src/raylib.h`
  beside `PSP_SetDepthBias` (`raylib.h:1106`) and implemented in `src/platforms/rcore_psp.c` — the same
  pattern every other `PSP_*` entry uses.
- **The sample is one app with arms** (`SKY=0/1`, `VIEWMODEL=0/1`), not two samples: the §6 table is
  baseline → sky → sky+viewmodel and a shared world keeps the only variable the recipe.
- **The gradient quad takes the rlgl triangle path**, not the pinned 2D sprite path: `rlpsp_2d.c` packs one
  tint per quad (`v[2i].r = v[2i+1].r`), so per-vertex colours cannot ride it. Expect `draws +1` on the
  arrays path, `teximages 0`.
- **The recipe is documented in `docs/psp/recipes/sky-and-viewmodel.md`** and added to `mkdocs.yml`; the
  phase index links it. T5 owns that page.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0a | **Precondition**: does `BeginScissorMode` land where it is asked? | done — it did not (requested rows 40..99, rendered 172..231); `glScissor` passed GL y to GU unchanged. Driver `b45` converts, probe now 40..99, gates exact | a rectangle probe at an asymmetric y, plus 284/613/hashes on the fixed driver | §0 review, §8 |
| T0 | Baseline: the sample with a flat clear and a clipped viewmodel | done — arm 0 is the flat clear; the weapon is hidden behind the wall edge, 0 px of it visible above the wall base | two identical captures | §6, §8 |
| T1 | Sky: clear colour+depth, draw the gradient in 2D with depth off | done — 18,366 px change, confined to the sky band; world z-tests over it | capture + counts | §8 |
| T2 | Colour: horizon/zenith sampling from pitch and FOV | done — pitch −6° `(144,148,160)`, +25° `(72,108,184)`, −18° `(192,172,152)`; the log and the capture agree | three captures | §8 |
| T3 | Viewmodel: `PSP_ClearDepthRegion` between world and weapon | done — 14,350 px change, **0 above `y=120`**; the wall edge behind the weapon is unchanged outside the rectangle | capture diff | §8 |
| T4 | API fit | done — sky is stock raylib; viewmodel needs `PSP_ClearDepthRegion` in `raylib.h` + `rcore_psp.c`, the only core-adjacent change | entry shipped | §8 |
| T5 | Capture both, gates, and write `docs/psp/recipes/sky-and-viewmodel.md` | done — 284 / 613 / hashes exact; recipe page in nav | gates + page | §8 |
| T6 | Close: adopt as samples, record the driver and library hashes | done — adopted as a sample and a recipe; `b45`, library `6151b392…` | decision in §8 | §8 |

### 4.1 The sky

Order per frame: `ClearBackground(horizonColour)` (colour+depth, depth→far by the existing conversion), then
draw the gradient with `BeginMode2D` and `DrawRectangleGradientV(0, 0, 480, 272, top, bottom)` or two
triangles, with `GL_DEPTH_TEST` disabled for the quad, then `BeginMode3D` and the world. The GL state must be
restored before the first 3D draw; a missing restore shows as the world not testing depth at all, which the
capture will show.

### 4.2 The colours

`t = sin(elev)` clamped to `[0,1]`, then `pow(t, 0.65)`, then `horizon + (zenith - horizon) * t`, sampled at
`pitch + fov/2` (top) and `pitch - fov/2` (bottom). The `pow` is the soft knee; without it the horizon line is
harsh. Use raylib's `ColorLerp` and a plain `powf`; this is two colours per frame, not a hot loop.

### 4.3 The viewmodel

After the world, `PSP_ClearDepthRegion(x, y, w, h)`: flush the batch, set the scissor, `glClear(GL_DEPTH_BUFFER_BIT)`
so the existing reversed-range conversion applies, restore the scissor, draw the weapon with the normal 3D
pipeline at a near scale.

Contract, because the implementer will otherwise guess it:

- **Coordinates are screen pixels, top-left origin**, the same as `BeginScissorMode` and `DrawRectangle`;
  clip to the screen. Internally: `rlDrawRenderBatchActive(); rlEnableScissorTest();
  rlScissor(x, GetScreenHeight() - (y + height), width, height); glClear(GL_DEPTH_BUFFER_BIT);
  rlDisableScissorTest();` — reusing `rlScissor` is what makes the `b45` conversion apply to the clear too.
- **Depth only.** Colour, clear colour, clear depth value, blend and cull state are unchanged; the depth
  value cleared is whatever the driver's `pspgu.clearDepth` holds (raylib's default 1.0 → far).
- **No-op with no depth buffer**, like `glClear`'s own DEPTH branch.
- One log line on first use is not needed; the sample's capture is the proof.
- If raylib ever grows a depth-only clear, this entry is the thing to delete.

### 4.4 API fit

The rule from P10-S25: a PSP feature that stock raylib can express stays in the sample; only what cannot be
expressed gets one `PSP_*` entry, named for the effect, in the platform layer, with a one-line doc comment.
Both recipes are candidates for "sample only" — the sprint's job is to find out which.

## 5. Budgets

- Sky: one clear (already there), one quad, ≤ 4 state commands; no VRAM, no texture.
- Viewmodel: one scissored clear, ≤ 3 state changes.
- Work time: no measurable change (measure anyway; the clear is the only new command).
- Gates exact; captures at 480×272.

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). The claims are "one
quad, one scissored clear, no measurable cost"; the profiler makes "no
measurable cost" checkable.

- **GE lists:** the sky adds one draw (and its clear); the viewmodel adds one
  depth-only clear. Attribute every added word; a second clear or a re-issued
  state block is the likely mistake.
- **Path:** the gradient quad rides the rlgl triangle path, not the pinned 2D
  sprite path (`rlpsp_2d.c` packs one tint per quad), so it shows up as an
  `arrays` draw with four colours, and `teximages` stays 0.
- **Counters:** draws +1 for the sky, 0 for the viewmodel; texture images 0 —
  a sky that uploads a texture has taken the wrong route.
- **Work time:** plain build; unmoved inside the run spread. The clear is the
  only new command.
- **Pixel evidence:** the captures at 480×272 are the gate (gradient present,
  weapon no longer clipped). The profiler cannot see "looks right".

**Implementability note.** rlgl's `ClearBackground` clears colour **and** depth
(`rlgl.h:2361`), and the driver's clear is scissor-aware (`egl.c:439`). The
viewmodel recipe therefore needs a named way to clear depth only — that is the
platform entry §4 is looking for.

## 6. Measurements

| # | Arm | Build | Sky | Weapon | Draws/frame | Capture | basic_shapes | batch_check |
|---|---|---|---|---|---|---|---|---|
| 0 | baseline | b45 | flat | clipped (hidden) | 6 | reference | 284 | 613 |
| 1 | sky | b45 | gradient | clipped | 7 | +18,366 px, all in the sky band | 284 | 613 |
| 2 | sky + viewmodel | b45 | gradient | **drawn over the wall** | 8 | +14,350 px, all inside `y≥120`; 0 px outside | 284 | 613 |

The sample is vsync-bound at 6 frames, so frame time is not an instrument here; the structural claims are
the counters (`arrays` 36 / 42 / 48 over 6 frames, i.e. 6 / 7 / 8 draws) and the capture diffs. A clear is
not a draw: the viewmodel's +1 is the second weapon draw, not the depth clear.

## 7. Exit criteria

- Both recipes work in their samples on hardware, captured, and are written into `docs/psp/recipes/` with the
  exact call order.
- **The scissor probe is part of the gate**: an asymmetric rectangle clears exactly its rows, before and
  after the recipe's use of it (this is what T0a measured; repeat it if `glScissor` is touched again).
- The gates are exact and the work time is unmoved.
- Any platform entry added is named, documented and listed as the only core-adjacent change.
- Library hash recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

**T0a — precondition, done (2026-12-08).** Probe: `BeginScissorMode(100, 40, 200, 60)` + `ClearBackground`.
On `b44` the red region rendered at rows **172..231** (mirrored); on `b45` at **40..99**. The bug was
`glScissor` handing GL-space y to `sceGuScissor`; the fix is `pspgu.height - (y + height)`, with the
draw-target height so FBO scissors inherit it. Gates on `b45`: `basic_shapes` 284, `batch_check` 613,
FBHASH `86b1e3c2 / c4b13eb4 / 670d502c`.

**T0..T3 — sample, sky, colours, viewmodel, done.** `psp-tests/sky_viewmodel` is one app with `SKY`,
`VIEWMODEL` and `PITCH` switches. The scene is a low wall with sky above it, a tall pillar (the scissor
witness), a wall edge 1.1 m in front of the eye, and two bars that poke through geometry. Facing +z puts
world +x on screen-left; the sample renders as designed.

- **Sky (T1):** 18,366 px changed between arm 0 and arm 1, confined to the sky band above the wall. The
  world z-tests over it: the wall, slab and ground pixels are identical in both arms.
- **Colours (T2):** the log and the capture agree at three pitches — −6° `(144,148,160)`, +25°
  `(72,108,184)` (zenith), −18° `(192,172,152)` (horizon). At −35° the whole visible sky is horizon
  colour, which is the recipe's expected degenerate case.
- **Viewmodel (T3):** 14,350 px changed between arm 1 and arm 2, **every one inside `y≥120`**; zero
  changed above it. The weapon that was hidden behind the wall edge now draws over it, and the pillar's
  bar — outside the rectangle — stays hidden. That is the scissor proof, not an assertion about it.

**T4 — API fit, done.** The sky needs no new entry (`rlDisableDepthTest`, `BeginMode2D`,
`DrawRectangleGradientV`). The viewmodel does: `PSP_ClearDepthRegion(int x, int y, int width, int height)`
in `src/raylib.h`, implemented in `src/platforms/rcore_psp.c`; top-left screen pixels, batch flushed,
depth only, scissor restored. It is the only core-adjacent change.

**T5 — gates and recipe, done.** `basic_shapes` 284, `batch_check` 613, FBHASH
`86b1e3c2 / c4b13eb4 / 670d502c` on the new library. The recipe is
[`docs/psp/recipes/sky-and-viewmodel.md`](../recipes/sky-and-viewmodel.md), in the nav.

**Profiler pass (§5b), as far as it applies.** Counters over 6 frames: `arrays` 36 (arm 0), 42 (arm 1),
48 (arm 2) → 6 / 7 / 8 draws per frame; the sky adds exactly one draw, the viewmodel exactly one more
(the second weapon draw), and the depth clear adds no draw. No texture is uploaded (`binds` is 0 in arm 0
and 6 in the sky arms — the panel/2D binds, not a sky texture). Frame time is vsync-bound in a 6-frame
sample and is not used as evidence.

**Traps found and fixed while building it** (both now in the recipe's Traps section):

- a zero-initialised `Camera2D` has `zoom = 0`, which collapses the ortho matrix: the gradient silently
  did not draw and the frame looked like the clear colour;
- a single 24×24 ground slab has vertices behind the camera, so the GE drops the primitive whole and the
  clear colour shows through as "ground" — the same no-X/Y-clipping trap the phase already documents.

**T6 — closed.** Adopted as a sample and a recipe. Driver `b45`, library `6151b392…`.

## 9. Follow-ups

- A textured skybox (a single 360° strip) is the next step if a gradient is not enough; it costs VRAM and is a
  separate sprint.
- The depth-clear recipe is the mechanism a portal-style mask needs (see 111's follow-up); note the pair.
- If `ClearBackground`'s eager depth clear shows up in a profile, a `PSP_ClearColorOnly` variant is a candidate,
  measured first.
- **`b45` changes what every scissor in the corpus does.** No existing test uses an asymmetric rectangle, so
  the gates stand, but any UI/raygui screen that scissors a panel should be looked at once on hardware.
- The FBO path shares `glScissor`; a scissored clear inside `BeginTextureMode` is untested and is the first
  thing to check if a render target's region lands mirrored.
