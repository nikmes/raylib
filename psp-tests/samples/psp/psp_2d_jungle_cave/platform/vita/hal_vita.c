#include "hal/hal.h"
#include "vita_compat.h"
#include "vita_post.h"
#include "platforms/rlpsp_light2d.h"
#include "v2d.h"
#include "../psp/psp_counters.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static PspLight2DTarget s_lightTarget;
static int s_lightReady = 0;

static const HalCaps s_caps = {
    .logical_w = 480,
    .logical_h = 272,
    .surface_scale = 2,
    .hd_layers = CAVE_HAVE_HD_LAYERS,
    .has_screen_camera = 1,
    .has_post_pass = 1,
    .has_post_shader = 0,
    .has_interp = 1,
    .has_lifecycle = 0,
    .has_save_api = 1,
    .has_profiling = 1,
    .has_video_bounds = 0,
    .audio_ogg = 1,
    .audio_thunder_synth = 0,
    .hud_fps_wallclock = 0,
    .title_back_quits = 1,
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

void hal_init(int vsync)
{
    SetExitKey(KEY_NULL);
    v2d_set_input_deadzone(0.0f);
    TraceLog(LOG_INFO, "CAVE vita v2d=%s build=%s", v2d_version(), v2d_build_id());
#if CAVE_POST
    vita_post_init();
#endif
    PSP_SetVsync(vsync);
}

void hal_shutdown(void)
{
#if CAVE_POST
    vita_post_shutdown();
#endif
}

void hal_finalize(void)
{
    CloseWindow();
}

void hal_log_startup(void)
{
    TraceLog(LOG_INFO, "CAVE vita v2d=%s build=%s", v2d_version(), v2d_build_id());
}

void hal_set_pacing(int vsync, int target_hz)
{
    (void)target_hz;
    PSP_SetVsync(vsync);
}

int hal_pacing_target(void) { return 60; }
int hal_interp_mode(int vsync) { return (vsync != 0); }
int hal_should_quit(void) { return 0; }
int hal_window_should_close(void) { return WindowShouldClose(); }
int hal_lifecycle_poll(CaveLifecycleEvent *ev) { (void)ev; return 0; }

void hal_request_quit(void)
{
    TraceLog(LOG_INFO, "CAVE quit requested");
    v2d_request_close();
}

void hal_poll_input(void) { PollInputEvents(); }
void hal_idle_tick(void) { }

int hal_sample_fps(void) { return GetFPS(); }
void hal_fps_timer_reset(void) { }

void hal_frame_begin(void)
{
#if CAVE_POST
    if (vita_post_active()) { vita_post_begin(); return; }
#endif
    ClearBackground((Color){ 5, 7, 12, 255 });
}

void hal_frame_end(void)
{
#if CAVE_POST
    if (vita_post_active()) vita_post_end();
#endif
}

void hal_frame_post_draw(int frame)
{
#if defined(CAVE_VITA_SHOTS)
    {
        const char *shot = NULL;
#if defined(CAVE_TEST)
        if (frame == 0) shot = "cave_gp_000.png";
        else if (frame == 60) shot = "cave_gp_060.png";
        else if (frame == 150) shot = "cave_gp_150.png";
        else if (frame == 300) shot = "cave_gp_300.png";
        else if (frame == 599) shot = "cave_gp_599.png";
        else if (frame == 340) shot = "cave_complete_340.png";
        else if (frame == 365) shot = "cave_complete_365.png";
#elif defined(TITLE_TEST)
        if (frame == 5) shot = "cave_title_005.png";
        else if (frame == 25) shot = "cave_options_025.png";
        else if (frame == 85) shot = "cave_credits_085.png";
        else if (frame == 115) shot = "cave_highscore_115.png";
        else if (frame == 131) shot = "cave_play_131.png";
#else
        if (frame == 30) shot = "cave_title_030.png";
        else if (frame == 120) shot = "cave_title_120.png";
#endif
        if (shot != NULL) v2d_screenshot(shot);
    }
#else
    (void)frame;
#endif
}

int hal_post_active(void)
{
#if CAVE_POST
    return vita_post_active();
#else
    return 0;
#endif
}

void hal_screen_begin(void) { BeginMode2D(vita_screen_camera()); }
void hal_screen_end(void) { EndMode2D(); }
Camera2D hal_screen_camera(void) { return vita_screen_camera(); }

Camera2D hal_world_camera(Vector2 target, float zoom)
{
    Camera2D c = { 0 };
    c.target = target;
    c.rotation = 0.0f;
    if (vita_post_active() && !vita_post_native_active())
    {
        c.offset = (Vector2){ 240.0f, 136.0f };
        c.zoom = zoom;
    }
    else
    {
        c.offset = (Vector2){ 480.0f, 272.0f };
        c.zoom = zoom*2.0f;
    }
    return c;
}

void hal_screen_bounds(float *x0, float *y0, float *x1, float *y1)
{
    if (x0 != NULL) *x0 = 0.0f;
    if (y0 != NULL) *y0 = 0.0f;
    if (x1 != NULL) *x1 = 480.0f;
    if (y1 != NULL) *y1 = 272.0f;
}

float hal_video_scale(void) { return 2.0f; }
float hal_view_pixel_scale(void) { return (vita_post_active() && !vita_post_native_active())? 1.0f : 2.0f; }
void hal_texture_format(int fmt) { (void)fmt; }

int hal_lightmap_init(int downscale)
{
    s_lightTarget = rlpspLoadLight2DTarget(downscale);
    s_lightReady = (s_lightTarget.ready || (s_lightTarget.falloff.id != 0)) ? 1 : 0;
    return s_lightReady;
}

int hal_lightmap_ready(void) { return s_lightReady; }

void hal_lightmap_info(int *w, int *h, int *downscale, int *fallback)
{
    if (w != NULL) *w = s_lightTarget.width;
    if (h != NULL) *h = s_lightTarget.height;
    if (downscale != NULL) *downscale = s_lightTarget.downscale;
    if (fallback != NULL) *fallback = s_lightTarget.ready? 0 : 1;
}

void hal_lightmap_begin(Color ambient) { rlpspBeginLight2D(&s_lightTarget, ambient); }

void hal_lightmap_draw(const CaveLight *lights, int n)
{
    PspLight2D tmp[128];
    if ((lights == NULL) || (n <= 0)) return;
    if (n > (int)(sizeof(tmp)/sizeof(tmp[0]))) n = (int)(sizeof(tmp)/sizeof(tmp[0]));
    memcpy(tmp, lights, (size_t)n*sizeof(PspLight2D));
    rlpspDrawLight2D(&s_lightTarget, tmp, n);
}

void hal_lightmap_end(void) { rlpspEndLight2D(&s_lightTarget); }

void hal_lightmap_shutdown(void)
{
    if (s_lightReady || s_lightTarget.ready || (s_lightTarget.falloff.id != 0))
        rlpspUnloadLight2DTarget(&s_lightTarget);
    memset(&s_lightTarget, 0, sizeof(s_lightTarget));
    s_lightReady = 0;
}

int hal_save_read(void *buf, int bytes, char *path_out, int path_out_size)
{
    char path[128];
    path[0] = '\0';
    vita_save_path(path, (int)sizeof(path));
    if (path_out != NULL && path_out_size > 0)
    {
        snprintf(path_out, (size_t)path_out_size, "%s", path);
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) return -1;
    int n = (int)fread(buf, 1, (size_t)bytes, f);
    fclose(f);
    return n;
}

int hal_save_write(const void *buf, int bytes, char *path_out, int path_out_size)
{
    char path[128];
    path[0] = '\0';
    vita_save_path(path, (int)sizeof(path));
    if (path_out != NULL && path_out_size > 0)
    {
        snprintf(path_out, (size_t)path_out_size, "%s", path);
    }
    FILE *f = fopen(path, "wb");
    if (f == NULL) return -1;
    int n = (int)fwrite(buf, 1, (size_t)bytes, f);
    fclose(f);
    return n;
}

void hal_profile_reset(void) { PspCountersReset(); }
void hal_profile_dump(const char *tag, int frame) { PspCountersDump(tag, frame); }
double hal_swap_ms_total(void) { return PspCountersSwapSeconds()*1000.0; }
unsigned int hal_swap_calls(void) { return PspCountersSwapCalls(); }
