#ifndef PSP_SAMPLES_H
#define PSP_SAMPLES_H
typedef struct Sample { const char *category; const char *name; void (*run)(void); } Sample;

void sample_core_2d_camera(void);
void sample_core_2d_camera_mouse_zoom(void);
void sample_core_2d_camera_platformer(void);
void sample_core_2d_camera_split_screen(void);
void sample_core_3d_camera_first_person(void);
void sample_core_3d_camera_fps(void);
void sample_core_3d_camera_free(void);
void sample_core_3d_camera_mode(void);
void sample_core_3d_camera_split_screen(void);
void sample_core_3d_picking(void);
void sample_core_basic_screen_manager(void);
void sample_core_basic_window(void);
void sample_core_compute_hash(void);
void sample_core_custom_frame_control(void);
void sample_core_custom_logging(void);
void sample_core_delta_time(void);
void sample_core_directory_files(void);
void sample_core_input_actions(void);
void sample_core_input_gamepad(void);
void sample_core_input_keys(void);
void sample_core_input_mouse(void);
void sample_core_input_mouse_wheel(void);
void sample_core_keyboard_testbed(void);
void sample_core_random_sequence(void);
void sample_core_random_values(void);
void sample_core_render_texture(void);
void sample_core_scissor_test(void);
void sample_core_screen_recording(void);
void sample_core_smooth_pixelperfect(void);
void sample_core_storage_values(void);
void sample_core_text_file_loading(void);
void sample_core_undo_redo(void);
void sample_core_viewport_scaling(void);
void sample_core_window_letterbox(void);
void sample_core_world_screen(void);
void sample_shapes_ball_physics(void);
void sample_shapes_basic_shapes(void);
void sample_shapes_bouncing_ball(void);
void sample_shapes_bullet_hell(void);
void sample_shapes_circle_sector_drawing(void);
void sample_shapes_clock_of_clocks(void);
void sample_shapes_collision_area(void);
void sample_shapes_colors_palette(void);
void sample_shapes_dashed_line(void);
void sample_shapes_digital_clock(void);
void sample_shapes_double_pendulum(void);
void sample_shapes_drag_puzzle(void);
void sample_shapes_easings_ball(void);
void sample_shapes_easings_box(void);
void sample_shapes_easings_rectangles(void);
void sample_shapes_easings_testbed(void);
void sample_shapes_ellipse_collision(void);
void sample_shapes_following_eyes(void);
void sample_shapes_hilbert_curve(void);
void sample_shapes_kaleidoscope(void);
void sample_shapes_lines_bezier(void);
void sample_shapes_lines_drawing(void);
void sample_shapes_logo_raylib(void);
void sample_shapes_logo_raylib_anim(void);
void sample_shapes_math_angle_rotation(void);
void sample_shapes_math_sine_cosine(void);
void sample_shapes_mouse_trail(void);
void sample_shapes_outlines_testbed(void);
void sample_shapes_outlines_thickness(void);
void sample_shapes_penrose_tile(void);
void sample_shapes_pie_chart(void);
void sample_shapes_polygon_lines(void);
void sample_shapes_rectangle_scaling(void);
void sample_shapes_recursive_tree(void);
void sample_shapes_ring_drawing(void);
void sample_shapes_rlgl_color_wheel(void);
void sample_shapes_rlgl_triangle(void);
void sample_shapes_rounded_rectangle_drawing(void);
void sample_shapes_simple_particles(void);
void sample_shapes_splines_drawing(void);
void sample_shapes_starfield_effect(void);
void sample_shapes_triangle_strip(void);
void sample_shapes_vector_angle(void);
void sample_textures_background_scrolling(void);
void sample_textures_blend_modes(void);
void sample_textures_bunnymark(void);
void sample_textures_cellular_automata(void);
void sample_textures_fog_of_war(void);
void sample_textures_framebuffer_rendering(void);
void sample_textures_gif_player(void);
void sample_textures_image_channel(void);
void sample_textures_image_drawing(void);
void sample_textures_image_generation(void);
void sample_textures_image_kernel(void);
void sample_textures_image_loading(void);
void sample_textures_image_processing(void);
void sample_textures_image_rotate(void);
void sample_textures_image_text(void);
void sample_textures_logo_raylib(void);
void sample_textures_magnifying_glass(void);
void sample_textures_mouse_painting(void);
void sample_textures_npatch_drawing(void);
void sample_textures_particles_blending(void);
void sample_textures_portal_window(void);
void sample_textures_raw_data(void);
void sample_textures_screen_buffer(void);
void sample_textures_sprite_animation(void);
void sample_textures_sprite_button(void);
void sample_textures_sprite_explosion(void);
void sample_textures_sprite_stacking(void);
void sample_textures_srcrec_dstrec(void);
void sample_textures_tiled_drawing(void);
void sample_textures_to_image(void);
void sample_text_3d_drawing(void);
void sample_text_animations(void);
void sample_text_codepoints_loading(void);
void sample_text_font_filters(void);
void sample_text_font_loading(void);
void sample_text_format_text(void);
void sample_text_inline_styling(void);
void sample_text_input_box(void);
void sample_text_rectangle_bounds(void);
void sample_text_sprite_fonts(void);
void sample_text_strings_management(void);
void sample_text_words_alignment(void);
void sample_text_writing_anim(void);
void sample_models_animation_blending(void);
void sample_models_animation_gpu_skinning(void);
void sample_models_animation_timing(void);
void sample_models_basic_voxel(void);
void sample_models_billboard_rendering(void);
void sample_models_bone_socket(void);
void sample_models_box_collisions(void);
void sample_models_cubicmap_rendering(void);
void sample_models_decals(void);
void sample_models_directional_billboard(void);
void sample_models_first_person_maze(void);
void sample_models_geometric_shapes(void);
void sample_models_heightmap_rendering(void);
void sample_models_loading(void);
void sample_models_loading_gltf(void);
void sample_models_loading_iqm(void);
void sample_models_loading_m3d(void);
void sample_models_mesh_generation(void);
void sample_models_mesh_picking(void);
void sample_models_mesh_uv_painting(void);
void sample_models_orthographic_projection(void);
void sample_models_procedural_decals(void);
void sample_models_rlgl_solar_system(void);
void sample_models_rotating_cube(void);
void sample_models_tesseract_view(void);
void sample_models_textured_cube(void);
void sample_models_waving_cubes(void);
void sample_models_yaw_pitch_roll(void);
void sample_shaders_ascii_rendering(void);
void sample_shaders_basic_lighting(void);
void sample_shaders_color_correction(void);
void sample_shaders_eratosthenes_sieve(void);
void sample_shaders_fog_rendering(void);
void sample_shaders_game_of_life(void);
void sample_shaders_julia_set(void);
void sample_shaders_mandelbrot_set(void);
void sample_shaders_mesh_instancing(void);
void sample_shaders_multi_sample2d(void);
void sample_shaders_palette_switch(void);
void sample_shaders_rounded_rectangle(void);
void sample_shaders_shapes_textures(void);
void sample_shaders_simple_mask(void);
void sample_shaders_spotlight_rendering(void);
void sample_shaders_texture_outline(void);
void sample_shaders_texture_rendering(void);
void sample_shaders_texture_tiling(void);
void sample_shaders_texture_waves(void);
void sample_audio_amp_envelope(void);
void sample_audio_mixed_processor(void);
void sample_audio_module_playing(void);
void sample_audio_music_stream(void);
void sample_audio_raw_stream(void);
void sample_audio_sound_loading(void);
void sample_audio_sound_multi(void);
void sample_audio_sound_positioning(void);
void sample_audio_spectrum_visualizer(void);
void sample_audio_stream_callback(void);
void sample_audio_stream_effects(void);
void sample_others_embedded_files_loading(void);
void sample_others_rlgl_standalone(void);
void sample_bench_showcase_2d(void);
void sample_bench_showcase_3d(void);

static Sample samples[] = {
    { "core", "2d_camera", sample_core_2d_camera },
    { "core", "2d_camera_mouse_zoom", sample_core_2d_camera_mouse_zoom },
    { "core", "2d_camera_platformer", sample_core_2d_camera_platformer },
    { "core", "2d_camera_split_screen", sample_core_2d_camera_split_screen },
    { "core", "3d_camera_first_person", sample_core_3d_camera_first_person },
    { "core", "3d_camera_fps", sample_core_3d_camera_fps },
    { "core", "3d_camera_free", sample_core_3d_camera_free },
    { "core", "3d_camera_mode", sample_core_3d_camera_mode },
    { "core", "3d_camera_split_screen", sample_core_3d_camera_split_screen },
    { "core", "3d_picking", sample_core_3d_picking },
    { "core", "basic_screen_manager", sample_core_basic_screen_manager },
    { "core", "basic_window", sample_core_basic_window },
    { "core", "compute_hash", sample_core_compute_hash },
    { "core", "custom_frame_control", sample_core_custom_frame_control },
    { "core", "custom_logging", sample_core_custom_logging },
    { "core", "delta_time", sample_core_delta_time },
    { "core", "directory_files", sample_core_directory_files },
    { "core", "input_actions", sample_core_input_actions },
    { "core", "input_gamepad", sample_core_input_gamepad },
    { "core", "input_keys", sample_core_input_keys },
    { "core", "input_mouse", sample_core_input_mouse },
    { "core", "input_mouse_wheel", sample_core_input_mouse_wheel },
    { "core", "keyboard_testbed", sample_core_keyboard_testbed },
    { "core", "random_sequence", sample_core_random_sequence },
    { "core", "random_values", sample_core_random_values },
    { "core", "render_texture", sample_core_render_texture },
    { "core", "scissor_test", sample_core_scissor_test },
    { "core", "screen_recording", sample_core_screen_recording },
    { "core", "smooth_pixelperfect", sample_core_smooth_pixelperfect },
    { "core", "storage_values", sample_core_storage_values },
    { "core", "text_file_loading", sample_core_text_file_loading },
    { "core", "undo_redo", sample_core_undo_redo },
    { "core", "viewport_scaling", sample_core_viewport_scaling },
    { "core", "window_letterbox", sample_core_window_letterbox },
    { "core", "world_screen", sample_core_world_screen },
    { "shapes", "ball_physics", sample_shapes_ball_physics },
    { "shapes", "basic_shapes", sample_shapes_basic_shapes },
    { "shapes", "bouncing_ball", sample_shapes_bouncing_ball },
    { "shapes", "bullet_hell", sample_shapes_bullet_hell },
    { "shapes", "circle_sector_drawing", sample_shapes_circle_sector_drawing },
    { "shapes", "clock_of_clocks", sample_shapes_clock_of_clocks },
    { "shapes", "collision_area", sample_shapes_collision_area },
    { "shapes", "colors_palette", sample_shapes_colors_palette },
    { "shapes", "dashed_line", sample_shapes_dashed_line },
    { "shapes", "digital_clock", sample_shapes_digital_clock },
    { "shapes", "double_pendulum", sample_shapes_double_pendulum },
    { "shapes", "drag_puzzle", sample_shapes_drag_puzzle },
    { "shapes", "easings_ball", sample_shapes_easings_ball },
    { "shapes", "easings_box", sample_shapes_easings_box },
    { "shapes", "easings_rectangles", sample_shapes_easings_rectangles },
    { "shapes", "easings_testbed", sample_shapes_easings_testbed },
    { "shapes", "ellipse_collision", sample_shapes_ellipse_collision },
    { "shapes", "following_eyes", sample_shapes_following_eyes },
    { "shapes", "hilbert_curve", sample_shapes_hilbert_curve },
    { "shapes", "kaleidoscope", sample_shapes_kaleidoscope },
    { "shapes", "lines_bezier", sample_shapes_lines_bezier },
    { "shapes", "lines_drawing", sample_shapes_lines_drawing },
    { "shapes", "logo_raylib", sample_shapes_logo_raylib },
    { "shapes", "logo_raylib_anim", sample_shapes_logo_raylib_anim },
    { "shapes", "math_angle_rotation", sample_shapes_math_angle_rotation },
    { "shapes", "math_sine_cosine", sample_shapes_math_sine_cosine },
    { "shapes", "mouse_trail", sample_shapes_mouse_trail },
    { "shapes", "outlines_testbed", sample_shapes_outlines_testbed },
    { "shapes", "outlines_thickness", sample_shapes_outlines_thickness },
    { "shapes", "penrose_tile", sample_shapes_penrose_tile },
    { "shapes", "pie_chart", sample_shapes_pie_chart },
    { "shapes", "polygon_lines", sample_shapes_polygon_lines },
    { "shapes", "rectangle_scaling", sample_shapes_rectangle_scaling },
    { "shapes", "recursive_tree", sample_shapes_recursive_tree },
    { "shapes", "ring_drawing", sample_shapes_ring_drawing },
    { "shapes", "rlgl_color_wheel", sample_shapes_rlgl_color_wheel },
    { "shapes", "rlgl_triangle", sample_shapes_rlgl_triangle },
    { "shapes", "rounded_rectangle_drawing", sample_shapes_rounded_rectangle_drawing },
    { "shapes", "simple_particles", sample_shapes_simple_particles },
    { "shapes", "splines_drawing", sample_shapes_splines_drawing },
    { "shapes", "starfield_effect", sample_shapes_starfield_effect },
    { "shapes", "triangle_strip", sample_shapes_triangle_strip },
    { "shapes", "vector_angle", sample_shapes_vector_angle },
    { "textures", "background_scrolling", sample_textures_background_scrolling },
    { "textures", "blend_modes", sample_textures_blend_modes },
    { "textures", "bunnymark", sample_textures_bunnymark },
    { "textures", "cellular_automata", sample_textures_cellular_automata },
    { "textures", "fog_of_war", sample_textures_fog_of_war },
    { "textures", "framebuffer_rendering", sample_textures_framebuffer_rendering },
    { "textures", "gif_player", sample_textures_gif_player },
    { "textures", "image_channel", sample_textures_image_channel },
    { "textures", "image_drawing", sample_textures_image_drawing },
    { "textures", "image_generation", sample_textures_image_generation },
    { "textures", "image_kernel", sample_textures_image_kernel },
    { "textures", "image_loading", sample_textures_image_loading },
    { "textures", "image_processing", sample_textures_image_processing },
    { "textures", "image_rotate", sample_textures_image_rotate },
    { "textures", "image_text", sample_textures_image_text },
    { "textures", "logo_raylib", sample_textures_logo_raylib },
    { "textures", "magnifying_glass", sample_textures_magnifying_glass },
    { "textures", "mouse_painting", sample_textures_mouse_painting },
    { "textures", "npatch_drawing", sample_textures_npatch_drawing },
    { "textures", "particles_blending", sample_textures_particles_blending },
    { "textures", "portal_window", sample_textures_portal_window },
    { "textures", "raw_data", sample_textures_raw_data },
    { "textures", "screen_buffer", sample_textures_screen_buffer },
    { "textures", "sprite_animation", sample_textures_sprite_animation },
    { "textures", "sprite_button", sample_textures_sprite_button },
    { "textures", "sprite_explosion", sample_textures_sprite_explosion },
    { "textures", "sprite_stacking", sample_textures_sprite_stacking },
    { "textures", "srcrec_dstrec", sample_textures_srcrec_dstrec },
    { "textures", "tiled_drawing", sample_textures_tiled_drawing },
    { "textures", "to_image", sample_textures_to_image },
    { "text", "3d_drawing", sample_text_3d_drawing },
    { "text", "animations", sample_text_animations },
    { "text", "codepoints_loading", sample_text_codepoints_loading },
    { "text", "font_filters", sample_text_font_filters },
    { "text", "font_loading", sample_text_font_loading },
    { "text", "format_text", sample_text_format_text },
    { "text", "inline_styling", sample_text_inline_styling },
    { "text", "input_box", sample_text_input_box },
    { "text", "rectangle_bounds", sample_text_rectangle_bounds },
    { "text", "sprite_fonts", sample_text_sprite_fonts },
    { "text", "strings_management", sample_text_strings_management },
    { "text", "words_alignment", sample_text_words_alignment },
    { "text", "writing_anim", sample_text_writing_anim },
    { "models", "animation_blending", sample_models_animation_blending },
    { "models", "animation_gpu_skinning", sample_models_animation_gpu_skinning },
    { "models", "animation_timing", sample_models_animation_timing },
    { "models", "basic_voxel", sample_models_basic_voxel },
    { "models", "billboard_rendering", sample_models_billboard_rendering },
    { "models", "bone_socket", sample_models_bone_socket },
    { "models", "box_collisions", sample_models_box_collisions },
    { "models", "cubicmap_rendering", sample_models_cubicmap_rendering },
    { "models", "decals", sample_models_decals },
    { "models", "directional_billboard", sample_models_directional_billboard },
    { "models", "first_person_maze", sample_models_first_person_maze },
    { "models", "geometric_shapes", sample_models_geometric_shapes },
    { "models", "heightmap_rendering", sample_models_heightmap_rendering },
    { "models", "loading", sample_models_loading },
    { "models", "loading_gltf", sample_models_loading_gltf },
    { "models", "loading_iqm", sample_models_loading_iqm },
    { "models", "loading_m3d", sample_models_loading_m3d },
    { "models", "mesh_generation", sample_models_mesh_generation },
    { "models", "mesh_picking", sample_models_mesh_picking },
    { "models", "mesh_uv_painting", sample_models_mesh_uv_painting },
    { "models", "orthographic_projection", sample_models_orthographic_projection },
    { "models", "procedural_decals", sample_models_procedural_decals },
    { "models", "rlgl_solar_system", sample_models_rlgl_solar_system },
    { "models", "rotating_cube", sample_models_rotating_cube },
    { "models", "tesseract_view", sample_models_tesseract_view },
    { "models", "textured_cube", sample_models_textured_cube },
    { "models", "waving_cubes", sample_models_waving_cubes },
    { "models", "yaw_pitch_roll", sample_models_yaw_pitch_roll },
    { "shaders", "ascii_rendering", sample_shaders_ascii_rendering },
    { "shaders", "basic_lighting", sample_shaders_basic_lighting },
    { "shaders", "color_correction", sample_shaders_color_correction },
    { "shaders", "eratosthenes_sieve", sample_shaders_eratosthenes_sieve },
    { "shaders", "fog_rendering", sample_shaders_fog_rendering },
    { "shaders", "game_of_life", sample_shaders_game_of_life },
    { "shaders", "julia_set", sample_shaders_julia_set },
    { "shaders", "mandelbrot_set", sample_shaders_mandelbrot_set },
    { "shaders", "mesh_instancing", sample_shaders_mesh_instancing },
    { "shaders", "multi_sample2d", sample_shaders_multi_sample2d },
    { "shaders", "palette_switch", sample_shaders_palette_switch },
    { "shaders", "rounded_rectangle", sample_shaders_rounded_rectangle },
    { "shaders", "shapes_textures", sample_shaders_shapes_textures },
    { "shaders", "simple_mask", sample_shaders_simple_mask },
    { "shaders", "spotlight_rendering", sample_shaders_spotlight_rendering },
    { "shaders", "texture_outline", sample_shaders_texture_outline },
    { "shaders", "texture_rendering", sample_shaders_texture_rendering },
    { "shaders", "texture_tiling", sample_shaders_texture_tiling },
    { "shaders", "texture_waves", sample_shaders_texture_waves },
    { "audio", "amp_envelope", sample_audio_amp_envelope },
    { "audio", "mixed_processor", sample_audio_mixed_processor },
    { "audio", "module_playing", sample_audio_module_playing },
    { "audio", "music_stream", sample_audio_music_stream },
    { "audio", "raw_stream", sample_audio_raw_stream },
    { "audio", "sound_loading", sample_audio_sound_loading },
    { "audio", "sound_multi", sample_audio_sound_multi },
    { "audio", "sound_positioning", sample_audio_sound_positioning },
    { "audio", "spectrum_visualizer", sample_audio_spectrum_visualizer },
    { "audio", "stream_callback", sample_audio_stream_callback },
    { "audio", "stream_effects", sample_audio_stream_effects },
    { "others", "embedded_files_loading", sample_others_embedded_files_loading },
    { "others", "rlgl_standalone", sample_others_rlgl_standalone },
    { "benchmarks", "showcase_2d", sample_bench_showcase_2d },
    { "benchmarks", "showcase_3d", sample_bench_showcase_3d },
};

static const char *categories[] = { "core", "shapes", "textures", "text", "models", "shaders", "audio", "others", "benchmarks" };
#define CATEGORY_COUNT ((int)(sizeof(categories)/sizeof(categories[0])))
#define SAMPLE_COUNT ((int)(sizeof(samples)/sizeof(samples[0])))

#endif
