#ifndef CAVE_VITA_COMPAT_H
#define CAVE_VITA_COMPAT_H

#include "raylib.h"
#include "v2d.h"

#define PSP_TEXTURE_5650  0
#define PSP_TEXTURE_5551  1
#define PSP_TEXTURE_4444  2
#define PSP_TEXTURE_8888  3
#define PSP_TEXTURE_AUTO  4

#define PSP_MODULE_INFO(name, attr, major, minor) extern int cave_vita_psp_module_info_dummy
#define PSP_MAIN_THREAD_ATTR(attr) extern int cave_vita_psp_main_thread_attr_dummy

void PSP_SetTextureFormat(int format);
void PSP_SetVsync(int enable);
int PSP_TextCacheCreate(Font font, const char *text, Vector2 position, float fontSize,
                        float spacing, Color tint);
int PSP_TextCacheReplay(int id);

Camera2D vita_screen_camera(void);
void vita_save_path(char *buf, int size);

#endif
