# Sprint 113 (P10-S39) — Sky gradient and depth-cleared viewmodel recipes

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S39 |
| Branch / base commit | `master` @ `ec073ae0`; driver pspgu `b43` (`09356e90…`) |
| Started / closed | 2026-12-06 (written) / — |
| Build number(s) | library `libraylib.a` rebuilt; two new samples |
| Tasks | 0/7 |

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

**Why it matters.** These are the two cheapest "does it look like a game" wins in the set:

- A gradient sky costs **one quad and one clear**: no texture, no VRAM, s16 positions so 16 bytes per vertex.
  Every outdoors sample in `examples/` looks flat without it.
- A depth-cleared viewmodel is the difference between a weapon that clips into a wall and one that does not,
  and it is one clear with a scissor — the same command the sky uses.

They are also the two places where our own API shape is the obstacle, not the driver: the recipe must fit
raylib's `EndMode3D` / `BeginMode2D` boundary or it becomes a core edit (P10-S25's rule).

**Read before acting**, in this order:

1. `tools/pspgu/gl_state.c:35-65` — `glClear`'s mask handling and the reversed-range conversion.
2. `tools/pspgu/egl.c:430-445` — the scissor-limited `sceGuClear`.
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
# both samples are created by this sprint: the sky demo in T1, the viewmodel in T3
( cd psp-tests/sky_viewmodel && find . -name '*.o' -delete && make >/tmp/sky.log 2>&1 )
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

- Clean worktree at `ae481762`; library and driver build; the 3D sample's camera is exposed (position, pitch,
  FOV) so the gradient can follow it.
- `glClear` depth works and is scissor-aware (verified: `gl_state.c:49`, `egl.c:439`).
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
  spread. Build traps: `PLATFORM=PLATFORM_PSP`, lane install ordering, header staging.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: the 3D sample with a flat clear; the viewmodel clipping case | todo | two captures, the clip is visible | §6 |
| T1 | Sky: clear colour+depth, draw the gradient in 2D with depth off | todo | the horizon follows the camera pitch; world z-tests over it | §4.1 |
| T2 | Colour: horizon/zenith sampling from pitch and FOV | todo | pitch up → zenith dominates; pitch down → horizon; capture | §4.2 |
| T3 | Viewmodel: scissored depth-only clear between world and weapon | todo | the weapon stops clipping; the wall behind is unchanged | §4.3 |
| T4 | Check the API fit: is a `PSP_*` entry needed, or does stock raylib express it? | todo | the sample uses stock calls where possible; any platform entry listed | §4.4 |
| T5 | Capture both, gates, and document the recipe in the samples docs | todo | 284 / 613 exact; the two captures in §6 | §6 |
| T6 | Close: adopt as samples, record the library hash | todo | decision in §8 | §8 |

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

After the world, `PSP_ClearDepthRegion(x, y, w, h)` shaped entry: set the scissor, `glClear(GL_DEPTH_BUFFER_BIT)`
so the existing conversion applies, restore the scissor, draw the weapon with the normal 3D pipeline at a near
scale. If stock raylib can express it (`BeginScissorMode` + `ClearBackground` would clear colour too), the
platform entry is justified; T4 decides with that test.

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

| # | Arm | Build | Sky | Weapon clips? | 3D work ms | basic_shapes | batch_check |
|---|---|---|---|---|---|---|---|
| 0 | baseline | | flat | yes | | 284 | 613 |
| 1 | sky | | gradient | yes | | | |
| 2 | sky + viewmodel | | gradient | no | | | |

## 7. Exit criteria

- Both recipes work in their samples on hardware, captured, and are written into the samples documentation with
  the exact call order.
- The gates are exact and the work time is unmoved.
- Any platform entry added is named, documented and listed as the only core-adjacent change.
- Library hash recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

Not started. Written 2026-12-06.

## 9. Follow-ups

- A textured skybox (a single 360° strip) is the next step if a gradient is not enough; it costs VRAM and is a
  separate sprint.
- The depth-clear recipe is the mechanism a portal-style mask needs (see 111's follow-up); note the pair.
- If `ClearBackground`'s eager depth clear shows up in a profile, a `PSP_ClearColorOnly` variant is a candidate,
  measured first.
