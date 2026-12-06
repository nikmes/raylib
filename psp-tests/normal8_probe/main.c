/*
 * normal8_probe - P10-S34 T1/T2: does the driver accept GL_BYTE normals, and does the GE
 * light them the same as float ones?
 *
 * Three quads in a row, each with one axis normal (+Z, +Y, +X), lit by one
 * directional light so the three faces land on three distinct dot products
 * (0.33 / 0.50 / 0.80), drawn as raw client arrays so the driver's converting
 * path packs them. Build two arms and two scales:
 *
 *   make                     -> normal8_probe.prx      float normals (the control)
 *   make NORMAL8=1           -> normal8_probe_s8.prx    signed-byte normals
 *   make SCALE=2             -> normal8_probe_s2.prx    float normals, model x2
 *   make NORMAL8=1 SCALE=2   -> normal8_probe_s8_s2.prx signed-byte normals, model x2
 *
 * T2 asks whether s8 lights like f32 at two model scales. The normal transform is
 * the WORLD matrix with no inverse transpose, and the dots are divided by |N|, so a
 * uniform model scale must cancel. Compare the sampled face colours arm to arm.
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

#ifndef PROBE_SCALE
#define PROBE_SCALE 1
#endif

#ifdef NORMAL8
static const signed char nrmA[3] = { 0, 0, 127 };   // +Z
static const signed char nrmB[3] = { 0, 127, 0 };   // +Y
static const signed char nrmC[3] = { 127, 0, 0 };   // +X
#define NRM_TYPE GL_BYTE
#else
static const float nrmA[3] = { 0.0f, 0.0f, 1.0f };  // +Z
static const float nrmB[3] = { 0.0f, 1.0f, 0.0f };  // +Y
static const float nrmC[3] = { 1.0f, 0.0f, 0.0f };  // +X
#define NRM_TYPE GL_FLOAT
#endif

#ifdef PROBE_IMMEDIATE
static void quad_immediate(const float *pos, const float *nrm)
{
    glBegin(GL_TRIANGLES);
    for (int v = 0; v < 6; v++)
    {
        glNormal3f(nrm[0], nrm[1], nrm[2]);
        glVertex3f(pos[v*3 + 0], pos[v*3 + 1], pos[v*3 + 2]);
    }
    glEnd();
}
#endif

static void quad(const float *pos, const void *nrm)
{
#ifdef PROBE_IMMEDIATE
    quad_immediate(pos, (const float *)nrm);
    return;
#endif
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pos);
#ifndef PROBE_VERTEX_ONLY
    glEnableClientState(GL_NORMAL_ARRAY);
    glNormalPointer(NRM_TYPE, 0, nrm);
#endif
    // The driver hands a direct-layout client array to the GE without copying it, and the
    // GE reads RAM, not the CPU cache. Flush before the draw or the quads rasterise from
    // stale lines (a probe-only cost; a real app flushes its baked buffers once).
    sceKernelDcacheWritebackRange(pos, 6*3*sizeof(float));
#ifndef PROBE_VERTEX_ONLY
    sceKernelDcacheWritebackRange(nrm, (NRM_TYPE == GL_BYTE)? 6*3 : 6*3*sizeof(float));
#endif
    glDrawArrays(GL_TRIANGLES, 0, 6);
#ifndef PROBE_VERTEX_ONLY
    glDisableClientState(GL_NORMAL_ARRAY);
#endif
    glDisableClientState(GL_VERTEX_ARRAY);
}

int main(void)
{
    InitWindow(480, 272, "normal8_probe");
    SetTargetFPS(0);
    // The quad order is CCW in GL terms; under the driver's cull-face/front-face mapping
    // that is a back face, so with raylib's default culling the probe rendered nothing.
    // A lighting probe must not lose faces to winding.
    rlDisableBackfaceCulling();

    Camera cam = { 0 };
    cam.position = (Vector3){ 0.0f, 0.0f, 6.0f };
    cam.target   = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up       = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy     = 50.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    // A unit direction chosen so the three axis normals give three distinct dots:
    // +Z -> 0.33, +Y -> 0.50, +X -> 0.80 (about 84 / 127 / 204 on a white material).
    const float lx = 0.8f, ly = 0.5f, lz = 0.33f;

    TraceLog(LOG_INFO, "NORMAL8 arm=%s type=0x%x scale=%d expect=84,127,204",
             (NRM_TYPE == GL_BYTE)? "s8" : "f32", NRM_TYPE, (int)PROBE_SCALE);

    // Lighting is configured once, outside a 3D block, exactly as psp_showcase does:
    // rlpspEnableLighting records the request and BeginMode3D applies it.
#ifdef PROBE_NO_LIGHT
    // Geometry check only: no lighting, vertex colour decides the pixel.
    rlpspEnableLighting(0);
#else
    rlpspEnableLighting(1);
    // psp_showcase's values: a dark ambient and a grey material ambient keep an
    // unlit face visible instead of black, so a wrong normal is a wrong shade, not
    // a vanished quad.
    rlpspLight(0, 1, lx, ly, lz,
               GE_RGBA(255, 245, 225, 255), GE_RGBA(110, 110, 110, 255), 0.0f, 0.0f, 0.0f);
    rlpspLightAmbient(GE_RGBA(22, 26, 44, 255));
    rlpspMaterial(GE_RGBA(70, 70, 70, 255), GE_RGBA(255, 255, 255, 255),
                  GE_RGBA(90, 90, 90, 255), 0, 8.0f);
#endif

    // Two identical frames: the queued-submission driver shows a completed frame one
    // behind the drawn one, so the capture is taken after the second.
    for (int frame = 0; frame < 2; frame++)
    {
        BeginDrawing();
            ClearBackground((Color){ 0, 0, 0, 255 });
            DrawText("normal8_probe", 10, 10, 10, (Color){ 120, 160, 220, 255 });

            BeginMode3D(cam);
                glColor4ub(255, 255, 255, 255);

#ifdef PROBE_DEBUG_CUBE
                DrawCube((Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, 1.0f, 1.0f, (Color){ 255, 255, 255, 255 });
#endif
                rlPushMatrix();
                rlScalef((float)PROBE_SCALE, (float)PROBE_SCALE, (float)PROBE_SCALE);
                quad(quadA, nrmA);
                quad(quadB, nrmB);
                quad(quadC, nrmC);
                rlPopMatrix();
            EndMode3D();
        EndDrawing();
    }

    TraceLog(LOG_INFO, "DONE frames 2 arm=%s scale=%d",
             (NRM_TYPE == GL_BYTE)? "s8" : "f32", (int)PROBE_SCALE);
    sceKernelSleepThread();
    return 0;
}
