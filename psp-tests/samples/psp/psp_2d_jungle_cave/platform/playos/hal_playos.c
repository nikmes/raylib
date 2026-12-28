#include "hal/hal.h"
#include "playos_compat.h"
#include "platforms/rlpsp_light2d.h"
#include "../psp/psp_counters.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define CAVE_LOGICAL_W 480.0f
#define CAVE_LOGICAL_H 272.0f

static PspLight2DTarget s_lightTarget;
static int s_lightReady = 0;
static double s_lastFpsT = 0.0;

static const HalCaps s_caps = {
    .logical_w = 480,
    .logical_h = 272,
    .surface_scale = 4,
    .hd_layers = CAVE_HAVE_HD_LAYERS,
    .has_screen_camera = 1,
    .has_post_pass = 1,
    .has_post_shader = 1,
    .has_interp = 1,
    .has_lifecycle = 1,
    .has_save_api = 1,
    .has_profiling = 1,
    .has_video_bounds = 1,
    .audio_ogg = 0,
    .audio_thunder_synth = 0,
    .hud_fps_wallclock = 1,
    .title_back_quits = 0,
    .glow_tex_n = CAVE_GLOW_TEX_N,
    .fog_w = CAVE_FOG_W,
    .fog_h = CAVE_FOG_H,
    .mist_bands = CAVE_MIST_BANDS,
};

const HalCaps *hal_caps(void) { return &s_caps; }

void hal_window_size(int *w, int *h)
{
    int winW = 480, winH = 272;
    const char *ws = getenv("CAVE_WINDOW");
    int ew = 0, eh = 0;
    if ((ws != NULL) && (sscanf(ws, "%dx%d", &ew, &eh) == 2) && (ew > 0) && (eh > 0))
    {
        winW = ew; winH = eh;
    }
    if (w != NULL) *w = winW;
    if (h != NULL) *h = winH;
}

void hal_init(int vsync)
{
    SetExitKey(KEY_NULL);
    cave_playos_install_signals();
    cave_playos_set_pacing(vsync);
    cave_playos_log_startup();
#if CAVE_POST
    cave_playos_post_init();
#endif
    s_lastFpsT = 0.0;
}

void hal_shutdown(void)
{
#if CAVE_POST
    cave_playos_post_shutdown();
#endif
}

void hal_finalize(void)
{
    CloseWindow();
}

void hal_log_startup(void)
{
    cave_playos_log_startup();
}

void hal_set_pacing(int vsync, int target_hz)
{
    (void)target_hz;
    cave_playos_set_pacing(vsync);
}

int hal_pacing_target(void) { return cave_playos_pacing_target(); }

int hal_interp_mode(int vsync)
{
    return (vsync != 0) && (cave_playos_pacing_target() > 60);
}

int hal_should_quit(void) { return cave_playos_quit_requested(); }
int hal_window_should_close(void) { return WindowShouldClose(); }

int hal_lifecycle_poll(CaveLifecycleEvent *ev)
{
    PlayOSLifecycleEvent pev;
    if ((ev == NULL) || (playos_lifecycle_poll(&pev) != 1)) return 0;
    switch (pev)
    {
        case PLAYOS_LIFECYCLE_FOREGROUND: *ev = CAVE_LIFECYCLE_FOREGROUND; break;
        case PLAYOS_LIFECYCLE_BACKGROUND: *ev = CAVE_LIFECYCLE_BACKGROUND; break;
        case PLAYOS_LIFECYCLE_SUSPEND: *ev = CAVE_LIFECYCLE_SUSPEND; break;
        case PLAYOS_LIFECYCLE_RESUME: *ev = CAVE_LIFECYCLE_RESUME; break;
        case PLAYOS_LIFECYCLE_TERMINATE: *ev = CAVE_LIFECYCLE_TERMINATE; break;
        default: *ev = CAVE_LIFECYCLE_NONE; break;
    }
    return 1;
}

void hal_request_quit(void) { }
void hal_poll_input(void) { }
void hal_idle_tick(void) { }

int hal_sample_fps(void)
{
    double nowT = GetTime();
    int fps = (s_lastFpsT > 0.0 && nowT > s_lastFpsT)? (int)(60.0/(nowT - s_lastFpsT) + 0.5) : 0;
    s_lastFpsT = nowT;
    return fps;
}

void hal_fps_timer_reset(void)
{
    s_lastFpsT = GetTime();
}

void hal_frame_begin(void)
{
#if CAVE_POST
    if (cave_playos_post_active()) { cave_playos_post_begin(); return; }
#endif
    ClearBackground((Color){ 5, 7, 12, 255 });
}

void hal_frame_end(void)
{
#if CAVE_POST
    if (cave_playos_post_active()) cave_playos_post_end();
#endif
}

void hal_frame_post_draw(int frame) { (void)frame; }

int hal_post_active(void)
{
#if CAVE_POST
    return cave_playos_post_active();
#else
    return 0;
#endif
}

void hal_screen_begin(void) { BeginMode2D(cave_playos_screen_camera()); }
void hal_screen_end(void) { EndMode2D(); }
Camera2D hal_screen_camera(void) { return cave_playos_screen_camera(); }
Camera2D hal_world_camera(Vector2 target, float zoom) { return cave_playos_world_camera(target, zoom); }
void hal_screen_bounds(float *x0, float *y0, float *x1, float *y1) { cave_playos_screen_bounds(x0, y0, x1, y1); }
float hal_video_scale(void) { return cave_playos_video_scale(); }
float hal_view_pixel_scale(void) { return cave_playos_video_scale(); }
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
    char path[512];
    path[0] = '\0';
    if (path_out != NULL && path_out_size > 0) path_out[0] = '\0';
    cave_playos_save_path(path, (int)sizeof(path));
    if (path[0] == '\0') return -1;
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
    char path[512];
    path[0] = '\0';
    if (path_out != NULL && path_out_size > 0) path_out[0] = '\0';
    cave_playos_save_path(path, (int)sizeof(path));
    if (path[0] == '\0') return -1;
    if (path_out != NULL && path_out_size > 0)
    {
        snprintf(path_out, (size_t)path_out_size, "%s", path);
    }
    if (playos_storage_atomic_write(path, buf, (size_t)bytes) == 0) return bytes;
    return -1;
}

void hal_profile_reset(void) { PspCountersReset(); }
void hal_profile_dump(const char *tag, int frame) { PspCountersDump(tag, frame); }
double hal_swap_ms_total(void) { return PspCountersSwapSeconds()*1000.0; }
unsigned int hal_swap_calls(void) { return PspCountersSwapCalls(); }
