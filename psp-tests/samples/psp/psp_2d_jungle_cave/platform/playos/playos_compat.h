#ifndef CAVE_PLAYOS_COMPAT_H
#define CAVE_PLAYOS_COMPAT_H

#include "raylib.h"
#include <playos/playos.h>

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
int cave_playos_post_native_active(void);
void cave_playos_post_begin(void);
void cave_playos_post_end(void);
void cave_playos_post_resume_scene(void);
void cave_playos_post_shutdown(void);

#endif
