#ifndef CAVE_HAL_H
#define CAVE_HAL_H

#include "config.h"
#include "raylib.h"

/* Platform-neutral texture format hint for hal_texture_format(). */
typedef enum {
    CAVE_TEX_5551 = 0,
    CAVE_TEX_8888 = 1
} CaveTexFormat;

/* Platform-neutral point light (matches raylib's PspLight2D layout). */
typedef struct {
    Vector2 position;
    float radius;
    Color color;
} CaveLight;

typedef enum {
    CAVE_LIFECYCLE_NONE = 0,
    CAVE_LIFECYCLE_FOREGROUND,
    CAVE_LIFECYCLE_BACKGROUND,
    CAVE_LIFECYCLE_SUSPEND,
    CAVE_LIFECYCLE_RESUME,
    CAVE_LIFECYCLE_TERMINATE
} CaveLifecycleEvent;

typedef struct {
    int logical_w, logical_h;
    int surface_scale;
    int hd_layers;
    int has_screen_camera;
    int has_post_pass;
    int has_post_shader;
    int has_interp;
    int has_lifecycle;
    int has_save_api;
    int has_chunk_store;
    int has_delta_journal;
    int has_profiling;
    int has_video_bounds;
    int audio_ogg;
    int audio_thunder_synth;
    int hud_fps_wallclock;
    int title_back_quits;
    int has_quit;
    int has_render3d;
    int glow_tex_n;
    int fog_w, fog_h;
    int mist_bands;
} HalCaps;

const HalCaps *hal_caps(void);

/* window + lifecycle */
void hal_window_size(int *w, int *h);
void hal_init(int vsync);
void hal_shutdown(void);
void hal_finalize(void);
void hal_log_startup(void);
void hal_set_pacing(int vsync, int target_hz);
int  hal_pacing_target(void);
int  hal_interp_mode(int vsync);
int  hal_should_quit(void);
int  hal_window_should_close(void);
int  hal_lifecycle_poll(CaveLifecycleEvent *ev);
void hal_request_quit(void);
void hal_poll_input(void);
void hal_idle_tick(void);

/* fps sampling (PlayOS wall-clock, others raylib GetFPS) */
int  hal_sample_fps(void);
void hal_fps_timer_reset(void);

/* display / frame / post */
void     hal_frame_begin(void);
void     hal_frame_end(void);
void     hal_frame_post_draw(int frame);
int      hal_post_active(void);
void     hal_screen_begin(void);
void     hal_screen_end(void);
Camera2D hal_screen_camera(void);
Camera2D hal_world_camera(Vector2 target, float zoom);
void     hal_screen_bounds(float *x0, float *y0, float *x1, float *y1);
float    hal_video_scale(void);
float    hal_view_pixel_scale(void);
void     hal_texture_format(int fmt);

/* lightmap backend */
int  hal_lightmap_init(int downscale);
int  hal_lightmap_ready(void);
void hal_lightmap_info(int *w, int *h, int *downscale, int *fallback);
void hal_lightmap_begin(Color ambient);
void hal_lightmap_draw(const CaveLight *lights, int n);
void hal_lightmap_end(void);
void hal_lightmap_shutdown(void);

/* save I/O (platform write semantics included) */
int hal_save_read(void *buf, int bytes, char *path_out, int path_out_size);
int hal_save_write(const void *buf, int bytes, char *path_out, int path_out_size);

/* optional memory-card chunk cache/store (fixed 2 KB aligned slots) */
#define HAL_CHUNK_SLOT_BYTES 2048
static inline unsigned int hal_chunk_slot_index(unsigned int seed, unsigned int key, unsigned int slots)
{
    unsigned int h = seed ^ (key*0x9E3779B1u);
    h ^= h >> 15;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    return h & (slots - 1u);
}
int  hal_chunk_store_read(unsigned int levelSeed, unsigned int key, void *buf, int cap);
int  hal_chunk_store_write(unsigned int levelSeed, unsigned int key, const void *buf, int len);
void hal_chunk_store_flush(void);

/* sparse delta journal: 16-byte header {magic, version, tag, roomCount} + 68-byte records
 * indexed directly by roomIdx (valid byte + 63 mask bytes + crc32). */
#define HAL_DELTA_HEADER_BYTES 16
#define HAL_DELTA_RECORD_BYTES 68
#define HAL_DELTA_PAYLOAD_BYTES 63
#define HAL_DELTA_SLOTS 1048576u
int  hal_delta_read(unsigned int tag, unsigned int roomIdx, void *buf, int cap);
int  hal_delta_write(unsigned int tag, unsigned int roomIdx, const void *buf, int len);

/* profiling counters */
void   hal_profile_reset(void);
void   hal_profile_dump(const char *tag, int frame);
double hal_swap_ms_total(void);
unsigned int hal_swap_calls(void);

#endif /* CAVE_HAL_H */
