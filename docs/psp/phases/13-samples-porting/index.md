# Phase 13 — Samples porting

| | |
|---|---|
| State | **done** — closed 2026-12-25 (P13-S18 all-corpus exit audit); scope is the whole upstream corpus (227 samples, 8 categories); ledger totals **181/227 ported** (core 35, shapes 43, textures 30, shaders 19, audio 11, text 13, others 2, models 28), **0 possible**, **0 blocked**, **46 drop** (2026-12-25 scope trim: 3 direct-GL-only rows removed: `shapes_rectangle_advanced`, `textures_polygon_drawing`, `textures_textured_curve`); **no blocked gates** — P13-S7 T1b closed as superseded 2026-12-04 (`batch_check` 613 on pspgu and pspGL). P13-S10 (033) **closed** 2026-12-25: the 5 texture render-target rows ported with two identical captures each (`fog_of_war`, `framebuffer_rendering`, `magnifying_glass`, `mouse_painting`, `portal_window`) — `G4` fully closed; `mouse_painting` save implemented via sample-local `glReadPixels` + `ExportImage` (host0 PNG, `G7` API path unchanged); P13-S9 (032) **closed** 2026-12-25: 11 core/shapes render-target rows resolved — 9 ported with two identical captures each, 2 dropped (`core_vr_simulator` G9 shader + over-size target, `shapes_top_down_lights` blend/alpha/RT count), RTT VRAM limits and target traps published; P13-S16 (158) **closed** 2026-12-25: 36 `shaders` rows resolved — 19 rewritten, 17 dropped, `G9` policy below (`audio_spectrum_visualizer` possible → 034); P13-S17 (159) **closed** 2026-12-25 (others: 2 ported, 2 drop); P13-S8 (031) **closed** 2026-12-25 (G3 texture rows: 4 ported, `explosion.png` prepped for 034; text `G3` rows remain with 156); P13-S11 (034) **closed** 2026-12-25: 6 feature rows + 12 drops resolved — `textures_sprite_button` re-verified, `textures_sprite_explosion` ported (`2bf3067f…`), `textures_to_image` ported via sample-local readback (`0544df11…`), `audio_spectrum_visualizer` G9 rewrite ported (`e3dd977b…`), both clipboard rows dropped (PSP has no system clipboard; `G6` closed by verdict), 12 drop reasons recorded; `G7` resolved for its sample (raylib API still blank); P13-S14 (156) **closed** 2026-12-25: all 17 text rows resolved — 12 ported with two identical captures each (`text_animations` `7fcdcc90…`, `text_codepoints_loading` `1db9a549…`, `text_font_filters` G3 atlas rewrite `58ff424d…`, `text_format_text` `2217412b…`, `text_inline_styling` `5e1ad25e…`, `text_input_box` `c6568bd8…`, `text_rectangle_bounds` `cd987c86…`, `text_sprite_fonts` `b206b5f5…`, `text_strings_management` `becb85ba…`, `text_words_alignment` `81339b88…`, `text_writing_anim` `690b4501…`, `text_3d_drawing` G9 rewrite `b9568fe3…`), 1 blocked (`text_font_loading` G3 — measured both atlases 512×512, 1,048,576 B at 4444 > 916,992), 4 drop (`text_font_sdf` G9; `text_font_spritefont`, `text_unicode_emojis`, `text_unicode_ranges` G3); ledger 149/0/39/39; evidence `/home/psp/evidence/p13s14/`); P13-S15 (157) **closed** 2026-12-25: all 32 models rows resolved — 27 ported with two identical captures each (4 old ports refreshed, 10 rewrites: CPU-skinning `UpdateMeshBuffer` workaround, local analytic meshes, world-space draw helpers; `loading`/`yaw_pitch_roll` rely on the automatic heap — no `PSP_HEAP_SIZE_KB` override), 1 blocked (`loading_m3d` G8 M3D loader unaligned fault), 4 drop (`animation_blend_custom` G9, `loading_vox` G9 + VOX loader fault, `point_rendering` missing rl point mode, `skybox_rendering` G9 + cubemap/HDR); ledger 176/0/8/43; evidence `/home/psp/evidence/p13s15/`); P13-S18 (160) **closed** 2026-12-25: all 227 rows verified — 176/0/8/43 at close (2 bring-up shapes rows re-homed `42c4f13f…`/`cf4eb72a…`, `core_input_gamepad` re-captured `8851bcc4…`; gates exact `16e3726d…`/`b69830b8…`/blend PASS/`scene_3d`; representatives per category; Lane A 32 MB `16e3726d…`; evidence `/home/psp/evidence/p13s18/`); **post-close residual follow-up 2026-12-25** resolved all 8 blocked rows — 5 core input testbeds ported with the sample-local remap (`core_input_keys` `edaec72e…`, `core_input_mouse` `63c6f841…`, `core_input_mouse_wheel` `2163b987…`, `core_keyboard_testbed` `d201deef…`, `core_undo_redo` `f20df1c1…`), `text_font_loading` G3 rewrite (`862ba151…`: BMFont RGBA @4444 524,288 B + TTF 16 px 512×256 8888 524,288 B, sequential load), `models_loading_m3d` (`6ce66e8a…`: `src/external/m3d.h` numeric reads made memcpy-safe; cesium_man/seagull/suzanne load), `audio_sound_positioning` (`51e1c5a7…`: 3D rewrite, `SetSoundVolume`/`SetSoundPan`, 0 underruns/clips); final ledger at follow-up **184/0/0/43** (later 2026-12-25 GL-only trim: **181/0/0/46**), 184/184 ported rows verified at follow-up; libraries rebuilt for the `m3d.h` fix (Lane B `e09fa584…`, Lane A `1d3e63ca…`, driver `b64` unchanged), gates re-verified exact on Lane B + Lane A 32 MB, docs strict; Phase 13 closed || Depends on | nothing for wave 0; later waves consume Phase 6 (texture budget), Phase 7 (oversize assets), Phase 8 (input), Phase 9 (audio), Phase 10 (3D/models) |
| Exit criterion | **met 2026-12-25** — every sample in every upstream category — `core`, `shapes`, `textures`, `text`, `models`, `shaders`, `audio`, `others` — is either ported with a build marker and two identical captures, or marked `dropped`/deferred with a reason; the per-category tables match the device runs |

## What this phase is about

The upstream example corpus is the only broad regression suite raylib has. Our current corpus — `basic_shapes`,
`collision_area`, `logo_raylib_anim`, `bunnymark`, `cubicmap` plus the purpose-built probes — covers the paths
that mattered for phases 1–5, not the API surface a game will use. A port is also a capability test: a sample
that renders proves a path works, and a sample that does not names the missing capability precisely.

This phase is **continuous and capability-gated**, not a chronological successor to Phase 12. Its waves consume
the outputs of the renderer, input and audio phases. It never blocks them, and no other phase should wait for it.
It is placed after Phase 12 only because it spans every phase before it.

This phase is also the permanent home for the **whole** upstream example corpus — all **227** samples in eight
categories, not only the first three. A category enters the tables only after an audit, and a sample counts as
ported only when a device run exists; everything else stays explicitly unaudited or deferred.

Scope: `examples/core` (49), `shapes` (45), `textures` (33), `text` (17), `models` (32), `shaders` (36),
`audio` (11), `others` (4) — **227 samples**. `examples/examples_template.c` is the template, not a sample.

| category | samples | audit | home |
|---|---|---|---|
| `core` | 49 | audited 2026-11-21 | P13-S1, S3–S4, S11 |
| `shapes` | 45 | audited 2026-11-21 | P13-S1, S5–S6 |
| `textures` | 33 | audited 2026-11-21 | P13-S2, S7–S10 |
| `audio` | 11 | audited 2026-11-22 | P13-S12–S13 |
| `text` | 17 | audited 2026-12-25 | P13-S14 (`G1`) + P13-S18 follow-up — 13 ported, 0 blocked, 4 drop |
| `models` | 32 | audited 2026-12-25 | P13-S15 (`G8`) + P13-S18 follow-up — 28 ported, 0 blocked, 4 drop |
| `shaders` | 36 | audited 2026-12-25 | P13-S16 — 19 rewrites, 17 drops (`G9` closed) |
| `others` | 4 | audited 2026-12-25 | P13-S17 |
| **total** | **227** | 8 of 8 categories | |

The eight audited categories include the 36-row shaders audit (P13-S16), the 17-row text corpus
(P13-S14 + P13-S18 follow-up, 2026-12-25: 13 ported, 0 blocked, 4 drop) and the 32-row models corpus
(P13-S15 + P13-S18 follow-up, 2026-12-25: 28 ported, 0 blocked, 4 drop). No category remains unaudited.

Per-sample state is kept in one place: the [sample ledger](ledger.md) lists all **227** rows by raylib category
with `ported`/`pending` status and a `possible`/`blocked`/`drop` verdict. Every porting sprint updates it.

## What has to be true before starting

- [x] A working platform layer and a device run loop (`DONE` + `sceKernelSleepThread`, never `sceKernelExitGame`)
- [x] A capture protocol that produces trustworthy screenshots ([memory map §6](../../memory-map.md#6-measurement-protocol))
- [x] The PSP backend's actual capability list, read from `tools/pspgu/` and `src/platforms/rcore_psp.c`
- [x] 512-pixel window sampling with a buffer up to 1024 — sprint 020
- [ ] A reusable sample harness: one copy of an example plus a shared Makefile include
- [ ] A decision on asset staging (`host0:/resources/...` with `usbhostfs` rooted at the category directory, or
      resources copied beside the sample)
- [ ] The Phase 8 decision on whether the pad is also mapped to `CORE.Input.Keyboard` and the nub to the mouse

## Findings — the 2026-11-21 audit

Method: every `.c` file under `examples/{core,shapes,textures}` was scanned for raylib calls, then checked against
what the driver actually implements. Counts are `[derived: source scan, 2026-11-21]`, not `[measured: device]`.
No sample was built or run for this audit; wave 0 exists to validate the classification. This audit covers the
127 core/shapes/textures samples **only**; text, models, shaders and others were added to the phase scope on
2026-11-22 and were audited later (see the category table above).

**Already ported (4):** `shapes_basic_shapes`, `shapes_collision_area`, `shapes_logo_raylib_anim`,
`textures_bunnymark`. `models/cubicmap` was validated in sprint 002 in the external sample tree, but it is not in
`psp-tests/samples/`; it counts only after it is re-homed, so models remain 0 ported here.

**Ported since the audit (1):** `core_input_gamepad` at 480×272 in
`psp-tests/samples/core/input_gamepad/`, with a primitive layout. Device-validated on the PSP-1000: all 12
button enums, 1800 frames, 60 fps, log and capture in `/home/psp/evidence/sprint041/`. It moves from Tier B to
ported (Tier B 60, ported 5) without changing the audit's total.

| tier | core | shapes | textures | total |
|---|---|---|---|---|
| ported | 1 | 3 | 1 | **5** |
| A — drop-in | 4 | 5 | 4 | **13** |
| B — renders, input needs remap | 19 | 33 | 8 | **60** |
| C — blocked or not meaningful | 25 | 4 | 20 | **49** |
| **total** | **49** | **45** | **33** | **127** |

Audio adds **11 samples** outside these tiers (all 11 ported). The two late-added categories contribute
**49** rows: `text` 17 (13 ported, 0 blocked, 4 drop) and `models` 32 (28 ported, 0 blocked, 4 drop);
`shaders` (36) was audited and resolved in P13-S16
(19 rewritten, 17 dropped); `others` (4) was audited in P13-S17 (2 ported, 2 drop). The whole corpus is
**227 samples**.

Progress: **181/227 ported** — 4 bring-up + `core_input_gamepad` (P8-S1) + 13 Tier A + 8 Tier B textures
(P13-S2) + 7 Tier C `G2` samples (P13-S7) + 24 Tier B core/shapes (S3/S5) + 11 Tier B core cameras/UI (S4) +
**10 audio** (P13-S12/S13 + `audio_spectrum_visualizer`) + **textures_sprite_button** and
**embedded_files_loading** (2026-12-17) + **17 shapes** (2026-12-18) + **rlgl_standalone** (P13-S17, 2026-12-25) +
**image_channel**, **image_drawing**, **image_generation** and **sprite_stacking** (P13-S8, 2026-12-25) +
**19 shader rewrites** (P13-S16, 2026-12-25) + **9 core/shapes render-target ports** (P13-S9, 2026-12-25) +
**5 texture render-target ports** (P13-S10, 2026-12-25) + **textures_sprite_explosion**, **textures_to_image**
and **audio_spectrum_visualizer** (P13-S11, 2026-12-25; `textures_sprite_button` re-verified) + **12 text
ports** (P13-S14, 2026-12-25) + **27 model ports** (P13-S15, 2026-12-25) + **5 core input testbeds**, **`text_font_loading`**,
**`models_loading_m3d`** and **`audio_sound_positioning`** (post-close residual follow-up, 2026-12-25).
Remaining per the [sample ledger](ledger.md): **0 possible**, **0 blocked**, **46 drop**.

### What the driver supports today

Read from the code, with the path that decides it:

- **Immediate-mode GL11 drawing, blending, scissor, depth, culling.** `GL_BLEND`, `GL_DEPTH_TEST`, `GL_CULL_FACE`
  and `GL_SCISSOR_TEST` all map to GU state (`tools/pspgu/gl_state.c:75-95`). `core_3d_camera_mode` is the
  cheapest 3D probe that follows from this.
- **Render textures work on the native backend.** Phase 10 added render targets to the native GU backend;
  P13-S9/S10 device-verified them on driver `b64` (5650/8888 targets, colour-only FBOs, 3D depth, bilinear
  sampling, target sync on bind; see [P13-S9](../../sprints/032-phase13-render-targets-core-shapes.md) and
  [P13-S10](../../sprints/033-phase13-render-targets-textures.md)). Targets sample as opaque RGB (no alpha) and
  MIN/MAX blend equations are unsupported; the GL11 control build still returns 0 from `rlLoadFramebuffer()`.
- **No shaders.** `libGL.a` exports no shader symbols and rlgl has no GL11 shader path.
- **Gamepad, pad and nub.** `PollInputEvents()` fills `CORE.Input.Gamepad` and the pad maps to
  `CORE.Input.Keyboard`; the nub feeds `CORE.Input.Mouse` (`src/platforms/rcore_psp.c:1007-1019`), so
  `UpdateCamera(CAMERA_FREE)` is not static on PSP (non-zero mouse delta; P13-S10 keeps 3D cameras fixed).
- **Framebuffer readback works, the texture-readback API does not.** `glReadPixels` reads the bound framebuffer
  (`tools/pspgu/gl_query.c:72`; P13-S10/S11 read targets back with it). `LoadImageFromTexture`/
  `rlReadTexturePixels` is deliberately blank on PSP (`src/platforms/rl_native.c:259`, `src/rlgl.h:4053`).
- **GIF decodes.** `SUPPORT_FILEFORMAT_GIF` is 1 (`src/config.h:242`), so `LoadImageAnim` works.
- **Audio is implemented.** Phase 9 closed route A on 2026-11-22: `Sound`, `Music`, `AudioStream`, callbacks and
  stream processors all run on the device, and gate `G5` is closed. All **11** `examples/audio` samples are
  ported (nine in P13-S12/S13, `audio_spectrum_visualizer` in P13-S11 and `audio_sound_positioning` in the
  P13-S18 follow-up 3D rewrite).
- **Text and models are implemented in the renderer; loaders have gaps.** Phase 7's font, atlas and
  dynamic-text path is done and the 17
  `text` samples were resolved in P13-S14 (2026-12-25): TTF/FNT loaders are enabled, but `LoadFontFromMemory`
  rejects atlases >512×512 (falling back to the default font) and font atlases upload 8888 by default
  (`PSP_TEXTURE_4444` halves it; free VRAM after the default font 916,992 B; no mipmaps, TRILINEAR collapses to
  LINEAR). Result: **13 ported** (three via rewrites: `text_font_filters` 32 px atlas drawn 3×; `text_3d_drawing`
  world-space quads without the shader; `text_font_loading` G3 rewrite in the P13-S18 follow-up — BMFont RGBA
  @4444 524,288 B + TTF 16 px 512×256 8888 524,288 B, sequential load; `862ba151…` ×2), **0 blocked**,
  **4 drop** (`text_font_sdf`, `text_font_spritefont`, `text_unicode_emojis`, `text_unicode_ranges`). The 32 `models` samples were ported in P13-S15 (2026-12-25) after Phase 10
  closed: GLTF/IQM/OBJ loaders verified on device, VOX/M3D loaders hard-fault (unaligned MIPS access),
  CPU-skinned animation renders with the sample-local `UpdateMeshBuffer` workaround, `PSP_HEAP_SIZE_KB(n)`
  caps the heap (auto heap is nearly all user RAM: the 12,919-line `castle.obj` loads without a heap
  override), and par_shapes/`DrawCube*` traps are rewritten. Result: **28 ported** (4 existing old ports
  refreshed, 10 rewrites, plus `models_loading_m3d` in the P13-S18 follow-up after the `m3d.h` unaligned-read
  fix — `6ce66e8a…` ×2), **0 blocked**, **4 drop** (`animation_blend_custom` G9; `loading_vox` G9 + VOX fault;
  `point_rendering` rl point mode missing; `skybox_rendering` G9 + cubemap/HDR).

### The texture limits are two numbers, not one

The GE samples through **512-pixel windows**. Sprint 020 implemented the split: a texture's buffer dimension may
be up to **1024** (`tbw` up to 1024, `padW`/`padH` up to 1024), the upload is chunked into 512-column bands, and
the draw path emits one ≤512 window per piece. Anything whose padded size exceeds 1024 in either dimension is
rejected at upload (`tools/pspgu/gl_texture.c:611-615`). So the old “wider than 512 is silently wrong” finding is
closed; the remaining limit is **1024 buffer / 512 sampling window**.

The second limit is VRAM. Sprint 015 pads every NPOT texture to powers of two in both dimensions. The boot line
reports **982,528 B free** before any sample asset `[measured: sprint 015 T3]`;
[§3](../../memory-map.md#3-hardware-facts-that-bound-the-design) reports **913,344 B** after the corpus' textures. A
512×512 RGBA texture is **1,048,576 B**, so it cannot allocate against either figure — and the failure is a
logged allocation failure (`tools/pspgu/gl_texture.c:429`), not a crash.

| asset | logical | padded (8888) | bytes | verdict |
|---|---|---|---|---|
| `raylib_logo.png` | 256×256 | 256×256 | 262,144 | fits |
| `patterns.png` | 256×256 | 256×256 | 262,144 | fits |
| screen buffer at 480×272 (`SCALE_FACTOR=2`) | 240×136 | 256×256 | 262,144 | fits |
| `scarfy.png` (sprite sheet / srcrec) | 768×128 | 1024×128 | 524,288 | **fits** — two 512 windows |
| `scarfy_run.gif` (6 frames) | 128×128 texture; frame data stacked | 128×128 | 65,536 | fits; `UpdateTexture` per frame |
| `cat.png` | 384×512 | 512×512 | 1,048,576 | **over budget** |
| `parrots.png` | 512×384 | 512×512 | 1,048,576 | **over budget** |
| `fudesumi.png` | 384×512 | 512×512 | 1,048,576 | **over budget** |
| `custom_jupiter_crash.png` | 426×284 | 512×512 | 1,048,576 | **over budget** |
| `cyberpunk_street_background.png` | 512×192 | 512×256 | 524,288 | fits |
| `cyberpunk_street_foreground.png` | 704×192 | 1024×256 | 1,048,576 | **over budget** |
| `button.png` | 224×318 | 256×512 | 524,288 | fits |
| `ps3.png` / `xbox.png` | 800×450 | 1024×512 | 2,097,152 | **over budget** |
| `booth.png` | 112×11468 | 128×16384 | 8,388,608 | **rejected — height > 1024** |
| `explosion.png` | 1024×1024 | 1024×1024 | 4,194,304 | **over budget** |

`[derived: padW × padH × 4, sprint 015 padding and sprint 020 windowing]`

P13-S8 (2026-12-25) resolved the four `G3` texture rows against the default 916,992 B budget (after the default
font): `fudesumi.png` staged at 192×256 (0.5×), `booth.png` repacked as three 512×256 atlases (cells 56×47,
0.5× nearest), `explosion.png` staged at 256×256 for P13-S11, and runtime `PSP_SetTextureFormat` used for 4444
(font/channel/atlas) and 5650 (parrots/background/generated) uploads; all four ports fit (peak 786,432 B).

`textures_cellular_automata` is a special case: it hardcodes an **800×400** image, which pads to 1024×512 =
2,097,152 B and fails. Tied to the 480×272 window (480×240) it pads to 512×256 = 524,288 B and fits. That is a
port-time size change, not a capability.

Two build levers move the budget without touching a sample:

- `PSP_GU_DEPTH=0` returns **278,528 B** (272 KiB): the fresh free figure rises to about **1.26 MiB**, and §3's
  after-corpus figure to **1,191,872 B** — enough for one 1 MiB texture, not for a sample that holds three.
- `PSP_GU_TEXFMT=auto` (sprint 015 T2) halves an opaque `GL_RGB` texture to 5650, so `cat.png` and `parrots.png`
  become 524,288 B. RGBA sources without binary alpha stay 8888.

On the shipped default driver (8888/depth yes, 916,992 B free after the default font) the **app-level**
`PSP_SetTextureFormat(PSP_TEXTURE_5650|5551|4444|8888|AUTO)` selects the upload format for subsequent
textures without a driver rebuild; the request survives `InitWindow()`. `_AUTO` picks 5650 for `GL_RGB`,
4444 only for `GL_RGBA` with binary alpha and colour error ≤8, else 8888; **`GL_LUMINANCE_ALPHA`/
`GL_LUMINANCE` (GRAY_ALPHA/GRAYSCALE) sources are always 8888** (the font-atlas guard), so
`ImageFromChannel`+`ImageAlphaMask` channel images must be converted to RGBA to use 4444. `PSP_HEAP_SIZE_KB(n)`
must be declared in source — the Makefile variable of the same name is inert.

`textures_image_generation` was blocked on both counts (nine full-screen CPU images and nine textures). P13-S8
ported it as a documented one-at-a-time rewrite: one 480×272 image alive, uploaded at 5650 (524,288 B), heap
declared in source, all nine textures cycled deterministically (`6a56cd6a…` ×2).

## Tier definitions

- **A — drop-in.** The sample's intended frame needs no input and no missing backend feature; its assets fit.
  Only the standard harness changes are required.
- **B — renders, input needs a remap.** The frame draws today, but the demo's mouse, keyboard or touch interaction
  does nothing. One platform-level remap can unlock most of these without editing the samples.
- **C — blocked or not meaningful.** Either a backend feature is missing (render targets, clipboard,
  texture readback), the asset cannot fit or exceed the 1024 buffer, the input hardware does not exist on a PSP,
  or the sample demonstrates a desktop-only concept.

## Tier A — port now (13)

Standard harness only: 480×272, `PSP_MODULE_INFO`, a bounded loop ending in `DONE` + `sceKernelSleepThread()`,
assets staged under `host0:`.

- [x] `core_basic_window` — window and text smoke test
- [x] `core_custom_logging` — logging path
- [x] `core_random_values` — CPU only
- [x] `core_3d_camera_mode` — static cube and grid; first real 3D probe
- [x] `shapes_logo_raylib` — shapes and text
- [x] `shapes_math_angle_rotation` — trig and rotation
- [x] `shapes_outlines_thickness` — outline paths
- [x] `shapes_circle_sector_drawing` — arcs and sectors
- [x] `shapes_rectangle_advanced` — direct `rlBegin`/`rlVertex` path
- [x] `textures_image_loading` — load image, upload a 256×256 texture
- [x] `textures_logo_raylib` — texture draw
- [x] `textures_screen_buffer` — procedural buffer and `UpdateTexture`
- [x] `textures_srcrec_dstrec` — 768×128 sheet through two windows; no input

## Tier B — renders now, interaction needs a remap (60)

The frame is valid; only the interaction is dead. `G1` is the Phase 8 mapping of the nub to
`CORE.Input.Mouse` and the pad to `CORE.Input.Keyboard`, or per-sample pad handling.

**core (19):** `core_2d_camera`, `core_2d_camera_mouse_zoom`, `core_2d_camera_platformer`,
`core_3d_camera_first_person`, `core_3d_camera_fps`, `core_3d_camera_free`, `core_3d_picking`,
`core_basic_screen_manager`, `core_compute_hash`, `core_custom_frame_control`, `core_delta_time`,
`core_directory_files`, `core_input_actions`, `core_random_sequence`,
`core_scissor_test`, `core_screen_recording`, `core_storage_values`, `core_text_file_loading`,
`core_world_screen`.

`core_input_gamepad` is the natural input test. It is ported at 480×272 with a primitive layout;
`GetGamepadName()` is populated by P8-S1 and the 800×450 pad art is not used. `core_screen_recording` uses
`LoadImageFromScreen()` and writes a GIF; the readback exists, the output path needs a writable location.

**shapes (33):** `shapes_ball_physics`, `shapes_bouncing_ball`, `shapes_clock_of_clocks`,
`shapes_colors_palette`, `shapes_dashed_line`, `shapes_digital_clock`, `shapes_drag_puzzle`,
`shapes_easings_ball`, `shapes_easings_box`, `shapes_easings_rectangles`, `shapes_easings_testbed`,
`shapes_ellipse_collision`, `shapes_following_eyes`, `shapes_hilbert_curve`, `shapes_kaleidoscope`,
`shapes_lines_bezier`, `shapes_math_sine_cosine`, `shapes_mouse_trail`, `shapes_outlines_testbed`,
`shapes_penrose_tile`, `shapes_pie_chart`, `shapes_polygon_lines`, `shapes_rectangle_scaling`,
`shapes_recursive_tree`, `shapes_ring_drawing`, `shapes_rlgl_color_wheel`, `shapes_rlgl_triangle`,
`shapes_rounded_rectangle_drawing`, `shapes_simple_particles`, `shapes_splines_drawing`,
`shapes_starfield_effect`, `shapes_triangle_strip`, `shapes_vector_angle`.

**textures (8, assets fit):** `textures_cellular_automata` (tie its image to 480×240), `textures_gif_player`,
`textures_image_rotate`, `textures_npatch_drawing`, `textures_particles_blending`,
`textures_sprite_animation`, `textures_textured_curve`, `textures_tiled_drawing`.

These eight were ported in P13-S2; only their interaction waits for `G1`.

## Tier C — blocked or not meaningful (42 remaining; 7 ported in P13-S7)

**Render targets / FBO (0 remaining; 11 resolved in P13-S9, 5 in P13-S10).** Closed by Phase 10 (`G4`); P13-S9 resolved
the 11 core/shapes rows (2026-12-25): `core_render_texture` (`5c003843…`), `core_2d_camera_split_screen`
(`89c60229…`), `core_3d_camera_split_screen` (`59671a59…`), `core_smooth_pixelperfect` (`85e8a863…`),
`core_viewport_scaling` (`681eaeab…`), `core_window_letterbox` (`e7a1ca93…`), `shapes_bullet_hell`
(`9f5ea4a8…`), `shapes_double_pendulum` (`56baf7db…`), `shapes_lines_drawing` (`82409969…`) ported; `core_vr_simulator`
dropped (G9 distortion shader + 2160×1200 target over the GE 1024 limit) and `shapes_top_down_lights` dropped
(MIN/MAX blend equations, alpha targets, 16 full-screen mask RTs). P13-S10 resolved the 5 texture rows (2026-12-25):
`textures_fog_of_war` (`60a2c5f2…`, CPU 25×15 fog image), `textures_framebuffer_rendering` (`97737be3…`, two
180×204 5650+depth targets), `textures_magnifying_glass` (`e3f83bfd…`, CPU 256×256 magnified image), `textures_mouse_painting`
(`69fe51c4…`, 320×180 5650 canvas; save via `glReadPixels` + `ExportImage`), `textures_portal_window` (`9789e9d3…`,
240×320 5650 target + oblique frustum) — all ×2 captures. `G4` is fully closed.

**Texture size / VRAM (0 remaining; 7 ported in P13-S7, 4 in P13-S8).**
- The seven `G2` samples — `image_kernel`, `image_processing`, `image_text`, `polygon_drawing`,
  `raw_data`, `background_scrolling`, `blend_modes` — and the 45° `image_rotate` case were ported in P13-S7.
- All four `G3` texture rows were resolved in P13-S8 (2026-12-25): `textures_image_channel`
  (fudesumi 0.5× 192×256 staged, channels GRAY_ALPHA→RGBA, 4444/5650, 786,432 B, capture `3036cadf…` ×2),
  `textures_image_drawing` (font 4444 then unloaded, parrots 5650, peak 524,288 B, capture `62a5c1ec…` ×2),
  `textures_sprite_stacking` (booth repacked 3×512×256 atlases, 4444 786,432 B, capture `37771a0a…` ×2),
  `textures_image_generation` (one-at-a-time rewrite, 5650 524,288 B, heap declared; capture `6a56cd6a…` ×2).
  The four `text_*` rows that named `G3`: `text_font_filters` rewrite (P13-S14), `text_font_loading` G3 rewrite in the P13-S18 follow-up (BMFont RGBA @4444 524,288 B + TTF 16 px 512×256 8888 524,288 B, sequential load; `862ba151…` ×2), `text_font_spritefont`, `text_unicode_emojis` and `text_unicode_ranges` drop.

**Audio gate closed, input remains (2 resolved in P13-S11).** Phase 9 shipped audio on 2026-11-22, so audio no
longer blocks these. `textures_sprite_button` was ported 2026-12-17 with the sample-local nub pointer and
re-verified in P13-S11 (2026-12-25; capture `2427e1c8…` ×2); `textures_sprite_explosion` was ported in P13-S11
with the staged `explosion.png` (256×256 RGBA, 262,144 B at 8888) and `boom.wav` (capture `2bf3067f…` ×2).

**Clipboard (2 dropped in P13-S11).** `core_clipboard_text`, `textures_clipboard_image` — the PSP has no system
clipboard; `SetClipboardText`/`GetClipboardText` are warning stubs returning NULL and `GetClipboardImage` returns
an empty image (`src/platforms/rcore_psp.c:350,357,579`). Both are **drop** by verdict (`G6` closed,
2026-12-25).

**Texture readback (1 ported in P13-S11).** `textures_to_image` — `LoadImageFromTexture`/`rlReadTexturePixels`
returns a blank buffer (`src/platforms/rl_native.c:259`), but framebuffer `glReadPixels` works; P13-S11 ported
it with sample-local readback (texture drawn to a 256×256 8888 target, read back while bound; capture
`0544df11…` ×2); the raylib API path stays a Phase 6 follow-up.

**Input hardware, mostly (9).** Keyboard/mouse testbeds ported in the P13-S18 follow-up via the sample-local
remap and scheduled input: `core_input_keys`, `core_input_mouse`, `core_input_mouse_wheel`,
`core_keyboard_testbed`, `core_undo_redo` (`GetKeyPressed`/`GetCharPressed` stay 0 on PSP). Touch-only samples with
no PSP equivalent: `core_input_gestures`, `core_input_gestures_testbed`, `core_input_multitouch`,
`core_input_virtual_controls`.

**Desktop-only concept (8).** Drop unless a reason appears: `core_highdpi_demo`, `core_highdpi_testbed`,
`core_monitor_detector`, `core_window_flags`, `core_window_web`, `core_drop_files`,
`core_window_should_close`, `core_automation_events`. `core_window_should_close` can be adapted in one line if
the exit-key path is ever worth testing.

## Audio corpus (11)

The scope was extended on 2026-11-22, when Phase 9 closed `G5`. The audio samples are a fifth corpus, not a tier:
ten are ported (nine in P13-S12/S13 plus `audio_spectrum_visualizer` in P13-S11) and one is deferred with a reason
and a trigger.

| sample | API path | verdict |
|---|---|---|
| `audio_sound_loading` | `LoadSound` WAV + OGG | ported (S12) |
| `audio_sound_multi` | `LoadSound` + `LoadSoundAlias` | ported (S12) |
| `audio_music_stream` | `LoadMusicStream` MP3 | ported (S12) |
| `audio_mixed_processor` | `Music` + `Sound` + `AttachAudioStreamProcessor` | ported (S12) |
| `audio_module_playing` | `LoadMusicStream` XM | ported (S12) |
| `audio_raw_stream` | `LoadAudioStream` + `UpdateAudioStream` | ported (S13) |
| `audio_stream_callback` | `SetAudioStreamCallback` | ported (S13) |
| `audio_amp_envelope` | envelope + `IsAudioStreamProcessed` | ported (S13) |
| `audio_stream_effects` | `AttachAudioStreamProcessor` LPF + delay | ported (S13) |
| `audio_sound_positioning` | `SetSoundVolume` + `SetSoundPan` | ported (P13-S18 follow-up, 2026-12-25) — 3D rewrite: local sphere mesh, fixed camera, frame/60, staged `coin.wav`; capture `51e1c5a7…` ×2; meaudio 0 underruns/clips |
| `audio_spectrum_visualizer` | `LoadWave` + FFT + `BeginShaderMode` | ported (P13-S11, 2026-12-25) — G9 rewrite: CPU FFT + 256 one-px `DrawRectangle` bars, 6 s `country_6s.mp3` excerpt, heap 8192 KB; capture `e3dd977b…` ×2; audio stream writes=434, callbacks errors=0 |

**Costs closed by P9-S8.** MP3 and XM now decode on the feeder; `audio_stream_effects` went 50 → 58 fps,
and the remaining 2 fps is sample-side (drawing/effects). `audio_module_playing` stays 30 fps because its 64
circles, not audio, are the bound; the XM audio path is clean (0 underruns). The 30 fps entries in S12/S13
are upstream `SetTargetFPS(30)` caps, not regressions. See
[P9-S8](../../sprints/068-phase9-music-format-coverage.md).

Keyboard input is still dead (`G1` is not done), so the ports call the gamepad API directly; P8-S1 already fills
it. One row per upstream key:

| upstream key | PSP button |
|---|---|
| `KEY_SPACE` (play/pause) | CROSS |
| `KEY_ENTER` (second sound) | SQUARE |
| `KEY_P` (stop) | CIRCLE |
| `KEY_UP` / `KEY_DOWN` | D-pad up/down |
| `KEY_LEFT` / `KEY_RIGHT` | D-pad left/right |
| effect toggles (`F`, `D`, …) | TRIANGLE |

**Deferred and rewritten.** `audio_sound_positioning` is a 3D scene (`BeginMode3D`, `DrawSphere`, `DrawGrid`);
the P13-S18 follow-up ported it as a 3D rewrite (local sphere mesh, fixed camera, frame/60, staged `coin.wav`;
`SetSoundVolume`/`SetSoundPan`; capture `51e1c5a7…` ×2, meaudio 0 underruns/clips).
`audio_spectrum_visualizer` loaded `fft.fs` and drew
through `BeginShaderMode`; under the G9 policy P13-S11 ported it as a rewrite (2026-12-25): the sample's CPU FFT
is kept, the shader + 800×450 render target are dropped, the 512 bins are folded into 256 one-pixel
`DrawRectangle` bars, the full 93.6 s `country.mp3` (≈41 MB decode peak) is replaced by a staged 6 s excerpt
`country_6s.mp3` (265,007 frames mono16, heap 8192 KB), and the FFT window advances a fixed 735 samples/frame for
a deterministic capture while the `AudioStream` still plays for audible output (stream writes=434, callbacks
errors=0). No audio sample needs capture/recording.

Acceptance is stricter than a screenshot: each sample needs the backend's `callbacks=… errors=0` line, a non-zero
`GetMusicTimePlayed` where it exists, and a listening note naming what was heard. Two identical captures still
prove the frame, not the sound.

## Capability gates

| gate | capability | owner phase | unlocks |
|---|---|---|---|
| `G0` | harness, 480×272, asset staging | this phase | 13 Tier A + 8 small-asset texture samples |
| `G1` | nub→`Mouse`, pad→`Keyboard`, gamepad name | Phase 8 | 35 Tier B core/shapes ported with the sample-local pad/nub layer; the 5 input testbeds (`core_input_keys`, `core_input_mouse`, `core_input_mouse_wheel`, `core_keyboard_testbed`, `core_undo_redo`) ported in the P13-S18 follow-up with the same sample-local remap (scheduled input; `GetKeyPressed`/`GetCharPressed` stay 0) |
| `G2` | depth-off build and/or `PSP_GU_TEXFMT=auto`, larger heap | Phase 6, Phase 11 | 7 texture samples + 45° `image_rotate` — **done in P13-S7** |
| `G3` | downscale or slice assets beyond 1024 or over budget | Phase 7 (windows already done in sprint 020) | **texture rows resolved in P13-S8** (4 ported; `explosion.png` consumed by P13-S11); **text rows resolved** — `text_font_filters` rewrite (P13-S14), `text_codepoints_loading` ported, `text_font_loading` G3 rewrite in the P13-S18 follow-up (BMFont RGBA @4444 + TTF 16 px 512×256 8888, sequential), `text_font_spritefont`/`text_unicode_emojis`/`text_unicode_ranges` drop |
| `G4` | render targets / FBO on the native backend | Phase 10 (with Phase 5) | **closed** — core/shapes rows resolved in P13-S9 (9 ported, 2 drop) and texture rows in P13-S10 (2026-12-25: 5 ported); 16/16 rows resolved |
| `G5` | `sceAudio` output | Phase 9 | **closed 2026-11-22** — the texture samples' audio blocker is cleared; 10 audio samples ported (9 in P13-S12/S13, `audio_spectrum_visualizer` in P13-S11) |
| `G6` | clipboard | Phase 8 / platform | **closed by verdict (P13-S11, 2026-12-25)** — the PSP has no system clipboard (stubs return NULL/empty); both clipboard samples dropped |
| `G7` | texture readback (`glGetTexImage` equivalent) | Phase 6 | **resolved for its only sample (P13-S11, 2026-12-25)** — `textures_to_image` ported via sample-local framebuffer readback; the raylib API path is a Phase 6 follow-up |
| `G8` | 3D mesh and model path (`DrawMesh`, model load, lighting) | Phase 10 | **closed by P13-S15 (2026-12-25), completed by the P13-S18 follow-up**: 28 model samples ported (4 old ports refreshed, 10 rewrites; `models_loading_m3d` ported after `src/external/m3d.h` numeric reads became memcpy-safe — cesium_man/seagull/suzanne load, `6ce66e8a…` ×2), 0 blocked, 4 drop (`animation_blend_custom` G9; `loading_vox` G9 + VOX loader unaligned chunk fault; `point_rendering` rl point-mode symbols missing / no GE points; `skybox_rendering` G9 + cubemap unimplemented + HDR 2048×1536); skinned glTF/IQM animation uses the sample-local `UpdateMeshBuffer` workaround; OBJ loads on the automatic heap |
| `G9` | shader policy: CPU effect rewrite or explicit drop | **closed by P13-S16 (2026-12-25)** — no programmable shaders; verdict per sample | 36 shader samples: 19 rewritten, 17 dropped |

`G2` is closed by P13-S7, `G4` by P13-S9/S10 (RTT verified on b64; all 16 render-target rows resolved),
`G5` by Phase 9 and `G9` by P13-S16 (policy below). `G8` closed by P13-S15 (2026-12-25; the one loader-blocked model row was resolved in the P13-S18 follow-up by the `m3d.h` unaligned-read fix). `G2` and
`G3` are separate on purpose: a 1 MiB padded texture fits the 1024 buffer and still does not fit the 8888 VRAM
budget, while a 11468-tall sheet fits neither.

## G9 shader policy — closed by P13-S16 (2026-12-25)

The GU backend has no programmable shaders (0 driver shader symbols; `LoadShader`/`BeginShaderMode` are stubs).
`G9` is therefore closed by **verdict**, not by shader support: every one of the 36 `examples/shaders` samples
is either **rewritten** with an existing PSP mechanism or **dropped** with a recorded reason. The 36-row audit
is recorded in the P13-S16 evidence (`t0-audit.md`, `/home/psp/evidence/p13s16/`).

**Allowed rewrite mechanisms (existing capabilities only):** CPU image composition uploaded once
(`LoadTextureFromImage`); packed 16-bit CPU images (`R5G6B5`/`R4G4B4A4`, packed in the GE's R-low order)
updated with `UpdateTexture`; fixed-function shapes (`DrawRectangleRounded`/`LinesEx`); fixed-function
lighting/fog (`rlpspEnableLighting`/`Light`/`LightAmbient`/`Material`/`EnableFog`/`Fog`) on `GenMesh*` or local
meshes through `DrawMesh`/`DrawModel`/`DrawMeshInstanced`; mesh texcoord scaling + `TEXTURE_WRAP_REPEAT`;
textured `rlBegin(RL_QUADS)` vertex grids; local `Mesh` builders (`psp-tests/samples/shaders/mesh_local.h`)
where a `GenMesh*` path is unsafe on PSP.

**Fidelity and recording rules.** A rewrite reproduces the sample's visual effect closely enough to be
recognisable and documents every difference (resolution, cell size, linear vs exponential fog, no gamma,
instance count, downscaled asset). Per-pixel CPU work must stay interactive and deterministic: fixed 1/60
steps or frame schedules, seeded RNG, no `DrawFPS`, two identical 391,734 B captures after `DONE frames 600`.
Device traps found during P13-S16 and required by later sample work: the 16-bit `UpdateTexture` fast path swaps
R/B unless the source is already packed (`R5G6B5`/`R4G4B4A4`); the 4 MB newlib heap cannot hold two 384×512
copies plus the texture shadow (stage downscaled assets or keep wide buffers in static BSS); par_shapes
`GenMeshTorus`/`GenMeshSphere` trap with FPU IUV (uninitialised normals normalised while welding; use
`mesh_local.h`); 2D `rlBegin(RL_QUADS)` must use raylib's TL,BL,BR,TR winding because 2D culling is on.

**Drop vs blocked.** `drop` = the effect needs a programmable-pipeline capability the GE cannot express
(fragment/vertex shaders, multi-texture COMBINE, MRT/deferred, depth-texture read, fragment-depth write,
shadow-map FBO, compute shaders, shader hot reload). No shader row is left `blocked`: none has a remaining
capability with an owner. Result: **19 rewritten, 17 dropped**. `audio_spectrum_visualizer` (audio) is no longer
blocked on G9: it is `possible` (the sample already does the CPU FFT; 512 bars via `DrawRectangle`), and P13-S11
ported it as a rewrite with a 6 s excerpt (2026-12-25; capture `e3dd977b…` ×2). The two text G9 rows were classified
in P13-S14 (2026-12-25): `text_3d_drawing` ported as a rewrite (world-space glyph quads + alpha blend, no
shader; capture `b9568fe3…` ×2), `text_font_sdf` dropped (SDF fragment shader required); `core_vr_simulator`
remains blocked on `G4` with P13-S9 (032).

## Wave plan

| wave | gate | samples | exit |
|---|---|---|---|
| W0 — Tier A | `G0` | 13 | all 13 render; captures archived; harness reusable by copy + Makefile include |
| W0b — small-asset textures | `G0` | 8 | eight texture paths render (`UpdateTexture`, GIF, NPatch, blend, wrap/filter, rlgl curve, sheet windows); interaction deferred |
| W1 — input remap | `G1` | 17 | **done** — 35 Tier B samples ported with the sample-local pad/nub layer; the 5 input testbeds ported in the P13-S18 follow-up (scheduled input, `GetKeyPressed`/`GetCharPressed` stay 0) |
| W2 — texture budget | `G2`/`G3` | 11 | each asset's padded size, PSM and build flags recorded; visual delta counted where an asset is downscaled — **G2 done in P13-S7, G3 texture rows done in P13-S8** |
| W3 — render targets | `G4` | 16 | **done** — P13-S9: 9 core/shapes ported (two identical captures each), 2 dropped; P13-S10: 5 texture rows ported; `G4` closed |
| W4 — remaining features | `G1`, `G3`, `G6`, `G7` | 6 (+12 drop rows) | **done** — P13-S11 (2026-12-25): `sprite_button` re-verified, `sprite_explosion` and `to_image` ported, `audio_spectrum_visualizer` rewritten, both clipboard rows dropped, 12 drop reasons recorded; `G6` closed |
| W5 — audio | `G5` (closed) | 11 | **done** — 11 render and are audible (9 in P13-S12/S13 + `audio_spectrum_visualizer` in P13-S11 + `audio_sound_positioning` 3D rewrite in the P13-S18 follow-up) |
| W6 — text | `G1` | 17 | **done** — 13 ported (12 in P13-S14 with two identical captures each + `text_font_loading` G3 rewrite in the P13-S18 follow-up, `862ba151…` ×2), 0 blocked, 4 drop (`text_font_sdf` G9; `text_font_spritefont`, `text_unicode_emojis`, `text_unicode_ranges` G3) |
| W7 — models | `G8` | 32 | **done** — 28 ported (27 in P13-S15 with two identical captures each + `models_loading_m3d` in the P13-S18 follow-up after the `m3d.h` unaligned-read fix, `6ce66e8a…` ×2), 0 blocked, 4 drop (`animation_blend_custom` G9, `loading_vox` G9+VOX fault, `point_rendering` rl point mode missing, `skybox_rendering` G9+cubemap/HDR) |
| W8 — shaders | `G9` | 36 | **done in P13-S16** — 19 rewritten with a CPU/fixed-function effect (two identical captures each), 17 dropped with reasons |
| W9 — others | per sample | 4 | 2 ported (`embedded_files_loading`, `rlgl_standalone`), 2 drop (`gl_scissor_shapes` stencil absent, `raylib_opengl_interop` desktop GL) |
| W10 — all-corpus close | — | — | exit table over 227; every sample ported or dropped |
| dropped | — | 12 | each carries a one-line reason in this page; 4 touch-only, 8 desktop-only |

5 ported + 13 + 8 + 57 + 11 + 16 + 5 + 12 = 127 core/shapes/textures; + 11 audio + 17 text + 32 models +
36 shaders + 4 others = **227**.

## Deriving sprints from this page

- **One gate per sprint.** A sprint that mixes `G1` and `G2` cannot attribute a failure. A sprint belongs to
  exactly one phase ([§13](../../memory-map.md#13-working-method-sprints-features-recipes)); for a samples sprint
  that phase is this one, and the gate names the dependency it consumes.
- **Take a feature slice, not a random subset.** For example W0's core/shapes, then the texture paths, then the
  input slice, then the shapes sweep. A slice that shares a path produces one diagnosis when it fails.
- **Every sprint opens with a §0 handover** naming the gate, the sample list, the asset root, the exact `pspsh`
  command and the build marker.
- **Tasks carry `T` IDs and evidence**, as in every sprint. A sample is `done` only with a build marker, the boot
  log, `DONE frames N`, and two identical captures. If it has interaction, that interaction was exercised on the
  device.
- **Do not edit `examples/` in place.** Copy into `psp-tests/samples/<category>/<name>/` and keep the upstream
  file untouched, so the corpus stays updatable.
- **A driver bug found by a sample is a task in the owning phase**, not a workaround in the copied sample.

## Porting recipe

1. Copy `examples/<category>/<name>/<name>.c` and only the resources that sample uses into
   `psp-tests/samples/<category>/<name>/`.
2. Set the window to 480×272; keep the layout arithmetic if it still reads well. If a sample hardcodes an image
   size (cellular automata), tie it to the new window rather than leaving the 800-wide constant.
3. Add the PSP module header, `PSP_MODULE_INFO`, `PSP_MAIN_THREAD_ATTR`, and the `PSP_LARGE_MEMORY=0` build flag.
4. Replace `while (!WindowShouldClose())` with a bounded loop (600 frames by default; longer or input-scripted for
   interactive samples). Log `FRAME` every 60 and end with `DONE` + `sceKernelSleepThread()`.
5. Use the shared `psp-tests/samples/Makefile.inc` (`TARGET = <name>` + `include ../../Makefile.inc`); it keeps
   the pspgu link line and appends `-lpspaudio -lpthread -latomic` after `build.mak`. Set `PSP_HEAP_SIZE_KB`
   explicitly when the sample holds full-screen images.
6. Stage assets with `usbhostfs_pc` rooted at `examples/<category>` and address them as `host0:/resources/...`,
   or copy them beside the sample.
7. Capture per [§6](../../memory-map.md#6-measurement-protocol): two identical captures, a visible build marker, and
   the frame log stopped before the capture.
8. Update the [sample ledger](ledger.md) row and the summary counts in the same commit. A sprint that changes a
   sample's state and leaves the ledger stale is not done.

## What we already know

- **A single remap unlocks most of Tier B.** The memory map's Phase 8 already asks whether to feed
  `CORE.Input.Keyboard` from the pad; the audit makes the payoff explicit: 57 samples.
- **The 512-pixel window split exists.** Sprint 020 raised the buffer to 1024 and implemented the per-draw window
  split. A 768-wide sheet (scarfy) now fits and samples correctly through two windows (P13-S2, no seam); >1024
  is rejected. A GIF is a frame-sized image with stacked data, not a stacked texture.
- **`LoadImageAnim` returns one frame.** The six GIF frames live in the image data; the texture is 128×128 and
  `UpdateTexture` advances it. The audit's 128×768 texture expectation was wrong. `[measured: P13-S2]`
- **Three texture samples are CPU-bound.** `screen_buffer` 16 fps, `cellular_automata` 43 fps and
  `particles_blending` 43 fps; the other nine hold 60 fps. These are sample costs, not renderer regressions.
  `[measured: PSP-1000, P13-S2]`
- **Direct-rlgl samples need the GL entry points, not the `rl*` wrappers.** The installed `libraylib.a` exports the
  high-level `rl*` API but not the GL11 vertex-level `rlBegin`/`rlVertex2f`/`rlColor4ub`. A sample that includes
  `rlgl.h` must build with `-DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11` and call `glBegin`/`glVertex2f`/`glColor4ub`
  (as P13-S1 does) or link the rlgl implementation itself. `[measured: build, 2026-11-21]`
- **`scrshot` returns before hostfs has written the BMP.** A 0-byte, 128 KiB partial or black frame is a capture
  race. Wait for the full 391,734-byte file and require two identical captures; P13-S1 hit this three times before
  adding the wait. `[measured: P13-S1, 2026-11-21]`
- **`InitWindow` installs the platform `CustomLog`, replacing a pre-init `SetTraceLogCallback`.** A custom logger
  must be installed after `InitWindow` on PSP; `core_custom_logging` does that and flushes each line.
  `[measured: P13-S1, 2026-11-21]`
- **A sample can be code-correct and still fail on assets.** The image samples are the clearest case: their code
  path already works, but `cat.png` pads to 1 MiB and cannot allocate. Quote the boot line with every texture
  result.
- **RTT works on the native build (P13-S9).** Targets pad to 256×256 in 8888 or up to 512×256 in 5650 (free 916,992 B; attach peak = 2×colour + depth); targets sample upright with positive source height and opaque RGB; `DrawCube`/`DrawPlane` batch 3D shapes lose per-object transforms in the native build — use `GenMesh*` + `DrawMesh`.
- **The classification is static.** No sample in this phase has been built or run. Wave 0 is also the validation
  of the tier definitions: if a Tier A sample fails, the failure belongs in the owning phase, not here.

## Risks and open questions

- **The denominator is 227, not 138.** Quote a fraction with the categories it covers: 33/227 is the whole corpus;
  a smaller denominator silently excludes the unaudited categories.
- **Shaders are closed by policy (P13-S16).** 19 rewritten with existing CPU/fixed-function mechanisms, 17
  dropped with reasons; no shader backend is promised. Device traps (16-bit `UpdateTexture` R/B swap, 4 MB
  heap, par_shapes FPU IUV, 2D quad winding) are recorded in the G9 policy and the sprint evidence.
- **Models closed in P13-S15 (2026-12-25), follow-up completed in P13-S18.** 28 ported (4 old ports
  from `29b4d3fb9` refreshed; `models_loading_m3d` after the `m3d.h` unaligned-read fix), 0 blocked,
  4 drop. CPU-skinned animation needs the sample-local `UpdateMeshBuffer` workaround; the VOX loader
  still hard-faults on MIPS unaligned chunk reads (its row is a G9 drop); OBJ uses the automatic heap
  (`PSP_HEAP_SIZE_KB` caps it — do not declare a small heap for big OBJ files). The `waving_cubes`
  grid is 8³ (512 cubes) instead of 15³ for the PSP frame budget.
- **`text` may hide input and asset work.** The 17 samples are mostly font atlases, but they must be audited
  before a sprint count is promised.
- Does `G1` remap the nub to a mouse, to gamepad axes, or both? Feeding both is ambiguous; the decision belongs in
  Phase 8 and must be recorded before W1 starts.
- Does redefining `IsKeyDown` on PSP (pad-as-keyboard) break the gamepad path or change documented semantics?
- Downscaling an asset changes the picture. Every downscale needs a before/after pixel count, as sprint 015 did
  for NPOT padding; do not hide it in the capture.
- The window split is new. `textures_srcrec_dstrec` and `textures_sprite_animation` are the first independent
  checks of a 768-wide sheet, and P13-S2 found no seam. If a seam or a wrong window appears later, the failure
  belongs to Phase 7, not to the sample.
- Direct-rlgl samples: the library does not export the GL11 vertex-level `rl*` wrappers; the P13-S1 port calls the
  `gl*` entry points they map to. Any future rlgl sample must do the same or the link fails.
- The corpus grows with raylib. New samples must be appended to the tables, never renumbered or silently dropped.
- `textures_image_generation` was ported in P13-S8 as a documented one-at-a-time rewrite (one 480×272 image
  alive, 5650 524,288 B, heap declared in source, all nine textures cycled deterministically); it is no longer
  the upstream sample's all-at-once shape.

## Sprints

- [P13-S1 — Harness and Tier A core/shapes](../../sprints/024-phase13-harness-and-tier-a.md) — **done**;
  gate `G0`; 9 samples; evidence `/home/psp/evidence/sprint024/`; next is P13-S2
- [P13-S2 — Tier A textures and texture paths](../../sprints/025-phase13-texture-paths.md) — **done**;
  gate `G0`; 12 samples; evidence `/home/psp/evidence/sprint025/`; Tier A complete; next is P13-S3
- [P13-S3 — Input remap and core input slice](../../sprints/026-phase13-input-remap-and-core-slice.md) —
  **done**; 10/10 with the sample-local pad/nub layer; evidence `/home/psp/evidence/p13-possible/` and
  `/home/psp/evidence/p13-core11/`
- [P13-S4 — Core cameras and UI](../../sprints/027-phase13-core-cameras-and-ui.md) —
  **done**; 10/10; evidence `/home/psp/evidence/p13-core11/`
- [P13-S5 — Shapes sweep A](../../sprints/028-phase13-shapes-sweep-a.md) —
  **done** 2026-12-18; 17/17 (`shapes_kaleidoscope` closed); evidence `/home/psp/evidence/p13-possible/`
  and `/home/psp/evidence/shapes-17/`
- [P13-S6 — Shapes sweep B and testbeds](../../sprints/029-phase13-shapes-sweep-b.md) —
  shapes 16/16 **done** 2026-12-18 (evidence `/home/psp/evidence/shapes-17/`); the 5 input testbeds
  were ported in the P13-S18 follow-up (`G1` pointer, sample-local remap)
- [P13-S7 — Texture budget](../../sprints/030-phase13-texture-budget.md) —
  **in progress**; gate `G2`; 7 samples + 45° `image_rotate` captured, two identical each; T1b `batch_check`
  gate blocked by a shared `libraylib.a` rebuild; T2 (`image_channel`) dropped to S8
- [P13-S8 — 031 — Oversize assets and G3 resolution](../../sprints/031-phase13-oversize-assets.md) —
  **done** 2026-12-25; gate `G3`; four texture rows ported (`image_channel`, `image_drawing`,
  `image_generation`, `sprite_stacking`) and `explosion.png` (256×256, 262,144 B) prepared for 034;
  evidence `/home/psp/evidence/p13s8/`; four `text_*` G3 rows remain with P13-S14
- [P13-S9 — 032 — Render targets: core and shapes](../../sprints/032-phase13-render-targets-core-shapes.md) —
  **done** 2026-12-25; 11 core/shapes rows: 9 ported (`core_render_texture` `5c003843…`, `core_2d_camera_split_screen`
  `89c60229…`, `core_3d_camera_split_screen` `59671a59…`, `core_smooth_pixelperfect` `85e8a863…`,
  `core_viewport_scaling` `681eaeab…`, `core_window_letterbox` `e7a1ca93…`, `shapes_bullet_hell` `9f5ea4a8…`,
  `shapes_double_pendulum` `56baf7db…`, `shapes_lines_drawing` `82409969…` — all ×2), 2 drop
  (`core_vr_simulator` G9 shader + over-size target, `shapes_top_down_lights` blend/alpha/RT count);
  evidence `/home/psp/evidence/p13s9/`; next is P13-S10 (033)
- [P13-S10 — 033 — Render targets: textures](../../sprints/033-phase13-render-targets-textures.md) —
  **done** 2026-12-25; 5/5 ported (`textures_fog_of_war` `60a2c5f2…`, `textures_framebuffer_rendering` `97737be3…`,
  `textures_magnifying_glass` `e3f83bfd…`, `textures_mouse_painting` `69fe51c4…`, `textures_portal_window`
  `9789e9d3…` — all ×2); `fog_of_war`/`magnifying_glass` CPU-image rewrites, `framebuffer_rendering` two
  180×204 5650+depth targets, `mouse_painting` 320×180 5650 canvas with save via sample-local `glReadPixels` +
  `ExportImage` (host0 PNG OK; `G7` API path unchanged), `portal_window` 240×320 5650 + oblique frustum; ledger
  134/49; evidence `/home/psp/evidence/p13s10/`; next is P13-S11 (034)
- [P13-S11 — 034 — Remaining features and drop list](../../sprints/034-phase13-remaining-features.md) —
  **done** 2026-12-25; 6 feature rows + 12 drops resolved: `textures_sprite_button` re-verified (`2427e1c8…` ×2,
  same as 2026-12-17), `textures_sprite_explosion` ported (`2bf3067f…` ×2, 8888 sheet + `boom.wav`),
  `textures_to_image` ported via sample-local readback (`0544df11…` ×2), `audio_spectrum_visualizer` G9 rewrite
  ported (`e3dd977b…` ×2, CPU bars + 6 s `country_6s.mp3` excerpt, heap 8192 KB, stream callbacks errors=0),
  `core_clipboard_text` and `textures_clipboard_image` dropped (no PSP clipboard; `G6` closed), 12 drop reasons
  recorded; ledger 137/10/45/35; evidence `/home/psp/evidence/p13s11/`; next is P13-S14 (156)
- [P13-S12 — Audio: Sound and Music batch](../../sprints/063-phase13-audio-sound-and-music.md) — **done**;
  gate `G5` (closed); 5 samples; evidence `/home/psp/evidence/sprint063/`; next is P13-S13
- [P13-S13 — Audio: AudioStream batch](../../sprints/064-phase13-audio-stream.md) —
  **done**; gate `G5` (closed); 4 samples; evidence `/home/psp/evidence/sprint064/`; the phase stays open for
  W6–W10
- [P13-S14 — 156 — Text corpus](../../sprints/156-phase13-text-corpus.md) — **done** 2026-12-25; gate `G1`;
  17 text rows resolved: 12 ported (`text_animations` `7fcdcc90…`, `text_codepoints_loading` `1db9a549…`,
  `text_font_filters` `58ff424d…` G3 atlas rewrite, `text_format_text` `2217412b…`, `text_inline_styling`
  `5e1ad25e…`, `text_input_box` `c6568bd8…`, `text_rectangle_bounds` `cd987c86…`, `text_sprite_fonts`
  `b206b5f5…`, `text_strings_management` `becb85ba…`, `text_words_alignment` `81339b88…`, `text_writing_anim`
  `690b4501…`, `text_3d_drawing` `b9568fe3…` G9 rewrite — all ×2), 1 blocked (`text_font_loading` G3, measured
  both atlases 512×512 = 1,048,576 B at 4444), 4 drop (`text_font_sdf` G9; `text_font_spritefont`,
  `text_unicode_emojis`, `text_unicode_ranges` G3); ledger 149/0/39/39; evidence `/home/psp/evidence/p13s14/`
- [P13-S17 — 159 — Others corpus assessment](../../sprints/159-phase13-others.md) — **done** 2026-12-25;
  4 samples: `embedded_files_loading` re-verified on the current default (`877460d7…` ×2),
  `rlgl_standalone` PSP rewrite ported (`5bcb283a…` ×2), `gl_scissor_shapes` drop (stencil absent
  from GE/driver), `raylib_opengl_interop` drop (desktop GL interop); evidence
  `/home/psp/evidence/p13s17/`; next is P13-S18
- [P13-S16 — 158 — Shader policy, rewrites and drops](../../sprints/158-phase13-shader-policy.md) — **done**
  2026-12-25; 36 samples; gate `G9` closed: policy in this page, 19 rewrites (`palette_switch` `da60727a…`,
  `rounded_rectangle` `376fb17c…`, `shapes_textures` `0cfeb59e…`, `texture_outline` `bb2f3123…`,
  `multi_sample2d` `512d1100…`, `eratosthenes_sieve` `69779c56…`, `texture_tiling` `c4af58ea…`,
  `color_correction` `d248d6b4…`, `texture_rendering` `0b7cfea3…`, `mandelbrot_set` `107b50d3…`,
  `julia_set` `9f8f23ae…`, `game_of_life` `73bb4c27…`, `ascii_rendering` `6df943d1…`,
  `simple_mask` `3468c53d…`, `texture_waves` `c3c0c3dd…`, `spotlight_rendering` `fa7ba26b…`,
  `basic_lighting` `1c4442dc…`, `fog_rendering` `e40deec4…`, `mesh_instancing` `cee4a886…` — all ×2),
  17 drops; `audio_spectrum_visualizer` possible → 034; evidence `/home/psp/evidence/p13s16/`;
  next is P13-S9 (032)

Final waves (all closed):

- [P13-S15 — 157 — Models corpus](../../sprints/157-phase13-models-corpus.md) — **closed 2026-12-25**;
  gate `G8`; 32 models rows resolved: 27 ported (4 old ports refreshed, 10 rewrites; two identical
  captures each), 1 blocked (`loading_m3d` G8 M3D loader unaligned fault), 4 drop
  (`animation_blend_custom` G9; `loading_vox` G9 + VOX loader fault; `point_rendering` rl point mode
  missing; `skybox_rendering` G9 + cubemap/HDR); ledger 176/0/8/43; evidence
  `/home/psp/evidence/p13s15/final-summary.md`
- [P13-S18 — 160 — All-corpus exit audit and close](../../sprints/160-phase13-all-corpus-close.md) —
  **closed 2026-12-25**; 227-row audit at close: 176 ported / 0 possible / 8 blocked / 43 drop; 176/176
  ported rows have a sample dir, two identical captures and a `DONE`/`PASS` log; T1 re-homed
  `shapes_collision_area` (`42c4f13f…`) and `shapes_logo_raylib_anim` (`cf4eb72a…`) and re-captured
  `core_input_gamepad` (`8851bcc4…`); the 8 blocked notes carry owner/trigger (`audio_sound_positioning`
  reclassified from stale `G8 3D (Phase 10)` to accepted deferral; all resolved by the follow-up below);
  gates exact (`basic_shapes`
  `16e3726d…`, `batch_check` `b69830b8…`, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`)
  plus one representative per category and Lane A 32 MB `basic_shapes` `16e3726d…`; docs reconciled
  (`phases/index.md`, `plans/execution-plan.md`, `memory-map.md`); evidence
  `/home/psp/evidence/p13s18/` (`t0-audit.md`, `t1-verify.tsv`, `t3-gates.md`)
- **Post-close residual follow-up (P13-S18, 2026-12-25)** — the 8 blocked rows resolved: 5 core input
  testbeds (`edaec72e…`, `63c6f841…`, `2163b987…`, `d201deef…`, `f20df1c1…` ×2), `text_font_loading`
  (`862ba151…` ×2), `models_loading_m3d` (`6ce66e8a…` ×2, `m3d.h` unaligned-read fix; libraries rebuilt
  Lane B `e09fa584…` / Lane A `1d3e63ca…`, gates exact `16e3726d…`/`b69830b8…`/blend PASS/`scene_3d`,
  Lane A 32 MB `16e3726d…`), `audio_sound_positioning` (`51e1c5a7…` ×2); ledger **184/0/0/43**; evidence
  `/home/psp/evidence/p13s18/followup-summary.md`
- [P13-S19 — Corpus ledger](../../sprints/075-phase13-corpus-ledger.md) — **closed with Phase 13
  (2026-12-25)**; owns the [sample ledger](ledger.md) and its 227 rows/summary, which stay current for
  the released corpus.

## Related

- [Memory map §5 — roadmap](../../memory-map.md#5-roadmap)
- [Phase 5 — Native GU backend](../05-native-gu-backend/index.md) and [Phase 6 — Textures and VRAM](../06-textures-vram/index.md)
- [Phase 7 — 2D specialisation](../07-2d-specialisation/index.md) for the 512-pixel window split
- [Phase 8 — Input](../08-input/index.md) for the nub/pad mapping
- [Phase 9 — Audio](../09-audio/index.md) and [Phase 10 — 3D and advanced](../10-3d-advanced/index.md) for the remaining gates
- [Sprint template](../../templates/sprint.md) — fill a copy for each wave slice; leave the template intact
