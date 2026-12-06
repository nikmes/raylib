/*
 * normal8_probe - P10-S34 T1/T2: does the driver accept GL_BYTE normals, and does the GE
 * light them the same as float ones?
 *
 * Three quads in a row, each with a different unit normal (+Z, +Y, +X), lit by one
 * directional light, drawn as raw client arrays so the driver's converting path packs
 * them. Build two arms:
 *
 *   make                -> normal8_probe.prx      float normals (the control)
 *   make NORMAL8=1      -> normal8_probe_s8.prx    signed-byte normals
 *
 * Both stop on the last frame and sleep, so a `scrshot` capture is stable. The gate is
 * byte equality of the two captures: the control proves the scene exists, so an s8 arm
 * that differs is a driver/normal bug, not an empty screen.
 *
 * Before T1 the driver's arraysSupported() rejected anything but GL_FLOAT and skipped
 * the draw; this app is how that skip is made visible (the control has three quads, the
 * rejected arm has none).
 */

#include <pspkernel.h>
#include <stdio.h>

#include "raylib.h"
#include "rlgl.h"
#include <GL/gl.h>

PSP_MODULE_INFO("normal8_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

// The GE's colour order, as the showcase uses it: 0xAABBGGRR.
#define GE_RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | \
                             ((unsigned int)(g) << 8) | (unsigned int)(r))

// A 1.8 x 1.8 quad in the XY plane, facing +Z, six vertices for GL_TRIANGLES.
static const float quadA[18] = { -2.9f,-0.9f,0.0f,  -1.1f,-0.9f,0.0f,  -1.1f,0.9f,0.0f,
                                 -2.9f,-0.9f,0.0f,  -1.1f,0.9f,0.0f,   -2.9f,0.9f,0.0f };
static const float quadB[18] = { -0.9f,-0.9f,0.0f,   0.9f,-0.9f,0.0f,   0.9f,0.9f,0.0f,
                                 -0.9f,-0.9f,0.0f,   0.9f,0.9f,0.0f,   -0.9f,0.9f,0.0f };
static const float quadC[18] = {  1.1f,-0.9f,0.0f,   2.9f,-0.9f,0.0f,   2.9f,0.9f,0.0f,
                                  1.1f,-0.9f,0.0f,   2.9f,0.9f,0.0f,    1.1f,0.9f,0.0f };

#ifdef NORMAL8
static const signed char nrmA[3] = { 0, 0, 127 };
static const signed char nrmB[3] = { 0, 90, 90 };
static const signed char nrmC[3] = { 0, 127, 0 };
#define NRM_TYPE GL_BYTE
#else
static const float nrmA[3] = { 0.0f, 0.0f, 1.0f };
static const float nrmB[3] = { 0.0f, 0.70710678f, 0.70710678f };
static const float nrmC[3] = { 0.0f, 1.0f, 0.0f };
#define NRM_TYPE GL_FLOAT
#endif

static void quad(const float *pos, const void *nrm)
{
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pos);
    glEnableClientState(GL_NORMAL_ARRAY);
    glNormalPointer(NRM_TYPE, 0, nrm);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

int main(void)
{
    InitWindow(480, 272, "normal8_probe");
    SetTargetFPS(0);

    Camera cam = { 0 };
    cam.position = (Vector3){ 0.0f, 0.0f, 6.0f };
    cam.target   = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up       = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy     = 50.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    float lx = 0.0f, ly = 0.0f, lz = 1.0f;
    float ll = lx*lx + ly*ly + lz*lz;

    TraceLog(LOG_INFO, "NORMAL8 arm=%s type=0x%x", (NRM_TYPE == GL_BYTE)? "s8" : "f32", NRM_TYPE);

    // Lighting is configured once, outside a 3D block, exactly as psp_showcase does:
    // rlpspEnableLighting records the request and BeginMode3D applies it.
    rlpspEnableLighting(1);
    rlpspLight(0, 1, lx/ll, ly/ll, lz/ll,
               GE_RGBA(255, 255, 255, 255), GE_RGBA(0, 0, 0, 255), 0.0f, 0.0f, 0.0f);
    rlpspLightAmbient(GE_RGBA(0, 0, 0, 255));
    rlpspMaterial(GE_RGBA(0, 0, 0, 255), GE_RGBA(255, 255, 255, 255),
                  GE_RGBA(0, 0, 0, 255), 0, 8.0f);

    // Two identical frames: the queued-submission driver shows a completed frame one
    // behind the drawn one, so the capture is taken after the second.
    for (int frame = 0; frame < 2; frame++)
    {
        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            DrawText("normal8_probe", 10, 10, 10, (Color){ 120, 160, 220, 255 });

            BeginMode3D(cam);
                glColor4ub(255, 255, 255, 255);

                quad(quadA, nrmA);
                quad(quadB, nrmB);
                quad(quadC, nrmC);
            EndMode3D();
        EndDrawing();
    }

    TraceLog(LOG_INFO, "DONE frames 2");
    sceKernelSleepThread();
    return 0;
}
