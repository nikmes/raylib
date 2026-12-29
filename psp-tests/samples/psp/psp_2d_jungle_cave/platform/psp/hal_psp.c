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
    .has_chunk_store = 1,
    .has_delta_journal = 1,
    .has_profiling = 1,
    .has_video_bounds = 0,
    .audio_ogg = 0,
    .audio_thunder_synth = 1,
    .hud_fps_wallclock = 0,
    .title_back_quits = 0,
    .has_render3d = 1,
    .has_quit = 0,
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

/* Optional memory-card chunk store: fixed 2 KB aligned slots in chunks.bin (cwd then host0). */
#define PSP_CHUNK_SLOTS 1024u
int hal_chunk_store_read(unsigned int levelSeed, unsigned int key, void *buf, int cap)
{
    static const char *paths[2] = { "chunks.bin", "host0:/chunks.bin" };
    if ((buf == NULL) || (cap <= 0)) return -1;
    unsigned long off = (unsigned long)hal_chunk_slot_index(levelSeed, key, PSP_CHUNK_SLOTS) * HAL_CHUNK_SLOT_BYTES;
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "rb");
        if (f == NULL) continue;
        if (fseek(f, (long)off, SEEK_SET) != 0) { fclose(f); continue; }
        int n = (int)fread(buf, 1, (size_t)cap, f);
        fclose(f);
        if (n > 0) return n;
    }
    return -1;
}

int hal_chunk_store_write(unsigned int levelSeed, unsigned int key, const void *buf, int len)
{
    static const char *paths[2] = { "chunks.bin", "host0:/chunks.bin" };
    if ((buf == NULL) || (len <= 0) || (len > HAL_CHUNK_SLOT_BYTES)) return -1;
    unsigned long off = (unsigned long)hal_chunk_slot_index(levelSeed, key, PSP_CHUNK_SLOTS) * HAL_CHUNK_SLOT_BYTES;
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "r+b");
        if (f == NULL) f = fopen(paths[i], "wb+");
        if (f == NULL) continue;
        if (fseek(f, (long)off, SEEK_SET) != 0) { fclose(f); continue; }
        int n = (int)fwrite(buf, 1, (size_t)len, f);
        fclose(f);
        if (n == len) return 0;
    }
    return -1;
}

void hal_chunk_store_flush(void) { }

/* Sparse delta journal (direct-indexed per-room records). */
static unsigned int hal_delta_crc(const unsigned char *p, int n)
{
    unsigned int crc = 0xFFFFFFFFu;
    for (int i = 0; i < n; i++)
    {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (unsigned int)(-(int)(crc & 1u)));
    }
    return ~crc;
}
static void hal_delta_header(unsigned char *h, unsigned int tag)
{
    h[0] = 'C'; h[1] = 'V'; h[2] = 'D'; h[3] = 'L';
    h[4] = 1; h[5] = 0; h[6] = 0; h[7] = 0;
    h[8] = (unsigned char)(tag & 0xFFu); h[9] = (unsigned char)((tag >> 8) & 0xFFu);
    h[10] = (unsigned char)((tag >> 16) & 0xFFu); h[11] = (unsigned char)((tag >> 24) & 0xFFu);
    h[12] = (unsigned char)(HAL_DELTA_SLOTS & 0xFFu);
    h[13] = (unsigned char)((HAL_DELTA_SLOTS >> 8) & 0xFFu);
    h[14] = (unsigned char)((HAL_DELTA_SLOTS >> 16) & 0xFFu);
    h[15] = (unsigned char)((HAL_DELTA_SLOTS >> 24) & 0xFFu);
}

#define PSP_DELTA_PATHS { "deltas.dat", "host0:/deltas.dat" }
int hal_delta_read(unsigned int tag, unsigned int roomIdx, void *buf, int cap)
{
    static const char *paths[2] = PSP_DELTA_PATHS;
    if ((buf == NULL) || (cap < HAL_DELTA_PAYLOAD_BYTES) || (roomIdx >= HAL_DELTA_SLOTS)) return -1;
    unsigned char hdr[HAL_DELTA_HEADER_BYTES], rec[HAL_DELTA_RECORD_BYTES];
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "rb");
        if (f == NULL) continue;
        int ok = (fread(hdr, 1, sizeof(hdr), f) == sizeof(hdr));
        if (ok) ok = (hdr[0] == 'C' && hdr[1] == 'V' && hdr[2] == 'D' && hdr[3] == 'L' && hdr[4] == 1);
        unsigned int htag = (unsigned int)hdr[8] | ((unsigned int)hdr[9] << 8) |
                            ((unsigned int)hdr[10] << 16) | ((unsigned int)hdr[11] << 24);
        if (ok) ok = (htag == tag);
        if (ok)
        {
            long off = (long)HAL_DELTA_HEADER_BYTES + (long)roomIdx * HAL_DELTA_RECORD_BYTES;
            ok = (fseek(f, off, SEEK_SET) == 0) && (fread(rec, 1, sizeof(rec), f) == sizeof(rec));
        }
        if (ok)
        {
            unsigned int crc = (unsigned int)rec[64] | ((unsigned int)rec[65] << 8) |
                               ((unsigned int)rec[66] << 16) | ((unsigned int)rec[67] << 24);
            ok = (rec[0] == 1) && (crc == hal_delta_crc(rec, 64));
        }
        fclose(f);
        if (ok) { memcpy(buf, rec + 1, HAL_DELTA_PAYLOAD_BYTES); return HAL_DELTA_PAYLOAD_BYTES; }
    }
    return -1;
}
int hal_delta_write(unsigned int tag, unsigned int roomIdx, const void *buf, int len)
{
    static const char *paths[2] = PSP_DELTA_PATHS;
    if ((buf == NULL) || (len < HAL_DELTA_PAYLOAD_BYTES) || (roomIdx >= HAL_DELTA_SLOTS)) return -1;
    unsigned char hdr[HAL_DELTA_HEADER_BYTES], rec[HAL_DELTA_RECORD_BYTES];
    hal_delta_header(hdr, tag);
    rec[0] = 1;
    memcpy(rec + 1, buf, HAL_DELTA_PAYLOAD_BYTES);
    unsigned int crc = hal_delta_crc(rec, 64);
    rec[64] = (unsigned char)(crc & 0xFFu); rec[65] = (unsigned char)((crc >> 8) & 0xFFu);
    rec[66] = (unsigned char)((crc >> 16) & 0xFFu); rec[67] = (unsigned char)((crc >> 24) & 0xFFu);
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "r+b");
        if (f == NULL) f = fopen(paths[i], "wb+");
        if (f == NULL) continue;
        long off = (long)HAL_DELTA_HEADER_BYTES + (long)roomIdx * HAL_DELTA_RECORD_BYTES;
        int ok = (fseek(f, 0, SEEK_SET) == 0) && (fwrite(hdr, 1, sizeof(hdr), f) == sizeof(hdr));
        if (ok) ok = (fseek(f, off, SEEK_SET) == 0) && (fwrite(rec, 1, sizeof(rec), f) == sizeof(rec));
        if (ok) fflush(f);
        fclose(f);
        if (ok) return 0;
    }
    return -1;
}


void hal_profile_reset(void) { PspCountersReset(); }
void hal_profile_dump(const char *tag, int frame) { PspCountersDump(tag, frame); }
double hal_swap_ms_total(void) { return PspCountersSwapSeconds()*1000.0; }
unsigned int hal_swap_calls(void) { return PspCountersSwapCalls(); }
