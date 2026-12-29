#include "cave.h"
#include "render3d.h"
#include "hal/hal3d.h"
#include "title3d.h"

/* Runtime 2D/3D render-mode plumbing (sprint-015). 2D stays the default; 3D resources
 * are initialized lazily on the first toggle and every failure falls back to 2D. The
 * actual 3D title/gameplay scene rendering arrives in sprints 016/017. */

#if CAVE_RENDER3D
static int s_render3dInit = 0;
static int s_render3dFailed = 0;
#endif

int render3d_available(void)
{
#if CAVE_RENDER3D
    return (hal_caps()->has_render3d != 0) ? 1 : 0;
#else
    return 0;
#endif
}

int render3d_init(void)
{
#if CAVE_RENDER3D
    if (s_render3dInit) return 1;
    if (!render3d_available() || !hal3d_available())
    {
        TraceLog(LOG_WARNING, "CAVE 3D init failed backend=%s reason=unavailable", CAVE_TARGET_NAME);
        s_render3dFailed = 1;
        return 0;
    }
    if (hal3d_init() <= 0)
    {
        TraceLog(LOG_WARNING, "CAVE 3D init failed backend=%s reason=init", CAVE_TARGET_NAME);
        s_render3dFailed = 1;
        return 0;
    }
    if (!title3d_init())
    {
        TraceLog(LOG_WARNING, "CAVE 3D init failed backend=%s reason=assets", CAVE_TARGET_NAME);
        hal3d_shutdown();
        s_render3dFailed = 1;
        return 0;
    }
    s_render3dInit = 1;
    s_render3dFailed = 0;
    TraceLog(LOG_INFO, "CAVE 3D init ok backend=%s meshes=%d verts=%d tex=%d",
             CAVE_TARGET_NAME, title3d_mesh_count(), title3d_vert_count(), title3d_texture_count());
    return 1;
#else
    return 0;
#endif
}

void render3d_shutdown(void)
{
#if CAVE_RENDER3D
    if (!s_render3dInit) return;
    title3d_shutdown();
    hal3d_shutdown();
    s_render3dInit = 0;
    TraceLog(LOG_INFO, "CAVE 3D shutdown");
#endif
}

void render3d_set_enabled(int on)
{
#if CAVE_RENDER3D
    if (on)
    {
        if (render3d_available() && render3d_init())
        {
            g_ui.render3d = 1;
            TraceLog(LOG_INFO, "CAVE render mode=3d");
        }
        else
        {
            g_ui.render3d = 0;
            TraceLog(LOG_WARNING, "CAVE render mode=2d");
        }
    }
    else
    {
        g_ui.render3d = 0;
        TraceLog(LOG_INFO, "CAVE render mode=2d");
    }
#else
    (void)on;
    g_ui.render3d = 0;
#endif
}

int render3d_is_enabled(void)
{
    return (g_ui.render3d != 0) ? 1 : 0;
}

int render3d_is_active(void)
{
#if CAVE_RENDER3D
    return (g_ui.render3d && s_render3dInit && !s_render3dFailed) ? 1 : 0;
#else
    return 0;
#endif
}

int render3d_render_title(float t, int frame)
{
#if CAVE_RENDER3D
    if (!render3d_is_active()) return 0;
    return title3d_render(t, frame);
#else
    (void)t;
    (void)frame;
    return 0;
#endif
}

int render3d_render_gameplay(float t, int frame)
{
    (void)t;
    (void)frame;
    return 0;
}
