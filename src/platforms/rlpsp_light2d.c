/*
 * rlpsp_light2d.c - opt-in 2D light-map effects for the PSP backend (P7-S7, sprint 133).
 *
 * Kept in platforms/ so raylib core stays untouched. The lightmap is a half-resolution
 * colour-only FBO; lights are drawn additively into it, then the target is multiplied over
 * the screen with the driver's Cd*Cs blend pair. Without FBO support the same falloff
 * texture is drawn additively straight to the screen.
 *
 * P7-S13 (sprint 151): batched light run + culling (RLPSP_LIGHT2D_BATCH), lazy pass begin and
 * identity-ambient skip (RLPSP_LIGHT2D_SKIP), partial composite scissor (RLPSP_LIGHT2D_SCISSOR),
 * and the baked static light layer (PspLight2DBake; a same-size re-bake reuses the existing
 * colour target so the driver never recycles a used FBO/texture id).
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
    #define RLPSP_LIGHT2D_PINNED_COMPOSITE 1
#endif
#ifndef RLPSP_LIGHT2D_BATCH
    #define RLPSP_LIGHT2D_BATCH 0
#endif
#ifndef RLPSP_LIGHT2D_SKIP
    #define RLPSP_LIGHT2D_SKIP 0
#endif
#ifndef RLPSP_LIGHT2D_SCISSOR
    #define RLPSP_LIGHT2D_SCISSOR 0
#endif
#if RLPSP_LIGHT2D_PINNED_COMPOSITE && defined(PSP_BATCH) && (PSP_BATCH == 1)
    #include "rlpsp_2d.h"
#endif

static PspLight2DTarget *activeTarget = NULL;
static const PspLight2DBake *activeBake = NULL;
static int activeMode = 0;          // 0 = idle, 1 = lightmap FBO, 2 = additive fallback
static int activePending = 0;       // P7-S13: Begin deferred until first light or End
static int activeAmbientWhite = 0;  // ambient RGB is (255,255,255): multiply identity
static Color activeAmbient = { 0 };
static int activeHasLights = 0;
static float activeMinX, activeMinY, activeMaxX, activeMaxY;

static void beginLight2DPass(PspLight2DTarget *target, Color ambient, int mode)
{
    if (mode == 1)
    {
        rlDrawRenderBatchActive();
        BeginTextureMode(target->rt);
        ClearBackground(ambient);
        rlSetBlendMode(RL_BLEND_ADDITIVE);
    }
    else
    {
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ADDITIVE);
    }
}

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

// Draw the valid lights of `lights` into the current target. targetScaled = 1 for the FBO
// target (positions divided by downscale, bounds in target pixels), 0 for the direct-screen
// fallback. Returns the number of lights emitted and optionally their union bounds in the
// same coordinate space. Batching uses the pinned 2D sprite entry (same 24-byte vertices and
// UV math as DrawTexturePro's unrotated fast path) with target-bounds culling.
static int drawLightsRun(Texture2D falloff, int targetScaled, int downscale,
                         int boundsW, int boundsH, const PspLight2D *lights, int count,
                         float *outMinX, float *outMinY, float *outMaxX, float *outMaxY)
{
    float inv = targetScaled? (1.0f/(float)downscale) : 1.0f;
    float fw = (float)falloff.width;
    float fh = (float)falloff.height;
    int drawn = 0;
    float mnx = 0.0f, mny = 0.0f, mxx = 0.0f, mxy = 0.0f;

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

#if RLPSP_LIGHT2D_BATCH
        if ((x + s <= 0.0f) || (x >= (float)boundsW) || (y + s <= 0.0f) || (y >= (float)boundsH)) continue;
#endif

        if (drawn == 0)
        {
            mnx = x; mny = y; mxx = x + s; mxy = y + s;
        }
        else
        {
            if (x < mnx) mnx = x;
            if (y < mny) mny = y;
            if (x + s > mxx) mxx = x + s;
            if (y + s > mxy) mxy = y + s;
        }

#if RLPSP_LIGHT2D_BATCH && defined(RLPSP_BATCH_ENABLED)
        // Same sprite pair DrawTexturePro's unrotated fast path emits, in one batched run:
        // the first light settles the texture/mode and the rest append to the same run.
        rlpspDrawQuad(falloff.id, 0.0f, 0.0f, fw, fh, fw, fh,
                      x, y, x + s, y + s, c.r, c.g, c.b, c.a);
        drawn++;
#else
        (void)fw; (void)fh;
        DrawTexturePro(falloff, (Rectangle){ 0.0f, 0.0f, fw, fh },
                       (Rectangle){ x, y, s, s }, (Vector2){ 0.0f, 0.0f }, 0.0f, c);
        drawn++;
#endif
    }

    if ((drawn > 0) && (outMinX != NULL))
    {
        *outMinX = mnx; *outMinY = mny; *outMaxX = mxx; *outMaxY = mxy;
    }
    return drawn;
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

static int createColorTarget(RenderTexture2D *rt, int width, int height, int fmt)
{
    memset(rt, 0, sizeof(*rt));

    unsigned int fbo = rlLoadFramebuffer();
    if (fbo == 0) return 0;

    unsigned int tex;
    if (fmt == 1)
    {
        int prevFormat = PSP_GetTextureFormat();
        PSP_SetTextureFormat(PSP_TEXTURE_5650);
        tex = rlLoadTexture(NULL, width, height, RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5, 1);
        PSP_SetTextureFormat(prevFormat);
    }
    else
    {
        tex = rlLoadTexture(NULL, width, height, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    }
    if (tex == 0)
    {
        rlUnloadFramebuffer(fbo);
        return 0;
    }

    rlFramebufferAttach(fbo, tex, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(fbo))
    {
        rlUnloadTexture(tex);
        rlUnloadFramebuffer(fbo);
        return 0;
    }

    rt->id = fbo;
    rt->texture.id = tex;
    rt->texture.width = width;
    rt->texture.height = height;
    rt->texture.format = (fmt == 1)? PIXELFORMAT_UNCOMPRESSED_R5G6B5
                                  : PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    rt->texture.mipmaps = 1;
    return 1;
}

int rlpspBakeLight2D(PspLight2DBake *bake, const PspLight2DTarget *target, Color ambient,
                     const PspLight2D *staticLights, int staticCount)
{
    if (bake == NULL) return 0;
    if (activeTarget != NULL) return 0;
    if ((target == NULL) || (staticCount < 0) ||
        ((staticLights == NULL) && (staticCount > 0))) return 0;
    if (!target->ready || (target->rt.id == 0) || (target->falloff.id == 0)) return 0;

    int reuse = bake->ready && (bake->rt.id != 0) && (bake->rt.texture.id != 0) &&
                (bake->width == target->width) && (bake->height == target->height) &&
                (bake->downscale == target->downscale) && (bake->format == target->format);

    if (!reuse)
    {
        if ((bake->rt.id != 0) || (bake->rt.texture.id != 0)) rlpspUnloadLight2DBake(bake);
        memset(bake, 0, sizeof(*bake));

        RenderTexture2D rt;
        if (!createColorTarget(&rt, target->width, target->height, target->format)) return 0;

        bake->rt = rt;
        bake->width = target->width;
        bake->height = target->height;
        bake->downscale = target->downscale;
        bake->format = target->format;
    }
    bake->ready = 0;

    Color clear = { ambient.r, ambient.g, ambient.b, 255 };
    rlDrawRenderBatchActive();
    BeginTextureMode(bake->rt);
    ClearBackground(clear);
    rlSetBlendMode(RL_BLEND_ADDITIVE);
    if (staticCount > 0)
    {
        drawLightsRun(target->falloff, 1, target->downscale, target->width, target->height,
                      staticLights, staticCount, NULL, NULL, NULL, NULL);
    }
    rlDrawRenderBatchActive();
    EndTextureMode();
    rlDrawRenderBatchActive();
    rlSetBlendMode(RL_BLEND_ALPHA);

    bake->ready = 1;
    TraceLog(LOG_INFO, "LIGHT2D bake %dx%d downscale=%d format=%s static=%d fbo=%u tex=%u ready=1",
             bake->width, bake->height, bake->downscale,
             (bake->format == 1)? "5650" : "8888", staticCount,
             bake->rt.id, bake->rt.texture.id);
    return 1;
}

void rlpspUnloadLight2DBake(PspLight2DBake *bake)
{
    if (bake == NULL) return;
    if ((activeBake == bake) && (activeTarget != NULL)) rlpspEndLight2D(activeTarget);
    if (bake->rt.texture.id != 0) rlUnloadTexture(bake->rt.texture.id);
    if (bake->rt.id != 0) rlUnloadFramebuffer(bake->rt.id);
    memset(bake, 0, sizeof(*bake));
}

void rlpspBeginBakedLight2D(PspLight2DTarget *target, const PspLight2DBake *bake, Color ambientFallback)
{
    if ((target == NULL) || (activeTarget != NULL)) return;

    int usable = (target->ready && (target->rt.id != 0) && (target->falloff.id != 0) &&
                  (bake != NULL) && bake->ready && (bake->rt.id != 0) &&
                  (bake->rt.texture.id != 0) && (bake->downscale == target->downscale) &&
                  (bake->format == target->format) && (bake->width == target->width) &&
                  (bake->height == target->height));
    if (!usable)
    {
        rlpspBeginLight2D(target, ambientFallback);
        return;
    }

    activeTarget = target;
    activeBake = bake;
    activeMode = 1;
    activeAmbient = ambientFallback;
    activeAmbientWhite = 0;     // the baked layer covers the full screen; no scissor
    activeHasLights = 0;
    activePending = 0;

    rlDrawRenderBatchActive();
    BeginTextureMode(target->rt);
    ClearBackground(BLACK);             // the additive copy below replaces the target
    rlSetBlendMode(RL_BLEND_ADDITIVE);
#if RLPSP_LIGHT2D_PINNED_COMPOSITE && defined(PSP_BATCH) && (PSP_BATCH == 1)
    {
        Rectangle dst = { 0.0f, 0.0f, (float)target->width, (float)target->height };
        rlpspDrawTextureQuadsEx(bake->rt.texture, NULL, &dst, NULL, 1, WHITE);
    }
#else
    DrawTexturePro(bake->rt.texture,
                   (Rectangle){ 0.0f, 0.0f, (float)bake->rt.texture.width, (float)bake->rt.texture.height },
                   (Rectangle){ 0.0f, 0.0f, (float)target->width, (float)target->height },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    rlDrawRenderBatchActive();
#endif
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

    int mode = 0;
    if (target->ready && (target->rt.id != 0)) mode = 1;
    else if (target->falloff.id != 0) mode = 2;
    else return;

    activeTarget = target;
    activeMode = mode;
    activeAmbient = ambient;
    activeAmbientWhite = (ambient.r == 255) && (ambient.g == 255) && (ambient.b == 255);
    activeHasLights = 0;
    activePending = 0;

#if RLPSP_LIGHT2D_SKIP
    activePending = 1;
#else
    beginLight2DPass(target, ambient, mode);
#endif
}

void rlpspDrawLight2D(PspLight2DTarget *target, const PspLight2D *lights, int count)
{
    if ((target == NULL) || (target != activeTarget) || (lights == NULL) || (count <= 0)) return;
    if (target->falloff.id == 0) return;

    if (activePending)
    {
        beginLight2DPass(target, activeAmbient, activeMode);
        activePending = 0;
    }

    int fbo = (activeMode == 1);
    int boundsW = fbo? target->width : GetScreenWidth();
    int boundsH = fbo? target->height : GetScreenHeight();
    float lx0 = 0.0f, ly0 = 0.0f, lx1 = 0.0f, ly1 = 0.0f;
    int drawn = drawLightsRun(target->falloff, fbo, target->downscale, boundsW, boundsH,
                              lights, count, &lx0, &ly0, &lx1, &ly1);

    if (drawn > 0)
    {
        if (!activeHasLights)
        {
            activeMinX = lx0; activeMinY = ly0; activeMaxX = lx1; activeMaxY = ly1;
        }
        else
        {
            if (lx0 < activeMinX) activeMinX = lx0;
            if (ly0 < activeMinY) activeMinY = ly0;
            if (lx1 > activeMaxX) activeMaxX = lx1;
            if (ly1 > activeMaxY) activeMaxY = ly1;
        }
        activeHasLights = 1;
    }
}

void rlpspEndLight2D(PspLight2DTarget *target)
{
    if ((target == NULL) || (target != activeTarget)) return;

#if RLPSP_LIGHT2D_SKIP
    if (activePending)
    {
        activePending = 0;
        if (activeMode == 1)
        {
            if (activeAmbientWhite)
            {
                // Nothing was drawn and ambient is the multiply identity: the screen is unchanged.
                activeTarget = NULL;
                activeBake = NULL;
                activeMode = 0;
                activeHasLights = 0;
                return;
            }
            beginLight2DPass(target, activeAmbient, activeMode);
        }
        else
        {
            // Fallback with no valid light: no blend/state was changed.
            activeTarget = NULL;
            activeBake = NULL;
            activeMode = 0;
            activeHasLights = 0;
            return;
        }
    }
#endif

    if (activeMode == 1)
    {
        rlDrawRenderBatchActive();
        EndTextureMode();
        rlDrawRenderBatchActive();

        // P7-S7 T1: multiply the target over the screen (Cd * Cs).
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
#if RLPSP_LIGHT2D_SCISSOR
        int useScissor = 0;
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if (activeAmbientWhite && activeHasLights)
        {
            int screenW = GetScreenWidth();
            int screenH = GetScreenHeight();
            float scaleX = (float)screenW/(float)target->width;
            float scaleY = (float)screenH/(float)target->height;
            int x0 = (int)floorf(activeMinX*scaleX) - 2;
            int y0 = (int)floorf(activeMinY*scaleY) - 2;
            int x1 = (int)ceilf(activeMaxX*scaleX) + 2;
            int y1 = (int)ceilf(activeMaxY*scaleY) + 2;
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > screenW) x1 = screenW;
            if (y1 > screenH) y1 = screenH;
            if ((x1 > x0) && (y1 > y0) &&
                ((x0 > 0) || (y0 > 0) || (x1 < screenW) || (y1 < screenH)))
            {
                sx = x0; sy = y0; sw = x1 - x0; sh = y1 - y0;
                rlEnableScissorTest();
                rlScissor(sx, screenH - (sy + sh), sw, sh);
                useScissor = 1;
            }
        }
#endif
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
#if RLPSP_LIGHT2D_SCISSOR
        if (useScissor) rlDisableScissorTest();
#endif
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ALPHA);
    }
    else if (activeMode == 2)
    {
        rlDrawRenderBatchActive();
        rlSetBlendMode(RL_BLEND_ALPHA);
    }

    activeTarget = NULL;
    activeBake = NULL;
    activeMode = 0;
    activePending = 0;
    activeHasLights = 0;
}

#endif // PLATFORM_PSP && GRAPHICS_API_OPENGL_11
