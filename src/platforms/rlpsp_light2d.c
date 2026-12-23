/*
 * rlpsp_light2d.c - opt-in 2D light-map effects for the PSP backend (P7-S7, sprint 133).
 *
 * Kept in platforms/ so raylib core stays untouched. The lightmap is a half-resolution
 * colour-only FBO; lights are drawn additively into it, then the target is multiplied over
 * the screen with the driver's Cd*Cs blend pair. Without FBO support the same falloff
 * texture is drawn additively straight to the screen.
 */

#include "rlpsp_light2d.h"

#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)

#include <math.h>
#include <string.h>

#include "../rlgl.h"
#if defined(RLPSP_NATIVE)
    #include "rlpsp_native_gl.h"
#else
    #include <GL/gl.h>
#endif

#ifndef RLPSP_LIGHT2D_FALLOFF_SIZE
    #define RLPSP_LIGHT2D_FALLOFF_SIZE 64
#endif
#ifndef RLPSP_LIGHT2D_TARGET_5650
    #define RLPSP_LIGHT2D_TARGET_5650 0
#endif
#ifndef RLPSP_LIGHT2D_PINNED_COMPOSITE
    #define RLPSP_LIGHT2D_PINNED_COMPOSITE 0
#endif
#if RLPSP_LIGHT2D_PINNED_COMPOSITE && defined(PSP_BATCH) && (PSP_BATCH == 1)
    #include "rlpsp_2d.h"
#endif

static PspLight2DTarget *activeTarget = NULL;
static int activeMode = 0;      // 0 = idle, 1 = lightmap FBO, 2 = additive fallback

static Texture2D makeFalloffTexture(void)
{
    Texture2D tex = { 0 };
    int size = RLPSP_LIGHT2D_FALLOFF_SIZE;
    Image img = GenImageColor(size, size, (Color){ 255, 255, 255, 0 });

    if (img.data == NULL) return tex;

    Color *px = (Color *)img.data;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            float dx = (x + 0.5f)/size*2.0f - 1.0f;
            float dy = (y + 0.5f)/size*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float a = (d >= 1.0f)? 0.0f : (1.0f - d)*(1.0f - d);
            px[y*size + x] = (Color){ 255, 255, 255, (unsigned char)(a*255.0f + 0.5f) };
        }
    }

    tex = LoadTextureFromImage(img);
    UnloadImage(img);

    if (tex.id != 0)
    {
        SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
    }

    return tex;
}

PspLight2DTarget rlpspLoadLight2DTarget(int downscale)
{
    PspLight2DTarget target;
    memset(&target, 0, sizeof(target));

    if (downscale <= 0) downscale = 2;
    target.downscale = downscale;

    int screenW = GetScreenWidth();
    int screenH = GetScreenHeight();
    target.width = (screenW + downscale - 1)/downscale;
    target.height = (screenH + downscale - 1)/downscale;
    if (target.width < 1) target.width = 1;
    if (target.height < 1) target.height = 1;

    target.falloff = makeFalloffTexture();
    if (target.falloff.id == 0)
    {
        TraceLog(LOG_WARNING, "LIGHT2D: falloff texture creation failed");
        return target;
    }

    unsigned int fbo = rlLoadFramebuffer();
    if (fbo == 0)
    {
        // rlLoadFramebuffer() already logs once when the driver has no FBOs.
        target.ready = 0;
        TraceLog(LOG_INFO, "LIGHT2D target %dx%d downscale=%d format=%s ready=0 (fallback)",
                 target.width, target.height, target.downscale,
                 (target.format == 1)? "5650" : "8888");
        return target;
    }

    unsigned int tex;
#if RLPSP_LIGHT2D_TARGET_5650
    {
        int prevFormat = PSP_GetTextureFormat();
        PSP_SetTextureFormat(PSP_TEXTURE_5650);
        tex = rlLoadTexture(NULL, target.width, target.height,
                            RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5, 1);
        PSP_SetTextureFormat(prevFormat);
        target.format = 1;
    }
#else
    tex = rlLoadTexture(NULL, target.width, target.height,
                        RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    target.format = 0;
#endif
    if (tex == 0)
    {
        rlUnloadFramebuffer(fbo);
        TraceLog(LOG_WARNING, "LIGHT2D: lightmap texture creation failed (%dx%d)",
                 target.width, target.height);
        target.ready = 0;
        return target;
    }

    rlFramebufferAttach(fbo, tex, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(fbo))
    {
        rlUnloadTexture(tex);
        rlUnloadFramebuffer(fbo);
        TraceLog(LOG_WARNING, "LIGHT2D: lightmap framebuffer incomplete (%dx%d)",
                 target.width, target.height);
        target.ready = 0;
        return target;
    }

    target.rt.id = fbo;
    target.rt.texture.id = tex;
    target.rt.texture.width = target.width;
    target.rt.texture.height = target.height;
    target.rt.texture.format = (target.format == 1)? PIXELFORMAT_UNCOMPRESSED_R5G6B5
                                                   : PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    target.rt.texture.mipmaps = 1;
    target.ready = 1;

    TraceLog(LOG_INFO, "LIGHT2D target %dx%d downscale=%d format=%s fbo=%u tex=%u ready=1",
             target.width, target.height, target.downscale,
             (target.format == 1)? "5650" : "8888", fbo, tex);

    return target;
}

void rlpspUnloadLight2DTarget(PspLight2DTarget *target)
{
    if (target == NULL) return;

    if (activeTarget == target) rlpspEndLight2D(target);

    if (target->rt.texture.id != 0) rlUnloadTexture(target->rt.texture.id);
    if (target->rt.id != 0) rlUnloadFramebuffer(target->rt.id);
    if (target->falloff.id != 0) rlUnloadTexture(target->falloff.id);

    memset(target, 0, sizeof(*target));
}

void rlpspBeginLight2D(PspLight2DTarget *target, Color ambient)
{
    if ((target == NULL) || (activeTarget != NULL)) return;

    if (target->ready && (target->rt.id != 0))
    {
        rlDrawRenderBatchActive();
        BeginTextureMode(target->rt);
        ClearBackground(ambient);
        rlSetBlendMode(RL_BLEND_ADDITIVE);
        activeTarget = target;
        activeMode = 1;
    }
    else if (target->falloff.id != 0)
    {
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ADDITIVE);
        activeTarget = target;
        activeMode = 2;
    }
}

void rlpspDrawLight2D(PspLight2DTarget *target, const PspLight2D *lights, int count)
{
    if ((target == NULL) || (target != activeTarget) || (lights == NULL) || (count <= 0)) return;
    if (target->falloff.id == 0) return;

    float inv = (activeMode == 1)? 1.0f/(float)target->downscale : 1.0f;
    float fw = (float)target->falloff.width;
    float fh = (float)target->falloff.height;

    for (int i = 0; i < count; i++)
    {
        float px = lights[i].position.x;
        float py = lights[i].position.y;
        float r = lights[i].radius;
        Color c = lights[i].color;

        if (!isfinite(px) || !isfinite(py) || !isfinite(r) || (r <= 0.0f)) continue;
        if (c.a == 0) continue;

        float x = (px - r)*inv;
        float y = (py - r)*inv;
        float s = 2.0f*r*inv;

        DrawTexturePro(target->falloff,
                       (Rectangle){ 0.0f, 0.0f, fw, fh },
                       (Rectangle){ x, y, s, s },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, c);
    }
}

void rlpspEndLight2D(PspLight2DTarget *target)
{
    if ((target == NULL) || (target != activeTarget)) return;

    if (activeMode == 1)
    {
        rlDrawRenderBatchActive();
        EndTextureMode();
        rlDrawRenderBatchActive();

        // P7-S7 T1: multiply the target over the screen (Cd * Cs).
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
#if RLPSP_LIGHT2D_PINNED_COMPOSITE && defined(PSP_BATCH) && (PSP_BATCH == 1)
        {
            Rectangle src = { 0.0f, 0.0f, (float)target->rt.texture.width,
                              (float)target->rt.texture.height };
            Rectangle dst = { 0.0f, 0.0f, (float)GetScreenWidth(),
                              (float)GetScreenHeight() };
            rlpspDrawTextureQuadsEx(target->rt.texture, &src, &dst, NULL, 1, WHITE);
        }
#else
        DrawTexturePro(target->rt.texture,
                       (Rectangle){ 0.0f, 0.0f, (float)target->rt.texture.width,
                                    (float)target->rt.texture.height },
                       (Rectangle){ 0.0f, 0.0f, (float)GetScreenWidth(),
                                    (float)GetScreenHeight() },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
#endif
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ALPHA);
    }
    else
    {
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ALPHA);
    }

    activeTarget = NULL;
    activeMode = 0;
}

#endif // PLATFORM_PSP && GRAPHICS_API_OPENGL_11
