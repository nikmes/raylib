/*
 * rlpsp_native_gl.c - P10-S47 (N1): shims for the GL entry points core still names.
 *
 * No-ops in N1, except glGetString, which reports the backend honestly. The 2D path's real
 * bodies arrive in T3 (T2/T3 of sprint 122); nothing here links libGL.
 */
#include "raylib.h"
#include "rlpsp_native_gl.h"

void rlnGlEnable(GLenum cap) { (void)cap; }
void rlnGlDisable(GLenum cap) { (void)cap; }
void rlnGlEnableClientState(GLenum cap) { (void)cap; }
void rlnGlDisableClientState(GLenum cap) { (void)cap; }
void rlnGlBindTexture(GLenum target, GLuint texture) { (void)target; (void)texture; }
void rlnGlVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{ (void)size; (void)type; (void)stride; (void)ptr; }
void rlnGlTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{ (void)size; (void)type; (void)stride; (void)ptr; }
void rlnGlNormalPointer(GLenum type, GLsizei stride, const GLvoid *ptr)
{ (void)type; (void)stride; (void)ptr; }
void rlnGlColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr)
{ (void)size; (void)type; (void)stride; (void)ptr; }
void rlnGlColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) { (void)r; (void)g; (void)b; (void)a; }
void rlnGlDrawArrays(GLenum mode, GLint first, GLsizei count) { (void)mode; (void)first; (void)count; }
void rlnGlClear(GLbitfield mask) { (void)mask; }
void rlnGlLockArraysEXT(GLint first, GLsizei count) { (void)first; (void)count; }
void rlnGlUnlockArraysEXT(void) { }

const GLubyte *rlnGlGetString(GLenum name)
{
    (void)name;
    return (const GLubyte *)"rl-native (N1)";
}
