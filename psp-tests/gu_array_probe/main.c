/*
 * gu_array_probe - P10-S34/S40: the pspgu client-array path without raylib.
 *
 * The raylib-based normal8_probe could not certify the GL_BYTE normal defect:
 * its f32 arm rendered in one session and not in another. This app owns the
 * whole GL setup (EGL, matrices, lighting, culling) and draws the same six
 * vertices through the driver's converting path twice:
 *
 *   control : glNormalPointer(GL_FLOAT)  -> fmt normal32f + vertex32f
 *   test    : glNormalPointer(GL_BYTE)   -> fmt normal8   + vertex32f
 *
 * No raylib, no rlgl, no batches. The verdict is a pixel count and a diff on
 * glReadPixels, printed to PSPLink; the driver's own log line confirms the fmt.
 */
#include <pspkernel.h>
#include <GL/gl.h>
#include <GLES/egl.h>
#include <pspgu.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

PSP_MODULE_INFO("gu_array_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCR_W 480
#define SCR_H 272

static unsigned char shot_control[SCR_W * SCR_H * 4] __attribute__((aligned(64)));
static unsigned char shot_test[SCR_W * SCR_H * 4] __attribute__((aligned(64)));

static const float positions[18] = {
    -2.9f, -0.9f, 0.0f,   -1.1f, -0.9f, 0.0f,   -1.1f, 0.9f, 0.0f,
    -2.9f, -0.9f, 0.0f,   -1.1f, 0.9f, 0.0f,    -2.9f, 0.9f, 0.0f,
};

static const float normals_f32[18] = {
    0.0f, 0.0f, 1.0f,   0.0f, 0.0f, 1.0f,   0.0f, 0.0f, 1.0f,
    0.0f, 0.0f, 1.0f,   0.0f, 0.0f, 1.0f,   0.0f, 0.0f, 1.0f,
};

static const signed char normals_s8[18] = {
    0, 0, 127,   0, 0, 127,   0, 0, 127,
    0, 0, 127,   0, 0, 127,   0, 0, 127,
};

static int init_egl(EGLDisplay *dpy, EGLSurface *surface, EGLContext *ctx)
{
    const EGLint attribs[] = {
        EGL_RED_SIZE, 1, EGL_GREEN_SIZE, 1, EGL_BLUE_SIZE, 1,
        EGL_ALPHA_SIZE, 0, EGL_DEPTH_SIZE, 1, EGL_NONE
    };
    EGLConfig config;
    EGLint num = 0;

    *dpy = eglGetDisplay(0);
    if (*dpy == EGL_NO_DISPLAY) { printf("egl: no display\n"); return 0; }
    if (eglInitialize(*dpy, NULL, NULL) == EGL_FALSE) { printf("egl: init failed\n"); return 0; }
    if (eglChooseConfig(*dpy, attribs, &config, 1, &num) == EGL_FALSE || num != 1)
    {
        printf("egl: no config (num=%d)\n", (int)num);
        return 0;
    }
    *ctx = eglCreateContext(*dpy, config, NULL, NULL);
    if (*ctx == EGL_NO_CONTEXT) { printf("egl: no context\n"); return 0; }
    *surface = eglCreateWindowSurface(*dpy, config, 0, NULL);
    if (*surface == EGL_NO_SURFACE) { printf("egl: no surface\n"); return 0; }
    if (eglMakeCurrent(*dpy, *surface, *surface, *ctx) == EGL_FALSE)
    {
        printf("egl: make current failed\n");
        return 0;
    }
    eglSwapInterval(*dpy, 0);
    return 1;
}

static void setup_state(void)
{
    glViewport(0, 0, SCR_W, SCR_H);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glShadeModel(GL_SMOOTH);

    {
        const GLfloat pos[4] = { 0.8f, 0.5f, 0.33f, 0.0f };
        const GLfloat diffuse[4] = { 1.0f, 0.95f, 0.88f, 1.0f };
        const GLfloat light_ambient[4] = { 0.08f, 0.10f, 0.17f, 1.0f };
        const GLfloat mat_ambient[4] = { 0.27f, 0.27f, 0.27f, 1.0f };
        const GLfloat mat_diffuse[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        const GLfloat mat_specular[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

        glLightfv(GL_LIGHT0, GL_POSITION, pos);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
        glLightfv(GL_LIGHT0, GL_AMBIENT, light_ambient);
        glMaterialfv(GL_FRONT, GL_AMBIENT, mat_ambient);
        glMaterialfv(GL_FRONT, GL_DIFFUSE, mat_diffuse);
        glMaterialfv(GL_FRONT, GL_SPECULAR, mat_specular);
    }

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-0.822, 0.822, -0.466, 0.466, 0.5, 100.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -6.0f);
}

static void draw_quad(int s8)
{
    glClear(GL_COLOR_BUFFER_BIT);

    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glEnableClientState(GL_NORMAL_ARRAY);

    if (s8) glNormalPointer(GL_BYTE, 0, normals_s8);
    else    glNormalPointer(GL_FLOAT, 0, normals_f32);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static int non_black(const unsigned char *shot)
{
    int n = 0;
    for (int i = 0; i < SCR_W * SCR_H; i++)
    {
        if (shot[i*4] || shot[i*4 + 1] || shot[i*4 + 2]) n++;
    }
    return n;
}

int main(void)
{
    EGLDisplay dpy;
    EGLSurface surface;
    EGLContext ctx;

    setvbuf(stdout, NULL, _IONBF, 0);

    if (!init_egl(&dpy, &surface, &ctx)) { sceKernelSleepThread(); return 1; }

    setup_state();

    /* Two frames per arm: the driver's submission is one frame behind. */
    for (int frame = 0; frame < 2; frame++) draw_quad(0);
    glReadPixels(0, 0, SCR_W, SCR_H, GL_RGBA, GL_UNSIGNED_BYTE, shot_control);
    eglSwapBuffers(dpy, surface);

    for (int frame = 0; frame < 2; frame++) draw_quad(1);
    glReadPixels(0, 0, SCR_W, SCR_H, GL_RGBA, GL_UNSIGNED_BYTE, shot_test);
    eglSwapBuffers(dpy, surface);

    {
        int control = non_black(shot_control);
        int test = non_black(shot_test);
        int maxdiff = 0, differing = 0;

        for (int i = 0; i < SCR_W * SCR_H; i++)
        {
            int d = 0;
            for (int c = 0; c < 3; c++)
            {
                int v = abs((int)shot_control[i*4 + c] - (int)shot_test[i*4 + c]);
                if (v > d) d = v;
            }
            if (d) differing++;
            if (d > maxdiff) maxdiff = d;
        }

        printf("gu-array control(f32 n) nonblack=%d  test(s8 n) nonblack=%d  maxdiff=%d differing=%d\n",
               control, test, maxdiff, differing);
        printf("%s\n", (control > 1000 && test > 1000)? "VERDICT: both arms render" :
                        ((control > 1000)? "VERDICT: control renders, GL_BYTE arm does not" :
                                           "VERDICT: control does not render - harness problem"));
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}
