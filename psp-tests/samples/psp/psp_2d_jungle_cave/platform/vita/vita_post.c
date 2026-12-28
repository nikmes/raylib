/*
 * Optional Vita post-process pass (CAVE_POST=1, CMake option, default OFF).
 * Mirrors the PlayOS design (playos_compat.c): the scene is rendered into a 480x272
 * logical render target, the lightmap pass temporarily binds its own RT and resumes the
 * scene RT afterwards (FBO contents persist), and the scene RT is finally blitted 2x to the
 * 960x544 display with v2d_grade_draw (subtle contrast/saturation lift).
 *
 * v2d notes: BeginTextureMode is single-level and nested begins are ignored, so
 * rlpspBeginLight2D() ends the scene RT before binding the lightmap RT and
 * rlpspEndLight2D() resumes it via vita_post_resume_scene(). Render-target textures are
 * top-down and LINEAR, so the final source rect is a plain {0,0,480,272} (no PlayOS flip).
 */
#include "vita_post.h"
#include "vita_compat.h"

#include <string.h>

#ifndef CAVE_POST
    #define CAVE_POST 0
#endif
#ifndef CAVE_POST_NATIVE
    #define CAVE_POST_NATIVE 0
#endif

#define CAVE_LOGICAL_W 480.0f
#define CAVE_LOGICAL_H 272.0f

#if CAVE_POST
typedef struct {
    RenderTexture2D scene;
    int ready;
    int native;
    int rtW, rtH;
} VitaPostState;

static VitaPostState s_post;

int vita_post_init(void)
{
    if (s_post.ready) return 1;
    s_post.native = 0;
#if CAVE_POST_NATIVE
    s_post.scene = LoadRenderTexture((int)(CAVE_LOGICAL_W*2.0f), (int)(CAVE_LOGICAL_H*2.0f));
    if (IsRenderTextureValid(s_post.scene) && (s_post.scene.texture.id != 0))
        s_post.native = 1;
    else
    {
        if ((s_post.scene.id != 0) || (s_post.scene.texture.id != 0))
            UnloadRenderTexture(s_post.scene);
        memset(&s_post.scene, 0, sizeof(s_post.scene));
        s_post.scene = LoadRenderTexture((int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H);
    }
#else
    s_post.scene = LoadRenderTexture((int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H);
#endif
    s_post.rtW = (s_post.scene.texture.width > 0) ? s_post.scene.texture.width : (int)CAVE_LOGICAL_W;
    s_post.rtH = (s_post.scene.texture.height > 0) ? s_post.scene.texture.height : (int)CAVE_LOGICAL_H;
    s_post.ready = (IsRenderTextureValid(s_post.scene) &&
                    (s_post.scene.texture.id != 0)) ? 1 : 0;
    if (s_post.ready)
    {
        SetTextureWrap(s_post.scene.texture, TEXTURE_WRAP_CLAMP);
        SetTextureFilter(s_post.scene.texture, TEXTURE_FILTER_POINT);
    }
    TraceLog(LOG_INFO, "POST scene %dx%d logical=%dx%d native=%d ready=%d",
             s_post.rtW, s_post.rtH, (int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H,
             s_post.native, s_post.ready);
    return s_post.ready;
}

int vita_post_active(void)
{
    return s_post.ready;
}

int vita_post_native_active(void)
{
    return (s_post.ready && s_post.native) ? 1 : 0;
}

void vita_post_begin(void)
{
    if (!s_post.ready) return;
    BeginTextureMode(s_post.scene);
    ClearBackground((Color){ 5, 7, 12, 255 });
}

void vita_post_resume_scene(void)
{
    if (!s_post.ready) return;
    BeginTextureMode(s_post.scene);
}

void vita_post_end(void)
{
    if (!s_post.ready) return;
    EndTextureMode();
    V2dGradeParams grade = { 1.02f, 1.05f, 1.10f };
    v2d_grade_draw(s_post.scene.texture,
                   (Rectangle){ 0.0f, 0.0f, (float)s_post.scene.texture.width,
                                (float)s_post.scene.texture.height },
                   (Rectangle){ 0.0f, 0.0f, (float)s_post.rtW, (float)s_post.rtH },
                   &grade);
}

void vita_post_shutdown(void)
{
    if (s_post.scene.id != 0) UnloadRenderTexture(s_post.scene);
    memset(&s_post, 0, sizeof(s_post));
}
#else
int vita_post_init(void) { return 0; }
int vita_post_active(void) { return 0; }
int vita_post_native_active(void) { return 0; }
void vita_post_begin(void) { }
void vita_post_end(void) { }
void vita_post_resume_scene(void) { }
void vita_post_shutdown(void) { }
#endif
