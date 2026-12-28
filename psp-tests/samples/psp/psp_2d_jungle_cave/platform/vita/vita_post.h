#ifndef CAVE_VITA_POST_H
#define CAVE_VITA_POST_H

#include "raylib.h"

int vita_post_init(void);
int vita_post_active(void);
int vita_post_native_active(void);
void vita_post_begin(void);
void vita_post_end(void);
void vita_post_resume_scene(void);
void vita_post_shutdown(void);

#endif
