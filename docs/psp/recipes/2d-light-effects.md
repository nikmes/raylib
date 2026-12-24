# 2D light effects (PSP platform helper)

Opt-in 2D lighting for the PSP backend without touching raylib core: a half-resolution
colour-only lightmap accumulates an ambient colour plus additive radial lights, then
multiplies over the scene with the driver's `Cd*Cs` blend pair. The API lives in
`src/platforms/rlpsp_light2d.h` (installed with `platforms/`).

## Use

```c
#include "platforms/rlpsp_light2d.h"

PspLight2DTarget lights = rlpspLoadLight2DTarget(2);   // 240x136 logical, 256x256 padded
PspLight2D glows[4] = {
    { { 120, 80 }, 90, { 255, 80, 60, 255 } },
    // position in screen pixels, radius in screen pixels, RGB tint, A = intensity
};

BeginDrawing();
    ClearBackground(raylibBackground);
    // ...draw the scene geometry...

    if (lights.ready)
    {
        rlpspBeginLight2D(&lights, (Color){ 70, 70, 84, 255 }); // ambient
        rlpspDrawLight2D(&lights, glows, 4);
        rlpspEndLight2D(&lights);
    }
    // HUD and sprites after the light pass use normal alpha blending
EndDrawing();

rlpspUnloadLight2DTarget(&lights);
```

`rlpspBeginLight2D`/`rlpspEndLight2D` are a pair inside the drawing block. A zeroed or failed
target (`ready == 0`) draws the lights as direct additive glows on the screen; ambient
darkening is not applied in that fallback. Only one light pass may be active at a time.

### Baked static layer (opt-in, P7-S13)

When most lights are static, bake ambient + static lights once into a `PspLight2DBake`
colour-only FBO (same downscale/format as the target) and accumulate only dynamic lights per
frame:

```c
#include "platforms/rlpsp_light2d.h"

PspLight2DBake bake;
memset(&bake, 0, sizeof(bake));

BeginDrawing();
    ClearBackground(bg);
    // ...scene...
    if (lights.ready)
    {
        // create during the drawing frame and use it in that same frame
        if (!bake.ready)
            rlpspBakeLight2D(&bake, &lights, ambient, staticLights, nStatic);
        rlpspBeginBakedLight2D(&lights, &bake, ambient);   // falls back to direct if
        rlpspDrawLight2D(&lights, dynamicLights, nDyn);    // bake is unready/mismatched
        rlpspEndLight2D(&lights);
    }
EndDrawing();

rlpspUnloadLight2DBake(&bake);   // not while a pass is active
rlpspUnloadLight2DTarget(&lights);
```

- `rlpspBakeLight2D` returns 1 and sets `bake.ready = 1` on success, 0/`ready = 0` on invalid
  args, unready target or allocation failure. Re-baking with the same width/height/downscale/
  format reuses the existing target; a mismatch frees and recreates it. `rlpspUnloadLight2DBake`
  ends an active pass that uses that bake before freeing.
- `rlpspBeginBakedLight2D` copies the baked layer into the target (additive, opaque), then the
  caller accumulates dynamic lights with `rlpspDrawLight2D` and composites with
  `rlpspEndLight2D` as usual. An unready, zeroed or size/format-mismatched bake falls back to
  `rlpspBeginLight2D(target, ambientFallback)` with the supplied lights.
- Pixel parity: static-only, static+dynamic, zero-static and re-bake match the direct path
  exactly (probe hashes and sample `SHOTHASH` identical). VRAM: +256 KiB at d2 8888 (half that
  at 5650), 12-cycle create/unload delta 0.
- **Cost note (measured on PSP Street / driver `b64`):** the per-frame copy+swap costs more GE
  fill than the static light quads it replaces — LIGHTS=8 4.134→5.546 ms, LIGHTS=32
  5.141→6.032 ms (direct vs baked, 600f VSYNC=0). Keep the direct path unless profiling shows
  the static light count dominates; the bake is exact and lifecycle-clean, but not a win here.
- **Driver quirk:** recreating a bake after a used bake was unloaded recycles the same FBO/
  texture ids and can show stale bottom-row blocks on `b64`. Re-baking in place (same size/
  format reuses the target) avoids it; create the bake once and re-bake rather than
  unload/recreate. Create the bake during a drawing frame and use it in that frame.
- `light2d_probe` `BAKE=1` runs the bake arms; it hashes the frame with `PSP_FramebufferHash()`
  after `sceKernelDcacheWritebackInvalidateAll()` (using `LoadImageFromScreen` without the
  cache invalidate on back-to-back frames can show stale 64-byte blocks in trailing rows).

## How it works

- **Target:** colour-only FBO (`rlLoadFramebuffer` + `rlLoadTexture(NULL, w, h, R8G8B8A8, 1)` +
  attach `COLOR_CHANNEL0`/`TEXTURE2D` + `rlFramebufferComplete`), default logical 240×136
  (480×272 / downscale 2), padded 256×256 8888 = **256 KiB**, no depth. `PSP_LIGHT2D_TARGET_5650=1`
  wraps target creation in `PSP_SetTextureFormat(PSP_TEXTURE_5650)`/restore for a 128 KiB target;
  `rlpspLoadLight2DTarget(3)` gives 160×91 (128 KiB 8888 / 64 KiB 5650), opt-in with quantisation.
- **Begin:** flush with `rlDrawRenderBatchActive()`, `BeginTextureMode`, clear to ambient,
  switch to `RL_BLEND_ADDITIVE`.
- **Lights:** generated 64×64 radial falloff texture (white RGB, alpha ramp) drawn as tinted
  quads at `1/downscale`; RGB tint, alpha intensity.
- **End:** flush, `EndTextureMode`, set `glBlendFunc(GL_ZERO, GL_SRC_COLOR)` (driver multiplies
  `Cd * Cs`), draw the target full-screen with a positive source rect
  `(0,0,width,height)` (do not use the `-height` flip), flush, restore
  `rlSetBlendMode(RL_BLEND_ALPHA)`.
- Native builds use the `rlnGlBlendFunc` shim so no GL entry point is linked.

## Measured facts and limits (driver b64, PSP Street, Lane B)

- `light2d_probe`: ambient / single / overlap / corner / orientation / restore all PASS
  (`LIGHT2D_GATE PASS`, capture `74229c0f…`); fallback PASS; 12 create/unload cycles delta 0;
  `BAKE=1` all arms PASS (`BAKE_GATE PASS`, capture `74229c0f…`). Default is 8888 target
  downscale 2 (256 KiB), pinned composite (`RLPSP_LIGHT2D_PINNED_COMPOSITE=1` adopted P7-S9,
  byte-identical), batched light run + cull (`PSP_LIGHT2D_BATCH=1` adopted P7-S13, exact; draw
  stage 39.3→36.4 µs) and lazy begin + identity-ambient skip (`PSP_LIGHT2D_SKIP=1` adopted
  P7-S13; zero-light non-white exact, white-ambient no-light 3.769→0.549 ms = no pass, white
  multiply identity quantisation 4/8). `DOWNSCALE=3` (160×91, 128 KiB 8888 / 64 KiB 5650)
  passes the probe within tolerance; `PSP_LIGHT2D_TARGET_5650=1` halves target VRAM (128 KiB at
  downscale 2) but has quantised captures. Both are opt-in. `PSP_LIGHT2D_SCISSOR=1` is
  opt-in/rejected (4.127→4.068 ms, quantised capture differs).
- Demo `psp_2d_lights` 600 frames VSYNC=1: 4 lights 16.678 ms / 59.96 fps capture
  `4fcf7049…` (Lane A 16.673 / 59.98, same capture). VSYNC=0 average frame (final, P7-S13
  defaults): 0.540 ms (LIGHTS=0), 3.814 (1), 4.127 (8), 5.136 (32); opt-in `DOWNSCALE=3`:
  0.545 (0), **3.009 (8)**, 3.797 (32); combined 5650+pinned+downscale-3: 3.032 (8), 3.778 (32).
  Best light extra is **+2.464 ms at 8 lights** (vs +3.587 at downscale 2), still ~0.96 ms over
  the ~1.5 ms budget. Stage CPU begin/draw/end is 20.7/102.3/104.4 µs (227.4 total; lazy begin
  moves pass-begin into draw) — the cost is GE fill, not CPU submission.
  Storm demo (also consumes light2d) capture `4c091358…`; 600f v1 16.684 ms / work 7.823,
  v0 avg 7.645 / work 7.887 (t0 7.986/8.070; layout + variance; same captures).
- Render targets are sampled opaque RGB. The GE draw buffer retains no alpha in 8888, 4444
  or 5551 (all alpha readback 0), so transparent targets are unsupported.
- Bilinear filtering on a render target works when requested (`SetTextureFilter(target.texture,
  TEXTURE_FILTER_BILINEAR)`); default remains `GU_NEAREST` (half-res lightmap is 2×2 blocks).
- Render-target stride must be ≥64 and a multiple of 64; logical sizes below 64 are promoted
  by the driver. Odd logical dimensions need the rounded-up draw offset, fixed in `gl_fbo.c`.
- A colour-only FBO detaches the screen depth buffer and disables/restores `GU_DEPTH_TEST`;
  a depth-tested scene after unbind matches the no-FBO reference.
- Do not use `IsRenderTextureValid()` on the colour-only target (it requires a depth id).
- Driver trap: `glClear` must open the GU list before emitting clear colour/depth state in
  `GU_SEND` mode, or a target clear colour leaks into the next frame's screen clear.

## What to avoid

- Do not rely on target alpha, blending a transparent target, or per-pixel lighting without a
  shader backend.
- Keep the target and falloff texture created once outside the frame loop; there is no
  per-frame allocation or upload.
- Call `rlDrawRenderBatchActive()` before every blend or framebuffer state change, and restore
  alpha blending after the multiply composite.
- Lightmaps are drawn at screen resolution with the target's filter; half-res is intentional
  (CPU and fill savings, 2×2 blocks).
