# Sky gradient and depth-cleared viewmodel

> Both recipes ran on hardware (PSP-1000, driver pspgu `b45`, library `6151b392…`) with the sample
> `psp-tests/sky_viewmodel`. Numbers are in [Measured](#measured).

## Problem

A 3D scene needs a backdrop behind its geometry and a first-person weapon that does not clip into the
world. Stock raylib clears colour **and** depth together, so neither can be expressed without a way to
clear depth on its own.

## When to use it

- **Sky gradient**: an outdoor or open space where the camera can pitch up enough to see above the
  geometry. It is a backdrop, not geometry: one quad, no texture, no VRAM.
- **Depth-cleared viewmodel**: a weapon, tool or hands model placed near the camera that intersects walls
  or the floor when the player stands close. That intersection is the whole reason for the recipe.

Wrong for:

- A **textured skybox** (cubemap or 360° strip) — that is geometry and costs VRAM; this recipe does not
  cover it.
- A **second viewport** or split screen — the clear is per rectangle in one frame, not per view.
- Cases where the weapon is legitimately part of the world (a thrown object in flight): clearing depth
  would draw it through walls, which is exactly the bug in reverse.

## Solution

Both halves live in `psp-tests/sky_viewmodel/main.c`. Order per frame:

```c
BeginDrawing();
    ClearBackground(skyBottom);            // colour + depth; the driver clears depth to FAR

    // --- sky: drawn first, in 2D, with the depth test off ---
    rlDisableDepthTest();
    Camera2D screen = { 0 };
    screen.zoom = 1.0f;                    // zoom 0 collapses the matrix and nothing draws
    BeginMode2D(screen);
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), skyTop, skyBottom);
    EndMode2D();

    BeginMode3D(camera);                   // turns the depth test back on
        drawWorld();

        // --- viewmodel: depth-only clear inside a rectangle, then draw again ---
        PSP_ClearDepthRegion(0, 120, 480, 152);
        DrawCube(weapon, ...);             // same call as the world pass; the clear is the difference
    EndMode3D();
EndDrawing();
```

Colours from the camera pitch and vertical FOV:

```c
static Color skyColour(float elevation)      // radians
{
    float t = sinf(elevation);
    if (t < 0.0f) t = 0.0f;                  // below the horizon: all horizon colour
    if (t > 1.0f) t = 1.0f;
    float s = powf(t, 0.65f);                // the soft knee; without it the horizon line is hard
    return ColorLerp(SKY_HORIZON, SKY_ZENITH, s);
}

float halfFov = camera.fovy*DEG2RAD*0.5f;
Color skyTop    = skyColour(pitch + halfFov);   // top edge of the field of view
Color skyBottom = skyColour(pitch - halfFov);   // bottom edge
```

`PSP_ClearDepthRegion(x, y, width, height)` takes **screen pixels, top-left origin**, like
`BeginScissorMode`. It flushes the batch, sets the scissor, issues a depth-only `glClear`, and restores
the scissor. It does not change colour, blend, cull or the clear depth value.

## Why it works

- The sky is drawn before the world with the depth test off, so it neither tests nor writes. The world
  then z-tests over it, and the frame's initial depth clear (to far) is what makes that possible.
- `BeginMode3D` enables the depth test and `EndMode3D` disables it, which is why the sky needs no explicit
  re-enable — but call `rlEnableDepthTest()` yourself if you draw the sky between 3D passes.
- The viewmodel clear keeps the depth buffer's far value where the weapon will draw, so every weapon
  fragment passes `LEQUAL` regardless of what the world stored. The scissor limits that to the rectangle,
  so a HUD or a second region keeps the world's depth.

## Measured

| what | value | conditions |
|---|---|---|
| sky changed pixels | 18,366, confined to the sky band | `[measured: PSP-1000, b45]` |
| sky top, pitch −6° | `(144,148,160)` | sample log + capture |
| sky top, pitch +25° | `(72,108,184)` — zenith dominates | capture |
| sky top, pitch −18° | `(192,172,152)` — horizon dominates | capture |
| viewmodel changed pixels | 14,350, **0 above the rectangle** | capture diff, region `y≥120` |
| draws per frame | 6 baseline / 7 with sky / 8 with viewmodel | counters, 6 frames |
| list cost of the clear | no draw added | counters: `arrays` 42 → 48 is the second weapon draw |
| gates | `basic_shapes` 284, `batch_check` 613, FBHASH `86b1e3c2 / c4b13eb4 / 670d502c` | exact |

## Traps

- **`Camera2D.zoom` must be 1.** A zero-initialised `Camera2D` collapses the ortho matrix; the gradient
  simply does not draw and the frame looks like the clear colour. Symptom: `DrawRectangleGradientV` has
  no effect, no error.
- **A huge ground quad is dropped whole.** The GE has no X/Y clipping: a primitive with a vertex outside
  the 4096-pixel window is discarded. One 24×24 slab with vertices behind the camera vanishes and the
  clear colour shows through as "ground". Keep the floor in front of the camera or tessellate it.
- **Facing +z, world +x is on screen-left.** A camera that looks along +z is turned 180° from the default
  −z view, so the scene is mirrored against your mental map. That is correct; do not "fix" the projection.
- **The clear must be after the world's flush.** The batch is still in RAM when you call it; the platform
  entry flushes first. A hand-rolled `glClear` without `rlDrawRenderBatchActive()` clears *before* the
  world draws, which does nothing visible except in the profiler's list order.
- **A depth clear is not a colour clear.** `ClearBackground` inside the rectangle would erase the world;
  that is why this is a `PSP_*` entry and not a recipe.

## Sources

- `ports/pocket3d/domain/crates/pocket3d-gu/src/sky.rs` — clear, 2D s16 gradient quad, `pow(t, 0.65)`
  mix, sky brush faces skipped at cook time (OpenStrike).
- `ports/pocket3d/domain/crates/pocket3d-gu/src/mesh.rs:55-58` — `clear_depth_for_viewmodel()`.
- Driver: `tools/pspgu/gl_state.c` `glClear`/`glScissor`; `src/platforms/rcore_psp.c`
  `PSP_ClearDepthRegion`.
- Sprint: [P10-S39](../sprints/113-phase10-sky-viewmodel-recipes.md).

## Used by

`psp-tests/sky_viewmodel` (this sprint). Not yet used by any shipped sample; the outdoors samples are
the intended first users.
