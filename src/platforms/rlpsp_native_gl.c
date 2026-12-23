/*
 * rlpsp_native_gl.c - P10-S47 (N1/T3): the GL names core still calls, routed to the driver.
 *
 * The batcher's flush (platforms/rcore_psp.c) sets client arrays and calls glDrawArrays; the
 * pinned 2D path calls glBindTexture and the enable/disable pair. Under RLPSP_NATIVE those
 * names map here instead of to libGL, and each body is the driver call the GL entry point
 * would have made. The draw flushes the GUM matrix stack first: sceGum* only sends dirty
 * matrices when asked, and the driver's native draw does not upload its own.
 */
#include <pspgum.h>

#include "raylib.h"
#include "pspgu_native.h"
#include "rl_native_math.h"
#include "rlpsp_native_gl.h"

#ifndef RLPSP_STATE_CACHE
    #define RLPSP_STATE_CACHE 0
#endif

// P7-S11: compact native state block. Disabled by default (control = direct driver calls).
static struct {
    int valid;
    int enableBlend, enableDepth, enableCull, enableScissor, enableTexture;
    GLenum blendS, blendD;
    GLuint boundTex;
} rlnState;

void rlnStateInvalidate(void)
{
    rlnState.valid = 0;
}

static void rlnStateEnsure(void)
{
    if (!rlnState.valid)
    {
        rlnState.valid = 1;
        rlnState.enableBlend = -1; rlnState.enableDepth = -1; rlnState.enableCull = -1;
        rlnState.enableScissor = -1; rlnState.enableTexture = -1;
        rlnState.blendS = 0; rlnState.blendD = 0;
        rlnState.boundTex = 0xFFFFFFFFu;
    }
}

void rlnGlEnable(GLenum cap)
{
#if RLPSP_STATE_CACHE
    rlnStateEnsure();
    int *p = NULL;
    switch (cap) {
        case GL_BLEND: p = &rlnState.enableBlend; break;
        case GL_DEPTH_TEST: p = &rlnState.enableDepth; break;
        case GL_CULL_FACE: p = &rlnState.enableCull; break;
        case GL_SCISSOR_TEST: p = &rlnState.enableScissor; break;
        case GL_TEXTURE_2D: p = &rlnState.enableTexture; break;
        default: break;
    }
    if (p && (*p == 1)) return;
    if (p) *p = 1;
#endif
    pspguNativeEnable(cap);
}
void rlnGlDisable(GLenum cap)
{
#if RLPSP_STATE_CACHE
    rlnStateEnsure();
    int *p = NULL;
    switch (cap) {
        case GL_BLEND: p = &rlnState.enableBlend; break;
        case GL_DEPTH_TEST: p = &rlnState.enableDepth; break;
        case GL_CULL_FACE: p = &rlnState.enableCull; break;
        case GL_SCISSOR_TEST: p = &rlnState.enableScissor; break;
        case GL_TEXTURE_2D: p = &rlnState.enableTexture; break;
        default: break;
    }
    if (p && (*p == 0)) return;
    if (p) *p = 0;
#endif
    pspguNativeDisable(cap);
}
void rlnGlBlendFunc(GLenum sfactor, GLenum dfactor)
{
#if RLPSP_STATE_CACHE
    rlnStateEnsure();
    if ((rlnState.blendS == sfactor) && (rlnState.blendD == dfactor)) return;
    rlnState.blendS = sfactor; rlnState.blendD = dfactor;
#endif
    pspguNativeBlendFunc(sfactor, dfactor);
}
void rlnGlEnableClientState(GLenum cap) { pspguNativeEnableClientState(cap); }
void rlnGlDisableClientState(GLenum cap) { pspguNativeDisableClientState(cap); }

void rlnGlBindTexture(GLenum target, GLuint texture)
{
#if RLPSP_STATE_CACHE
    rlnStateEnsure();
    if (rlnState.boundTex == texture) return;
    rlnState.boundTex = texture;
#endif
    pspguNativeBindTexture(target, texture);
}

void rlnGlVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{
    pspguNativeVertexPointer(size, type, stride, ptr);
}

void rlnGlTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{
    pspguNativeTexCoordPointer(size, type, stride, ptr);
}

void rlnGlNormalPointer(GLenum type, GLsizei stride, const GLvoid *ptr)
{
    pspguNativeNormalPointer(type, stride, ptr);
}

void rlnGlColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{
    pspguNativeColorPointer(size, type, stride, ptr);
}

void rlnGlColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a)
{
    pspguNativeColor4ub(r, g, b, a);
}

void rlnGlDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    float mvp[16];

    rlpspNativeGetMVP(mvp);
    sceGumUpdateMatrix();
    pspguDrawArraysGU(mode, first, count, mvp);
}

void rlnGlClear(GLbitfield mask) { pspguNativeClear(mask); }

void rlnGlReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                     GLenum type, GLvoid *pixels)
{
    pspguNativeReadPixels(x, y, width, height, format, type, pixels);
}

void rlnGlLockArraysEXT(GLint first, GLsizei count) { (void)first; (void)count; }
void rlnGlUnlockArraysEXT(void) { }

const GLubyte *rlnGlGetString(GLenum name)
{
    // pspGeAvailable() and the PSP capability checks look for "pspgu" in GL_VENDOR.
    // Report the driver family honestly but keep that token, or the native build silently
    // skips the baked-mesh path (found by the showcase FBHASH gate, P10-S49).
    if (name == GL_VENDOR) return (const GLubyte *)"pspgu (rl-native)";
    if (name == GL_VERSION) return (const GLubyte *)"1.1 pspgu-native";
    if (name == GL_RENDERER) return (const GLubyte *)"rl-native on pspgu internals";

    return (const GLubyte *)"rl-native";
}

// The three flags rcore.c shares with rlgl's implementation block. The GL build keeps
// them there; the native build owns them here.
int rln3DActive = 0;
int rlnLightingRequested = 0;
int rlnFogRequested = 0;
