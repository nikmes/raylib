#include "vita_compat.h"
#include "vita_post.h"

#include <stdio.h>

typedef struct {
    Font font;
    const char *text;
    Vector2 position;
    float fontSize;
    float spacing;
    Color tint;
    int used;
} VitaTextLabel;

static VitaTextLabel s_labels[8];

void PSP_SetTextureFormat(int format)
{
    (void)format;
}

void PSP_SetVsync(int enable)
{
    v2d_set_vblank_interval(enable ? 1 : 0);
}

int PSP_TextCacheCreate(Font font, const char *text, Vector2 position, float fontSize,
                        float spacing, Color tint)
{
    for (int i = 0; i < 8; i++) {
        if (s_labels[i].used) continue;
        s_labels[i].used = 1;
        s_labels[i].font = font;
        s_labels[i].text = text;
        s_labels[i].position = position;
        s_labels[i].fontSize = fontSize;
        s_labels[i].spacing = spacing;
        s_labels[i].tint = tint;
        return i;
    }
    return -1;
}

int PSP_TextCacheReplay(int id)
{
    if (id < 0 || id >= 8 || !s_labels[id].used) return 0;
    DrawTextEx(s_labels[id].font, s_labels[id].text, s_labels[id].position,
               s_labels[id].fontSize, s_labels[id].spacing, s_labels[id].tint);
    return 1;
}

Camera2D vita_screen_camera(void)
{
    Camera2D c = { 0 };
    c.offset = (Vector2){ 0.0f, 0.0f };
    c.target = (Vector2){ 0.0f, 0.0f };
    c.rotation = 0.0f;
    /* CAVE_POST renders into a 480x272 logical RT: the screen camera is 1:1 there */
    c.zoom = vita_post_active() ? 1.0f : 2.0f;
    return c;
}

void vita_save_path(char *buf, int size)
{
    if (buf == NULL || size <= 0) return;
    snprintf(buf, (size_t)size, "%s/intothecaves.sav", v2d_user_dir());
}
