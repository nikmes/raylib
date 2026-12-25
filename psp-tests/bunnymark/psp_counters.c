#if defined(WRAP_COUNTERS) && !defined(WRAP_GU_ONLY)
#define GL_GLEXT_PROTOTYPES
#endif
#include <string.h>

#include "raylib.h"
#include "psp_counters.h"

PspCounters pspCounters = { 0 };

static double swapSeconds;
static unsigned int swapCalls;

// Driver-level bind stats: the --wrap counter cannot see the native backend, and the
// driver exports these from libGL.a in both modes. Weak so host builds still link.
extern void pspguTextureBindStats(unsigned int *binds, unsigned int *unbinds) __attribute__((weak));
extern void pspguTextureBindReset(void) __attribute__((weak));
#if defined(WRAP_COUNTERS) && !defined(WRAP_GU_ONLY)
// pspGL exports these in both the shipped 2022 and fork builds. Weak so a non-pspGL
// link still compiles; the stats lines are emitted only when the backend provides them.
extern unsigned int __pspgl_vidmem_avail(void) __attribute__((weak));
#endif

void PspCountersReset(void)
{
    unsigned int keepUploads = pspCounters.uploadsTotal;
    unsigned int keepUploadPixels = pspCounters.uploadPixelsTotal;
    memset(&pspCounters, 0, sizeof(pspCounters));
    pspCounters.uploadsTotal = keepUploads;
    pspCounters.uploadPixelsTotal = keepUploadPixels;
    swapSeconds = 0.0;
    swapCalls = 0;
    if (pspguTextureBindReset != NULL) pspguTextureBindReset();
#if defined(WRAP_COUNTERS) && !defined(WRAP_GU_ONLY)
    glEnableStatsPSP(GL_STATS_TIMING_PSP);
    glResetStatsPSP(GL_STATS_CMDISSUES_PSP);
    glResetStatsPSP(GL_STATS_QUEUEWAITTIME_PSP);
#endif
}

#include <pspgu.h>

#ifdef WRAP_COUNTERS
#if !defined(WRAP_GU_ONLY)
// Provided by libGL.a; the linker redirects these through --wrap.
extern void __real_glBegin(GLenum mode);
extern void __real_glEnd(void);
extern void __real_glVertex2f(GLfloat x, GLfloat y);
extern void __real_glVertex2i(GLint x, GLint y);
extern void __real_glBindTexture(GLenum target, GLuint texture);
extern void __real_glDrawArrays(GLenum mode, GLint first, GLsizei count);
extern void __real_glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices);
#endif
// P10-S47: the one entry every draw reaches, in both the GL and the native backend. The gl*
// wrappers cannot see the native path, so submissions are compared on this counter.
extern void __real_sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices);

void __wrap_sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices)
{
    pspCounters.guDraws++;
    __real_sceGuDrawArray(prim, vtype, count, indices, vertices);
}

#if !defined(WRAP_GU_ONLY)
void __wrap_glBegin(GLenum mode)
{
    pspCounters.begins++;
    __real_glBegin(mode);
}

void __wrap_glEnd(void)
{
    pspCounters.ends++;
    __real_glEnd();
}

void __wrap_glVertex2f(GLfloat x, GLfloat y)
{
    pspCounters.vertices++;
    __real_glVertex2f(x, y);
}

void __wrap_glVertex2i(GLint x, GLint y)
{
    pspCounters.vertices++;
    __real_glVertex2i(x, y);
}

void __wrap_glBindTexture(GLenum target, GLuint texture)
{
    if (texture != 0) pspCounters.binds++;
    else pspCounters.unbinds++;

#ifdef TRACE_DRAWS
    TraceLog(LOG_INFO, "BIND texture=%u", (unsigned)texture);
#endif
    __real_glBindTexture(target, texture);
}

void __wrap_glDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    pspCounters.drawArrays++;
    // The batched path submits no glVertex* calls at all, so the vertex total has to
    // come from here or the batched arm would report zero vertices drawn.
    if (count > 0) pspCounters.arrayVertices += (unsigned int)count;
#ifdef TRACE_DRAWS
    TraceLog(LOG_INFO, "DRAW arrays mode=%i count=%i", (int)mode, (int)count);
#endif
    __real_glDrawArrays(mode, first, count);
}

void __wrap_glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices)
{
    pspCounters.drawElements++;
    __real_glDrawElements(mode, count, type, indices);
}

extern void __real_glTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width,
                                GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid *data);
extern void __real_glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                   GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *data);

void __wrap_glTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width,
                         GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid *data)
{
    pspCounters.uploads++;
    pspCounters.uploadsTotal++;
    if ((width > 0) && (height > 0))
    {
        unsigned int px = (unsigned int)width * (unsigned int)height;
        pspCounters.uploadPixels += px;
        pspCounters.uploadPixelsTotal += px;
    }
    __real_glTexImage2D(target, level, internalFormat, width, height, border, format, type, data);
}

void __wrap_glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                            GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *data)
{
    pspCounters.uploads++;
    pspCounters.uploadsTotal++;
    if ((width > 0) && (height > 0))
    {
        unsigned int px = (unsigned int)width * (unsigned int)height;
        pspCounters.uploadPixels += px;
        pspCounters.uploadPixelsTotal += px;
    }
    __real_glTexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, data);
}

#else // WRAP_GU_ONLY: native arm uploads through pspguNativeTexImage2D/SubImage2D

extern void __real_pspguNativeTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width,
                                         GLsizei height, GLint border, GLenum format, GLenum type,
                                         const GLvoid *pixels);
extern void __real_pspguNativeTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                            GLsizei width, GLsizei height, GLenum format, GLenum type,
                                            const GLvoid *pixels);

void __wrap_pspguNativeTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width,
                                  GLsizei height, GLint border, GLenum format, GLenum type,
                                  const GLvoid *pixels)
{
    pspCounters.uploads++;
    pspCounters.uploadsTotal++;
    if ((width > 0) && (height > 0))
    {
        unsigned int px = (unsigned int)width * (unsigned int)height;
        pspCounters.uploadPixels += px;
        pspCounters.uploadPixelsTotal += px;
    }
    __real_pspguNativeTexImage2D(target, level, internalformat, width, height, border, format, type, pixels);
}

void __wrap_pspguNativeTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                     GLsizei width, GLsizei height, GLenum format, GLenum type,
                                     const GLvoid *pixels)
{
    pspCounters.uploads++;
    pspCounters.uploadsTotal++;
    if ((width > 0) && (height > 0))
    {
        unsigned int px = (unsigned int)width * (unsigned int)height;
        pspCounters.uploadPixels += px;
        pspCounters.uploadPixelsTotal += px;
    }
    __real_pspguNativeTexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, pixels);
}

#endif // !WRAP_GU_ONLY

// eglSwapBuffers is wrapped with opaque pointer types on purpose: including
// GLES/egl.h alongside GL/gl.h risks redefining the same types. P10-S50: outside the
// WRAP_GU_ONLY guard because the native driver exports eglSwapBuffers and needs the swap
// term too; WRAP=0 builds compile no wrappers and need no --wrap.
extern unsigned int __real_eglSwapBuffers(void *dpy, void *surf);

unsigned int __wrap_eglSwapBuffers(void *dpy, void *surf)
{
    double t0 = GetTime();
    unsigned int r = __real_eglSwapBuffers(dpy, surf);
    swapSeconds += GetTime() - t0;
    swapCalls++;
    return r;
}

#endif // WRAP_COUNTERS

double PspCountersSwapSeconds(void) { return swapSeconds; }
unsigned int PspCountersSwapCalls(void) { return swapCalls; }

void PspCountersDump(const char *tag, int frames)
{
    if (pspguTextureBindStats != NULL)
        pspguTextureBindStats(&pspCounters.driverBinds, &pspCounters.driverUnbinds);
    TraceLog(LOG_INFO, "COUNT %s frames=%d begins=%u ends=%u verts=%u binds=%u unbinds=%u arrays=%u arrayVerts=%u gudraws=%u driver_binds=%u driver_unbinds=%u uploads=%u uploadPixels=%u uploadsAll=%u uploadPixelsAll=%u",
             tag, frames, pspCounters.begins, pspCounters.ends, pspCounters.vertices,
             pspCounters.binds, pspCounters.unbinds,
             pspCounters.drawArrays + pspCounters.drawElements, pspCounters.arrayVertices,
             pspCounters.guDraws, pspCounters.driverBinds, pspCounters.driverUnbinds,
             pspCounters.uploads, pspCounters.uploadPixels,
             pspCounters.uploadsTotal, pspCounters.uploadPixelsTotal);
#if defined(WRAP_COUNTERS) && !defined(WRAP_GU_ONLY)
    {
        GLuint waitUs = 0, issues = 0;
        int vramFree = -1;
        glGetStatisticsuivPSP(GL_STATS_QUEUEWAITTIME_PSP, &waitUs);
        glGetStatisticsuivPSP(GL_STATS_CMDISSUES_PSP, &issues);
        if (__pspgl_vidmem_avail != NULL) vramFree = (int)__pspgl_vidmem_avail();
        TraceLog(LOG_INFO, "PSPGLSTATS queue_wait_us=%u cmd_issues=%u vram_free=%d",
                 (unsigned)waitUs, (unsigned)issues, vramFree);
    }
#endif
}
