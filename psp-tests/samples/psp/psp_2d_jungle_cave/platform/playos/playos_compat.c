/*
 * playos_compat - PSP -> PlayOS compatibility shims for psp_2d_jungle_cave.
 *
 * Screen-space camera scaling: the game is authored in 480x272 logical units; the
 * PlayOS surface is the compositor-assigned fullscreen size (1920x1080 on the Ally).
 * Near-16:9 surfaces fill the screen (1920x1080 -> 4x, 1 logical px cropped top/bottom);
 * other aspect ratios use scale = min(w/480, h/272) with centred letterbox. World camera
 * keeps the logical view at zoom ZOOM * scale with the world target at the centre.
 */
#include "playos_compat.h"

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAVE_LOGICAL_W 480.0f
#define CAVE_LOGICAL_H 272.0f

static volatile sig_atomic_t s_quit = 0;

static void on_stop_signal(int sig)
{
    (void)sig;
    s_quit = 1;
}

void cave_playos_install_signals(void)
{
    signal(SIGTERM, on_stop_signal);
    signal(SIGINT, on_stop_signal);
}

int cave_playos_quit_requested(void)
{
    return s_quit ? 1 : 0;
}

static int s_surfaceW = 0, s_surfaceH = 0;

static void surface_size(int *w, int *h)
{
    int sw = (s_surfaceW > 0)? s_surfaceW : GetScreenWidth();
    int sh = (s_surfaceH > 0)? s_surfaceH : GetScreenHeight();
    if (sw <= 0) sw = 480;
    if (sh <= 0) sh = 272;
    *w = sw;
    *h = sh;
}

void cave_playos_surface_override(int w, int h)
{
    s_surfaceW = (w > 0)? w : 0;
    s_surfaceH = (h > 0)? h : 0;
}

static void video_metrics(float *scale, float *ox, float *oy)
{
    int w = 0, h = 0;
    surface_size(&w, &h);

    float sx = (float)w / CAVE_LOGICAL_W;
    float sy = (float)h / CAVE_LOGICAL_H;
    float fit = (sy < sx) ? sy : sx;
    float fill = (sy > sx) ? sy : sx;
    if (fit <= 0.0f) fit = 1.0f;
    if (fill <= 0.0f) fill = 1.0f;

    /* 480x272 is ~16:9: when filling the screen crops at most ~3 logical px per
     * axis (1920x1080 -> 4.0x integer scale, 1 px cropped top and bottom), fill
     * the whole screen instead of letterboxing. Thin letterbox margins would show
     * adjacent pixel-art texels of the scrolling parallax layers as vertical
     * edge strips. Wide/tall aspect ratios keep the full view letterboxed. */
    float visW = (float)w / fill;
    float visH = (float)h / fill;
    float s = ((CAVE_LOGICAL_W - visW <= 3.0f) && (CAVE_LOGICAL_H - visH <= 3.0f)) ? fill : fit;

    if (scale != NULL) *scale = s;
    if (ox != NULL) *ox = ((float)w - CAVE_LOGICAL_W * s) * 0.5f;
    if (oy != NULL) *oy = ((float)h - CAVE_LOGICAL_H * s) * 0.5f;
}

float cave_playos_video_scale(void)
{
    float s = 1.0f;
    video_metrics(&s, NULL, NULL);
    return s;
}

float cave_playos_video_x(void)
{
    float ox = 0.0f;
    video_metrics(NULL, &ox, NULL);
    return ox;
}

float cave_playos_video_y(void)
{
    float oy = 0.0f;
    video_metrics(NULL, NULL, &oy);
    return oy;
}

/* Visible logical rectangle under the screen camera, including the letterbox
 * margins that the 512-logical-wide backdrop fills. Used to extend the backdrop
 * gradient and lightmap composite so the side margins are lit like the centre. */
void cave_playos_screen_bounds(float *x0, float *y0, float *x1, float *y1)
{
    float s = 1.0f;
    float ox = 0.0f;
    float oy = 0.0f;
    video_metrics(&s, &ox, &oy);
    int w = 0, h = 0;
    surface_size(&w, &h);
    if (x0 != NULL) *x0 = -ox / s;
    if (y0 != NULL) *y0 = -oy / s;
    if (x1 != NULL) *x1 = ((float)w - ox) / s;
    if (y1 != NULL) *y1 = ((float)h - oy) / s;
}

Camera2D cave_playos_screen_camera(void)
{
    float s = 1.0f;
    float ox = 0.0f;
    float oy = 0.0f;
    video_metrics(&s, &ox, &oy);

    Camera2D c = { 0 };
    c.offset = (Vector2){ ox, oy };
    c.target = (Vector2){ 0.0f, 0.0f };
    c.rotation = 0.0f;
    c.zoom = s;
    return c;
}

Camera2D cave_playos_world_camera(Vector2 target, float zoom)
{
    float s = 1.0f;
    float ox = 0.0f;
    float oy = 0.0f;
    video_metrics(&s, &ox, &oy);

    Camera2D c = { 0 };
    c.offset = (Vector2){ ox + CAVE_LOGICAL_W * 0.5f * s, oy + CAVE_LOGICAL_H * 0.5f * s };
    c.target = target;
    c.rotation = 0.0f;
    c.zoom = zoom * s;
    return c;
}





void cave_playos_save_path(char *buf, int size)
{
    if ((buf == NULL) || (size <= 0)) return;
    buf[0] = '\0';
    const char *dir = playos_storage_get_saves_path();
    if ((dir == NULL) || (dir[0] == '\0'))
    {
        TraceLog(LOG_WARNING, "CAVE playos: saves path unavailable");
        return;
    }
    snprintf(buf, (size_t)size, "%s/intothecaves.sav", dir);
}

void cave_playos_log_startup(void)
{
    const char *os = playos_system_os_version();
    const char *device = playos_system_device_model();
    TraceLog(LOG_INFO, "CAVE playos api=%u os=%s device=%s window=%dx%d",
             (unsigned int)playos_system_api_version(),
             (os != NULL) ? os : "?",
             (device != NULL) ? device : "?",
             GetScreenWidth(), GetScreenHeight());
}

#if defined(CAVE_PLAYOS_DEVICE)
/* raylib PLATFORM_PLAYOS opt-in frame pacing: compositor frame callback + absolute
 * deadline (60 Hz = every second vblank on a 120 Hz panel, 120 Hz = every vblank).
 * Exported by libraylib.so.600. */
extern void platform_playos_set_frame_pacing(int enabled, double target_fps);
#endif

#ifndef CAVE_PLAYOS_REFRESH
    #define CAVE_PLAYOS_REFRESH 60
#endif
#ifndef CAVE_INTERP
    #define CAVE_INTERP 0
#endif
#ifndef FRAMES
    #define FRAMES 0
#endif

static int s_pacingTarget = CAVE_PLAYOS_REFRESH;

int cave_playos_pacing_target(void)
{
    return s_pacingTarget;
}

void cave_playos_set_pacing(int vsync)
{
    int target = CAVE_PLAYOS_REFRESH;
    const char *env = getenv("CAVE_REFRESH");
    if (env != NULL)
    {
        if ((strcmp(env, "60") == 0) || (strcmp(env, "120") == 0))
            target = atoi(env);
    }
#if (FRAMES > 0) || defined(CAVE_TEST) || defined(TITLE_TEST) || !CAVE_INTERP
    /* test/soak arms run one logic tick per loop iteration, and an interpolation-less
     * build cannot present above 60 Hz without running logic faster: keep 60 Hz pacing */
    target = 60;
#endif
    s_pacingTarget = target;
#if defined(CAVE_PLAYOS_DEVICE)
    platform_playos_set_frame_pacing(vsync ? 1 : 0, (double)target);
    SetTargetFPS(0);
#else
    SetTargetFPS(vsync ? target : 0);
#endif
    TraceLog(LOG_INFO, "PACING target=%d vsync=%d mode=%s",
             target, vsync,
             (!vsync)? "uncapped" : ((target > 60)? "interp120" : "logic60"));
}

/* ------------------------------------------------------------------------------------------
 * Optional PlayOS post-process pass (CAVE_POST=1, CMake option, default OFF).
 * The scene is rendered into a 480x272 render target; the lightmap pass temporarily binds
 * its own RT and re-binds the scene RT afterwards (single-level BeginTextureMode allows
 * sequential target switches; FBO content persists). The scene RT is then drawn to the
 * window with a GLSL 330 fragment shader (translated to ES 3.00 on the PlayOS ES3 backend):
 * soft bloom + slight contrast lift + gentle vignette.
 * ---------------------------------------------------------------------------------------- */
#if CAVE_POST
typedef struct {
    RenderTexture2D scene;
    Shader shader;
    int ready;
    int native;
    int rtW, rtH;
} PlayosPostState;

static PlayosPostState s_post;

static const char *POST_FS =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "in vec4 fragColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec2 texSize;\n"
    "out vec4 finalColor;\n"
    "void main()\n"
    "{\n"
    "    vec2 uv = fragTexCoord;\n"
    "    vec3 c = texture(texture0, uv).rgb;\n"
    "    vec2 px = 1.0 / texSize;\n"
    "    vec3 bl = vec3(0.0);\n"
    "    for (int i = 0; i < 8; i++)\n"
    "    {\n"
    "        float ang = float(i) * 0.7853981634;\n"
    "        vec2 off = vec2(cos(ang), sin(ang)) * px * 2.5;\n"
    "        vec3 sm = texture(texture0, uv + off).rgb;\n"
    "        bl += max(sm - vec3(0.50), vec3(0.0));\n"
    "    }\n"
    "    bl /= 8.0;\n"
    "    c += bl * 0.55;\n"
    "    c = pow(max(c, vec3(0.0)), vec3(0.96));\n"
    "    vec2 q = uv * 2.0 - 1.0;\n"
    "    float v = smoothstep(0.65, 1.35, length(vec2(q.x * 0.85, q.y)));\n"
    "    c *= 1.0 - 0.28 * v;\n"
    "    finalColor = vec4(c, 1.0) * fragColor;\n"
    "}\n";

int cave_playos_post_init(void)
{
    if (s_post.ready) return 1;
    s_post.native = 0;
    {
        int ww = GetScreenWidth(), wh = GetScreenHeight();
        if (ww <= 0) ww = (int)CAVE_LOGICAL_W;
        if (wh <= 0) wh = (int)CAVE_LOGICAL_H;
#if CAVE_POST_NATIVE
        if ((ww != (int)CAVE_LOGICAL_W) || (wh != (int)CAVE_LOGICAL_H))
        {
            s_post.scene = LoadRenderTexture(ww, wh);
            if (IsRenderTextureValid(s_post.scene) && (s_post.scene.texture.id != 0))
                s_post.native = 1;
            else
            {
                if ((s_post.scene.id != 0) || (s_post.scene.texture.id != 0))
                    UnloadRenderTexture(s_post.scene);
                memset(&s_post.scene, 0, sizeof(s_post.scene));
                s_post.scene = LoadRenderTexture((int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H);
            }
        }
        else
#endif
        {
            s_post.scene = LoadRenderTexture((int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H);
        }
    }
    s_post.rtW = (s_post.scene.texture.width > 0) ? s_post.scene.texture.width : (int)CAVE_LOGICAL_W;
    s_post.rtH = (s_post.scene.texture.height > 0) ? s_post.scene.texture.height : (int)CAVE_LOGICAL_H;
    s_post.shader = LoadShaderFromMemory(NULL, POST_FS);
    s_post.ready = (IsRenderTextureValid(s_post.scene) && (s_post.scene.texture.id != 0) &&
                    (s_post.shader.id != 0)) ? 1 : 0;
    if (s_post.ready)
    {
        if (s_post.scene.texture.id != 0)
        {
            SetTextureWrap(s_post.scene.texture, TEXTURE_WRAP_CLAMP);
            SetTextureFilter(s_post.scene.texture, TEXTURE_FILTER_POINT);
        }
        /* keep the bloom radius in logical pixels (2.5 px at 480x272) at any RT size */
        float ts[2] = { CAVE_LOGICAL_W, CAVE_LOGICAL_H };
        SetShaderValue(s_post.shader, GetShaderLocation(s_post.shader, "texSize"), ts, SHADER_UNIFORM_VEC2);
    }
    TraceLog(LOG_INFO, "POST scene %dx%d logical=%dx%d native=%d shader=%d ready=%d",
             s_post.rtW, s_post.rtH, (int)CAVE_LOGICAL_W, (int)CAVE_LOGICAL_H,
             s_post.native, (s_post.shader.id != 0)? 1 : 0, s_post.ready);
    return s_post.ready;
}

int cave_playos_post_active(void)
{
    return s_post.ready;
}

int cave_playos_post_native_active(void)
{
    return (s_post.ready && s_post.native) ? 1 : 0;
}

void cave_playos_post_begin(void)
{
    if (!s_post.ready) return;
    cave_playos_surface_override(s_post.rtW, s_post.rtH);
    BeginTextureMode(s_post.scene);
    ClearBackground((Color){ 5, 7, 12, 255 });
}

void cave_playos_post_resume_scene(void)
{
    if (!s_post.ready) return;
    cave_playos_surface_override(s_post.rtW, s_post.rtH);
    BeginTextureMode(s_post.scene);
}

void cave_playos_post_end(void)
{
    if (!s_post.ready) return;
    EndTextureMode();
    cave_playos_surface_override(0, 0);
    float tw = (float)s_post.scene.texture.width;
    float th = (float)s_post.scene.texture.height;
    if (s_post.native)
    {
        /* native RT is already the window image: exact 1:1 blit, same flip convention as
         * the 480 path ({0,0,tw,-th}); the bounds formula would use fractional 1080/272 */
        int w = 0, h = 0;
        surface_size(&w, &h);
        Rectangle src = { 0.0f, 0.0f, tw, -th };
        Rectangle dst = { 0.0f, 0.0f, (float)w, (float)h };
        BeginShaderMode(s_post.shader);
        DrawTexturePro(s_post.scene.texture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        EndShaderMode();
        return;
    }
    float x0 = 0.0f, y0 = 0.0f, x1 = CAVE_LOGICAL_W, y1 = CAVE_LOGICAL_H;
    cave_playos_screen_bounds(&x0, &y0, &x1, &y1);
    float s = cave_playos_video_scale();
    float ox = cave_playos_video_x();
    float oy = cave_playos_video_y();
    Rectangle src = { x0*tw/CAVE_LOGICAL_W, (CAVE_LOGICAL_H - y1)*th/CAVE_LOGICAL_H,
                      (x1 - x0)*tw/CAVE_LOGICAL_W, -(y1 - y0)*th/CAVE_LOGICAL_H };
    Rectangle dst = { ox + x0*s, oy + y0*s, (x1 - x0)*s, (y1 - y0)*s };
    BeginShaderMode(s_post.shader);
    DrawTexturePro(s_post.scene.texture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    EndShaderMode();
}

void cave_playos_post_shutdown(void)
{
    if (s_post.shader.id != 0) UnloadShader(s_post.shader);
    if (s_post.scene.id != 0) UnloadRenderTexture(s_post.scene);
    cave_playos_surface_override(0, 0);
    memset(&s_post, 0, sizeof(s_post));
}
#else
int cave_playos_post_init(void) { return 0; }
int cave_playos_post_active(void) { return 0; }
int cave_playos_post_native_active(void) { return 0; }
void cave_playos_post_begin(void) { }
void cave_playos_post_end(void) { }
void cave_playos_post_resume_scene(void) { }
void cave_playos_post_shutdown(void) { }
#endif
