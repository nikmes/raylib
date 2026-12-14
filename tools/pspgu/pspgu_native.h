/*
 * pspgu_native.h - P10-S47 (N1): the driver surface the rl-native backend may call.
 *
 * This header is the contract between `platforms/rl_native.c` and the driver. Everything
 * declared here is implemented in tools/pspgu and shipped as libpspgu_native.a, the native archive
 * built with pspgu_native_rename.h: the same driver code, with gl* names renamed to
 * pspguNative* so the native ELF contains no GL entry point.
 *
 * Anything not declared here is private to the driver. Adding a function is a driver review,
 * not a backend convenience.
 *
 * T2 (sprint 122) establishes the header and the 2D matrix path; T3/T4 fill the texture and
 * submission bodies the 2D gates need. The signatures deliberately keep the GL types the
 * driver already implements (GLenum, GLuint, ...): the native path skips rlgl's batched GL
 * calls, not the driver's GL-shaped state model.
 */
#ifndef PSPGU_NATIVE_H
#define PSPGU_NATIVE_H

#include <GL/gl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Submission. The driver's ordinary draw entry uploads its CPU matrix stacks first; the
// native backend keeps its matrices on the GE (sceGum*), so it calls this entry instead.
// The caller must have flushed the GUM stack (sceGumUpdateMatrix) before drawing.
void pspguDrawArraysGU(GLenum mode, GLint first, GLsizei count);

// Framebuffer and raster state
void pspguNativeClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha);
void pspguNativeClearDepth(GLclampd depth);
void pspguNativeClear(GLbitfield mask);
void pspguNativeViewport(GLint x, GLint y, GLsizei width, GLsizei height);
void pspguNativeScissor(GLint x, GLint y, GLsizei width, GLsizei height);
void pspguNativeEnable(GLenum cap);
void pspguNativeDisable(GLenum cap);
void pspguNativeBlendFunc(GLenum sfactor, GLenum dfactor);
void pspguNativeDepthFunc(GLenum func);
void pspguNativeDepthMask(GLboolean flag);
void pspguNativeCullFace(GLenum mode);
void pspguNativeFrontFace(GLenum mode);
void pspguNativeShadeModel(GLenum mode);
void pspguNativeLineWidth(GLfloat width);
void pspguNativePixelStorei(GLenum pname, GLint param);

// Client vertex arrays: what the batcher's flush sets before pspguDrawArraysGU
void pspguNativeEnableClientState(GLenum array);
void pspguNativeDisableClientState(GLenum array);
void pspguNativeVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void pspguNativeTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void pspguNativeColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void pspguNativeNormalPointer(GLenum type, GLsizei stride, const GLvoid *ptr);
void pspguNativeColor4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha);

// Textures: upload, bind, parameters and residency, reusing the driver's tables
void pspguNativeGenTextures(GLsizei n, GLuint *textures);
void pspguNativeDeleteTextures(GLsizei n, const GLuint *textures);
void pspguNativeBindTexture(GLenum target, GLuint texture);
void pspguNativeTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width,
                           GLsizei height, GLint border, GLenum format, GLenum type,
                           const GLvoid *pixels);
void pspguNativeTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                              GLsizei width, GLsizei height, GLenum format, GLenum type,
                              const GLvoid *pixels);
void pspguNativeTexParameteri(GLenum target, GLenum pname, GLint param);

// T4: the driver's bind count, independent of the backend. The userland --wrap counter
// sees only the GL entry points; this counts the binds the native path also makes.
void pspguTextureBindStats(unsigned int *binds, unsigned int *unbinds);
void pspguTextureBindReset(void);

#ifdef __cplusplus
}
#endif

#endif
