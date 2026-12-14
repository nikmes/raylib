/*
 * pspgu_native_rename.h - P10-S47 (N1): the driver's GL names, renamed for the native build.
 *
 * The native archive is the same driver implementation as libGL.a, compiled with this header
 * force-included. Every GL entry point becomes pspguNative<name>; the archive therefore has
 * no gl* symbol for the linker to pull, and the native ELF's audit ("zero GL entry points")
 * is true by construction rather than by object-granularity luck.
 *
 * EGL names are not renamed: the native build owns the window through the driver's egl*
 * platform glue, and T1 recorded that those names are the platform layer, not GL.
 *
 * The list is generated from `psp-nm libGL.a | grep ' T gl'`. Regenerate it when the driver
 * grows a GL entry point, or the build will link a gl* symbol again.
 */
#ifndef PSPGU_NATIVE_RENAME_H
#define PSPGU_NATIVE_RENAME_H

// P10-S52: lets shared driver code know which archive it is being compiled into (GUM
// matrices and no CPU upload in the native one).
#define PSPGU_NATIVE_BUILD 1

#define glAreTexturesResident pspguNativeAreTexturesResident
#define glBegin pspguNativeBegin
#define glBindFramebuffer pspguNativeBindFramebuffer
#define glBindRenderbuffer pspguNativeBindRenderbuffer
#define glBindTexture pspguNativeBindTexture
#define glBlendFunc pspguNativeBlendFunc
#define glCheckFramebufferStatus pspguNativeCheckFramebufferStatus
#define glClear pspguNativeClear
#define glClearColor pspguNativeClearColor
#define glClearDepth pspguNativeClearDepth
#define glColor3f pspguNativeColor3f
#define glColor4f pspguNativeColor4f
#define glColor4ub pspguNativeColor4ub
#define glColorMask pspguNativeColorMask
#define glColorMaterial pspguNativeColorMaterial
#define glColorPointer pspguNativeColorPointer
#define glCullFace pspguNativeCullFace
#define glDeleteFramebuffers pspguNativeDeleteFramebuffers
#define glDeleteRenderbuffers pspguNativeDeleteRenderbuffers
#define glDeleteTextures pspguNativeDeleteTextures
#define glDepthFunc pspguNativeDepthFunc
#define glDepthMask pspguNativeDepthMask
#define glDisable pspguNativeDisable
#define glDisableClientState pspguNativeDisableClientState
#define glDrawArrays pspguNativeDrawArrays
#define glDrawElements pspguNativeDrawElements
#define glEnable pspguNativeEnable
#define glEnableClientState pspguNativeEnableClientState
#define glEnd pspguNativeEnd
#define glFogf pspguNativeFogf
#define glFogfv pspguNativeFogfv
#define glFogi pspguNativeFogi
#define glFramebufferRenderbuffer pspguNativeFramebufferRenderbuffer
#define glFramebufferTexture2D pspguNativeFramebufferTexture2D
#define glFrontFace pspguNativeFrontFace
#define glFrustum pspguNativeFrustum
#define glGenFramebuffers pspguNativeGenFramebuffers
#define glGenRenderbuffers pspguNativeGenRenderbuffers
#define glGenTextures pspguNativeGenTextures
#define glGetFloatv pspguNativeGetFloatv
#define glGetFloatvMatrices pspguNativeGetFloatvMatrices
#define glGetString pspguNativeGetString
#define glGetTexParameteriv pspguNativeGetTexParameteriv
#define glLightf pspguNativeLightf
#define glLightfv pspguNativeLightfv
#define glLightModelfv pspguNativeLightModelfv
#define glLightModeli pspguNativeLightModeli
#define glLineWidth pspguNativeLineWidth
#define glLoadIdentity pspguNativeLoadIdentity
#define glMaterialf pspguNativeMaterialf
#define glMaterialfv pspguNativeMaterialfv
#define glMatrixMode pspguNativeMatrixMode
#define glMultMatrixf pspguNativeMultMatrixf
#define glNormal3f pspguNativeNormal3f
#define glNormalPointer pspguNativeNormalPointer
#define glOrtho pspguNativeOrtho
#define glPixelStorei pspguNativePixelStorei
#define glPolygonMode pspguNativePolygonMode
#define glPopMatrix pspguNativePopMatrix
#define glPrioritizeTextures pspguNativePrioritizeTextures
#define glPushMatrix pspguNativePushMatrix
#define glReadPixels pspguNativeReadPixels
#define glRenderbufferStorage pspguNativeRenderbufferStorage
#define glRotatef pspguNativeRotatef
#define glScalef pspguNativeScalef
#define glScissor pspguNativeScissor
#define glShadeModel pspguNativeShadeModel
#define glTexCoord2f pspguNativeTexCoord2f
#define glTexCoordPointer pspguNativeTexCoordPointer
#define glTexEnvf pspguNativeTexEnvf
#define glTexEnvfv pspguNativeTexEnvfv
#define glTexEnvi pspguNativeTexEnvi
#define glTexImage2D pspguNativeTexImage2D
#define glTexParameteri pspguNativeTexParameteri
#define glTexSubImage2D pspguNativeTexSubImage2D
#define glTranslatef pspguNativeTranslatef
#define glVertex2f pspguNativeVertex2f
#define glVertex2i pspguNativeVertex2i
#define glVertex3f pspguNativeVertex3f
#define glVertexPointer pspguNativeVertexPointer
#define glViewport pspguNativeViewport

#endif
