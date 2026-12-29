#ifndef CAVE_RENDER3D_H
#define CAVE_RENDER3D_H

#include "core.h"

int  render3d_available(void);
int  render3d_init(void);
void render3d_shutdown(void);
void render3d_set_enabled(int on);
int  render3d_is_enabled(void);
int  render3d_is_active(void);

/* Return 1 when the 3D scene path drew the frame (sprint-016/017); 0 means the caller
 * must draw the existing 2D path. Sprint-015 keeps both stubs returning 0. */
int  render3d_render_title(float t, int frame);
int  render3d_render_gameplay(float t, int frame);

#endif /* CAVE_RENDER3D_H */
