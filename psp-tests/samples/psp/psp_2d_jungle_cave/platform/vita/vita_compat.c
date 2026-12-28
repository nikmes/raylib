#include "vita_compat.h"
#include "vita_post.h"

#include <stdio.h>

void PSP_SetVsync(int enable)
{
    v2d_set_vblank_interval(enable ? 1 : 0);
}





Camera2D vita_screen_camera(void)
{
    Camera2D c = { 0 };
    c.offset = (Vector2){ 0.0f, 0.0f };
    c.target = (Vector2){ 0.0f, 0.0f };
    c.rotation = 0.0f;
    /* CAVE_POST 480x272 logical RT: 1:1 screen camera; native 960x544 RT and direct: 2x */
    c.zoom = (vita_post_active() && !vita_post_native_active()) ? 1.0f : 2.0f;
    return c;
}

void vita_save_path(char *buf, int size)
{
    if (buf == NULL || size <= 0) return;
    snprintf(buf, (size_t)size, "%s/intothecaves.sav", v2d_user_dir());
}
