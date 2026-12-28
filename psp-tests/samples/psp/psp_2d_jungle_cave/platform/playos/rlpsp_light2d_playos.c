/*
 * rlpsp_light2d on PlayOS raylib 6.0: same API/semantics as the PSP sample's light2d
 * platform helper. The 480x272 logical screen is downscaled into a 240x136 colour
 * render target, lights are added with a 64x64 radial falloff, then the target is
 * multiplied over the scene under the PlayOS screen camera.
 *
 * PlayOS raylib notes: BeginTextureMode/EndTextureMode are single-level (EndTextureMode
 * restores the window framebuffer and resets the modelview), so the screen camera is
 * re-applied after EndTextureMode. Render-target textures are bottom-up, so the
 * composite samples the RT with a negative-height source rectangle.
 */
#include "platforms/rlpsp_light2d.h"
#include "playos_compat.h"

#include <math.h>
#include <string.h>

#define CAVE_LOGICAL_W 480.0f
#define CAVE_LOGICAL_H 272.0f

#ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 2
#endif

static PspLight2DTarget *s_active;
static int s_fallback;

static void make_falloff(PspLight2DTarget *t)
{
#if CAVE_LIGHT_DOWNSCALE <= 1
    const int n = 128;              /* 480x272 target on PlayOS: finer falloff */
#else
    const int n = 64;
#endif
    Image img = GenImageColor(n, n, (Color){ 255, 255, 255, 0 });
    Color *px = (Color *)img.data;
    if (px != NULL)
    {
        for (int y = 0; y < n; y++)
        {
            for (int x = 0; x < n; x++)
            {
                float dx = ((float)x + 0.5f) / (float)n * 2.0f - 1.0f;
                float dy = ((float)y + 0.5f) / (float)n * 2.0f - 1.0f;
                float d = sqrtf(dx * dx + dy * dy);
                float a = (d >= 1.0f) ? 0.0f : (1.0f - d) * (1.0f - d);
                px[y * n + x] = (Color){ 255, 255, 255, (unsigned char)(a * 255.0f + 0.5f) };
            }
        }
    }
    t->falloff = LoadTextureFromImage(img);
    UnloadImage(img);
    if (t->falloff.id != 0)
    {
        SetTextureFilter(t->falloff, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t->falloff, TEXTURE_WRAP_CLAMP);
    }
}

PspLight2DTarget rlpspLoadLight2DTarget(int downscale)
{
    PspLight2DTarget t;
    memset(&t, 0, sizeof(t));
    if (downscale <= 0) downscale = 2;
    t.downscale = downscale;
    t.width = ((int)CAVE_LOGICAL_W + downscale - 1) / downscale;
    t.height = ((int)CAVE_LOGICAL_H + downscale - 1) / downscale;
    t.format = 0;
    make_falloff(&t);
    t.rt = LoadRenderTexture(t.width, t.height);
    if (IsRenderTextureValid(t.rt) && (t.rt.texture.id != 0))
    {
        SetTextureWrap(t.rt.texture, TEXTURE_WRAP_CLAMP);
        /* native post scene RT upscales the 480x272 lightmap 4x: smooth the light grade */
        SetTextureFilter(t.rt.texture,
                         cave_playos_post_native_active()? TEXTURE_FILTER_BILINEAR
                                                        : TEXTURE_FILTER_POINT);
    }
    t.ready = (IsRenderTextureValid(t.rt) && t.falloff.id != 0) ? 1 : 0;
    TraceLog(LOG_INFO, "LIGHT2D target %dx%d downscale=%d ready=%d fallback=%d",
             t.width, t.height, t.downscale, t.ready, t.ready ? 0 : 1);
    return t;
}

void rlpspUnloadLight2DTarget(PspLight2DTarget *t)
{
    if (t == NULL) return;
    if (s_active == t) rlpspEndLight2D(t);
    if (t->rt.id != 0) UnloadRenderTexture(t->rt);
    if (t->falloff.id != 0) UnloadTexture(t->falloff);
    memset(t, 0, sizeof(*t));
}

void rlpspBeginLight2D(PspLight2DTarget *t, Color ambient)
{
    if ((t == NULL) || (s_active != NULL)) return;
    s_active = t;
    s_fallback = (t->ready && (t->rt.id != 0) && (t->falloff.id != 0)) ? 0 : 1;
    if (s_fallback)
    {
        BeginBlendMode(BLEND_ADDITIVE);
        return;
    }
    BeginTextureMode(t->rt);
    ClearBackground(ambient);
    BeginBlendMode(BLEND_ADDITIVE);
}

void rlpspDrawLight2D(PspLight2DTarget *t, const PspLight2D *lights, int count)
{
    if ((t == NULL) || (t != s_active) || (lights == NULL) || (count <= 0)) return;
    if (t->falloff.id == 0) return;
    float inv = s_fallback ? 1.0f : (1.0f / (float)t->downscale);
    float boundsW = s_fallback ? CAVE_LOGICAL_W : (float)t->width;
    float boundsH = s_fallback ? CAVE_LOGICAL_H : (float)t->height;
    for (int i = 0; i < count; i++)
    {
        float px = lights[i].position.x;
        float py = lights[i].position.y;
        float r = lights[i].radius;
        Color c = lights[i].color;
        if (!isfinite(px) || !isfinite(py) || !isfinite(r) || (r <= 0.0f) || (c.a == 0)) continue;
        float x = (px - r) * inv;
        float y = (py - r) * inv;
        float s = 2.0f * r * inv;
        if (((x + s) <= 0.0f) || (x >= boundsW) || ((y + s) <= 0.0f) || (y >= boundsH)) continue;
        DrawTexturePro(t->falloff,
                       (Rectangle){ 0.0f, 0.0f, (float)t->falloff.width, (float)t->falloff.height },
                       (Rectangle){ x, y, s, s }, (Vector2){ 0.0f, 0.0f }, 0.0f, c);
    }
}

void rlpspEndLight2D(PspLight2DTarget *t)
{
    if ((t == NULL) || (t != s_active)) return;
    if (s_fallback)
    {
        EndBlendMode();
    }
    else
    {
        EndBlendMode();
        EndTextureMode();
        cave_playos_post_resume_scene();
        BeginMode2D(cave_playos_screen_camera());
        BeginBlendMode(BLEND_MULTIPLIED);
        {
            /* multiply only over the visible logical rectangle (full-bleed scaling
             * crops 1 logical px top/bottom on 16:9); the RT is bottom-up, so the
             * clamped source rect starts at the logical bottom row y1 */
            float x0 = 0.0f, y0 = 0.0f, x1 = CAVE_LOGICAL_W, y1 = CAVE_LOGICAL_H;
            cave_playos_screen_bounds(&x0, &y0, &x1, &y1);
            float tw = (float)t->rt.texture.width;
            float th = (float)t->rt.texture.height;
            DrawTexturePro(t->rt.texture,
                           (Rectangle){ x0 * tw / CAVE_LOGICAL_W,
                                        (CAVE_LOGICAL_H - y1) * th / CAVE_LOGICAL_H,
                                        (x1 - x0) * tw / CAVE_LOGICAL_W,
                                        -(y1 - y0) * th / CAVE_LOGICAL_H },
                           (Rectangle){ x0, y0, x1 - x0, y1 - y0 },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        }
        EndBlendMode();
    }
    s_active = NULL;
    s_fallback = 0;
}
