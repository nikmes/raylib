/*
 * rlpsp_native_gl_names.h - P10-S47 (T3): GL name mapping for rcore_psp.c only.
 *
 * rcore_psp.c already includes the GLES headers before this point, and pulling in <GL/gl.h>
 * there collides with them. This header therefore declares the rln* shims with the GL types
 * the platform file already has and maps only the names the batcher flush and the identity
 * log use. Everything else in the native build goes through pspgu_native.h.
 */
#ifndef RLPSP_NATIVE_GL_NAMES_H
#define RLPSP_NATIVE_GL_NAMES_H

#define glEnable             rlnGlEnable
#define glDisable            rlnGlDisable
#define glEnableClientState  rlnGlEnableClientState
#define glDisableClientState rlnGlDisableClientState
#define glBindTexture        rlnGlBindTexture
#define glVertexPointer      rlnGlVertexPointer
#define glTexCoordPointer    rlnGlTexCoordPointer
#define glColorPointer       rlnGlColorPointer
#define glDrawArrays         rlnGlDrawArrays
#define glClear              rlnGlClear
#define glGetString          rlnGlGetString
#define glLockArraysEXT      rlnGlLockArraysEXT
#define glUnlockArraysEXT    rlnGlUnlockArraysEXT

void rlnGlEnable(GLenum cap);
void rlnGlDisable(GLenum cap);
void rlnGlEnableClientState(GLenum cap);
void rlnGlDisableClientState(GLenum cap);
void rlnGlBindTexture(GLenum target, GLuint texture);
void rlnGlVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlDrawArrays(GLenum mode, GLint first, GLsizei count);
void rlnGlClear(GLbitfield mask);
const GLubyte *rlnGlGetString(GLenum name);
void rlnGlLockArraysEXT(GLint first, GLsizei count);
void rlnGlUnlockArraysEXT(void);

#endif
