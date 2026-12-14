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
#include "rlpsp_native_gl.h"

void rlnGlEnable(GLenum cap) { pspguNativeEnable(cap); }
void rlnGlDisable(GLenum cap) { pspguNativeDisable(cap); }
void rlnGlEnableClientState(GLenum cap) { pspguNativeEnableClientState(cap); }
void rlnGlDisableClientState(GLenum cap) { pspguNativeDisableClientState(cap); }

void rlnGlBindTexture(GLenum target, GLuint texture)
{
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
    sceGumUpdateMatrix();
    pspguDrawArraysGU(mode, first, count);
}

void rlnGlClear(GLbitfield mask) { pspguNativeClear(mask); }

void rlnGlLockArraysEXT(GLint first, GLsizei count) { (void)first; (void)count; }
void rlnGlUnlockArraysEXT(void) { }

const GLubyte *rlnGlGetString(GLenum name)
{
    (void)name;
    return (const GLubyte *)"rl-native (N1)";
}

// The three flags rcore.c shares with rlgl's implementation block. The GL build keeps
// them there; the native build owns them here.
int rln3DActive = 0;
int rlnLightingRequested = 0;
int rlnFogRequested = 0;
