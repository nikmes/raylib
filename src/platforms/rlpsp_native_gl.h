/*
 * rlpsp_native_gl.h - P10-S47 (N1): the GL names the native build must not link.
 *
 * The rl* bodies are rl_native.c's; but core and the platform files also call a handful of
 * GL entry points directly (the baked draw, the 2D pinned path, the depth-clear and the
 * diagnostics). Under RLPSP_NATIVE those names map to rlnGl* shims, so the ELF contains no
 * GL entry point and libGL.a is not a dependency. N1 fills the shims with no-ops; T2/T3
 * give the ones the 2D path needs their real bodies.
 */
#ifndef RLPSP_NATIVE_GL_H
#define RLPSP_NATIVE_GL_H

#include <GL/gl.h>

void rlnGlEnable(GLenum cap);
void rlnGlDisable(GLenum cap);
void rlnGlBlendFunc(GLenum sfactor, GLenum dfactor);
void rlnGlEnableClientState(GLenum cap);
void rlnGlDisableClientState(GLenum cap);
void rlnGlBindTexture(GLenum target, GLuint texture);
void rlnGlVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlNormalPointer(GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *ptr);
void rlnGlColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a);
void rlnGlDrawArrays(GLenum mode, GLint first, GLsizei count);
void rlnGlClear(GLbitfield mask);
void rlnGlReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                     GLenum type, GLvoid *pixels);
void rlnGlLockArraysEXT(GLint first, GLsizei count);
void rlnGlUnlockArraysEXT(void);
const GLubyte *rlnGlGetString(GLenum name);
void rlnStateInvalidate(void);
void rlnStateResetStats(void);
void rlnStateStats(unsigned int *emitted, unsigned int *suppressed);

#define glEnable             rlnGlEnable
#define glDisable            rlnGlDisable
#define glBlendFunc          rlnGlBlendFunc
#define glEnableClientState  rlnGlEnableClientState
#define glDisableClientState rlnGlDisableClientState
#define glBindTexture        rlnGlBindTexture
#define glVertexPointer      rlnGlVertexPointer
#define glTexCoordPointer    rlnGlTexCoordPointer
#define glNormalPointer      rlnGlNormalPointer
#define glColorPointer       rlnGlColorPointer
#define glColor4ub           rlnGlColor4ub
#define glDrawArrays         rlnGlDrawArrays
#define glClear              rlnGlClear
#define glReadPixels         rlnGlReadPixels
#define glLockArraysEXT      rlnGlLockArraysEXT
#define glUnlockArraysEXT    rlnGlUnlockArraysEXT
#define glGetString          rlnGlGetString

// The three flags rcore.c shares with rlgl's implementation block (they live inside
// RLGL_IMPLEMENTATION today) and the four shader-name constants rcore.c logs.
extern int rln3DActive;
extern int rlnLightingRequested;
extern int rlnFogRequested;

#define rlpsp3DActive          rln3DActive
#define rlpspLightingRequested rlnLightingRequested
#define rlpspFogRequested      rlnFogRequested

#ifndef RL_DEFAULT_SHADER_ATTRIB_NAME_POSITION
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_POSITION   "vertexPosition"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD   "vertexTexCoord"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TEXCOORD2  "vertexTexCoord2"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_NORMAL     "vertexNormal"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_TANGENT    "vertexTangent"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_COLOR      "vertexColor"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_BONEINDICES "vertexBoneIndices"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_BONEWEIGHTS "vertexBoneWeights"
    #define RL_DEFAULT_SHADER_ATTRIB_NAME_INSTANCETRANSFORM "vertexInstanceTransform"
#endif

#ifndef RL_DEFAULT_SHADER_UNIFORM_NAME_MVP
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_MVP        "mvp"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_VIEW       "matView"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_PROJECTION "matProjection"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_MODEL      "matModel"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_NORMAL     "matNormal"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_COLOR      "colDiffuse"
    #define RL_DEFAULT_SHADER_UNIFORM_NAME_BONEMATRICES "boneMatrices"
#endif

#ifndef RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE0
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE0 "texture0"
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE1 "texture1"
    #define RL_DEFAULT_SHADER_SAMPLER2D_NAME_TEXTURE2 "texture2"
#endif

#endif
