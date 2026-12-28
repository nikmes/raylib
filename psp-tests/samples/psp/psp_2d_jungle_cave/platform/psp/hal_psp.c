#include <pspkernel.h>
#include <psppower.h>

#include "hal/hal.h"
#include "psp_counters.h"
#include "psp_selfreport.h"
#include "platforms/rlpsp_light2d.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("psp_2d_jungle_cave", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static PspLight2DTarget s_lightTarget;
static int s_lightReady = 0;

static const HalCaps s_caps = {
    .logical_w = 480,
    .logical_h = 272,
    .surface_scale = 1,
    .hd_layers = CAVE_HAVE_HD_LAYERS,
    .has_screen_camera = 0,
    .has_post_pass = 0,
    .has_post_shader = 0,
    .has_interp = 0,
    .has_lifecycle = 0,
    .has_save_api = 1,
    .has_profiling = 1,
    .has_video_bounds = 0,
    .audio_ogg = 0,
    .audio_thunder_synth = 1,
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

void hal_init(int vsync)
{
    PSP_PROFILE_SELF_REPORT("psp_2d_jungle_cave");
#if defined(PSP_CLOCK_MHZ) && (PSP_CLOCK_MHZ > 0)
    scePowerSetClockFrequency(PSP_CLOCK_MHZ, PSP_CLOCK_MHZ, PSP_CLOCK_MHZ/2);
#endif
    TraceLog(LOG_INFO, "CLOCK requested=%d cpu=%d bus=%d",
#if defined(PSP_CLOCK_MHZ) && (PSP_CLOCK_MHZ > 0)
             PSP_CLOCK_MHZ,
#else
             0,
#endif
             scePowerGetCpuClockFrequency(), scePowerGetBusClockFrequency());
    PSP_SetVsync(vsync);
    SetTargetFPS(0);
}

void hal_shutdown(void) { }

void hal_finalize(void)
{
    for (;;)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }
}

void hal_log_startup(void) { }

void hal_set_pacing(int vsync, int target_hz)
{
    (void)target_hz;
    PSP_SetVsync(vsync);
    SetTargetFPS(0);
}

int hal_pacing_target(void) { return 60; }
int hal_interp_mode(int vsync) { (void)vsync; return 0; }
int hal_should_quit(void) { return 0; }
int hal_window_should_close(void) { return 0; }
int hal_lifecycle_poll(CaveLifecycleEvent *ev) { (void)ev; return 0; }
void hal_request_quit(void) { }
void hal_poll_input(void) { }
void hal_idle_tick(void) { scePowerTick(PSP_POWER_TICK_ALL); }

int hal_sample_fps(void) { return GetFPS(); }
void hal_fps_timer_reset(void) { }

void hal_frame_begin(void) { ClearBackground((Color){ 5, 7, 12, 255 }); }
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

void hal_texture_format(int fmt)
{
    PSP_SetTextureFormat((fmt == CAVE_TEX_5551)? PSP_TEXTURE_5551 : PSP_TEXTURE_8888);
}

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
    static const char *paths[2] = { "intothecaves.sav", "host0:/intothecaves.sav" };
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "rb");
        if (f == NULL) continue;
        int n = (int)fread(buf, 1, (size_t)bytes, f);
        fclose(f);
        if (path_out != NULL && path_out_size > 0)
            snprintf(path_out, (size_t)path_out_size, "%s", paths[i]);
        return n;
    }
    return -1;
}

int hal_save_write(const void *buf, int bytes, char *path_out, int path_out_size)
{
    static const char *paths[2] = { "intothecaves.sav", "host0:/intothecaves.sav" };
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "wb");
        if (f == NULL) continue;
        int n = (int)fwrite(buf, 1, (size_t)bytes, f);
        fclose(f);
        if (path_out != NULL && path_out_size > 0)
            snprintf(path_out, (size_t)path_out_size, "%s", paths[i]);
        return n;
    }
    return -1;
}

void hal_profile_reset(void) { PspCountersReset(); }
void hal_profile_dump(const char *tag, int frame) { PspCountersDump(tag, frame); }
double hal_swap_ms_total(void) { return PspCountersSwapSeconds()*1000.0; }
unsigned int hal_swap_calls(void) { return PspCountersSwapCalls(); }
