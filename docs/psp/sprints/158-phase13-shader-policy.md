# Sprint 158 (P13-S16) — Shader corpus policy, rewrites and drops

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S16 |
| Branch / base commit | `master` @ `8d0f3c0bd` (031 closed; 159/155/145/153/154 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B) |
| Started / closed | 2026-12-23 (written) / 2026-12-25 |
| Build number(s) | rewrite sample builds only; library/driver unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver pspgu `b64` `4903f2d0…` unchanged; 19 rewrite PRXs built (`NATIVE=1`), all run 600 frames on Lane B |
| Tasks | 5/5 done |
| Status | **Done** — 2026-12-25. `G9` closed by policy: 36 `shaders` rows resolved (19 rewritten with two identical 391,734 B captures each, 17 dropped with reasons); `audio_spectrum_visualizer` marked `possible` for P13-S11 (034); ledger 120/227 ported, 11 possible, 65 blocked, 31 drop; evidence `/home/psp/evidence/p13s16/` |

## 0. Handover

**Situation.** All 36 `examples/shaders` samples are pending/blocked by gate
`G9` (shader policy). The PSP GL11 path and `pspgu` driver expose no GLSL
shader pipeline (0 driver shader symbols; `rl_native` shader stubs;
`LoadShader` returns id 0); Phase 13's exit allows each sample to be
**rewritten with a CPU/fixed-function effect** or **dropped with a reason**.
No policy exists yet, and the category has never been audited. This sprint
defines the policy, implements the feasible rewrites using existing
capabilities, and records a verdict for every row; it changes no driver or
core shader code. `audio_spectrum_visualizer` (audio) is also blocked on G9
(its CPU FFT + `fft.fs` bar shader is a feasible CPU/2D rewrite); text
`G9` rows (`text_3d_drawing`, `text_font_sdf`) are owned by P13-S14 (156),
and `core_vr_simulator` by P13-S9 (032).

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — `G9`, category
   tables, porting/evidence rules; the `shaders` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [Phase 10](../phases/10-3d-advanced/index.md) (RTT/render-target status),
   [Phase 7](../phases/07-2d-specialisation/index.md) (lightmap/blend
   support), `docs/psp/memory-map.md` §7/§9/§13/§15 — verify which
   fixed-function blend/texenv/CLUT/RTT/light2d capabilities actually exist
   before promising a rewrite.
3. [P13-S1 (024)](024-phase13-harness-and-tier-a.md), [P13-S2 (025)](025-phase13-texture-paths.md)
   — harness/capture rules; `examples/shaders/` sources and resources.
4. `tools/pspgu/` (read-only capability facts), `src/rlgl.h` /
   `src/platforms/rl_native.c` (available fixed-function paths).

**First action.** Audit all 36 shader sources: identify the shader effect,
required inputs/resources, and whether it can be expressed with existing
fixed-function blend modes, texture matrix/wrap, CLUT palette, CPU image/
vertex work, light2d or existing render-target passes. Write the
classification table and draft the G9 policy before copying any sample.

**Readiness audit (2026-12-25).** Verified on `8d0f3c0bd` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; evidence
`/home/psp/evidence/p13s16/readiness-summary.md`,
`resource-measurements.txt`. Keep these pinned while implementing:

- **Environment.** Lanes A/B free; driver `b64` verified (`pspgu-build.sh
  --check`, 0 pspGL objects); libraries `d61e1e8a…`/`cf75fa50…`; installed
  `raylib.h` matches `src/raylib.h`; harness builds. All 36 `.c` sources,
  `examples/shaders/resources/` (`glsl{100,120,330}`, `glsl430`,
  `models/`, PNGs) and `raygui.h`/`rlights.h` are present.
- **No shader pipeline (code-verified).** `libpspgu_native.a` exports 0
  shader/program/uniform symbols; `src/platforms/rl_native.c:688-700` shader
  entry points are stubs; `LoadShader`/`LoadShaderFromMemory`
  (`src/rcore.c:1331-1380`) call `rlLoadShaderProgram` → 0 with `locs` -1
  (samples compile/run unshaded with `rl-native: ... unimplemented`
  warnings). Some shader samples cannot link on the native library:
  `rlLoadShaderProgramCompute`, `rlComputeShaderDispatch`,
  `rlBindShaderBuffer`, `rlUpdateShaderBuffer`, `rlUnloadShaderBuffer`,
  `rlUnloadShader`, `rlActiveDrawBuffers`, `rlBlitFramebuffer`,
  `rlLoadDrawQuad`, `rlLoadShader` are not exported (`rlgl_compute`,
  `deferred_rendering`, etc.). Exported: `rlEnableShader`, `rlSetShader`,
  `rlDisableShader`, `rlLoadShaderProgram`, `rlGetLocationUniform/Attrib`,
  `rlSetUniform`, `rlSetUniformSampler`, `rlGetShaderIdDefault/LocsDefault`,
  `rlLoadVertexBuffer`, `rlSetVertexAttribute`, `rlActiveTextureSlot`.
- **Fixed-function capabilities (use only these for rewrites).** Blend:
  ALPHA/ADDITIVE/ADD_COLORS/ALPHA_PREMULTIPLY supported
  (`rl_native.c:603-635`; MULTIPLIED/SUBTRACT log unsupported). Texenv:
  MODULATE default; REPLACE/DECAL/ADD/BLEND via `glTexEnvi`
  (`tools/pspgu/gl_texture.c:1638-1670`), **no COMBINE** (no two-texture
  sampling). Wrap: REPEAT/CLAMP (`gl_texture.c:1325`); filter nearest/bilinear.
  **No texture matrix** (`tools/pspgu/gl_matrix.c:139`). CLUT: cooked T8/T4
  via `PSP_LoadTextureCooked` (no runtime palette mutation API found).
  RTT/FBO: native `rlLoadFramebuffer`/`BeginTextureMode` exist
  (`rl_native.c:584-600`, `rcore.c:1114-1150`, `rtt_probe`; Phase 10 closed);
  `LoadImageFromTexture` is blank (`rlgl.h:4053`), so CPU post-processing
  should compose source images rather than read RTTs. Fixed-function
  lighting/fog/texenv: `rlpspEnableLighting`, `rlpspLight`, `rlpspLightSpot`,
  `rlpspLightAmbient`, `rlpspMaterial`, `rlpspEnableFog`, `rlpspFog`,
  `rlpspTexEnv` (`rlgl.h:716-725`, `rl_native.c:391-490`), verified by
  `scene_3d LIGHT=ge/FOG=linear` and `psp_showcase`. **Trap:** `rlNormal3f`
  is a no-op in `rlpsp_batch.h:175`, so `DrawCube`/`DrawPlane`/`DrawSphere`
  batch vertices have no normals; use `GenMesh*` + `DrawMesh`/`DrawModel`/
  `DrawMeshInstanced` for lit 3D. Fog is linear start/end, not exponential.
  Procedural meshes work; raw OBJ/glTF `LoadModel` is P13-S15 (157) and
  not device-verified here.
- **Resource/VRAM measurements** (`resource-measurements.txt`, default
  916,992 B after font; 1024/512 limits; runtime `PSP_SetTextureFormat`;
  GRAY_ALPHA forced 8888; `PSP_HEAP_SIZE_KB(n)` in source only):
  `fudesumi`/`cat`/`parrots`/`mandrill`/`plasma`/`tiles_*` pad 512²
  (1,048,576 at 8888 / 524,288 at 16-bit); `space.png` 640×480 pads 1024×512
  (2,097,152 / 1,048,576) — over; `texel_checker` and car/road textures are
  1024² (4,194,304 / 2,097,152) — over; `mask`/`cubicmap_atlas` 256²
  (262,144 / 131,072); `raysan` 64² (16,384); `game_of_life/*` ≤ 256².
  Stage downscaled copies (P13-S8 fudesumi 192×256 pattern) or use one
  texture at a time at 16-bit; 512² at 8888 does not fit (1,048,576 >
  916,992).
- **Preliminary classification** (T0 confirms; T1 publishes the policy):
  - **Candidate rewrites (~19):** `palette_switch` (fixed bars),
    `rounded_rectangle` (raylib rounded shapes), `shapes_textures` (CPU
    grayscale + shape colours), `multi_sample2d` (solid red/blue split/CPU),
    `eratosthenes_sieve` (CPU grid once), `game_of_life` (CPU grid +
    UpdateTexture), `mandelbrot_set`/`julia_set` (CPU reduced-res fractal,
    recompute on input), `color_correction` (CPU colour transform, one image
    at a time), `ascii_rendering` (CPU reduced-grid ASCII; avoid 800×450
    RTT), `texture_outline` (CPU alpha dilation), `texture_rendering`
    (CPU/shape animated pattern, 480×272), `texture_waves` (strip UV/CPU
    warp; downscale `space.png`), `texture_tiling` (scale mesh texcoords ×3 +
    `SetTextureWrap(REPEAT)` + DrawModel), `spotlight_rendering` (CPU overlay
    or light2d), `simple_mask` (CPU masked plasma on GenMesh models, medium),
    `basic_lighting` (fixed-function lighting on GenMesh plane/cube — not
    DrawCube/DrawPlane), `fog_rendering` (fixed-function linear fog+lighting
    on GenMesh; downscale/generate `texel_checker`), `mesh_instancing`
    (fixed-function lighting + DrawMeshInstanced; T0 verifies),
    `model_shader` (CPU grayscale + DrawModel only if raw OBJ is verified;
    else drop).
  - **Likely drops (~16):** `basic_pbr`, `cel_shading`, `custom_uniform`,
    `deferred_rendering`, `depth_rendering`, `depth_writing`,
    `hybrid_rendering`, `hot_reloading`, `lightmap_rendering`,
    `lights_bloom`, `normalmap_rendering`, `postprocessing` (13 filters),
    `raymarching_rendering`, `rlgl_compute`, `shadowmap_rendering`,
    `vertex_displacement`.
  - **G9-dependent rows outside the 36:** `audio_spectrum_visualizer` —
    CPU FFT already runs in the sample; `fft.fs` only draws 512 vertical bars
    from the FFT row; CPU/2D `DrawRectangle` rewrite is feasible, 158
    policy/T3 should record it and update the row (or assign 034).
    `text_3d_drawing`/`text_font_sdf` are 156 (P13-S14) rows;
    `core_vr_simulator` is 032 (P13-S9, also G4).
- **Harness traps.** Do not use `psp-tests/samples/run_sample.sh` on Lane B
  (hardcodes Lane A `PSPDEV`/`HOSTFS`); do not pipe `psp-lane.sh lock` into
  `tail`/`head`; stage required rewrite resources into
  `$HOSTFS/resources/`; capture after `DONE` twice (391,734 B, `cmp`).
  Rewrites must be deterministic (fixed 1/60 step or scheduled frames;
  seeded RNG; `psp_input.h` virtual 800×450/`PspSceneCamera` or direct pad
  schedule) and reach `DONE frames 600`. Per-pixel CPU effects must be
  budgeted (480×272 or reduced resolution; record resolution/frame time);
  declare `PSP_HEAP_SIZE_KB(4096)` in source for full-screen images.
- **T4 docs:** G9 policy text in Phase 13 page (+ recipe if useful), all 36
  shader ledger rows + totals (`shaders` currently 0 ported / 36 blocked;
  total 101/10/102/14), category table (`shaders` audited 2026-12-25), G9
  row, W8 row, wave list (P13-S16 done), `memory-map.md` Phase 13 totals,
  `phases/index.md` row, sprint 158, execution-plan step 19 (9→8 open, next
  step 20 = 032 P13-S9), 160 pre-audit totals; `mkdocs --strict`.

**Hard rules.**

- **No shader implementation in this sprint.** No GLSL/compiled shader path,
  no driver `tools/pspgu/*` changes; missing capability means `drop` or
  `blocked` with a reason/trigger.
- **Rewrites are original sample code** under `psp-tests/samples/shaders/`
  with provenance notes; never edit `examples/`. Rewrites must produce the
  sample's intended visual effect closely enough to document; record any
  fidelity difference.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:/resources/`, two identical 391,734-byte captures per
  ported/rewritten sample, evidence `/home/psp/evidence/p13s16/`.
- **Existing capabilities only.** Use fixed-function blend/texenv/wrap/
  CLUT/RTT/light2d/`rlpsp*` lighting-fog/CPU image/vertex work; no texture
  matrix (GE has none), no COMBINE; fixed-function lighting needs `GenMesh*`
  + `DrawMesh`/`DrawModel` (batch `rlNormal3f` is a no-op). Rewritten
  per-pixel effects must be budgeted and deterministic; stage downscaled
  assets or use `PSP_SetTextureFormat` + one texture at a time (P13-S8
  rules); declare `PSP_HEAP_SIZE_KB(4096)` in source for full-screen images.
- **Gate `G9` requires a verdict on every row**: no `blocked` row left
  without a named mechanism/trigger; no silent deletion. Resolve the
  G9-dependent `audio_spectrum_visualizer` row's policy verdict in T1/T3;
  text G9 rows (`text_3d_drawing`, `text_font_sdf`) stay with P13-S14 (156)
  and `core_vr_simulator` with P13-S9 (032).
- **Ledger discipline.** Update all changed rows/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check for heavy assets; leave `examples/plants/` untouched. Do not
  use `psp-tests/samples/run_sample.sh` on Lane B (hardcodes Lane A paths);
  use the verified lane procedure in **Commands**.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s16

# after creating a rewrite under psp-tests/samples/shaders/<name>/:
make -C psp-tests/samples/shaders/<name> clean
make -C psp-tests/samples/shaders/<name> NATIVE=1
cp psp-tests/samples/shaders/<name>/<name>.prx "$HOSTFS/<name>.prx"

# stage only the resources the rewrite loads (copy/transform into the sample
# dir first; then $HOSTFS/resources/)
mkdir -p "$HOSTFS/resources"
cp psp-tests/samples/shaders/<name>/resources/* "$HOSTFS/resources/" 2>/dev/null || true
cp examples/shaders/resources/<needed>.png "$HOSTFS/resources/" 2>/dev/null || true

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S16 shader policy" > /home/psp/evidence/p13s16/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s16/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s16/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the
verified Lane B procedure. Sample pattern: `TARGET = <name>`; `include
../../Makefile.inc`.

**Do not touch.** `examples/` (upstream corpus), `tools/pspgu/*`, shader/
renderer core code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Publish a concrete `G9` shader policy and apply it to all 36 shader
samples: rewrite feasible effects using documented existing PSP fixed-
function/CPU/RTT/light2d mechanisms with two identical captures, and mark
the rest `drop` (or `blocked` with a precise trigger) with reasons; update
the ledger and close the shader category.

## 2. Why now

`shaders` is the largest category (36 samples) and is completely
unattributed. A policy now prevents repeated re-litigation of "can PSP do
shaders?" in every porting sprint and lets the all-corpus audit resolve
these rows as explicit drops or rewrites. Existing fixed-function features
(blend modes, CLUT, light2d, RTT) make a small subset genuinely rewriteable.

## 3. Scope

**In:** audit and policy document (Phase 13 page/spec/recipe), original
rewrite samples under `psp-tests/samples/shaders/<name>/`, `examples/shaders`
resource inspection (read-only), ledger and Phase 13 tables, docs/evidence.

**Out:** GLSL/shader pipeline or driver changes, new rendering features,
edits to `examples/`, other categories, asset-cooker changes, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` (`4903f2d0…`) verified; libraries
      `d61e1e8a…`/`cf75fa50…`; sample harness build probe PASS.
- [x] Current fixed-function/RTT/light2d/CLUT/shader capabilities verified
      from code (0 driver shader symbols; native stubs; blend/texenv/wrap/
      no texture matrix; RTT; `rlpsp*` lighting-fog; batch normals no-op).
- [x] `examples/shaders` sources/resources measured (`resource-measurements.txt`);
      ledger `shaders` rows archived (36 pending/blocked G9) and
      `audio_spectrum_visualizer` flagged as an extra G9 row.
- [x] Agreed evidence/capture rules from P13-S1/S2 recorded (Lane B procedure
      in **Commands**; two identical 391,734 B captures after `DONE`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 36 shader samples.** Table per sample: effect, inputs, resources, candidate mechanism (fixed blend/texenv, texture matrix/wrap, CLUT palette, CPU image/vertex, light2d, existing RTT pass, shader-only/drop) and candidate verdict. Check asset sizes/VRAM and whether inputs need remap. | `done` | audit table for all 36 rows with source/resource evidence; no code change | `/home/psp/evidence/p13s16/t0-audit.md` (36 rows, 19 rewrite / 17 drop; G9-dependent rows; device findings) |
| T1 | **Define and publish `G9` policy.** Document allowed rewrite mechanisms, fidelity/recording rules, and what qualifies as `drop` vs `blocked`; record in Phase 13 page (and a recipe if appropriate); confirm gate `G9` is closed by verdict assignment, not by shader support. | `done` | policy text is concrete and executable; category table uses it; no shader feature promised beyond available capabilities | Phase 13 page: "G9 shader policy — closed by P13-S16" (mechanisms, fidelity rules, device traps, drop vs blocked); gate table/`W8` updated |
| T2 | **Implement feasible rewrites.** For T0-selected feasible effects (e.g. palette switch via CLUT, CPU pixel effects like Julia/Mandelbrot/game-of-life, texture tiling/waves via UV/vertex work, fixed-function colour/fog/mask effects), write original samples under `psp-tests/samples/shaders/`, build/run, capture twice; record fidelity notes. | `done` | each rewrite builds/runs with two identical captures; effect documented; no library/driver change | 19 rewrites under `psp-tests/samples/shaders/` + `mesh_local.h`; two identical 391,734 B captures each (`/home/psp/evidence/p13s16/<name>_{1,2}.raw`); logs `<name>.log`; fidelity notes in `final-summary.md` and ledger |
| T3 | **Resolve remaining rows.** Mark non-feasible samples `drop` (with reason/trigger: requires vertex/fragment shader, shadow map, compute, post-processing pipeline, etc.) or `blocked` only with a specific missing feature owner; update every ledger row and totals. | `done` | all 36 rows have verdict/reason; no `G9` placeholder remains; totals consistent | ledger: 19 ported + 17 drop; `audio_spectrum_visualizer` → possible (034); totals 120/11/65/31 |
| T4 | **Gates, ledger and docs close.** Verify representative rewrite captures/gates, ledger totals, Phase 13 page/table consistency; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | docs strict; ledger consistent; evidence archived; lanes free | `mkdocs build --strict` PASS; ledger totals match the category table; no library/driver diff; lanes A/B free; `/home/psp/evidence/p13s16/final-summary.md` |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `8d0f3c0bd` + driver `b64` + libmeaudio `595b84f`: lanes free; libs `d61e1e8a…`/`cf75fa50…`; harness probe builds. Capability audit: `libpspgu_native.a` 0 shader/program/uniform symbols; `rl_native.c:688-700` shader stubs; `LoadShader` (`rcore.c:1331-1380`) → `rlLoadShaderProgram` returns 0 with `locs` -1; missing rl* symbols pinned (`rlLoadShaderProgramCompute`/`rlComputeShaderDispatch`/`rlBindShaderBuffer`/`rlUpdateShaderBuffer`/`rlUnloadShaderBuffer`/`rlUnloadShader`/`rlActiveDrawBuffers`/`rlBlitFramebuffer`/`rlLoadDrawQuad`/`rlLoadShader`). Fixed-function levers: blend ALPHA/ADDITIVE/ADD_COLORS/PREMULTIPLY; texenv MODULATE/REPLACE/DECAL/ADD/BLEND (no COMBINE); wrap REPEAT/CLAMP; no texture matrix; CLUT cooked only; native RTT/`BeginTextureMode` exists (`LoadImageFromTexture` blank); `rlpspEnableLighting/Light/LightSpot/LightAmbient/Material/EnableFog/Fog/TexEnv` exist with batch `rlNormal3f` no-op (use `GenMesh*`+DrawMesh/Model); raw OBJ/glTF `LoadModel` is P13-S15. Resource measurements in `resource-measurements.txt` (512²=1,048,576 8888/524,288 16-bit; space 1024×512 over; 1024² assets over; game_of_life tiny). Preliminary classification: ~19 candidate rewrites (palette_switch, rounded_rectangle, shapes_textures, multi_sample2d, eratosthenes_sieve, game_of_life, mandelbrot_set, julia_set, color_correction, ascii_rendering, texture_outline, texture_rendering, texture_waves, texture_tiling, spotlight_rendering, simple_mask, basic_lighting, fog_rendering, mesh_instancing/model_shader conditional) and ~16 likely drops (basic_pbr, cel_shading, custom_uniform, deferred_rendering, depth_rendering, depth_writing, hybrid_rendering, hot_reloading, lightmap_rendering, lights_bloom, normalmap_rendering, postprocessing, raymarching_rendering, rlgl_compute, shadowmap_rendering, vertex_displacement); `audio_spectrum_visualizer` flagged as an extra G9 row (CPU bar rewrite feasible); text G9 rows with 156 and core_vr_simulator with 032. Corrected sprint commands to the verified Lane B procedure (`run_sample.sh` hardcodes Lane A paths; lock not piped); added heap/format/determinism/lighting-normals traps. Evidence `/home/psp/evidence/p13s16/readiness-summary.md`. Status → ready for implementation.
- 2026-12-25 — **implementation**: 19 rewrites written under `psp-tests/samples/shaders/` (palette_switch, rounded_rectangle, shapes_textures, texture_outline, multi_sample2d, eratosthenes_sieve, texture_tiling, color_correction, texture_rendering, mandelbrot_set, julia_set, game_of_life, ascii_rendering, simple_mask, texture_waves, spotlight_rendering, basic_lighting, fog_rendering, mesh_instancing) plus `mesh_local.h`; transformed assets `texture_waves/resources/space_320x240.png`, `fog_rendering/resources/texel_checker_256.png`, `simple_mask/resources/plasma_256.png`. Device findings fixed in sample code (no library/driver change): 16-bit `UpdateTexture` fast path swaps R/B → pack 5650/4444 in GE order (R5G6B5/R4G4B4A4); 4 MB newlib heap cannot hold two 384×512 copies + shadow → static BSS buffers, one image at a time, plasma 256²; par_shapes `GenMeshTorus`/`GenMeshSphere` trap with FPU IUV (uninitialised normals normalised while welding) → local torus/sphere meshes; 2D `rlBegin(RL_QUADS)` needs TL,BL,BR,TR winding; `texture_rendering` reduced to 240×136 scaled 2× (12→60 fps), `ascii_rendering` cell-based 7-px cells (99.5 ms→8 ms CPU, 30 fps), `spotlight_rendering` overlay 120×68 scaled 4× (15→60 fps). All 19: 600 frames, two identical 391,734 B captures; `G9` closed; docs + ledger updated; `mkdocs build --strict` PASS; lanes A/B free.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 36 shader rows resolved (rewrite or drop/blocked with reason) | 36/36 (19 rewritten, 17 drop, 0 blocked) | T3 |
| parity | no shader/driver/library change; other gates unaffected | 0 library/driver diffs; libs `d61e1e8a…`/`cf75fa50…` | T4 |
| resources | rewrite assets fit VRAM/heap; fidelity differences documented | VRAM max 1,704,448 used / 392,704 free (shapes_textures, 524,288 B); heap traps fixed in sample code; fidelity notes in `final-summary.md` | T2/T4 |
| docs | `G9` policy in site; ledger totals consistent; `mkdocs --strict` | policy in Phase 13; ledger 120/11/65/31; `mkdocs --strict` PASS | T4 |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 36 shader samples | rows classified | 36 (19 rewrite / 17 drop) | T0 `t0-audit.md` |
| rewrite | Lane B `d61e1e8a…` | each rewritten sample | frames/captures/hash | 600 frames, 2×391,734 B identical | 19 samples, hashes in ledger/final summary |
| rewrite | Lane B | CPU effects | frame rate | texture_rendering 60 (was 12 @480×272), ascii_rendering 30 (CPU 8.1 ms, was 99.5 ms), spotlight 60 (was 15 @240×136), simple_mask 55–60, mesh_instancing 54, remainder 60 | per-sample logs |
| rewrite | Lane B | VRAM | used/free | max 1,704,448 / 392,704 (shapes_textures); most ≤1,442,304 used | `VRAM [assets]` lines |
| close | — | ledger | rewritten/blocked/drop total | 19 / 0 / 17 (shaders); corpus 120 ported, 11 possible, 65 blocked, 31 drop | T3/T4 |

## 8. Exit criteria

- [x] `G9` policy is written in the site and applied to all 36 rows.
- [x] Feasible effects are rewritten and captured twice; remaining samples
      have explicit `drop`/`blocked` verdicts with reasons and triggers.
- [x] No renderer/driver/shader implementation changes; ledger and Phase 13
      totals are consistent; evidence archived; docs strict; lanes free.

## 9. Result

Closed 2026-12-25. `G9` shader policy is published in the Phase 13 page and
all 36 `examples/shaders` rows are resolved: **19 rewrites** (palette_switch
`da60727a…`, rounded_rectangle `376fb17c…`, shapes_textures `0cfeb59e…`,
texture_outline `bb2f3123…`, multi_sample2d `512d1100…`, eratosthenes_sieve
`69779c56…`, texture_tiling `c4af58ea…`, color_correction `d248d6b4…`,
texture_rendering `0b7cfea3…`, mandelbrot_set `107b50d3…`, julia_set
`9f8f23ae…`, game_of_life `73bb4c27…`, ascii_rendering `6df943d1…`,
simple_mask `3468c53d…`, texture_waves `c3c0c3dd…`, spotlight_rendering
`fa7ba26b…`, basic_lighting `1c4442dc…`, fog_rendering `e40deec4…`,
mesh_instancing `cee4a886…`; each 600 frames, two identical 391,734 B
captures) and **17 drops** with reasons (PBR, cel, custom_uniform,
deferred, depth_rendering/writing, hybrid, hot_reloading, lightmap,
lights_bloom, model_shader, normalmap, postprocessing, raymarching,
rlgl_compute, shadowmap, vertex_displacement). `audio_spectrum_visualizer`
is `possible` (CPU FFT + `DrawRectangle` bars) and assigned to P13-S11 (034);
text G9 rows stay with P13-S14 (156) and `core_vr_simulator` with P13-S9
(032). Ledger: `shaders` 19 ported / 17 drop; corpus 120 ported, 11 possible,
65 blocked, 31 drop. Evidence `/home/psp/evidence/p13s16/` (`t0-audit.md`,
`final-summary.md`, logs, capture pairs). No library or driver change.

## 10. Follow-ups

- Any genuinely required rendering feature is a Phase 10/7 follow-up with a
  named owner and driver number; it is not silently promised here.
- Sample-code workarounds recorded for later sample sprints: packed 16-bit
  buffers for `UpdateTexture` (driver R/B swap in the RGBA8→16-bit fast path),
  static BSS for wide CPU buffers on the 4 MB newlib heap, `mesh_local.h` for
  torus/sphere (par_shapes FPU IUV), and TL,BL,BR,TR winding for 2D
  `rlBegin(RL_QUADS)`.
- Audio spectrum bars are assigned to P13-S11 (034); text G9 rows to 156;
  `core_vr_simulator` to 032.
- All-corpus audit/close is P13-S18 (160).
