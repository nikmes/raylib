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
int rlpspNativeGetCull2D(float *m0, float *m5, float *m12, float *m13);
void rlpspNativeGetMVP(float out[16]);
const float *rlpspNativeGetMVPRef(int *perspective);

#endif
