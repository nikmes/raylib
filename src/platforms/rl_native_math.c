/*
 * rl_native_math.c - P10-S47 (N1/T2): the 2D matrix stack on the GE.
 *
 * rlgl's GL11 path keeps a CPU stack and uploads it with sceGuSetMatrix before every draw
 * (tools/pspgu/gl_matrix.c). The native path pushes the same operations onto libgum's stack,
 * so the GE composes the matrices and only dirty stacks are written. rlpspNativeMathFlush()
 * is the single upload point: it must run before any raw sceGuDrawArray, because libgum only
 * sends the stack when asked.
 *
 * Conventions: raylib's Matrix is GL column-major and libgum's ScePspFMatrix4 has the same
 * memory layout (the driver's toGuMatrix() relies on this too), so matrices are copied, not
 * transposed.
 */
#include <math.h>
#include <string.h>

#include <pspgu.h>
#include <pspgum.h>

#include "rl_native_math.h"
#include "../rlgl.h"
#include "../raymath.h"
#include "pspgu_native.h"

#define DEG2RAD_NATIVE (3.14159265358979323846f/180.0f)

static int currentMode = GU_MODEL;

// The cull and the merge-run view check ask for the same two matrices on every DrawMesh
// call. sceGumStoreMatrix is not free, so the last stored value is cached and invalidated
// by every operation that can change it. GUM is only touched through this file.
static Matrix cachedModelview;
static Matrix cachedProjection;
static int modelviewValid = 0;
static int projectionValid = 0;
static float cachedMVP[16];
static int mvpValid = 0;
RlpspCull2D rlpspCull2DState = { -1, 0, 0.0f, 0.0f, 0.0f, 0.0f };

static void invalidateCurrent(void)
{
    mvpValid = 0;
    rlpspCull2DState.state = -1;
    if (currentMode == GU_MODEL) modelviewValid = 0;
    else if (currentMode == GU_PROJECTION) projectionValid = 0;
}

static void copyMatrix(Matrix *dst, const ScePspFMatrix4 *src)
{
    memcpy(dst, src, sizeof(Matrix));
}

void rlpspNativeMathFlush(void)
{
    sceGumUpdateMatrix();
}

void rlpspNativeMathReset(void)
{
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    currentMode = GU_MODEL;
    modelviewValid = 0;
    projectionValid = 0;
    mvpValid = 0;
    rlpspCull2DState.state = -1;
    sceGumUpdateMatrix();
}

void rlpspNativeMatrixMode(int mode)
{
    if (mode == RL_PROJECTION) currentMode = GU_PROJECTION;
    else if (mode == RL_MODELVIEW) currentMode = GU_MODEL;
    // RL_TEXTURE has no GE equivalent in the 2D path

    sceGumMatrixMode(currentMode);
}

void rlpspNativeLoadIdentity(void)
{
    sceGumLoadIdentity();
    invalidateCurrent();
}

void rlpspNativePushMatrix(void)
{
    sceGumPushMatrix();
    invalidateCurrent();
}

void rlpspNativePopMatrix(void)
{
    sceGumPopMatrix();
    invalidateCurrent();
}

void rlpspNativeOrtho(float left, float right, float bottom, float top, float znear, float zfar)
{
    sceGumOrtho(left, right, bottom, top, znear, zfar);
    invalidateCurrent();
}

// P10-S48 (N2): BeginMode3D's perspective, on the GE instead of a CPU frustum matrix.
// fovy is degrees, as raylib's Camera carries it.
void rlpspSetPerspective(float fovy, float aspect, float znear, float zfar)
{
    sceGumPerspective(fovy, aspect, znear, zfar);
    invalidateCurrent();
}

void rlpspNativeFrustum(float left, float right, float bottom, float top, float znear, float zfar)
{
    // libgum has no frustum entry; build the GL matrix and multiply the current stack.
    float m[16] = { 0 };
    ScePspFMatrix4 gu;

    m[0] = (2.0f*znear)/(right - left);
    m[5] = (2.0f*znear)/(top - bottom);
    m[8] = (right + left)/(right - left);
    m[9] = (top + bottom)/(top - bottom);
    m[10] = -(zfar + znear)/(zfar - znear);
    m[11] = -1.0f;
    m[14] = -(2.0f*zfar*znear)/(zfar - znear);

    memcpy(&gu, m, sizeof(gu));
    sceGumMultMatrix(&gu);
}

void rlpspNativeTranslatef(float x, float y, float z)
{
    ScePspFVector3 v = { x, y, z };

    sceGumTranslate(&v);
    invalidateCurrent();
}

void rlpspNativeRotatef(float angle, float x, float y, float z)
{
    // 2D only rotates about Z; the axis form keeps the general GL contract without a
    // soft-float matrix multiply in the common path.
    if ((x == 0.0f) && (y == 0.0f) && ((z == 1.0f) || (z == -1.0f)))
    {
        sceGumRotateZ(((z > 0.0f)? angle : -angle)*DEG2RAD_NATIVE);
        invalidateCurrent();
        return;
    }

    {
        float c = cosf(angle*DEG2RAD_NATIVE);
        float s = sinf(angle*DEG2RAD_NATIVE);
        float inv = 1.0f - c;
        float m[16] = {
            x*x*inv + c,     x*y*inv + z*s, x*z*inv - y*s, 0.0f,
            y*x*inv - z*s,   y*y*inv + c,   y*z*inv + x*s, 0.0f,
            z*x*inv + y*s,   z*y*inv - x*s, z*z*inv + c,   0.0f,
            0.0f,            0.0f,          0.0f,          1.0f
        };
        ScePspFMatrix4 gu;

        memcpy(&gu, m, sizeof(gu));
        sceGumMultMatrix(&gu);
        invalidateCurrent();
    }
}

void rlpspNativeScalef(float x, float y, float z)
{
    ScePspFVector3 v = { x, y, z };

    sceGumScale(&v);
    invalidateCurrent();
}

void rlpspNativeMultMatrixf(const float *matf)
{
    ScePspFMatrix4 gu;

    memcpy(&gu, matf, sizeof(gu));
    sceGumMultMatrix(&gu);
    invalidateCurrent();
}

void rlpspNativeViewport(int x, int y, int width, int height)
{
    pspguNativeViewport(x, y, width, height);
}

void rlpspNativeSetMatrix(int mode, const Matrix *m)
{
    ScePspFMatrix4 gu;

    memcpy(&gu, m, sizeof(gu));
    sceGumMatrixMode(mode);
    sceGumLoadMatrix(&gu);
    currentMode = mode;

    mvpValid = 0;

    if (mode == GU_MODEL) { cachedModelview = *m; modelviewValid = 1; rlpspCull2DState.state = -1; }
    else if (mode == GU_PROJECTION) { cachedProjection = *m; projectionValid = 1; }
}

void rlpspNativeCull2DRefresh(void)
{
    if (!modelviewValid) rlpspNativeGetMatrixModelview();
    const Matrix *mv = &cachedModelview;
    if ((mv->m1 == 0.0f) && (mv->m4 == 0.0f) && (mv->m2 == 0.0f) && (mv->m6 == 0.0f) &&
        (mv->m3 == 0.0f) && (mv->m7 == 0.0f) && (mv->m15 == 1.0f))
    {
        rlpspCull2DState.m0 = mv->m0; rlpspCull2DState.m5 = mv->m5;
        rlpspCull2DState.m12 = mv->m12; rlpspCull2DState.m13 = mv->m13;
        rlpspCull2DState.identity = (mv->m0 == 1.0f) && (mv->m5 == 1.0f) &&
                                    (mv->m12 == 0.0f) && (mv->m13 == 0.0f);
        rlpspCull2DState.state = 1;
    }
    else rlpspCull2DState.state = 0;
}

Matrix rlpspNativeGetMatrixModelview(void)
{
    if (!modelviewValid)
    {
        ScePspFMatrix4 gu;
        int previous = currentMode;

        sceGumMatrixMode(GU_MODEL);
        sceGumStoreMatrix(&gu);
        sceGumMatrixMode(previous);

        copyMatrix(&cachedModelview, &gu);
        modelviewValid = 1;
    }

    return cachedModelview;
}

Matrix rlpspNativeGetMatrixProjection(void)
{
    if (!projectionValid)
    {
        ScePspFMatrix4 gu;
        int previous = currentMode;

        sceGumMatrixMode(GU_PROJECTION);
        sceGumStoreMatrix(&gu);
        sceGumMatrixMode(previous);

        copyMatrix(&cachedProjection, &gu);
        projectionValid = 1;
    }

    return cachedProjection;
}

// The driver's clip path needs projection * modelview; native draws pass this down because
// the driver's CPU stacks are not maintained on this build.
const float *rlpspNativeGetMVPRef(int *perspective)
{
    if (!mvpValid)
    {
        Matrix m = MatrixMultiply(rlpspNativeGetMatrixProjection(), rlpspNativeGetMatrixModelview());
        memcpy(cachedMVP, &m, sizeof(cachedMVP));
        mvpValid = 1;
    }

    if (perspective != NULL)
    {
        if (!projectionValid) rlpspNativeGetMatrixProjection();
        *perspective = ((((const float *)&cachedProjection)[11]) != 0.0f);
    }

    return cachedMVP;
}

void rlpspNativeGetMVP(float out[16])
{
    const float *mvp = rlpspNativeGetMVPRef(NULL);

    memcpy(out, mvp, 16*sizeof(float));
}
