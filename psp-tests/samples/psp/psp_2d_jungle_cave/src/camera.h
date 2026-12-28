#ifndef CAVE_CAMERA_H
#define CAVE_CAMERA_H

#include "core.h"
#include "state.h"

#if CAVE_ZOOM
extern const float ZOOM_PRESETS[CAVE_ZOOM_NUM_PRESETS];
void zoom_apply_preset(int preset);
#endif
/* camera catch-up slack (world px) and conservative jump-height bound (sprint-012 F5) */
#define CAM_CATCHUP_SLACK_X 8.0f
#define CAM_CATCHUP_TOP 20.0f
#define CAM_CATCHUP_BOT 6.0f
#define CAM_JUMP_H ((JUMP_V*JUMP_V)/(2.0f*GRAV))
/* vertical recentre while supported (standing or on rope/ladder): the 16-world-px hero
 * sprite is centred on screen (feet at viewH/2 + 8 world px from the top) so standing on a
 * high platform/climbing a rope shows balanced room above and below */
#define CAM_CENTRE_HALF_H 8.0f
#define CAM_CENTRE_RATE 6.0f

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
