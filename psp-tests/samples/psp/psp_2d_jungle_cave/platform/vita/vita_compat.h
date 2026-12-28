#ifndef CAVE_VITA_COMPAT_H
#define CAVE_VITA_COMPAT_H

#include "raylib.h"
#include "v2d.h"

void PSP_SetVsync(int enable);

Camera2D vita_screen_camera(void);
void vita_save_path(char *buf, int size);

#endif
