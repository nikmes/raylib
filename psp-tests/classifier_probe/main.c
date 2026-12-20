/*
 * classifier_probe - P10-S59 (sprint 141): deterministic per-instance classifier parity
 * and isolated timing probe.
 *
 * Builds a fixed grid of transforms, classifies each with pspGeClassifyMesh under a
 * perspective camera and an ortho control block, and prints a FNV hash over the class
 * sequence plus per-class totals and isolated us/call. Two library arms (PSP_CULL_FAST=0/1)
 * must produce the same CLASSHASH and totals.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "platforms/rlpsp_mesh.h"

PSP_MODULE_INFO("classifier_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef EXPECT_CULL_FAST
    #define EXPECT_CULL_FAST 0
#endif

#define XFORM_COUNT 4096
#define BENCH_PASSES 8

static Matrix xforms[XFORM_COUNT];
static int clsList[XFORM_COUNT];
static int idxClean[XFORM_COUNT], idxDirty[XFORM_COUNT], idxCull[XFORM_COUNT];
static int nClean, nDirty, nCull;

#define PROBE_TAN225 0.41421356f
#define PROBE_ASPECT (480.0f/272.0f)

static void buildTransforms(void)
{
    for (int i = 0; i < XFORM_COUNT; i++)
    {
        float x, y, z, s, ang;

        if (i < 3072)
        {
            int ix = i & 31;
            int iy = (i >> 5) % 12;
            int iz = (i / (32*12)) % 8;
            x = ((float)ix - 16.0f)*1.6f;
            y = ((float)iy - 6.0f)*1.8f;
            z = ((float)iz - 5.0f)*2.5f + 0.5f;
            s = 0.4f + 0.1f*(float)(i & 7);
            ang = (float)(i & 15)*0.3f;
        }
        else if (i < 3840)
        {
            int j = i - 3072;
            z = -10.0f + (float)(j % 8)*1.5f;
            float d = 4.0f - z;
            float halfW = d*PROBE_TAN225*PROBE_ASPECT;
            float side = ((j / 8) & 1)? 1.0f : -1.0f;
            float nx = 6.0f + 0.6f*(float)((j / 2) % 16);
            x = side*nx*halfW;
            y = ((float)((j / 128) % 4) - 1.5f)*1.5f;
            s = 0.5f + 0.15f*(float)((j / 16) & 7);
            ang = (float)(j & 15)*0.25f;
        }
        else if (i < 3968)
        {
            int j = i - 3840;
            z = -10.0f + (float)(j % 8)*1.5f;
            float d = 4.0f - z;
            float halfH = d*PROBE_TAN225;
            float side = ((j / 8) & 1)? 1.0f : -1.0f;
            float ny = 6.0f + 0.6f*(float)((j / 2) % 16);
            y = 1.0f + side*ny*halfH;
            x = ((float)((j / 128) % 4) - 1.5f)*1.5f;
            s = 0.5f + 0.15f*(float)((j / 16) & 7);
            ang = (float)(j & 15)*0.25f;
        }
        else if (i < 4032)
        {
            int j = i - 3968;
            x = ((float)(j % 4) - 1.5f)*0.1f;
            y = 1.0f + ((float)((j / 4) % 4) - 1.5f)*0.1f;
            z = 3.95f + 0.01f*(float)((j / 16) % 4);
            s = 0.5f + 0.15f*(float)(j & 3);
            ang = (float)(j & 7)*0.3f;
        }
        else
        {
            int j = i - 4032;
            x = ((float)(j % 4) - 1.5f)*1.0f;
            y = 1.0f + ((float)((j / 4) % 4) - 1.5f)*1.0f;
            z = -94.0f - 2.0f*(float)((j / 16) % 4);
            s = 1.0f + 0.7f*(float)(j & 3);
            ang = (float)(j & 7)*0.3f;
        }

        xforms[i] = MatrixMultiply(MatrixMultiply(MatrixScale(s, s, s), MatrixRotateY(ang)),
                                   MatrixTranslate(x, y, z));
    }
}

int main(void)
{
    InitWindow(480, 272, "classifier_probe");
    SetTargetFPS(0);
    rlpspEnableCulling(1);

    Mesh cube = GenMeshCube(1.5f, 1.5f, 1.5f);
    buildTransforms();

    Camera cam = { 0 };
    cam.position = (Vector3){ 0.0f, 1.0f, 4.0f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    Camera ocam = cam;
    ocam.fovy = 8.0f;
    ocam.projection = CAMERA_ORTHOGRAPHIC;

    int counts[3] = { 0, 0, 0 };
    unsigned int hash = 2166136261u;

    BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);
            for (int i = 0; i < XFORM_COUNT; i++)
            {
                int cls = pspGeClassifyMesh(&cube, xforms[i]);
                clsList[i] = cls;
                if (cls == 0) idxCull[nCull++] = i;
                else if (cls == 1) idxClean[nClean++] = i;
                else idxDirty[nDirty++] = i;
                if ((cls >= 0) && (cls <= 2)) counts[cls]++;
                hash ^= (unsigned int)(cls + 1);
                hash *= 16777619u;
            }
        EndMode3D();
    EndDrawing();

    int ortho2 = 0;
    int orthoN = 64;
    BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(ocam);
            for (int i = 0; i < orthoN; i++)
            {
                int cls = pspGeClassifyMesh(&cube, xforms[i*17]);
                if (cls == 2) ortho2++;
                hash ^= (unsigned int)(cls + 1);
                hash *= 16777619u;
            }
        EndMode3D();
    EndDrawing();

    volatile int sink = 0;
    int acc = 0;
    double usAll = 0.0, usClean = 0.0, usDirty = 0.0, usCull = 0.0;
    int nAll = XFORM_COUNT*BENCH_PASSES;

    BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);
            for (int i = 0; i < XFORM_COUNT; i++) acc += pspGeClassifyMesh(&cube, xforms[i]);
            acc = 0;
            SceInt64 t0 = sceKernelGetSystemTimeWide();
            for (int p = 0; p < BENCH_PASSES; p++)
                for (int i = 0; i < XFORM_COUNT; i++) acc += pspGeClassifyMesh(&cube, xforms[i]);
            SceInt64 t1 = sceKernelGetSystemTimeWide();
            usAll = (double)(t1 - t0)/nAll;

            if (nClean > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nClean; j++) acc += pspGeClassifyMesh(&cube, xforms[idxClean[j]]);
                t1 = sceKernelGetSystemTimeWide();
                usClean = (double)(t1 - t0)/(nClean*BENCH_PASSES);
            }
            if (nDirty > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nDirty; j++) acc += pspGeClassifyMesh(&cube, xforms[idxDirty[j]]);
                t1 = sceKernelGetSystemTimeWide();
                usDirty = (double)(t1 - t0)/(nDirty*BENCH_PASSES);
            }
            if (nCull > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nCull; j++) acc += pspGeClassifyMesh(&cube, xforms[idxCull[j]]);
                t1 = sceKernelGetSystemTimeWide();
                usCull = (double)(t1 - t0)/(nCull*BENCH_PASSES);
            }
        EndMode3D();
    EndDrawing();
    sink = acc;

    TraceLog(LOG_INFO, "CLASSHASH %08x clean=%d dirty=%d cull=%d ortho2=%d/%d",
             hash, counts[1], counts[2], counts[0], ortho2, orthoN);
    TraceLog(LOG_INFO, "CLASSBENCH all=%.3f clean=%.3f dirty=%.3f cull=%.3f n=%d acc=%d sink=%d",
             usAll, usClean, usDirty, usCull, nAll, acc, (int)sink);
    TraceLog(LOG_INFO, "DONE frames 2 arm=%d", EXPECT_CULL_FAST);
    sceKernelSleepThread();
    return 0;
}
