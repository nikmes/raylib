# Sprint 133 (P7-S7) — 2D light-like effects without touching core raylib

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (follow-on after P7-S1–S6) |
| Sprint | P7-S7 |
| Branch / base commit | `master` @ `065f5f76b` (2026-12-16 upstream merge); worktree carries unrelated uncommitted sample work and driver `b61` — stage only this sprint's paths |
| Started / closed | 2026-12-16 (written) / 2026-12-16 |
| Build number(s) | driver pspgu `b61` → **`b63`** (T1 multiply pair + T7 render-target follow-up + clear-order/odd-offset fixes; content hash `0fc304b38d306739f2130b7356cdc4edf89ac671b7d465d49df216d1eca09c8f`); library `libraylib.a` sha256 `7724a3b8481ce2df…` |
| Tasks | 6/7 done — T5 residual (cost budget) blocked; all other tasks done |

## 0. Handover

**Situation.** The PSP port has fixed-function 3D lighting and fog, but no 2D lighting and no
programmable shaders. The 2D path already has additive blend modes and real render-to-texture;
what it lacks is a way to accumulate lights and darken the scene around them in a 2D frame.
This sprint adds an **opt-in PSP platform module** (`src/platforms/rlpsp_light2d.{c,h}`) plus one
driver blend-pair mapping, with **zero changes to raylib core files**, so desktop and existing PSP
rendering are untouched.

**What already works.**

- **Additive 2D blending works.** `rlSetBlendMode` (GL11 PSP block, `src/rlgl.h:2398`) and the
  driver (`tools/pspgu/gl_state.c:160`) implement ALPHA, ADDITIVE, ADD_COLORS and
  ALPHA_PREMULTIPLY. `psp-tests/blend_gate` passes on the native build.
- **Render-to-texture works on pspgu.** `tools/pspgu/gl_fbo.c` supports one colour attachment.
  A 256×256 8888 target is 256 KiB and passes the `rtt_probe` parity gate. Current limits that
  T7 closes: render targets are sampled with `GU_TCC_RGB` (8888 draw buffers retain no alpha, so
  a target is opaque RGB), sampling is forced to `GU_NEAREST` (`tools/pspgu/gl_texture.c:722-726`),
  targets narrower than 64 are rejected (`pspguTextureRenderTarget` requires `padW >= 64` at
  `gl_texture.c:1636`; `glRenderbufferStorage` rejects width < 64 at `gl_fbo.c:324`), and
  `glReadPixels` expands only 5650 and 8888 (`tools/pspgu/gl_query.c:115`). `pspGL` has no FBOs:
  `rlLoadFramebuffer` returns 0 and logs once.
- **Colour-only FBOs have a latent depth-state bug.** `glBindFramebuffer` saves
  `pspgu.depthOffset` but only overwrites it when a depth renderbuffer is attached
  (`gl_fbo.c:190,228`); with no depth attachment the screen depth buffer stays bound at the
  target's stride and `glClear`/depth commands can still touch it. T7d detaches the depth buffer
  for colour-only targets and restores it on unbind; T2 depends on T7d.
- **Power-of-two padding.** A 240×136 lightmap pads to 256×256: **256 KiB** at 8888, **128 KiB**
  at 16-bit. `LoadRenderTexture` always allocates a depth renderbuffer; the lightmap does not
  need one, so create a colour-only FBO directly through `rlLoadFramebuffer` /
  `rlLoadTexture` / `rlFramebufferAttach` / `rlFramebufferComplete`. `IsRenderTextureValid()`
  requires a depth attachment, so the helper must not use that predicate for the colour-only
  target.
- **The fog-of-war driver follow-up is T7.** `textures_fog_of_war` needs a 25×15 target, target
  alpha through `ClearBackground(BLANK)` / `Fade(BLACK, 0.8)`, and `TEXTURE_FILTER_BILINEAR` on
  the target; T7a–T7c add filter honouring, sub-64 stride promotion and alpha-capable targets with
  readback/gates. The sample port itself belongs to Phase 13 after T7, not this sprint.
- **The multiply pair is missing.** `glBlendFunc` silently maps unknown pairs to alpha.
  `pspgu.h` documents `GU_OTHER_COLOR` (dst colour as source factor, src colour as destination
  factor) and `GU_FIX`; `GL_ZERO, GL_SRC_COLOR` should map to `GU_FIX(0), GU_OTHER_COLOR`, giving
  `Cd * Cs`. This is a hypothesis until T1 proves it on device.
- **Direct additive glows already batch.** `BeginBlendMode(BLEND_ADDITIVE)` plus the existing
  batcher (or `rlpspDrawTextureQuadsEx`) draws tinted glow sprites with one draw per texture run.
  That is the zero-VRAM tier and the fallback when no FBO exists.

**Design boundary — what is "core raylib".** These files must have **zero diff**:
`src/raylib.h`, `src/rcore.c`, `src/rlgl.h`, `src/rshapes.c`, `src/rtext.c`, `src/rtextures.c`,
`src/rmodels.c`, `src/raudio.c`, `src/raymath.h`, `src/rcamera.h`, `src/rgestures.h`.
All changes live in:

- new `src/platforms/rlpsp_light2d.c` and `src/platforms/rlpsp_light2d.h` (public additive header,
  installed by the existing `cp -r src/platforms` step);
- one `OBJS += platforms/rlpsp_light2d.o` line in the PSP block of `src/Makefile`;
- `src/platforms/rlpsp_native_gl.c/.h` — a `rlnGlBlendFunc` shim for the native build;
- `tools/pspgu/gl_state.c`, `gl_texture.c`, `gl_fbo.c`, `gl_query.c` and `pspgu_internal.h`
  (blend pair, T7 render-target follow-up and build tags);
- `psp-tests/light2d_probe/` and new `rtt_probe` arms for T7, a new demo sample, docs.

**Read before acting**, in this order:

1. [Sprint 132 §8](132-phase10-external-instruments.md#8-result) and
   [memory map §9](../memory-map.md#9-traps-that-will-bite-here) — traps: state leaks, blending
   flush order, render-target alpha, driver hashes, device session rules.
2. `tools/pspgu/gl_state.c:160-199` (`glBlendFunc`), `tools/pspgu/gl_fbo.c` (FBO bind/save and
   `glRenderbufferStorage`), `tools/pspgu/gl_texture.c:700-760` (render-target sampling) and
   `gl_texture.c:1631-1688` (`pspguTextureRenderTarget`), `tools/pspgu/gl_query.c:80-150`
   (readback formats), `tools/pspgu/pspgu_internal.h` (`PSPGU_BUILD`).
3. `src/rlgl.h:2398-2430` (`rlSetBlendMode` GL11 PSP block), `src/rlgl.h:1980-2020`
   (PSP framebuffer enable/disable), `src/platforms/rlpsp_native_gl.c/.h` (native GL shim pattern),
   `src/platforms/rl_native.c:576-590` (`rlEnableFramebuffer`/active tracker),
   `src/platforms/rlpsp_2d.h` (public platform-header pattern).
4. `src/rcore.c:1085-1134` (`BeginTextureMode`/`EndTextureMode`), `src/rtextures.c:4743-4792`
   (`LoadRenderTexture`/`UnloadRenderTexture`), `psp-tests/blend_gate/main.c` (pixel gate pattern),
   `psp-tests/rtt_probe/main.c` (target lifecycle pattern).
5. `docs/psp/sprints/065-phase10-render-to-texture.md` §Design notes and §7 — measured RTT limits
   and the 300×200 rejection; `docs/psp/sprints/100-phase10-2d-quad-fast-path.md` and `101` —
   the core-diff and gate discipline.

**First action.** Run `tools/pspgu-build.sh --check` and confirm the installed driver is at least
`b61`; record the library hash. Then add the T1 multiply pair and a bare probe arm before writing
the full module, so the GE factor mapping is proven against a CPU model first.

**Hard rules.**

- **Zero core diff.** Never edit the core files listed above. New behaviour is opt-in and
  `PLATFORM_PSP`-guarded; desktop and existing PSP paths stay unchanged.
- **Flush before state changes.** Pending 2D vertices are emitted with the *current* blend state.
  Flush with `rlDrawRenderBatchActive()` before `glBlendFunc`, before binding an FBO, and before
  restoring blend state. Any helper call that changes blend must flush again before restoring
  ALPHA.
- **No state leaks.** The API leaves the screen bound, alpha blending restored, and the default
  texture state intact. A normal `DrawTexture`/`DrawText` after `rlpspEndLight2D` must match the
  no-lights reference. Flush pending 2D vertices with the public `rlDrawRenderBatchActive()`
  before every blend/framebuffer state change; it flushes both the 2D batch and the merged 3D
  run on the GL11 and native builds.
- **Colour-only targets must not own depth.** T7d detaches `pspgu.depthOffset` when an FBO has no
  depth renderbuffer and restores the scene depth on unbind; clearing a colour-only target must
  leave the screen depth contents intact.
- **Render-target driver changes stay opt-in per target.** Existing 256×256 `rtt_probe` parity
  (`MODE=direct|rtt|depth|churn|readback|size`) and the 284/613 gates must remain unchanged;
  filter is honoured only when the app sets a filter on the target, and alpha sampling only for
  an alpha-capable target format.
- **Lightmap is RGB, opaque.** Do not rely on alpha in the render target; encode intensity in
  RGB (or use additive RGB accumulation and a tinted radial texture with `SRC_ALPHA, ONE` while
  drawing into it). Render targets are sampled `GU_NEAREST`; half-res is 2×2 blocks.
- **No per-frame allocation or upload.** The target and falloff texture are created once and
  unloaded explicitly. No full GE wait, no mid-frame texture upload.
- **Degrade visibly, never crash.** Without an FBO (pspGL, allocation failure) the API logs once
  and falls back to direct additive light sprites on the screen; it does not silently draw
  nothing.
- **Colour order:** driver/GE colours are `0xAABBGGRR`; raylib `Color` is `{r,g,b,a}`. Convert at
  the driver boundary only.
- **Device discipline.** Lane lock, `reset`, AC power, two identical captures per point, no
  plugins on gate runs. Scripts refuse without `PSP_DEVICE_APPROVED=1`; set it only with the
  user's explicit permission for the session.
- **Stage only this sprint's paths.** The current worktree has unrelated uncommitted samples and
  driver `b61` changes; keep them out of sprint commits. Commit messages carry the task ID:
  `sprint 133 T1: ...`. Refresh installed headers (`src/*.h` and `src/platforms/`) in every lane
  toolchain after header changes; a stale `rlgl.h`/`platforms/*.h` corrupts the batch layout
  (seen as an FPU exception in `rlgl_color_wheel`).

**Commands.**

```sh
cd /home/psp/raylib-psp
PSP_LANE_OWNER=studio-1 L=/home/psp/raylib-psp/tools/psp-lane.sh

# Device session: one lane only; lock it and take its toolchain (lane B default)
$L --lane b status && $L --lane b lock --purpose "P7-S7"
eval "$($L --lane b env)"          # exports PSPDEV, HOSTFS, PSP_PORT for lane B
export PATH="$PSPDEV/bin:$PATH"

# Baseline / driver state (never assume the installed archive)
tools/pspgu-build.sh --check
git status --short

# Build + install into the selected lane's toolchain only (never mix lane libs).
# `$L --lane b install` also copies src/libraylib.a and rebuilds the driver there.
tools/pspgu-build.sh && tools/pspgu-build.sh --verify-install
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 \
  && cp libraylib.a "$PSPDEV/psp/lib/libraylib.a" \
  && cp libraylib.a "$PSPDEV/psp/lib/libraylib_meaudio.a" )
for h in raylib.h rlgl.h raymath.h rcamera.h rgestures.h; do
  cp src/$h "$PSPDEV/psp/include/$h"
done
cp -r src/platforms "$PSPDEV/psp/include/"

# Probe (bounded, DONE + sleep); copy PRX into the lane root and run attached.
# pspsh needs -p "$PSP_PORT" (lane A is 11000, lane B 10000).
( cd psp-tests/light2d_probe && make clean && make )
cp psp-tests/light2d_probe/light2d_probe.prx "$HOSTFS/p7s7_probe.prx"
( cd "$HOSTFS" && ( printf './p7s7_probe.prx\n'; sleep 15 ) \
  | timeout 35 pspsh -p "$PSP_PORT" ) > /tmp/p7s7_probe.log 2>&1
# capture only after DONE; keep the last rendered frame, never send shell 'exit'
pspsh -p "$PSP_PORT" -e "scrshot host0:/p7s7_probe.raw"

# T7 gates (unique names in the shared lane root): small / filter / alpha arms
for arm in small filter alpha; do
  ( cd psp-tests/rtt_probe && make clean && make NATIVE=1 MODE=$arm )
  cp psp-tests/rtt_probe/rtt_probe.prx "$HOSTFS/p7s7_rtt_$arm.prx"
  # run attached as above, with pspsh -p "$PSP_PORT"; archive under /home/psp/evidence/p7s7/
done

$L --lane b unlock
```

Never build with a hard-coded `PSPDEV=/home/psp/pspdev` before selecting the lane: that installs
driver and library into the wrong toolchain. Lane A spot-checks repeat the block with
`--lane a` (and `unlock` lane B first).

T7d (`gl_fbo.c` depth detach) must be in the installed driver before T2's colour-only FBO gate
can pass; T7a–T7c are independent and can proceed in parallel with T1–T6.

Use unique PRX names and evidence paths (`/home/psp/evidence/p7s7/...`) so other sessions sharing a
lane root are not disturbed. Never run `reset` after the final capture.

**Do not touch.** The core raylib files above; `src/platforms/rlpsp_batch.h`, `rlpsp_2d.c`,
`rlpsp_mesh.c`, `rl_native.c` internals beyond the new blend shim; existing sample captures and
gate references (`batch_check`, `basic_shapes`, `blend_gate`, showcase hashes); audio files; any
lane while another owner holds it; unrelated uncommitted sample work.

**Done means** §8 below, with measured numbers and evidence in every task row.

## 1. Objective

Add an opt-in, PSP-only 2D light-effects API with **zero core raylib diff**:

- A colour-only lightmap target (default 240×136 logical → 256×256 padded 8888, **256 KiB**, no
  depth) is created once and survives create/unload cycles without leaking VRAM.
- A dark scene with ambient colour and N radial lights renders as additive lights accumulated in
  the lightmap, multiplied over the screen; results match a CPU model within 5650 quantisation
  tolerance for 0, 1 and overlapping lights, including screen edges/corners.
- The helper restores blend and texture state: a normal alpha sprite drawn afterwards is
  identical to the no-lights reference; two captures of the gate are byte-identical.
- Without FBO support (pspGL or allocation failure), the API logs once and falls back to direct
  additive light sprites.
- Existing gates are unchanged (`batch_check` 613, `basic_shapes` 284, `blend_gate` PASS, 2D
  showcase capture/hash, checksum `86b1e3c2 / c4b13eb4 / 670d502c`).
- Cost: full-screen multiply composite + half-res accumulation adds ≤ ~1.5 ms work at 8 lights;
  no vblank-step regression in the demo; VRAM delta recorded.

## 2. Why now

Phase 7 closed the 2D fast paths, and Phase 10 delivered RTT, additive blend modes and the
native backend. The remaining 2D capability gap is lighting: games need glows, coloured lights
and darkness without shaders. This is a Phase 7 follow-on that uses only existing platform
seams, keeps the port mergeable (zero core diff), and produces a reusable recipe for 2D games.
It is also the natural prerequisite for revisiting shader-blocked 2D examples such as
`shapes_top_down_lights` once shadow/mask composition is decided (not in this sprint).

## 3. Scope

**In:**

- Driver `glBlendFunc` multiply pair `(GL_ZERO, GL_SRC_COLOR)` mapped to GE
  `GU_FIX(0)` / `GU_OTHER_COLOR` (with the alternate `(GL_DST_COLOR, GL_ZERO)` documented if the
  first mapping does not behave); build tag `b62`.
- Native `glBlendFunc` shim `rlnGlBlendFunc` calling `pspguNativeBlendFunc`; no `gl*` symbol in
  the native ELF.
- T7 render-target follow-up (driver `b63`): honour `GL_TEXTURE_MIN_FILTER`/`GL_TEXTURE_MAG_FILTER`
  on render targets, legal ≥64-pixel stride for logical widths below 64, alpha-capable render
  targets with readback and `GU_TCC_RGBA` sampling, and colour-only FBO depth detach; new
  `rtt_probe` arms prove each change without altering the existing 256×256 RTT parity.
- New `src/platforms/rlpsp_light2d.{c,h}`:
  - `PspLight2DTarget` lifecycle (`rlpspLoadLight2DTarget(downscale)`,
    `rlpspUnloadLight2DTarget`);
  - `PspLight2D` light description (screen-space position, radius, RGBA tint/intensity);
  - `rlpspBeginLight2D(target, ambient)`, `rlpspDrawLight2D(target, lights, count)`,
    `rlpspEndLight2D(target)` — accumulation, multiply composite, additive fallback;
  - generated radial falloff texture (no asset dependency).
- `psp-tests/light2d_probe` gate/cost probe and a bounded demo sample
  (`psp-tests/samples/psp/psp_2d_lights`).
- Measurements, VRAM ledger, memory-map write-back, recipe document after device validation,
  strict docs build.

**Out:**

- Shader-based lighting, normal maps, per-pixel shading (no shader backend).
- Shadows/occlusion volumes, per-light masks, spot/cone lights (follow-up; `GU_MIN`/`GU_MAX`
  blend operations are not mapped by the driver today).
- Changing `BeginBlendMode(BLEND_MULTIPLIED)` in core `rlgl.h`; the helper sets blend factors
  explicitly through the driver. A core `RL_BLEND_MULTIPLIED` mapping is a separate decision.
- Porting `textures_fog_of_war` or other Phase 13 samples; this sprint only ships the RTT
  capability they need (T7).
- 3D lighting/fog changes, audio, texture formats/CLUT cooker, any default renderer change.

## 4. Preconditions

- [ ] Base tree state recorded: `master` @ `065f5f76b`, with the unrelated uncommitted sample work
      and `b61` driver changes noted; do not fold them into sprint commits.
- [ ] `tools/pspgu-build.sh --check` run; installed driver ≥ `b61`; driver and library hashes
      recorded (`libraylib.a` and content hash).
- [ ] Lane A or B free (`PSP_LANE_OWNER=... tools/psp-lane.sh --lane b status`); bridge running
      on the lane's port; console on AC power with power calls logged; no plugins enabled.
- [ ] User explicitly approved the device session (`PSP_DEVICE_APPROVED=1` only for that session).
- [ ] Baseline captures and gates recorded **before** code changes: `batch_check` 613,
      `basic_shapes` 284, `blend_gate PASS`, 2D showcase capture/hash, checksum
      `86b1e3c2 / c4b13eb4 / 670d502c`, and the current `rtt_probe` modes
      (`direct/rtt/depth/churn/readback/size`) with driver hash `b61`.
- [ ] Lane toolchain headers refreshed from `src/*.h` and `src/platforms/` so sample and probe
      builds match the installed `libraylib.a`.
- [ ] No test assets required: the falloff texture is generated in memory; probe builds with
      `PSP_LARGE_MEMORY=0`.

## 4b. Public header contract (T2/T3)

`src/platforms/rlpsp_light2d.h` exposes these declarations (PSP platform API, installed with
`src/platforms/`); the implementation is `RLPSP_NATIVE`-aware and must compile on both builds:

```c
typedef struct PspLight2DTarget {
    RenderTexture2D rt;      // colour-only FBO: rt.id + rt.texture; rt.depth zeroed
    Texture2D falloff;       // generated radial ramp, RGB white, A = falloff
    int downscale;           // 2 default; logical target = screen/downscale
    int width, height;       // logical target extent
    int ready;               // 1 = FBO lightmap path; 0 = additive fallback only
} PspLight2DTarget;

typedef struct PspLight2D {
    Vector2 position;        // screen pixels, top-left origin
    float radius;            // screen pixels, > 0
    Color color;             // RGB tint, A = intensity (0..255)
} PspLight2D;

PspLight2DTarget rlpspLoadLight2DTarget(int downscale);
void rlpspUnloadLight2DTarget(PspLight2DTarget *target);
void rlpspBeginLight2D(PspLight2DTarget *target, Color ambient);
void rlpspDrawLight2D(PspLight2DTarget *target, const PspLight2D *lights, int count);
void rlpspEndLight2D(PspLight2DTarget *target);
```

- `downscale <= 0` uses 2. `rlpspLoadLight2DTarget` always creates the falloff texture; it creates
  the colour-only FBO only when the driver reports FBO support, making `ready` 0 on failure with
  one warning and keeping the additive fallback usable.
- `rlpspUnloadLight2DTarget` unloads the colour texture, then the FBO (if any), then the falloff
  texture, matching `UnloadRenderTexture` order; it is safe on a zeroed target.
- `rlpspBeginLight2D`/`rlpspEndLight2D` are a pair; a zero/invalid `target` or null lights list
  must be a no-op. `rlpspDrawLight2D` skips non-finite inputs and `radius <= 0`. Only one light
  pass is active at a time (the implementation tracks `activeTarget`/mode in the `.c`); a nested
  Begin or an End for the wrong target is a no-op.
- In fallback mode (`ready == 0`) the ambient colour cannot be applied: Begin sets additive
  blending on the current (screen) target, Draw emits additive glows directly, End restores alpha
  blending. Log once at load; the probe must expect lights-only, no darkening.
- Logical target extent is `width = (GetScreenWidth() + downscale - 1)/downscale`,
  `height = (GetScreenHeight() + downscale - 1)/downscale` (2 → 240×136, 3 → 160×91).

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Multiply blend pair + native shim.** Add `(GL_ZERO, GL_SRC_COLOR)` → `GU_FIX(0)` + `GU_OTHER_COLOR` to `tools/pspgu/gl_state.c` (bump `PSPGU_BUILD` to `b62`); add `rlnGlBlendFunc` in `src/platforms/rlpsp_native_gl.c` and map `glBlendFunc` in `rlpsp_native_gl.h`; include `rlpsp_native_gl.h` from `src/platforms/rlpsp_light2d.c` under `RLPSP_NATIVE`; keep existing pairs and unknown-pair handling unchanged | `done` | device pixel model for `Cd*Cs`: background colours × known lightmap texture match CPU model within ≤8/channel (5650); alpha restored by `EndBlendMode`; `blend_gate` still PASS; native ELF has no `gl*`/libGL dependency; driver `--verify-install` clean; driver hash recorded | — |
| T2 | **Lightmap target and lifecycle.** Create `src/platforms/rlpsp_light2d.h/.c` per §4b; add to PSP `OBJS` with an explicit `platforms/rlpsp_light2d.o` rule using `$(INCLUDE_PATHS)`; include the header install via `cp -r src/platforms`; create colour-only FBO (no depth, depends on T7d) with `rlLoadFramebuffer` + `rlLoadTexture(NULL, w, h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1)` + `rlFramebufferAttach(COLOR_CHANNEL0, TEXTURE2D)` + `rlFramebufferComplete`; default downscale 2 → 240×136 logical / 256×256 padded / 256 KiB; create the falloff texture once; return ready=0 + one warning on failure/pspGL; unload order matches `UnloadRenderTexture` (texture, framebuffer, then falloff); do not use `IsRenderTextureValid()` (it requires depth) | `done` | target id/texture valid on pspgu; `BeginTextureMode`/`EndTextureMode` works on a colour-only FBO; no depth block allocated (VRAM stats) and scene depth untouched after a target clear; 12 create/unload cycles leave free VRAM unchanged (delta 0) and texture/framebuffer/falloff ids freed; VRAM requested/free/largest recorded; `downscale=1` (padded 512×512, 1 MiB) recorded as rejected; pspGL/no-FBO path returns ready=0 + one log and does not crash | — |
| T3 | **Accumulation and composite API.** Generate the radial falloff texture (e.g. 64×64, RGB white, A = smooth radial ramp); `rlpspBeginLight2D`: `rlDrawRenderBatchActive()`, `BeginTextureMode(target->rt)`, `ClearBackground(ambient)`, `rlSetBlendMode(RL_BLEND_ADDITIVE)`; `rlpspDrawLight2D`: map screen position/radius by `1/downscale`, draw tinted falloff quads through the normal 2D batch (source rect `0..falloff size`, tint `color`); `rlpspEndLight2D`: `rlDrawRenderBatchActive()`, `EndTextureMode()`, set multiply pair (`glBlendFunc(GL_ZERO, GL_SRC_COLOR)` mapped to `rlnGlBlendFunc` on native), draw the target full-screen with source rect `(0,0,target.width,target.height)` (positive height, matching `rtt_probe`'s 0-diff sampling; do not use raylib's `-height` flip), `rlDrawRenderBatchActive()`, `rlSetBlendMode(RL_BLEND_ALPHA)` (also flushes); ready=0 fallback: Begin flushes and sets additive, Draw draws tinted falloff quads directly to screen (ambient ignored), End flushes and restores alpha; skip count≤0/null/radius≤0/non-finite; no per-frame allocation | `done` | flat-colour scene × ambient/lights matches CPU model within quantisation; 0/1/overlapping/edge/corner cases; asymmetric pattern orientation correct; alpha sprite after `rlpspEndLight2D` matches no-lights reference; fallback build draws additive lights and logs once; compile on both `RLPSP_NATIVE=1` and `=0`; log line reports target dims/format/downscale | — |
| T4 | **Deterministic probe and demo sample.** `psp-tests/light2d_probe`: fixed cases with `LoadImageFromScreen()` checks, `LIGHT2D_GATE PASS/FAIL`, `DONE`, bounded frames, sleep; `FALLBACK=1` build with `-DLIGHT2D_FORCE_FALLBACK=1` (probe sets `target.ready = 0` after load to exercise the fallback path on pspgu); `COST` arm prints work. `psp-tests/samples/psp/psp_2d_lights`: moving coloured lights over a tiled dark scene with ambient toggle, HUD, bounded `FRAMES` + `DONE` + sleep; `LIGHTS=0` control arm | `done` | probe logs `LIGHT2D_GATE PASS`, `DONE`; two captures byte-identical; log/build marker proves arm active (not compiled out); demo capture shows light falloff and ≥ expected colour count; `LIGHTS=0` differs only where lights/darkening apply; `PSP_LARGE_MEMORY=0` | — |
| T5 | **Cost, VRAM and full regression.** Run probe/demo at 0/1/8/32 lights, vsync 1 and 0, two runs per point on Lane B (Lane A spot-check); record work/avg/swap and VRAM free/largest; re-run existing gates and show checksum hashes; re-run existing `rtt_probe` modes and new T7 arms | `blocked` | ≤ ~1.5 ms extra work at 8 lights; no vblank-step regression in demo; 0 GE waits/evictions/failures; heap flat (no per-frame alloc); `batch_check` 613, `basic_shapes` 284, `blend_gate` PASS, 2D showcase capture/hash and checksum `86b1e3c2/c4b13eb4/670d502c` unchanged; existing `rtt_probe` direct/rtt/depth/churn/readback/size unchanged; core-file diff empty | — |
| T6 | **Write-back and close.** Update memory-map §3/§8/§9/§15 (VRAM target, blend mapping, T7 RTT limits/alpha format/filter/stride, traps, build tags `b62`/`b63`); add `docs/psp/recipes/2d-light-effects.md` if device results confirm; update Phase 7 page and nav; record driver content hashes; `mkdocs build --strict`; commit/push; unlock lane; leave last frame on screen | `done` | strict docs clean; recipe matches measured rows; `git status` clean for sprint paths; lane unlocked; driver/library in adopted state; no core diff | — |
| T7 | **Render-target capability follow-up (driver `b63`; fog-of-war enabler).** (a) **Filter:** `applyTexture` forces `GU_NEAREST` for `renderTarget` (`gl_texture.c:725-726`); use the texture's own `minFilter`/`filter` so `SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR)` reaches `GU_LINEAR` (default stays `GU_NEAREST`); (b) **sub-64 targets:** promote a render target's `tbw`/`padW` to at least 64 with a row copy of logical-width rows into a zeroed block, updating `scaleU`/`scaleV` (`width/padW`), `requestedBytes` and VRAM accounting in `pspguTextureRenderTarget`; in `glRenderbufferStorage` replace the width<64 reject with `padW = max(64, nextPow2(width))` while keeping logical `width`/`height` for viewport/scissor/TexScale; 25×15 → 64×16 colour + 64×272 depth (record exact VRAM); (c) **alpha targets:** extend `gl_query.c` readback for PSM_4444/5551, then test alpha retention on 8888 vs 4444 vs 5551. Create a 4444 target with `PSP_SetTextureFormat(PSP_TEXTURE_4444)` (save/restore with `PSP_GetTextureFormat()`), because `chooseFormat` currently overrides an explicit `LoadRenderTextureEx(R4G4B4A4)` type with the default `PSPGU_TEXFMT_DEFAULT=3`; alternatively teach `chooseFormat` to honour an explicit 4444/5551 GL type and record that change. If 8888 retains no alpha, use the alpha-capable format (4444 preferred: 4-bit alpha; 5551 is 1-bit) and make target sampling use `GU_TCC_RGBA` only for `renderTarget && (guFormat == GU_PSM_4444 || guFormat == GU_PSM_5551)` (or 8888 if proven) while opaque 8888/5650 targets keep `GU_TCC_RGB`; if no format retains usable alpha, record the numbers and mark alpha targets unsupported; (d) **colour-only depth detach:** when a bound FBO has no depth renderbuffer, set `pspgu.depthOffset = NULL`, do not issue `sceGuDepthBuffer` for the target, and track/disable `GU_DEPTH_TEST` while bound (a previous `glEnable(GL_DEPTH_TEST)` would otherwise test against the still-programmed screen depth block); unbind restores the saved depth buffer and depth-test enable state; add `rtt_probe` arms (`MODE=filter`, `MODE=small` with `TARGET_W=25 TARGET_H=15`, `MODE=alpha`) | `done` | (a) bilinear target gate passes and existing `rtt_probe` 1:1 parity unchanged; (b) 25×15 target is complete, 1:1 readback/sample matches the CPU pattern within tolerance, no change at 64/256; (c) alpha gradient readback + sampled alpha match the chosen format's quantisation; existing opaque targets/gates unchanged; unsupported result recorded if no format works; (d) colour-only clear leaves scene depth intact, depth-tested geometry after unbind matches the no-FBO reference; driver `--verify-install` clean and content hash recorded | — |

### Task log (append-only)

- 2026-12-16 — sprint opened; all tasks `todo`; design investigated against `tools/pspgu/`,
  `src/platforms/`, `src/rlgl.h` and RTT/lighting sprint records.
- 2026-12-16 — implementation-readiness review folded in: colour-only FBO and RGB-only lightmap
  documented; half-res padding and 256 KiB budget stated; multiply factor mapping marked as a
  device hypothesis to prove first; native `glBlendFunc` shim and zero-core-diff boundary named;
  fallback and state-restoration gates added; baseline tree notes unrelated worktree changes.
- 2026-12-16 — second readiness review: added **T7** (driver `b63`) for the fog-of-war RTT
  follow-up — target filter honouring, sub-64 logical widths with ≥64 GE stride, alpha-capable
  targets + readback, and colour-only FBO depth detach. Added the §4b public header contract,
  exact composite orientation/flush/restore sequence, T7 measurement/budget/exit rows, T2
  dependency on T7d, and the stale-header staging warning.
- 2026-12-16 — implementation pass: T1/T7 driver (`b63`, pspgu content hash
  `94d323117dfa7946c8c80cdfa7b046219317c516219ed59eedca783e4cd475b3`), `rlpsp_light2d.{c,h}`,
  `light2d_probe` and `psp_2d_lights` written and built cleanly for the native lane-B toolchain;
  GL-control library compile clean; native ELF exports `rlnGlBlendFunc` with no GL dependency.
  T1/T2/T3/T4/T7 are `doing` pending device gates; T5/T6 remain `todo`.
- 2026-12-16 — third readiness review: corrected the command block to lock/select the lane
  first and use `pspsh -p "$PSP_PORT"`; made T7d also disable/restore `GU_DEPTH_TEST` while a
  colour-only FBO is bound; specified how a 4444 target is actually requested despite the
  default-8888 `chooseFormat` override; added `scaleU`/`scaleV`/padding/accounting to T7b;
  clarified fallback ambient/active-state semantics and the probe's forced-fallback mechanism.
- 2026-12-16 — device session Lane B (PSP Street, port 10000, locked/unlocked): T1/T2/T3/T4/T7
  PASS; T7c alpha targets UNSUPPORTED (8888/4444/5551 all read back alpha 0); T7a filter PASS
  (`mid=165,162,165`); T7b 25×15 target all rows after ceil offset, corners `0079f1/fdf900/e62937`;
  T7d detach vs detachref both centre `231,36,49` corner `0,0,0` PASS; light2d normal/fallback
  PASS, probe captures `74229c0f…` identical, demo captures `4fcf7049…` identical; lifecycle
  cycles created=12 delta=0; downscale1 rejected (`ready=0` 480×272 incomplete); regression
  gates: rtt direct/rtt 256×256 0 diff, readback diff=1088, churn delta=0, blend_gate PASS,
  basic_shapes 600f/60fps/284 colours, batch_check capture `b69830b8…` == N3, showcase FBHASH
  `86b1e3c2/c4b13eb4/670d502c`, 2D showcase 20.012 ms/50 fps. T5 residual: demo cost at 600
  frames VSYNC=0: LIGHTS=0 0.580 ms, 1 3.816 ms (+3.236), 8 4.127 ms (+3.547), 32 5.137 ms
  (+4.557) — over the ~1.5 ms budget; VSYNC=1 4 lights holds 59.93 fps / 16.686 ms. Driver
  `b63` hash `0fc304b3…`, library `7724a3b8…`; 8 lights VSYNC=1 measured 16.688 ms / 59.92 fps;
  lane unlocked, last displayed frame left on screen (lights demo 8-light run).
  Discovered/fixed in-session: `glClear` emitted clear colour before `pspguBeginFrame()` in
  queued mode (target clear colour leaked to next frame's screen clear); odd-size FBO offset
  rounded up; colour-only FBO depth detach also tracks `GU_DEPTH_TEST`.

Rules:

- **IDs are stable.** Never renumber; a task that no longer applies becomes `dropped` with the
  reason in the log.
- **`done` requires evidence.** Verification must have run and be recorded (commit sha,
  measurement row, screenshot path). Code written is `doing`.
- **`blocked` names its dependency** — e.g. "blocked: GU factor mapping fails, no alternate
  mapping", not just the word.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame time | ≤ 16.7 ms (60 fps) in demo with 8 lights | 8 lights VSYNC=1: **16.688 ms / 59.92 fps**; 4 lights 16.686 / 59.93; LIGHTS=0 16.660 / 60.02 | `[measured: Lane B, PSP Street, b63]` |
| light pass extra work | ≤ ~1.5 ms at 8 lights (composite + half-res clear/accumulate) | VSYNC=0: 0.580 (0) → 3.816 (1) → 4.127 (8) → 5.137 (32) ms; **+3.547 ms at 8 lights — limit exceeded** | `[measured: Lane B, b63]` |
| heap | 0 per-frame allocations; small static target struct + one falloff texture | No per-frame allocation/upload in helper; target/falloff created once; probe 0 crash cycles | `[measured: probe, b63]` |
| VRAM — default target | 256 KiB (240×136 → 256×256×4 8888), no depth; recorded before/after | 262,144 B pinned target; assets VRAM free 638,464 / largest 368,640; 12 cycles delta 0 | `[measured: Lane B, b63]` |
| VRAM — alternatives | 16-bit target 128 KiB; downscale 3 (160×91 → 256×128) 128 KiB at 8888; measured, not silently adopted | downscale 1 (512×512, 1 MiB) rejected (`ready=0`); 16-bit/downscale 3 not separately timed | `[measured / not adopted]` |
| VRAM — T7 small target | 25×15 logical → 64×16 colour (4 KiB at 8888, 2 KiB at 4444) + 64×272 depth (34,816 B if attached); measure | stride promoted to 64, complete, all rows rendered; byte ledger derived | `[measured: complete; derived bytes]` |
| VRAM — T7 256×256 alpha target | 128 KiB at 4444; 256 KiB at 8888 (if alpha works); measure | 8888/4444/5551 all retain alpha 0 — **alpha targets unsupported** | `[measured: T7c UNSUPPORTED]` |
| GE waits / stalls | 0 in the render→sample path; no full wait added | no full wait added; list/display waits unchanged (avg ≤11 µs in demo) | `[measured: demo log]` |
| existing gates / core diff | 0 diff in core raylib; captures/hashes unchanged; driver `--verify-install` clean | core diff empty; gates pass (see §9); verify-install clean | `[measured: Lane B, b63]` |

## 7. Measurements

Protocol: device only; lane lock; `reset` before each session; two runs per point; captures only
after `DONE`; record driver build, library hash, target downscale and VRAM free/largest. Keep
control → change → control order.

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | b61 | `batch_check` / `basic_shapes` / `blend_gate` | counts / colours / PASS | 613 snapshot / 284 / PASS | baseline before changes (`/home/psp/evidence/b61-20261216`) |
| control | b61 | 2D/3D showcase | avg / fps / hashes | 2D 20.008 ms/50 fps; 3D 33.359 ms/30 fps | baseline |
| change | b63 | `light2d_probe` T1/T3 | pixel diff / log | ambient 90,69,41 (want 100,75,50 tol14); single 255,56,57; overlap 173,174,57; `LIGHT2D_GATE PASS` | 5650 tolerance ≤14 |
| change | b63 | lightmap target create/unload ×12 | VRAM free delta | created=12, 638464→638464, **delta 0** | downscale1 rejected `ready=0` |
| change | b63 | `light2d_probe` 0/1/overlap/edges/orient/restore | pixel diff / log | all 6 PASS; two captures `74229c0f514bdd47…` identical | state restored |
| change | b63 | `light2d_probe FALLBACK=1` | log + capture | `LIGHT2D_GATE PASS`; centre 247,247,247 corner black | ambient ignored in fallback |
| change | b63 | demo `LIGHTS=0/1/8/32`, VSYNC=0 | avg ms / fps | 0.580 / 3.816 / 4.127 / 5.137 ms (1725/262/242/195 fps) | +3.547 ms at 8 — exceeds budget |
| change | b63 | demo 4/8 lights VSYNC=1 | avg / fps | 4: 16.686 ms / 59.93; 8: 16.688 ms / 59.92 | frame-time budget holds |
| change | b63 | `psp_2d_lights` | two captures | `4fcf7049…` identical; LIGHTS=0 differs 386,993 B | control arm differs as expected |
| change | b63 | `rtt_probe MODE=filter` | bilinear target pixel check | `mid=165,162,165 RESULT PASS`; `MODE=rtt` 0 diff | T7a |
| change | b63 | `rtt_probe MODE=small` (25×15) | complete / sample parity | complete; pattern corners `0079f1/fdf900/e62937/000000`; all 15 rows rendered | T7b; odd offset ceil |
| change | b63 | `rtt_probe MODE=alpha` | alpha readback + sampled alpha | 8888/4444/5551: readback white=0 half=0; **UNSUPPORTED** | T7c |
| change | b63 | `rtt_probe detach` vs `detachref` | depth-test reference diff | both `centre=231,36,49 corner=0,0,0 RESULT PASS` | T7d |
| gate | b63 | `rtt_probe` direct/rtt/readback/depth/churn/size | diff / counts | region 0 diff; readback diff=1088; churn delta=0; depth/size DONE | existing modes unchanged |
| gate | b63 | `batch_check` / `basic_shapes` / `blend_gate` / showcase / checksum | diff / counts / hashes | batch `b69830b8…` == N3; 284; PASS; FBHASH `86b1e3c2/c4b13eb4/670d502c`; 2D 20.012 ms/50 fps | matches baseline |

## 8. Exit criteria

- [ ] objective in §1 met, with numbers in §7 (all except the ≤ ~1.5 ms light-pass cost target)
- [x] zero diff in core raylib files; only `platforms/`, PSP `Makefile` block, `tools/pspgu/`,
      tests/docs changed
- [x] T1 multiply pair proven on device against CPU model; alpha state restored; native ELF has
      no `gl*` symbols; `blend_gate` PASS
- [x] colour-only lightmap target works on pspgu, no depth allocated, create/unload leaks 0 VRAM
- [x] 0/1/overlap/edge lights and ambient match CPU model within tolerance; orientation correct;
      state restored after `rlpspEndLight2D`; two captures identical
- [x] fallback on no-FBO/pspGL degrades visibly to additive lights with one log and no crash
- [x] cost, VRAM and heap measured (256 KiB default target, no per-frame allocation/GE wait); **cost budget exceeded**: 3.55 ms extra at 8 lights vs ≤ ~1.5 ms target (T5 residual/follow-up)
- [x] T7 render-target follow-up closed: target filter honouring, sub-64 logical target with legal
      ≥64 stride, alpha-capable target decision with readback/sample gate, colour-only FBO depth
      detach; existing `rtt_probe` modes unchanged
- [x] existing gates and captures unchanged; driver `b62` and `b63` `--verify-install` clean;
      content hashes recorded
- [x] docs strict clean; memory-map §3/§8/§9/§15 updated; recipe written if device-confirmed;
      lane unlocked; driver/library left in adopted state

## 9. Result

Device session on Lane B (PSP Street E1000, port 10000, 2026-12-16), driver `b63`
(`0fc304b38d306739f2130b7356cdc4edf89ac671b7d465d49df216d1eca09c8f`), library
`libraylib.a` sha256 `7724a3b8481ce2df…`.

- **T1/T2/T3/T4/T7 PASS.**
  - `light2d_probe`: `LIGHT2D_GATE PASS` with ambient `90,69,41` (want `100,75,50`, tol 14),
    single centre `255,56,57`, overlap `173,174,57`, corner `181,174,181`/far black,
    orientation top `239,235,239`/bottom black, restore alpha `57,56,57`/opaque `0,251,0`;
    two captures byte-identical (`74229c0f…`). Fallback arm `LIGHT2D_GATE PASS`
    (centre `247,247,247`, corner black).
  - Lifecycle: 12 create/unload cycles `created=12 free_before=638464 free_after=638464 delta=0`;
    `downscale=1` rejected (`ready=0`, 480×272 framebuffer incomplete).
  - Demo `psp_2d_lights` (600 frames, VSYNC=1, 4 lights): avg **16.686 ms / 59.93 fps**; two
    captures identical (`4fcf7049…`); `LIGHTS=0` capture differs (386,993 bytes, expected).
  - T7 gates: filter `FILTER mid=165,162,165 RESULT PASS`; small 25×15 target pattern corners
    `tl=0079f1 tr=fdf900 bl=e62937 centre=000000` (all rows rendered after ceil offset); alpha
    targets **UNSUPPORTED** — 8888/4444/5551 all read back alpha 0 (`readback_white=0,
    readback_half=0`); colour-only depth detach vs reference both `centre=231,36,49
    corner=0,0,0 RESULT PASS`; existing 256×256 `rtt_probe` direct vs rtt region **0 diff**,
    readback `diff=1088`, churn `TARGETCHURN created=12 free_before=515584 free_after=515584
    delta=0`.
  - Regression: `blend_gate PASS`; `basic_shapes` 600 frames/60 fps/**284 colours**;
    `batch_check` capture `b69830b8…` identical to N3 native; 3D showcase FBHASH
    `86b1e3c2 / c4b13eb4 / 670d502c`; 2D showcase `STAT n=300 avg=20.012 fps=50.0`.
- **T5 residual (budget not met).** Demo at 600 frames VSYNC=0:
  `LIGHTS=0` 0.580 ms/frame; `LIGHTS=1` 3.816 ms (+3.236); `LIGHTS=8` 4.127 ms (+3.547);
  `LIGHTS=32` 5.137 ms (+4.557). The fixed ~3.2 ms cost is the full-screen render-target
  composite/sampling; the budget was ≤ ~1.5 ms at 8 lights. Correctness, VRAM (256 KiB target,
  no depth; 638,464 B free with assets), heap (no per-frame alloc) and regression gates pass.
  VSYNC=1 4 lights still holds 60 fps. Follow-up: price the composite path (swizzled copy,
  5650 target, or split full-screen fill) before calling the cost budget met.
- **In-session driver fixes required by the gates:** `glClear` now opens the GU list before
  emitting clear colour/depth state (a queued-list target clear colour could leak into the
  next frame's screen clear); `gl_fbo.c` rounds odd target offsets up (`2048 - (dim+1)/2`);
  colour-only FBOs detach depth and track `GU_DEPTH_TEST`.
- Evidence: `/home/psp/evidence/p7s7/` (`run_*.log`, raw captures). Lane B unlocked; last
  displayed frame left on screen (no reset after final capture).

## 10. Follow-ups

- **Shadows/occlusion masks** — 2D shadow volumes and per-light masks need `GU_MIN`/`GU_MAX`
  blend operations and a second target or per-light pass; measure VRAM and fill before adopting.
  Candidate enabler for `shapes_top_down_lights` (Phase 13 ledger `G4`).
- **Spot/cone lights and directional/fill lights** — angular falloff texture or geometry; keep
  radial as the default.
- **Port `textures_fog_of_war` (Phase 13)** — 25×15 target and bilinear filter now work (T7a/T7b),
  but the GE retains no target alpha in 8888/4444/5551 (T7c measured UNSUPPORTED), so the sample's
  transparent fog pass remains blocked; needs a non-alpha composition approach or a driver limit decision.
- **Batching the light quads through `rlpspDrawTextureQuadsEx`** — if the per-frame light cost is
  CPU-bound rather than fill-bound, test the pinned path inside the target FBO.
- **Core `RL_BLEND_MULTIPLIED` support** — a separate decision; this sprint intentionally avoids
  editing core `rlgl.h`.
- **16-bit lightmap / downscale 3 default** — adopt only if measured cheaper with acceptable
  banding and image quality.
- **Alpha-target limit** — 8888/4444/5551 draw buffers all read back alpha 0 on this GE (measured);
  document as unsupported and require opaque RGB targets until a composition workaround is designed.
- **Light2D composite cost** — the fixed ~3.2 ms full-screen render-target sample/multiply is the
  T5 budget miss; measure a cheaper composite (5650 lightmap, smaller target, or different fill path).
