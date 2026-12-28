#ifndef CAVE_CAMERA_H
#define CAVE_CAMERA_H

#include "core.h"
#include "state.h"

#if CAVE_ZOOM
extern const float ZOOM_PRESETS[CAVE_ZOOM_NUM_PRESETS];
#endif

float view_pixel_scale(void);
float cam_smooth_damp(float cur, float target, float *vel, float smoothTime, float dt);
void camera_apply_render(float alpha);
void updateCamera(float dt);
Camera2D makeCaveCam(void);
void updateZoom(const CaveInput *in, float dt);
void render_prev_snapshot(void);
void render_prepare(float alpha, int interp);
float snap_world_px(float v);
#endif /* CAVE_CAMERA_H */
