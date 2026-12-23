/*
 * classifier_probe - P10-S59 (sprint 141): deterministic per-instance classifier parity
 * and isolated timing probe.
 *
 * Builds a fixed grid of transforms, classifies each with pspGeClassifyMeshRef under a
 * perspective camera and an ortho control block, and prints a FNV hash over the class
 * sequence plus per-class totals and isolated us/call. Library arms PSP_CULL_FAST=0/1
 * produce the same CLASSHASH and totals; arm 3 (P10-S60 guard-band hybrid) may move
 * culled-inside-guard-band objects to clean, which the separate CLASSEDGE block and the
 * lane comparison record (no object outside the exact clean set may be accepted).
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
#define EDGE_COUNT 96

#define PROBE_TAN225 0.41421356f
#define PROBE_ASPECT (480.0f/272.0f)

static Matrix xforms[XFORM_COUNT];
static Matrix edgeXforms[EDGE_COUNT];
static int edgeN;
static int clsList[XFORM_COUNT];
static int idxClean[XFORM_COUNT], idxDirty[XFORM_COUNT], idxCull[XFORM_COUNT];
static int nClean, nDirty, nCull;

// Boundary block for the guard band (7.9/8.0/8.53 NDC), near/far and wholly off-screen
// objects still inside the guard band. Kept separate from the 4096-transform CLASSHASH so
// the Sprint 141 baseline hash a4b76078 stays comparable across arms 0/1/3.
static void addEdge(float nx, float ny, float z, float s)
{
    if (edgeN >= EDGE_COUNT) return;

    float d = 4.0f - z;
    if (d < 0.05f) d = 0.05f;
    float halfW = d*PROBE_TAN225*PROBE_ASPECT;
    float halfH = d*PROBE_TAN225;
    float x = nx*halfW;
    float y = 1.0f + ny*halfH;

    edgeXforms[edgeN++] = MatrixMultiply(MatrixMultiply(MatrixScale(s, s, s), MatrixRotateZ(0.2f)),
                                         MatrixTranslate(x, y, z));
}

static void buildEdgeTransforms(void)
{
    static const float band[] = { 7.7f, 7.9f, 7.95f, 8.0f, 8.53f, 9.0f };
    static const float zs[] = { -8.0f, -16.0f };

    edgeN = 0;
    for (unsigned i = 0; i < sizeof(band)/sizeof(band[0]); i++)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            for (unsigned k = 0; k < sizeof(zs)/sizeof(zs[0]); k++)
            {
                addEdge(side*band[i], 0.0f, zs[k], 0.4f);
                addEdge(0.0f, side*band[i], zs[k], 0.4f);
            }
        }
    }
    // Wholly outside the visible screen but inside the 7.9 guard band (culled by exact arm).
    static const float off[] = { 3.0f, 5.0f, 7.0f };
    for (unsigned i = 0; i < sizeof(off)/sizeof(off[0]); i++)
    {
        addEdge(off[i], 0.0f, -10.0f, 0.3f);
        addEdge(-off[i], 0.0f, -10.0f, 0.3f);
        addEdge(0.0f, off[i], -10.0f, 0.3f);
        addEdge(0.0f, -off[i], -10.0f, 0.3f);
    }
    // Near-plane and far-plane margins.
    addEdge(0.0f, 0.0f, 3.94f, 0.2f);
    addEdge(0.0f, 0.0f, 3.95f, 0.2f);
    addEdge(0.0f, 0.0f, 3.96f, 0.2f);
    addEdge(0.0f, 0.0f, -90.0f, 1.0f);
    addEdge(0.0f, 0.0f, -94.0f, 1.0f);
    addEdge(0.0f, 0.0f, -98.0f, 1.0f);
}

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
    buildEdgeTransforms();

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
                int cls = pspGeClassifyMeshRef(&cube, &xforms[i]);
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
                int cls = pspGeClassifyMeshRef(&cube, &xforms[i*17]);
                if (cls == 2) ortho2++;
                hash ^= (unsigned int)(cls + 1);
                hash *= 16777619u;
            }
        EndMode3D();
    EndDrawing();

    int ecounts[3] = { 0, 0, 0 };
    unsigned int ehash = 2166136261u;
    BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);
            for (int i = 0; i < edgeN; i++)
            {
                int cls = pspGeClassifyMeshRef(&cube, &edgeXforms[i]);
                if ((cls >= 0) && (cls <= 2)) ecounts[cls]++;
                ehash ^= (unsigned int)(cls + 1);
                ehash *= 16777619u;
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
            for (int i = 0; i < XFORM_COUNT; i++) acc += pspGeClassifyMeshRef(&cube, &xforms[i]);
            acc = 0;
            SceInt64 t0 = sceKernelGetSystemTimeWide();
            for (int p = 0; p < BENCH_PASSES; p++)
                for (int i = 0; i < XFORM_COUNT; i++) acc += pspGeClassifyMeshRef(&cube, &xforms[i]);
            SceInt64 t1 = sceKernelGetSystemTimeWide();
            usAll = (double)(t1 - t0)/nAll;

            if (nClean > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nClean; j++) acc += pspGeClassifyMeshRef(&cube, &xforms[idxClean[j]]);
                t1 = sceKernelGetSystemTimeWide();
                usClean = (double)(t1 - t0)/(nClean*BENCH_PASSES);
            }
            if (nDirty > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nDirty; j++) acc += pspGeClassifyMeshRef(&cube, &xforms[idxDirty[j]]);
                t1 = sceKernelGetSystemTimeWide();
                usDirty = (double)(t1 - t0)/(nDirty*BENCH_PASSES);
            }
            if (nCull > 0)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int p = 0; p < BENCH_PASSES; p++)
                    for (int j = 0; j < nCull; j++) acc += pspGeClassifyMeshRef(&cube, &xforms[idxCull[j]]);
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
    TraceLog(LOG_INFO, "CLASSEDGE %08x clean=%d dirty=%d cull=%d n=%d",
             ehash, ecounts[1], ecounts[2], ecounts[0], edgeN);
    TraceLog(LOG_INFO, "DONE frames 2 arm=%d", EXPECT_CULL_FAST);
    sceKernelSleepThread();
    return 0;
}
