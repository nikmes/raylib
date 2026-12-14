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

#include "pspgu_baked.h"

#include <GL/gl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Submission. The driver's ordinary draw entry uploads its CPU matrix stacks first; the
// native backend keeps its matrices on the GE (sceGum*), so it calls this entry instead.
// The caller must have flushed the GUM stack (sceGumUpdateMatrix) before drawing.
void pspguDrawArraysGU(GLenum mode, GLint first, GLsizei count, const float *mvp);
int pspguDrawBakedMesh(const PspGuBakedDraw *d);   // P10-S52, shared with the GL archive

void pspguDrawElementsGU(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices,
                         const float *mvp);
int pspguDrawMergedArraysGU(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                            GLsizei vertexCount, const GLvoid *verts, unsigned int flags,
                            const float *mvp);
int pspguDrawMergedArraysPinnedGU(GLenum mode, GLsizei indexCount, const GLvoid *indices,
                                  GLsizei vertexCount, const GLvoid *verts, int slot,
                                  unsigned int flags, const float *mvp);
void *pspguMergeAlloc(unsigned int bytes);   // P10-S53, shared with the GL archive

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

// Lighting, fog and texture environment (T1 of N2)
void pspguNativeLightfv(GLenum light, GLenum pname, const GLfloat *params);
void pspguNativeLightf(GLenum light, GLenum pname, GLfloat param);
void pspguNativeLightModelfv(GLenum pname, const GLfloat *params);
void pspguNativeMaterialfv(GLenum face, GLenum pname, const GLfloat *params);
void pspguNativeMaterialf(GLenum face, GLenum pname, GLfloat param);
void pspguNativeFogf(GLenum pname, GLfloat param);
void pspguNativeFogfv(GLenum pname, const GLfloat *params);
void pspguNativeTexEnvi(GLenum target, GLenum pname, GLint param);
void pspguNativeTexEnvfv(GLenum target, GLenum pname, const GLfloat *params);

// Framebuffers and renderbuffers (T1 of N3). The driver's gl_fbo.c owns the state; these
// are the same entry points the GL build calls, renamed for the native archive.
void pspguNativeGenFramebuffers(GLsizei n, GLuint *ids);
void pspguNativeBindFramebuffer(GLenum target, GLuint framebuffer);
void pspguNativeFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget,
                                     GLuint texture, GLint level);
void pspguNativeFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum rbtarget,
                                        GLuint renderbuffer);
GLenum pspguNativeCheckFramebufferStatus(GLenum target);
void pspguNativeDeleteFramebuffers(GLsizei n, const GLuint *ids);
void pspguNativeGenRenderbuffers(GLsizei n, GLuint *ids);
void pspguNativeBindRenderbuffer(GLenum target, GLuint renderbuffer);
void pspguNativeRenderbufferStorage(GLenum target, GLenum format, GLsizei width, GLsizei height);
void pspguNativeDeleteRenderbuffers(GLsizei n, const GLuint *ids);
void pspguNativeReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                           GLenum type, GLvoid *pixels);

// T4: the driver's bind count, independent of the backend. The userland --wrap counter
// sees only the GL entry points; this counts the binds the native path also makes.
void pspguTextureBindStats(unsigned int *binds, unsigned int *unbinds);
void pspguTextureBindReset(void);

#ifdef __cplusplus
}
#endif

#endif
