/*
 * rl_native_math.h - P10-S47 (N1): the 2D matrix stack for the rl-native backend.
 *
 * The GE keeps the matrices (sceGum*), so a 2D frame composes and uploads them without the
 * driver's CPU matrix code. Queries that raylib makes for picking (rlGetMatrixModelview)
 * read the GE-side matrix back with sceGumStoreMatrix.
 */
#ifndef RL_NATIVE_MATH_H
#define RL_NATIVE_MATH_H

#include "raylib.h"

void rlpspNativeMathReset(void);            // identity projection/model, flush to the GE
void rlpspNativeMathFlush(void);            // sceGumUpdateMatrix: upload dirty stacks
void rlpspNativeMatrixMode(int mode);       // RL_PROJECTION / RL_MODELVIEW
void rlpspNativeLoadIdentity(void);
void rlpspNativePushMatrix(void);
void rlpspNativePopMatrix(void);
void rlpspNativeOrtho(float left, float right, float bottom, float top, float znear, float zfar);
void rlpspSetPerspective(float fovy, float aspect, float znear, float zfar);
void rlpspNativeFrustum(float left, float right, float bottom, float top, float znear, float zfar);
void rlpspNativeTranslatef(float x, float y, float z);
void rlpspNativeRotatef(float angle, float x, float y, float z);
void rlpspNativeScalef(float x, float y, float z);
void rlpspNativeMultMatrixf(const float *matf);
void rlpspNativeViewport(int x, int y, int width, int height);
void rlpspNativeSetMatrix(int mode, const Matrix *m);
Matrix rlpspNativeGetMatrixModelview(void);
Matrix rlpspNativeGetMatrixProjection(void);
typedef struct {
    int state;                  // -1 = stale, 0 = not 2D-affine, 1 = affine
    int identity;               // 1 when m0=m5=1, m12=m13=0
    float m0, m5, m12, m13;
} RlpspCull2D;

extern RlpspCull2D rlpspCull2DState;
void rlpspNativeCull2DRefresh(void);

// P18-S1: inline cached getter (the cache is invalidated by every matrix operation in
// rl_native_math.c) so the hot 2D cull path avoids an out-of-line call and four stores.
static inline int rlpspNativeGetCull2D(float *m0, float *m5, float *m12, float *m13)
{
    if (rlpspCull2DState.state < 0) rlpspNativeCull2DRefresh();
    if (!rlpspCull2DState.state) return 0;
    *m0 = rlpspCull2DState.m0;
    *m5 = rlpspCull2DState.m5;
    *m12 = rlpspCull2DState.m12;
    *m13 = rlpspCull2DState.m13;
    return 1;
}
void rlpspNativeGetMVP(float out[16]);
const float *rlpspNativeGetMVPRef(int *perspective);

#endif
