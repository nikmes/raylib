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
#include "pspgu_native.h"

#define DEG2RAD_NATIVE (3.14159265358979323846f/180.0f)

static int currentMode = GU_MODEL;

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
}

void rlpspNativePushMatrix(void)
{
    sceGumPushMatrix();
}

void rlpspNativePopMatrix(void)
{
    sceGumPopMatrix();
}

void rlpspNativeOrtho(float left, float right, float bottom, float top, float znear, float zfar)
{
    sceGumOrtho(left, right, bottom, top, znear, zfar);
}

// P10-S48 (N2): BeginMode3D's perspective, on the GE instead of a CPU frustum matrix.
// fovy is degrees, as raylib's Camera carries it.
void rlpspSetPerspective(float fovy, float aspect, float znear, float zfar)
{
    sceGumPerspective(fovy, aspect, znear, zfar);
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
}

void rlpspNativeRotatef(float angle, float x, float y, float z)
{
    // 2D only rotates about Z; the axis form keeps the general GL contract without a
    // soft-float matrix multiply in the common path.
    if ((x == 0.0f) && (y == 0.0f) && ((z == 1.0f) || (z == -1.0f)))
    {
        sceGumRotateZ(((z > 0.0f)? angle : -angle)*DEG2RAD_NATIVE);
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
    }
}

void rlpspNativeScalef(float x, float y, float z)
{
    ScePspFVector3 v = { x, y, z };

    sceGumScale(&v);
}

void rlpspNativeMultMatrixf(const float *matf)
{
    ScePspFMatrix4 gu;

    memcpy(&gu, matf, sizeof(gu));
    sceGumMultMatrix(&gu);
}

void rlpspNativeViewport(int x, int y, int width, int height)
{
    pspguNativeViewport(x, y, width, height);
}

Matrix rlpspNativeGetMatrixModelview(void)
{
    ScePspFMatrix4 gu;
    Matrix out;
    int previous = currentMode;

    sceGumMatrixMode(GU_MODEL);
    sceGumStoreMatrix(&gu);
    sceGumMatrixMode(previous);

    copyMatrix(&out, &gu);
    return out;
}

Matrix rlpspNativeGetMatrixProjection(void)
{
    ScePspFMatrix4 gu;
    Matrix out;
    int previous = currentMode;

    sceGumMatrixMode(GU_PROJECTION);
    sceGumStoreMatrix(&gu);
    sceGumMatrixMode(previous);

    copyMatrix(&out, &gu);
    return out;
}
