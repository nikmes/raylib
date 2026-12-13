/*
 * vram_reloc - P10-S38: static geometry in spare VRAM.
 *
 * A generated grid is big enough to matter (16,641 vertices, 20-byte bake = 333 KB), baked
 * with UploadMesh(..., false) so the relocation path runs. Phases:
 *   LEDGER  main-RAM and VRAM free before/after the bake
 *   WORK    120 frames, DRAWS draws each, work and swap from the counters harness
 *   CHURN   100 unload/rebuild cycles, VRAM free returns to its start
 *   ARENA   fill the arena, then a bake must fall back with vram=0
 *
 * A/B: build the driver with PSPGU_MESH_VRAM=0 to keep geometry in main RAM.
 */
#include "raylib.h"
#include <pspkernel.h>
#include <pspthreadman.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>
#include "psp_counters.h"

PSP_MODULE_INFO("vram_reloc", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

extern unsigned int pspguVramAllocStatic(unsigned int bytes) __attribute__((weak));
extern void pspguVramFreeStatic(unsigned int offset) __attribute__((weak));
extern unsigned int pspguVramFreeBytes(void) __attribute__((weak));

#define GRID 64
#define SIDE (GRID + 1)
#define FRAMES 60
#define DRAWS 8

static unsigned int vramFree(void)
{
    return (pspguVramFreeBytes != NULL)? pspguVramFreeBytes() : 0xFFFFFFFFu;
}

static Mesh buildGrid(void)
{
    // Unindexed triangle soup: the baked draw then hands one pointer to the GE, so the
    // measurement is the GE's vertex fetch, not the CPU's index expansion (114 T3).
    Mesh m = { 0 };
    m.vertexCount = GRID*GRID*6;
    m.triangleCount = GRID*GRID*2;
    m.vertices = (float *)malloc((size_t)m.vertexCount*3*sizeof(float));
    m.texcoords = (float *)malloc((size_t)m.vertexCount*2*sizeof(float));
    m.normals = (float *)malloc((size_t)m.vertexCount*3*sizeof(float));
    m.indices = NULL;

    int v = 0;
    for (int z = 0; z < GRID; z++)
        for (int x = 0; x < GRID; x++)
        {
            float x0 = (float)x/GRID*80.0f - 40.0f, x1 = (float)(x + 1)/GRID*80.0f - 40.0f;
            float z0 = (float)z/GRID*80.0f - 40.0f, z1 = (float)(z + 1)/GRID*80.0f - 40.0f;
            const float tri[6][3] = { { x0, 0.0f, z0 }, { x1, 0.0f, z0 }, { x1, 0.0f, z1 },
                                      { x0, 0.0f, z0 }, { x1, 0.0f, z1 }, { x0, 0.0f, z1 } };
            const float uv[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };

            for (int k = 0; k < 6; k++, v++)
            {
                m.vertices[v*3 + 0] = tri[k][0];
                m.vertices[v*3 + 1] = tri[k][1];
                m.vertices[v*3 + 2] = tri[k][2];
                m.texcoords[v*2 + 0] = uv[k][0];
                m.texcoords[v*2 + 1] = uv[k][1];
                m.normals[v*3 + 0] = 0.0f;
                m.normals[v*3 + 1] = 1.0f;
                m.normals[v*3 + 2] = 0.0f;
            }
        }

    return m;
}

int main(void)
{
    InitWindow(480, 272, "vram reloc");
    SetTargetFPS(0);

    struct mallinfo mi0 = mallinfo();
    int ram0 = (int)mi0.uordblks;
    unsigned int vr0 = vramFree();

    Mesh grid = buildGrid();
    UploadMesh(&grid, false);                 // bake (+ relocation when it fits)

    struct mallinfo mi1 = mallinfo();
    int ram1 = (int)mi1.uordblks;
    unsigned int vr1 = vramFree();
    int bakeBytes = grid.vertexCount*20;
    TraceLog(LOG_INFO, "LEDGER verts=%d bake_bytes=%d heap_delta=%d vram_used=%u",
             grid.vertexCount, bakeBytes, ram0 - ram1,
             (vr0 == 0xFFFFFFFFu)? 0u : (vr0 - vr1));

    Material mat = LoadMaterialDefault();
    Matrix identity = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };  // symmetric, order-safe
    Camera cam = { 0 };
    cam.position = (Vector3){ 0.0f, 70.0f, 70.0f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    PspCountersReset();
    float *ft = (float *)malloc(FRAMES*sizeof(float));
    double sum = 0.0;

    for (int f = 0; f < FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D(cam);
                for (int d = 0; d < DRAWS; d++) DrawMesh(grid, mat, identity);
            EndMode3D();
        EndDrawing();
        ft[f] = (float)GetFrameTime();
        sum += ft[f];
    }

    for (int i = 1; i < FRAMES; i++)
    {
        float v = ft[i];
        int j = i - 1;
        while ((j >= 0) && (ft[j] > v)) { ft[j + 1] = ft[j]; j--; }
        ft[j + 1] = v;
    }

    double swapAvg = (PspCountersSwapCalls() > 0)?
        (PspCountersSwapSeconds()/PspCountersSwapCalls())*1000.0 : 0.0;
    double workAvg = (float)(sum/FRAMES)*1000.0 - swapAvg;
    TraceLog(LOG_INFO, "WORK n=%d draws=%d median=%.3f work=%.3f swap=%.3f ms",
             FRAMES, DRAWS, (float)(ft[FRAMES/2]*1000.0), workAvg, swapAvg);

    // churn: the bake must free its run, and the ledger must come back
    unsigned int vrA = vramFree();
    for (int i = 0; i < 100; i++)
    {
        UnloadMesh(grid);
        grid = buildGrid();
        UploadMesh(&grid, false);
    }
    unsigned int vrB = vramFree();
    TraceLog(LOG_INFO, "CHURN cycles=100 vram_a=%u vram_b=%u ok=%d",
             vrA, vrB, (vrA == vrB));

    // full arena: every static request must fail, the bake must fall back
    static unsigned int runs[64];
    int runCount = 0;
    if (pspguVramAllocStatic != NULL)
    {
        // Down to the last block: a 480-byte bake rounds to 512, so the fill has to reach it.
        const unsigned int sizes[3] = { 64*1024, 8*1024, 512 };
        for (int k = 0; k < 3; k++)
        {
            for (;;)
            {
                unsigned int off = pspguVramAllocStatic(sizes[k]);
                if ((off == 0xFFFFFFFFu) || (runCount >= 64)) break;
                runs[runCount++] = off;
            }
        }
    }

    unsigned int vrC = vramFree();
    Mesh small = GenMeshCube(1.0f, 1.0f, 1.0f);
    UploadMesh(&small, false);                // must log vram=0
    unsigned int vrD = vramFree();
    TraceLog(LOG_INFO, "ARENA chunks=%d free_before=%u free_after=%u fell_back=%d",
             runCount, vrC, vrD, (vrC == vrD));

    for (int i = 0; i < runCount; i++)
        if (pspguVramFreeStatic != NULL) pspguVramFreeStatic(runs[i]);

    PspCountersDump("done", FRAMES);
    TraceLog(LOG_INFO, "DONE frames=%d", FRAMES);
    sceKernelSleepThread();
    return 0;
}
