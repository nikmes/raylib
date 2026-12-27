#ifndef CAVE_PLAYOS_COMPAT_H
#define CAVE_PLAYOS_COMPAT_H

#include "raylib.h"
#include <playos/playos.h>

#define PSP_TEXTURE_5650  0
#define PSP_TEXTURE_5551  1
#define PSP_TEXTURE_4444  2
#define PSP_TEXTURE_8888  3
#define PSP_TEXTURE_AUTO  4

#define PSP_MODULE_INFO(name, attr, major, minor) extern int cave_playos_psp_module_info_dummy
#define PSP_MAIN_THREAD_ATTR(attr) extern int cave_playos_psp_main_thread_attr_dummy

void PSP_SetTextureFormat(int format);
void PSP_SetVsync(int enable);
int PSP_TextCacheCreate(Font font, const char *text, Vector2 position, float fontSize,
                        float spacing, Color tint);
int PSP_TextCacheReplay(int id);

Camera2D cave_playos_screen_camera(void);
Camera2D cave_playos_world_camera(Vector2 target, float zoom);
float cave_playos_video_scale(void);
float cave_playos_video_x(void);
float cave_playos_video_y(void);
void cave_playos_screen_bounds(float *x0, float *y0, float *x1, float *y1);

/* logical surface override used while rendering into the CAVE_POST scene RT
 * (0, 0 restores the real window size) */
void cave_playos_surface_override(int w, int h);

void cave_playos_save_path(char *buf, int size);
void cave_playos_log_startup(void);
void cave_playos_set_pacing(int vsync);
int cave_playos_pacing_target(void);
int cave_playos_quit_requested(void);
void cave_playos_install_signals(void);

/* optional PlayOS post-process shader pass (CAVE_POST=1): scene -> 480x272 RT ->
 * shader upscale to the window (bloom + grade + vignette) */
int cave_playos_post_init(void);
int cave_playos_post_active(void);
void cave_playos_post_begin(void);
void cave_playos_post_end(void);
void cave_playos_post_resume_scene(void);
void cave_playos_post_shutdown(void);

#endif
