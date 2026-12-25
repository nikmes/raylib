# Sample ledger

One row per sample in the upstream `examples/` tree, grouped by category. This is the single place where a
sample's state and portability are recorded; every porting sprint updates its rows.

- **Status** — `ported` means a device-validated port with two identical captures. `pending` is everything else.
- **Portability** — what the remaining work needs:
  - `possible` — no missing backend capability; input may need the pad remap or the pending `G1` nub->mouse
    mapping, assets fit.
  - `blocked` — a named gate or backend feature is missing.
  - `drop` — no PSP equivalent (touch-only, desktop-only).
  - `—` — already ported.

**Totals: 227 samples — 181 ported, 0 possible, 0 blocked, 46 drop.** (2026-12-25 scope trim: the three direct-GL-only rows `shapes_rectangle_advanced`, `textures_polygon_drawing`, `textures_textured_curve` were removed from the native PSPGU corpus and reclassified `drop`.)

| Category | Samples | Ported | Possible | Blocked | Drop |
|---|---:|---:|---:|---:|---:|
| `core` | 49 | 35 | 0 | 0 | 14 |
| `shapes` | 45 | 43 | 0 | 0 | 2 |
| `textures` | 33 | 30 | 0 | 0 | 3 |
| `text` | 17 | 13 | 0 | 0 | 4 |
| `models` | 32 | 28 | 0 | 0 | 4 |
| `shaders` | 36 | 19 | 0 | 0 | 17 |
| `audio` | 11 | 11 | 0 | 0 | 0 |
| `others` | 4 | 2 | 0 | 0 | 2 |
| **total** | **227** | **181** | **0** | **0** | **46** |

A `possible` row that says `G1` needs the Phase 8 input remap before it is interactive; the renderer and assets
are already sufficient. A blocked row names the gate that has to close first (`G3` assets, `G4` render targets,
`G6` clipboard, `G7` readback, `G8` 3D/models, `G9` shaders), or the missing backend feature.

## core (49)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `core_2d_camera` | ported | — | S4 |
| `core_2d_camera_mouse_zoom` | ported | — | S4 |
| `core_2d_camera_platformer` | ported | — | S4 |
| `core_2d_camera_split_screen` | ported | — | 2026-12-25 P13-S9 (two 200×220 5650 targets, 0.5-zoom cameras, positive src; capture `89c60229…` ×2) |
| `core_3d_camera_first_person` | ported | — | S4 |
| `core_3d_camera_fps` | ported | — | S4 |
| `core_3d_camera_free` | ported | — | S4 |
| `core_3d_camera_mode` | ported | — | S1 |
| `core_3d_camera_split_screen` | ported | — | 2026-12-25 P13-S9 (two 180×204 5650 targets + depth, DrawMesh scene, positive src; capture `59671a59…` ×2) |
| `core_3d_picking` | ported | — | S4 |
| `core_automation_events` | pending | drop | desktop-only: automation-event replay (`LoadAutomationEventList`/`SetAutomationEventList`); no PSP automation harness |
| `core_basic_screen_manager` | ported | — | S3 |
| `core_basic_window` | ported | — | S1 |
| `core_clipboard_text` | pending | drop | PSP has no system clipboard (`SetClipboardText`/`GetClipboardText` are warning stubs returning NULL; `GetClipboardImage` returns an empty image) |
| `core_compute_hash` | ported | — | S3 |
| `core_custom_frame_control` | ported | — | S3 |
| `core_custom_logging` | ported | — | S1 |
| `core_delta_time` | ported | — | S3 |
| `core_directory_files` | ported | — | S4 |
| `core_drop_files` | pending | drop | desktop-only: OS drag & drop (`IsFileDropped`/`GetDroppedFiles`; source NOTE desktop/Html5 only) |
| `core_highdpi_demo` | pending | drop | desktop-only: monitor DPI (`GetMonitorCount`/`GetWindowScaleDPI`); PSP has one fixed 480×272 display |
| `core_highdpi_testbed` | pending | drop | desktop-only: monitor DPI testbed (`GetMonitorHeight`/`GetWindowScaleDPI`) |
| `core_input_actions` | ported | — | S3 |
| `core_input_gamepad` | ported | — | P8-S1; 2026-12-25 P13-S18 re-verified (FRAMES=600, two identical captures `8851bcc4…` ×2, DONE frames 600) |
| `core_input_gestures` | pending | drop | touch-only: touchscreen gestures (`SetGesturesEnabled`/`GetGestureDetected`/`GetTouchPosition`); PSP has no touchscreen |
| `core_input_gestures_testbed` | pending | drop | touch-only: touch gesture testbed (`GetTouchPointCount`/`GetTouchPosition`/`GetGesture*`) |
| `core_input_keys` | ported | — | 2026-12-25 P13-S18 follow-up (sample-local psp_input remap, 480×272, 600 frames; `IsKeyDown` held windows move the ball to 270,106; capture `edaec72e…` ×2) |
| `core_input_mouse` | ported | — | 2026-12-25 P13-S18 follow-up (nub virtual pointer centre; scheduled left click changes ball colour to MAROON; H schedule toggles the local cursor label; capture `63c6f841…` ×2) |
| `core_input_mouse_wheel` | ported | — | 2026-12-25 P13-S18 follow-up (shared `psp_input.h` wheel step at frame 90; box y=92; capture `2163b987…` ×2) |
| `core_input_multitouch` | pending | drop | touch-only: multi-touch points (`GetTouchPointCount`/`GetTouchPosition`); no touchscreen |
| `core_input_virtual_controls` | pending | drop | touch-only: on-screen touch controls (`GetTouchPointCount`/`GetTouchPosition`) |
| `core_keyboard_testbed` | ported | — | 2026-12-25 P13-S18 follow-up (800×450 virtual layout via 0.6 camera; pad-mapped keys highlighted by schedule; hover via virtual nub pointer; `GetKeyPressed`/`GetCharPressed` are 0 on PSP; capture `d201deef…` ×2) |
| `core_monitor_detector` | pending | drop | desktop-only: multi-monitor enumeration (`GetMonitorPosition`/`GetMonitorPhysical*`/`GetMonitorRefreshRate`) |
| `core_random_sequence` | ported | — | S3 |
| `core_random_values` | ported | — | S1 |
| `core_render_texture` | ported | — | 2026-12-25 P13-S9 (RT 180×180 8888, 0.6-scaled draw, positive source height; capture `5c003843…` ×2) |
| `core_scissor_test` | ported | — | S3 |
| `core_screen_recording` | ported | — | S4 |
| `core_smooth_pixelperfect` | ported | — | 2026-12-25 P13-S9 (160×90 8888 target, virtualRatio 3, frame/60, toggles; capture `85e8a863…` ×2) |
| `core_storage_values` | ported | — | S3 |
| `core_text_file_loading` | ported | — | S3 |
| `core_undo_redo` | ported | — | 2026-12-25 P13-S18 follow-up (800×450 virtual; arrow/SPACE schedule + scheduled CTRL+Z/CTRL+Y, seeded RNG; capture `f20df1c1…` ×2) |
| `core_viewport_scaling` | ported | — | 2026-12-25 P13-S9 (5650 targets 64²/256×240/320×180/160×120, 4K entry replaced, scripted buttons; capture `681eaeab…` ×2) |
| `core_vr_simulator` | pending | drop | G9: fragment lens-distortion shader; 2160×1200 target pads 4096×2048 > GE 1024 limit; no RTT readback for a CPU pass |
| `core_window_flags` | pending | drop | desktop-only: window flags (`SetWindowState`: resizable/undecorated/hidden/topmost/always-run/vsync) |
| `core_window_letterbox` | ported | — | 2026-12-25 P13-S9 (game 320×240 5650, bilinear letterbox, seeded colours; capture `e7a1ca93…` ×2) |
| `core_window_should_close` | pending | drop | desktop-only: window close-button event; PSP has no window-close event |
| `core_window_web` | pending | drop | desktop/web-only: `PLATFORM_WEB`/Emscripten canvas sample (`emscripten_set_main_loop`) |
| `core_world_screen` | ported | — | S4 |

## shapes (45)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `shapes_ball_physics` | ported | — | S5 |
| `shapes_basic_shapes` | ported | — | bring-up |
| `shapes_bouncing_ball` | ported | — | S5 |
| `shapes_bullet_hell` | ported | — | 2026-12-25 P13-S9 (CPU 24×24 RGBA bullet sprite, MAX_BULLETS 20000 BSS, scripted input; capture `9f5ea4a8…` ×2) |
| `shapes_circle_sector_drawing` | ported | — | S1 |
| `shapes_clock_of_clocks` | ported | — | S5 |
| `shapes_collision_area` | ported | — | bring-up; 2026-12-25 P13-S18 re-homed port (480×272, 600 frames, pad/nub schedule; capture `42c4f13f…` ×2, DONE frames 600) |
| `shapes_colors_palette` | ported | — | S5 |
| `shapes_dashed_line` | ported | — | S5 |
| `shapes_digital_clock` | ported | — | S5 |
| `shapes_double_pendulum` | ported | — | 2026-12-25 P13-S9 (240×136 8888 trail target 2×, fixed 1/60, alpha fade; capture `56baf7db…` ×2) |
| `shapes_drag_puzzle` | ported | — | S5 |
| `shapes_easings_ball` | ported | — | S5 |
| `shapes_easings_box` | ported | — | S5 |
| `shapes_easings_rectangles` | ported | — | S5 |
| `shapes_easings_testbed` | ported | — | S5 |
| `shapes_ellipse_collision` | ported | — | S5 |
| `shapes_following_eyes` | ported | — | S5 |
| `shapes_hilbert_curve` | ported | — | S5 |
| `shapes_kaleidoscope` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_lines_bezier` | ported | — | S5 |
| `shapes_lines_drawing` | ported | — | 2026-12-25 P13-S9 (240×136 8888 canvas 2×, nub mouse + stroke script; capture `82409969…` ×2) |
| `shapes_logo_raylib` | ported | — | S1 |
| `shapes_logo_raylib_anim` | ported | — | bring-up; 2026-12-25 P13-S18 re-homed port (480×272, 600 frames, R schedule; capture `cf4eb72a…` ×2, DONE frames 600) |
| `shapes_math_angle_rotation` | ported | — | S1 |
| `shapes_math_sine_cosine` | ported | — | S5 |
| `shapes_mouse_trail` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_outlines_testbed` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_outlines_thickness` | ported | — | S1 |
| `shapes_penrose_tile` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_pie_chart` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_polygon_lines` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_rectangle_advanced` | pending | drop | 2026-12-25 removed from native corpus: direct-GL-only sample (P16 scope trim) |
| `shapes_rectangle_scaling` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_recursive_tree` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_ring_drawing` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_rlgl_color_wheel` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_rlgl_triangle` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_rounded_rectangle_drawing` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_simple_particles` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_splines_drawing` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_starfield_effect` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_top_down_lights` | pending | drop | needs MIN/MAX blend equations (unsupported), alpha render targets (unsupported), up to 16 full-screen mask RTs |
| `shapes_triangle_strip` | ported | — | 2026-12-18 (pad/nub; two captures) |
| `shapes_vector_angle` | ported | — | 2026-12-18 (pad/nub; two captures) |

## textures (33)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `textures_background_scrolling` | ported | — | S7 |
| `textures_blend_modes` | ported | — | S7 |
| `textures_bunnymark` | ported | — | bring-up |
| `textures_cellular_automata` | ported | — | S2 |
| `textures_clipboard_image` | pending | drop | PSP has no system clipboard (`GetClipboardImage` returns an empty image) |
| `textures_fog_of_war` | ported | — | 2026-12-25 P13-S10 (CPU 25×15 fog image + UpdateTexture 8888, bilinear/clamp, two-pass tile draw at 60 fps; capture `60a2c5f2…` ×2) |
| `textures_framebuffer_rendering` | ported | — | 2026-12-25 P13-S10 (two 180×204 5650+depth targets 540,672 B, GenMeshCube+DrawMesh, manual 1/60 orbit; capture `97737be3…` ×2) |
| `textures_gif_player` | ported | — | S2 |
| `textures_image_channel` | ported | — | 2026-12-25 P13-S8 (fudesumi 0.5× 192×256 staged, channels GRAY_ALPHA→RGBA, 4444/5650, 786,432 B; captures `3036cadf…` ×2) |
| `textures_image_drawing` | ported | — | 2026-12-25 P13-S8 (font atlas 4444 then unloaded, parrots 5650, peak 524,288 B; capture `62a5c1ec…` ×2) |
| `textures_image_generation` | ported | — | 2026-12-25 P13-S8 (one-at-a-time rewrite, 5650 524,288 B, heap declared in source; all 9 textures cycled; capture `6a56cd6a…` ×2) |
| `textures_image_kernel` | ported | — | S7 |
| `textures_image_loading` | ported | — | S2 |
| `textures_image_processing` | ported | — | S7 |
| `textures_image_rotate` | ported | — | S2 |
| `textures_image_text` | ported | — | S7 |
| `textures_logo_raylib` | ported | — | S2 |
| `textures_magnifying_glass` | ported | — | 2026-12-25 P13-S10 (CPU 256×256 magnified image 8888 + UpdateTexture every 2nd frame; parrots 5650 524,288 B, bunny 4444 2,048 B; capture `e3f83bfd…` ×2) |
| `textures_mouse_painting` | ported | — | 2026-12-25 P13-S10 (320×180 5650 canvas, paint/clear/colour/erase schedule; save via glReadPixels + ExportImage, host0 PNG OK; capture `69fe51c4…` ×2) |
| `textures_npatch_drawing` | ported | — | S2 |
| `textures_particles_blending` | ported | — | S2 |
| `textures_polygon_drawing` | pending | drop | 2026-12-25 removed from native corpus: direct-GL-only sample (P16 scope trim) |
| `textures_portal_window` | ported | — | 2026-12-25 P13-S10 (240×320 5650 target 524,288 B, oblique frustum via rlFrustum, DrawMesh + analytic sphere, v-swapped portal quad; capture `9789e9d3…` ×2) |
| `textures_raw_data` | ported | — | S7 |
| `textures_screen_buffer` | ported | — | S2 |
| `textures_sprite_animation` | ported | — | S2 |
| `textures_sprite_button` | ported | — | 2026-12-17 (nub pointer; hover/press/action exercised); re-verified 2026-12-25 P13-S11 (capture `2427e1c8…` ×2, audio stats 0/0) |
| `textures_sprite_explosion` | ported | — | 2026-12-25 P13-S11 (staged 256×256 explosion sheet at 8888 262,144 B, `boom.wav`; nub pointer + clicks at frames 60/560, mid-explosion frame 3,2 at capture; capture `2bf3067f…` ×2) |
| `textures_sprite_stacking` | ported | — | 2026-12-25 P13-S8 (booth 0.5× repacked 3×512×256 atlases, 4444 786,432 B; capture `37771a0a…` ×2) |
| `textures_srcrec_dstrec` | ported | — | S2 |
| `textures_textured_curve` | pending | drop | 2026-12-25 removed from native corpus: direct-GL-only sample (P16 scope trim) |
| `textures_tiled_drawing` | ported | — | S2 |
| `textures_to_image` | ported | — | 2026-12-25 P13-S11 (sample-local readback: 256×256 8888 target + `glReadPixels`, 5650 textures 131,072 B; `G7` API still blank; capture `0544df11…` ×2) |

## text (17)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `text_3d_drawing` | ported | — | 2026-12-25 P13-S14 (G9 rewrite: baked world-space glyph quads + alpha blend/depth off, GenMeshCube+DrawMesh, manual 1/60 orbit, scheduled typing/keys; capture `b9568fe3…` ×2) |
| `text_animations` | ported | — | 2026-12-25 P13-S14 (default font, key schedule S/W/A/D/Z/X/Q/E, seeded shake; capture `7fcdcc90…` ×2) |
| `text_codepoints_loading` | ported | — | 2026-12-25 P13-S14 (DotGothic16 2 MB TTF, 49 unique codepoints → 48 glyphs, atlas 512×256 8888 524,288 B, heap 4096 KB; capture `1db9a549…` ×2) |
| `text_font_filters` | ported | — | 2026-12-25 P13-S14 (G3 rewrite: KAISG @32 atlas 512×256 8888 524,288 B drawn 3× at 96; POINT/BILINEAR + TRILINEAR≡BILINEAR; capture `58ff424d…` ×2) |
| `text_font_loading` | ported | — | 2026-12-25 P13-S18 follow-up (G3 rewrite: BMFont PNG repacked grayscale→white+alpha RGBA so it uploads at 4444 524,288 B; TTF atlas at 16 px = 512×256 8888 524,288 B drawn at 32 px; sequential single-font load; capture `862ba151…` ×2) |
| `text_font_sdf` | pending | drop | G9: SDF glyph rendering requires the `sdf.fs` fragment shader; a bitmap fallback removes the SDF effect |
| `text_font_spritefont` | pending | drop | G3: three sprite atlases pad to 512×512 (4444 524,288 each = 1,572,864 B; 8888 3,145,728 B) > 916,992 B; all three drawn at once |
| `text_format_text` | ported | — | 2026-12-25 P13-S14 (default font, fixed 1/60 timer; capture `2217412b…` ×2) |
| `text_inline_styling` | ported | — | 2026-12-25 P13-S14 (default font, seeded inline color, no input; capture `5e1ad25e…` ×2) |
| `text_input_box` | ported | — | 2026-12-25 P13-S14 (default font; nub pointer over box, scheduled "raylib PS" char queue + BACKSPACE at 220; capture `c6568bd8…` ×2) |
| `text_rectangle_bounds` | ported | — | 2026-12-25 P13-S14 (default font; pointer hover/resizer drag 100–220 + SPACE wrap toggle; capture `cd987c86…` ×2) |
| `text_sprite_fonts` | ported | — | 2026-12-25 P13-S14 (8×128×128 sprite PNGs at 8888 = 524,288 B, free 392,704; capture `b206b5f5…` ×2) |
| `text_strings_management` | ported | — | 2026-12-25 P13-S14 (default font; grab/drag/release, right-slice, shake, keys 1–6 transforms, seeded; capture `becb85ba…` ×2) |
| `text_unicode_emojis` | pending | drop | G3: dejavu 512² + noto_cjk 512² + symbola 1024² atlases (4444 3,145,728 B; symbola alone 2,097,152 B > 916,992 and >512 sampling) |
| `text_unicode_ranges` | pending | drop | G3: 7.1 MB NotoSansTC; `AddCodepointRange` reloads 95+N glyphs (range 1 +400, range 4 ~40k CJK) → atlas >512×512 guard rejects; no faithful downscale |
| `text_words_alignment` | ported | — | 2026-12-25 P13-S14 (default font; arrow schedule, frame/60 word cycle; capture `81339b88…` ×2) |
| `text_writing_anim` | ported | — | 2026-12-25 P13-S14 (default font; SPACE hold windows, ENTER restart at 300; capture `690b4501…` ×2) |

## models (32)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `models_animation_blend_custom` | pending | drop | G9: unconditional skinning shader + custom bone-matrix blend (the sample is the shader effect); `rlUpdateVertexBuffer` is a no-op on native |
| `models_animation_blending` | ported | — | 2026-12-25 P13-S15 (robot.glb; `SUPPORT_GPU_SKINNING` undefined in sample builds → CPU path; sample-local `UpdateMeshBuffer` workaround; raygui; fixed 1/60 orbit; SPACE/P schedule; capture `233f1a06…` ×2) |
| `models_animation_gpu_skinning` | ported | — | 2026-12-25 P13-S15 (greenman.glb body repacked 512→256, 262,144 B; shader block compiled out → CPU path; `UpdateMeshBuffer` workaround; LEFT/RIGHT; capture `a40f8f1f…` ×2) |
| `models_animation_timing` | ported | — | 2026-12-25 P13-S15 (robot.glb; raygui; P pause schedule; fixed 1/60 orbit; capture `2192e43a…` ×2) |
| `models_basic_voxel` | ported | — | 2026-12-25 P13-S15 (rewrite `DrawCubeWires` → lines; GenMeshCube; FIRST_PERSON pad schedule; click removes a voxel; capture `eefe0d09…` ×2) |
| `models_billboard_rendering` | ported | — | 2026-12-25 P13-S15 (billboard.png 128×256 at 8888 131,072 B; DrawBillboard/Pro; fixed 1/60 orbit; capture `e4871ae4…` ×2) |
| `models_bone_socket` | ported | — | 2026-12-25 P13-S15 (4 GLBs repacked: body 256², gear 128² = 327,680 B at 8888; `UpdateMeshBuffer` workaround; scripted T/G/F/H/1/2/3; capture `37330acf…` ×2) |
| `models_box_collisions` | ported | — | 2026-12-25 P13-S15 (rewrite cube/sphere/wire helpers; arrow-key schedule; capture `2cb6cf90…` ×2) |
| `models_cubicmap_rendering` | ported | — | 2026-12-25 P13-S15 (refreshed old port: host0 paths, fixed 1/60 orbit, no DrawFPS; cubicmap + 256² atlas; capture `3901fc49…` ×2) |
| `models_decals` | ported | — | 2026-12-25 P13-S15 (character_diffuse 1024→256²; raylib_logo 64²; sample-local GenMeshDecal; fixed camera; click places a decal; capture `cbb097fc…` ×2) |
| `models_directional_billboard` | ported | — | 2026-12-25 P13-S15 (skillbot.png 96×192 pads 128×256 at 8888 131,072 B; GetFrameTime → 1/60; fixed orbit; capture `4d28a659…` ×2) |
| `models_first_person_maze` | ported | — | 2026-12-25 P13-S15 (refreshed old port: host0 paths, pad-driven FIRST_PERSON schedule, no DrawFPS; capture `af873106…` ×2) |
| `models_geometric_shapes` | ported | — | 2026-12-25 P13-S15 (rewrite cubes/spheres → local meshes + wire lines; cylinders → DrawCylinderEx/WiresEx; capsule absolute; capture `357f3e18…` ×2) |
| `models_heightmap_rendering` | ported | — | 2026-12-25 P13-S15 (heightmap.png 128² 65,536 B; GenMeshHeightmap; fixed 1/60 orbit; capture `89a08017…` ×2) |
| `models_loading` | ported | — | 2026-12-25 P13-S15 (castle.obj 12,919 lines parses with the automatic heap; no `PSP_HEAP_SIZE_KB` override — a declared 8/16 MB heap OOMs; castle_diffuse 1024→256²; wire bounds helper; click selects; capture `9ac51d5b…` ×2) |
| `models_loading_gltf` | ported | — | 2026-12-25 P13-S15 (robot.glb has no TEXCOORD_0 so it does not bake and animates through the generic path; LEFT/RIGHT; capture `960a32bb…` ×2) |
| `models_loading_iqm` | ported | — | 2026-12-25 P13-S15 (guy.iqm + guyanim.iqm 61 keys; `UpdateMeshBuffer` workaround; guytex 1024→256²; LEFT/RIGHT/UP/DOWN; capture `84a95792…` ×2) |
| `models_loading_m3d` | ported | — | 2026-12-25 P13-S18 follow-up (`m3d.h` unaligned-safe memcpy reads; `cesium_man`/`seagull`/`suzanne` load; CPU-skinning workaround, cube/world helpers; capture `6ce66e8a…` ×2) |
| `models_loading_vox` | pending | drop | G9: voxel_lighting shader is the visual; VOX loader also hard-faults on MIPS unaligned chunk advance (nTRN/LAYR sizes not 4-multiple); fez.vox 1.1 MB |
| `models_mesh_generation` | ported | — | 2026-12-25 P13-S15 (rewrite GenMeshPlane/Sphere/HemiSphere/Cylinder/Torus/Knot with local analytic meshes; GenMeshCube/Poly/custom kept; fixed 1/60 orbit; mouse/arrow cycle; capture `05963351…` ×2) |
| `models_mesh_picking` | ported | — | 2026-12-25 P13-S15 (refreshed old port: world-space sphere/cube helpers, no DrawFPS; turret 256² staged; capture `fd413bdb…` ×2) |
| `models_mesh_uv_painting` | ported | — | 2026-12-25 P13-S15 (local sphere/cylinder/torus; 512² canvas at 5650 524,288 B; UpdateTexture RGBA8→5650; raygui panel relaid out for 480×272; click paints; capture `be577d72…` ×2) |
| `models_orthographic_projection` | ported | — | 2026-12-25 P13-S15 (rewrite shapes; SPACE toggles projection; capture `56919ca4…` ×2) |
| `models_point_rendering` | pending | drop | G9/G8: `rlEnablePointMode`/`rlDisablePointMode` are not exported by libraylib.a (link failure); the GE has no point primitive |
| `models_procedural_decals` | ported | — | 2026-12-25 P13-S15 (local torus; 512² generated checker at 5650 524,288 B; raygui; camera x=0.01 avoids the 1/0 FPU trap in `GetRayCollisionBox`; click places a decal; capture `a5e57e80…` ×2) |
| `models_rlgl_solar_system` | ported | — | 2026-12-25 P13-S15 (rewrite rl matrix stack → CPU matrices + local sphere DrawMesh; orbit circle DrawLine3D; `rlCheckRenderBatchLimit` dropped; capture `e4433dd7…` ×2) |
| `models_rotating_cube` | ported | — | 2026-12-25 P13-S15 (GenMeshCube + cubicmap_atlas crop; static camera; capture `54ac9a2d…` ×2) |
| `models_skybox_rendering` | pending | drop | G9: skybox/cubemap shaders; `rlLoadTextureCubemap` unimplemented; HDR 2048×1536 over GE limits; `rlDisableDepthMask` missing |
| `models_tesseract_view` | ported | — | 2026-12-25 P13-S15 (local sphere mesh; GetTime → frame/60; capture `67f6576e…` ×2) |
| `models_textured_cube` | ported | — | 2026-12-25 P13-S15 (custom world-space rl immediate quads work on the native batch; cubicmap_atlas 256²; capture `04f7b324…` ×2) |
| `models_waving_cubes` | ported | — | 2026-12-25 P13-S15 (GenMeshCube + DrawMesh per cube; grid 8³ = 512 cubes instead of 15³ (3375 = 5 fps) at 20 fps; GetTime → frame/60; capture `f1e8fabc…` ×2) |
| `models_yaw_pitch_roll` | ported | — | 2026-12-25 P13-S15 (refreshed old port; plane.obj 10,858 lines parses on the automatic heap; plane 1024→256²; capture `bef738fd…` ×2) |

## shaders (36)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `shaders_ascii_rendering` | ported | — | 2026-12-25 P13-S16 (CPU 7-px cells, packed 5650 524,288 B, 30 fps; capture `6df943d1…` ×2) |
| `shaders_basic_lighting` | ported | — | 2026-12-25 P13-S16 (fixed-function 4 point lights + ambient on GenMeshPlane/Cube, toggled off/on; capture `1c4442dc…` ×2) |
| `shaders_basic_pbr` | pending | drop | requires PBR/IBL shaders + glTF models; 1024² textures over budget |
| `shaders_cel_shading` | pending | drop | requires toon fragment shader + glTF model |
| `shaders_color_correction` | ported | — | 2026-12-25 P13-S16 (CPU contrast/brightness/saturation on 320×240 packed 5650 262,144 B, one picture at a time; capture `d248d6b4…` ×2) |
| `shaders_custom_uniform` | pending | drop | requires fragment UV-swirl shader on a model |
| `shaders_deferred_rendering` | pending | drop | MRT G-buffer/deferred shaders; rlActiveDrawBuffers/rlBlitFramebuffer missing |
| `shaders_depth_rendering` | pending | drop | requires depth-texture sampling + shader |
| `shaders_depth_writing` | pending | drop | requires fragment-depth write (gl_FragDepthEXT) |
| `shaders_eratosthenes_sieve` | ported | — | 2026-12-25 P13-S16 (CPU 1000×1000 factor grid once, 5650 524,288 B; capture `69779c56…` ×2) |
| `shaders_fog_rendering` | ported | — | 2026-12-25 P13-S16 (fixed-function lighting + linear GE fog, texel_checker 256² 4444 131,072 B, local torus/sphere; capture `e40deec4…` ×2) |
| `shaders_game_of_life` | ported | — | 2026-12-25 P13-S16 (CPU 320×180 world, step/4 frames, 4 presets, packed 5650 262,144 B; capture `73bb4c27…` ×2) |
| `shaders_hot_reloading` | pending | drop | requires GLSL shader pipeline/hot reload |
| `shaders_hybrid_rendering` | pending | drop | requires frag-depth + raymarch shaders + FBO |
| `shaders_julia_set` | ported | — | 2026-12-25 P13-S16 (CPU 240×136 8888 262,144 B scaled 2×, 141–333 ms on parameter change; capture `9f8f23ae…` ×2) |
| `shaders_lightmap_rendering` | pending | drop | two-UV/two-texture shader; no COMBINE or texcoord2 path |
| `shaders_lights_bloom` | pending | drop | multi-light shader + bloom post-process passes |
| `shaders_mandelbrot_set` | ported | — | 2026-12-25 P13-S16 (CPU 240×136 8888 262,144 B scaled 2×, 94–860 ms compute on input, iter 43 default; capture `107b50d3…` ×2) |
| `shaders_mesh_instancing` | ported | — | 2026-12-25 P13-S16 (fixed-function directional light + DrawMeshInstanced, 1500 cubes ×3 scale, 54 fps; capture `cee4a886…` ×2) |
| `shaders_model_shader` | pending | drop | fragment grayscale on OBJ; raw model loader is P13-S15, no shader pipeline |
| `shaders_multi_sample2d` | ported | — | 2026-12-25 P13-S16 (CPU packed 5650 524,288 B, divider 0.5→0.75 sweep; capture `512d1100…` ×2) |
| `shaders_normalmap_rendering` | pending | drop | requires tangent-space normal-map shader + glTF |
| `shaders_palette_switch` | ported | — | 2026-12-25 P13-S16 (8 DrawRectangle bars, 3 palettes cycled; capture `da60727a…` ×2) |
| `shaders_postprocessing` | pending | drop | requires 13-filter post-process shader pipeline |
| `shaders_raymarching_rendering` | pending | drop | requires full-screen fragment raymarcher |
| `shaders_rlgl_compute` | pending | drop | compute shaders (GL 4.3); rlComputeShaderDispatch etc. missing |
| `shaders_rounded_rectangle` | ported | — | 2026-12-25 P13-S16 (DrawRectangleRounded/LinesEx, offset 0.95 shadow; capture `376fb17c…` ×2) |
| `shaders_shadowmap_rendering` | pending | drop | requires shadow-map FBO + depth-compare shader + glTF |
| `shaders_shapes_textures` | ported | — | 2026-12-25 P13-S16 (CPU NTSC grayscale fudesumi 4444 524,288 B + GrayColor shapes/text; capture `0cfeb59e…` ×2) |
| `shaders_simple_mask` | ported | — | 2026-12-25 P13-S16 (CPU 128×128 packed 4444 32,768 B/frame, plasma_256 + mask, local meshes, alpha blend, 55–60 fps; capture `3468c53d…` ×2) |
| `shaders_spotlight_rendering` | ported | — | 2026-12-25 P13-S16 (CPU 120×68 8888 65,536 B overlay scaled 4×, seeded stars/spots, 60 fps; capture `fa7ba26b…` ×2) |
| `shaders_texture_outline` | ported | — | 2026-12-25 P13-S16 (CPU 384×512 packed 4444 524,288 B, rebuilt at wheel; capture `bb2f3123…` ×2) |
| `shaders_texture_rendering` | ported | — | 2026-12-25 P13-S16 (CPU 240×136 packed 4444 131,072 B/frame scaled 2×, 60 fps; capture `0b7cfea3…` ×2) |
| `shaders_texture_tiling` | ported | — | 2026-12-25 P13-S16 (mesh texcoords ×3 + REPEAT, cubicmap_atlas 4444 131,072 B; capture `c4af58ea…` ×2) |
| `shaders_texture_waves` | ported | — | 2026-12-25 P13-S16 (2×16×12 rlBegin quads grid, space 320×240 5650 262,144 B; capture `c3c0c3dd…` ×2) |
| `shaders_vertex_displacement` | pending | drop | requires vertex-shader displacement + perlin sampler |

## audio (11)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `audio_amp_envelope` | ported | — | S13 |
| `audio_mixed_processor` | ported | — | S12 |
| `audio_module_playing` | ported | — | S12 |
| `audio_music_stream` | ported | — | S12 |
| `audio_raw_stream` | ported | — | S13 |
| `audio_sound_loading` | ported | — | S12 |
| `audio_sound_multi` | ported | — | S12 |
| `audio_sound_positioning` | ported | — | 2026-12-25 P13-S18 follow-up (3D rewrite: local sphere mesh, fixed camera, frame/60, staged `coin.wav`; `SetSoundVolume`/`SetSoundPan`; meaudio 0 underruns/clips; capture `51e1c5a7…` ×2) |
| `audio_spectrum_visualizer` | ported | — | 2026-12-25 P13-S11 (G9 rewrite: CPU FFT + 256 one-px `DrawRectangle` bars, 6 s `country_6s.mp3` excerpt 265,007 frames mono16, heap 8192 KB, deterministic 735 samples/frame window, stream playback callbacks errors=0; capture `e3dd977b…` ×2) |
| `audio_stream_callback` | ported | — | S13 |
| `audio_stream_effects` | ported | — | S13 |

## others (4)

| Sample | Status | Portability | Note |
|---|---|---|---|
| `embedded_files_loading` | ported | — | 2026-12-17; re-verified 2026-12-25 (embedded image + 32-bit wave, sound played; captures `877460d7…` ×2) |
| `gl_scissor_shapes` | pending | drop | stencil buffer absent on PSP GE/driver (no `glStencil*`/`GL_STENCIL_*`; compile OK, link fails; no `rlColorMask` in native lib); no PSP equivalent |
| `raylib_opengl_interop` | pending | drop | desktop GLSL shader/VAO/VBO interop (no programmable shaders; compile fails `GLuint`; driver 0 shader/VAO symbols; `rl_native` stubs) |
| `rlgl_standalone` | ported | — | 2026-12-25 PSP rewrite (`InitWindow` + `rl*` matrix stack, 480×272, 600 frames; captures `5bcb283a…` ×2; ledger reason `rl* wrappers not exported` was stale — 110 `rl*` symbols exported) |

## How this is maintained

- The ledger is owned by [P13-S19](../../sprints/075-phase13-corpus-ledger.md), a continuous bookkeeping sprint.
- Every sprint that ports, drops or defers a sample updates that sample's row and the summary table in the same
  commit. The sprint's exit criteria include a ledger check.
- Do not renumber or remove rows: a dropped sample stays in the table with `drop` and a reason, so the category
  total always sums to the upstream count.
- The upstream tree can grow. Add new rows under their category, update the totals, and re-check the sum.
