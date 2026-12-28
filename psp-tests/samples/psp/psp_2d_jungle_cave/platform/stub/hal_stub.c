/* Minimal headless/stub platform backend: proves the game core builds and runs without
 * any platform-specific code. Used by the host unit tests and the portable-core check. */
#include "hal/hal.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static const HalCaps s_caps = {
    .logical_w = 480,
    .logical_h = 272,
    .surface_scale = 1,
    .hd_layers = 0,
    .has_screen_camera = 0,
    .has_post_pass = 0,
    .has_post_shader = 0,
    .has_interp = 0,
    .has_lifecycle = 0,
    .has_save_api = 0,
    .has_profiling = 0,
    .has_video_bounds = 0,
    .audio_ogg = 0,
    .audio_thunder_synth = 0,
    .hud_fps_wallclock = 0,
    .title_back_quits = 0,
    .glow_tex_n = CAVE_GLOW_TEX_N,
    .fog_w = CAVE_FOG_W,
    .fog_h = CAVE_FOG_H,
    .mist_bands = CAVE_MIST_BANDS,
};

const HalCaps *hal_caps(void) { return &s_caps; }

void hal_window_size(int *w, int *h)
{
    if (w != NULL) *w = 480;
    if (h != NULL) *h = 272;
}

void hal_init(int vsync) { (void)vsync; }
void hal_shutdown(void) { }
void hal_finalize(void) { }
void hal_log_startup(void) { }
void hal_set_pacing(int vsync, int target_hz) { (void)vsync; (void)target_hz; }
int hal_pacing_target(void) { return 60; }
int hal_interp_mode(int vsync) { (void)vsync; return 0; }
int hal_should_quit(void) { return 0; }
int hal_window_should_close(void) { return 0; }
int hal_lifecycle_poll(CaveLifecycleEvent *ev) { (void)ev; return 0; }
void hal_request_quit(void) { }
void hal_poll_input(void) { }
void hal_idle_tick(void) { }

int hal_sample_fps(void) { return GetFPS(); }
void hal_fps_timer_reset(void) { }

void hal_frame_begin(void) { }
void hal_frame_end(void) { }
void hal_frame_post_draw(int frame) { (void)frame; }
int hal_post_active(void) { return 0; }

void hal_screen_begin(void) { }
void hal_screen_end(void) { }

Camera2D hal_screen_camera(void)
{
    Camera2D c = { 0 };
    return c;
}

Camera2D hal_world_camera(Vector2 target, float zoom)
{
    Camera2D c = { 0 };
    c.target = target;
    c.offset = (Vector2){ 240.0f, 136.0f };
    c.rotation = 0.0f;
    c.zoom = zoom;
    return c;
}

void hal_screen_bounds(float *x0, float *y0, float *x1, float *y1)
{
    if (x0 != NULL) *x0 = 0.0f;
    if (y0 != NULL) *y0 = 0.0f;
    if (x1 != NULL) *x1 = 480.0f;
    if (y1 != NULL) *y1 = 272.0f;
}

float hal_video_scale(void) { return 1.0f; }
float hal_view_pixel_scale(void) { return 1.0f; }
void hal_texture_format(int fmt) { (void)fmt; }

int hal_lightmap_init(int downscale) { (void)downscale; return 0; }
int hal_lightmap_ready(void) { return 0; }
void hal_lightmap_info(int *w, int *h, int *downscale, int *fallback)
{
    if (w != NULL) *w = 0;
    if (h != NULL) *h = 0;
    if (downscale != NULL) *downscale = 0;
    if (fallback != NULL) *fallback = 1;
}
void hal_lightmap_begin(Color ambient) { (void)ambient; }
void hal_lightmap_draw(const CaveLight *lights, int n) { (void)lights; (void)n; }
void hal_lightmap_end(void) { }
void hal_lightmap_shutdown(void) { }

int hal_save_read(void *buf, int bytes, char *path_out, int path_out_size)
{
    const char *path = "intothecaves.sav";
    if (path_out != NULL && path_out_size > 0) snprintf(path_out, (size_t)path_out_size, "%s", path);
    FILE *f = fopen(path, "rb");
    if (f == NULL) return -1;
    int n = (int)fread(buf, 1, (size_t)bytes, f);
    fclose(f);
    return n;
}

int hal_save_write(const void *buf, int bytes, char *path_out, int path_out_size)
{
    const char *path = "intothecaves.sav";
    if (path_out != NULL && path_out_size > 0) snprintf(path_out, (size_t)path_out_size, "%s", path);
    FILE *f = fopen(path, "wb");
    if (f == NULL) return -1;
    int n = (int)fwrite(buf, 1, (size_t)bytes, f);
    fclose(f);
    return n;
}

void hal_profile_reset(void) { }
void hal_profile_dump(const char *tag, int frame) { (void)tag; (void)frame; }
double hal_swap_ms_total(void) { return 0.0; }
unsigned int hal_swap_calls(void) { return 0u; }
