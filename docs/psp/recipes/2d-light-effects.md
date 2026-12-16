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

## How it works

- **Target:** colour-only FBO (`rlLoadFramebuffer` + `rlLoadTexture(NULL, w, h, R8G8B8A8, 1)` +
  attach `COLOR_CHANNEL0`/`TEXTURE2D` + `rlFramebufferComplete`), default logical 240×136
  (480×272 / downscale 2), padded 256×256 8888 = **256 KiB**, no depth.
- **Begin:** flush with `rlDrawRenderBatchActive()`, `BeginTextureMode`, clear to ambient,
  switch to `RL_BLEND_ADDITIVE`.
- **Lights:** generated 64×64 radial falloff texture (white RGB, alpha ramp) drawn as tinted
  quads at `1/downscale`; RGB tint, alpha intensity.
- **End:** flush, `EndTextureMode`, set `glBlendFunc(GL_ZERO, GL_SRC_COLOR)` (driver multiplies
  `Cd * Cs`), draw the target full-screen with a positive source rect
  `(0,0,width,height)` (do not use the `-height` flip), flush, restore
  `rlSetBlendMode(RL_BLEND_ALPHA)`.
- Native builds use the `rlnGlBlendFunc` shim so no GL entry point is linked.

## Measured facts and limits (driver b63, PSP Street, Lane B)

- `light2d_probe`: ambient / single / overlap / corner / orientation / restore all PASS
  (`LIGHT2D_GATE PASS`, captures `74229c0f…`); fallback PASS; 12 create/unload cycles delta 0.
- Demo `psp_2d_lights` 600 frames VSYNC=1: 4 lights 16.686 ms / 59.93 fps, 8 lights
  16.688 ms / 59.92 fps. VSYNC=0 average frame: 0.580 ms (LIGHTS=0), 3.816 (1), 4.127 (8),
  5.137 (32) — the fixed ~3.2 ms is the full-screen target composite and exceeds the sprint's
  ~1.5 ms light-pass budget (recorded residual; optimize the composite before heavy use).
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
