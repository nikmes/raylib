/*
 * cooked_loader_probe - P15-S2 (sprint 138) T3.
 *
 * Exercises the transparent cooked sibling resolution through the standard
 * LoadTexture / LoadModel entry points, plus the explicit Sprint 137 loaders.
 *
 * Arms:
 *   A  source-only (host0:/p15s2/src)      raw PNG/OBJ path
 *   B  cooked-only (host0:/p15s2/cooked)   source absent, *.pspa sibling only
 *   C  invalid sibling (host0:/p15s2/invalid)  zero handle + warning, no crash
 *   D  explicit PSP_LoadTextureCooked / PSP_LoadCookedMesh
 *   E  50x load/unload cycles, heap/VRAM delta
 *   F  per-asset load time (raw vs cooked), textures 64/128/256 and mesh
 */

#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <malloc.h>

#include "raylib.h"
#include "raymath.h"
#include "platforms/rlpsp_asset.h"

#ifndef PSP_COOKED_ASSETS
    #define PSP_COOKED_ASSETS 0
#endif

PSP_MODULE_INFO("cooked_loader_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define FRAMES 4
#define ROOT "host0:/p15s2/"

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static unsigned int renderScene(const char *texPath, const char *modelPath, int *ok)
{
    *ok = 0;
    Texture2D tex = LoadTexture(texPath);
    Model model = LoadModel(modelPath);
    if ((tex.id == 0) || (model.meshCount < 1) || (model.materials == NULL))
    {
        if (model.meshCount > 0) UnloadModel(model);
        if (tex.id != 0) UnloadTexture(tex);
        return 0;
    }
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    Camera cam = { 0 };
    cam.position = (Vector3){ 2.5f, 2.0f, 3.5f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    for (int f = 0; f < FRAMES; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            DrawTexture(tex, 10, 10, WHITE);
            BeginMode3D(cam);
                DrawModel(model, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
            EndMode3D();
        EndDrawing();
    }

    Image img = LoadImageFromScreen();
    unsigned int h = (img.data != NULL) ? hashImage(img) : 0;
    if (img.data != NULL) UnloadImage(img);
    UnloadModel(model);
    UnloadTexture(tex);
    *ok = 1;
    return h;
}

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }

int main(void)
{
    InitWindow(480, 272, "cooked_loader_probe");
    SetTargetFPS(0);
    int ok = 1;

    /* A: source-only */
    int aOk = 0;
    unsigned int aHash = renderScene(ROOT "src/hero.png", ROOT "src/cube.obj", &aOk);
    printf("PROBE A source-only ok=%d hash=%08x\n", aOk, aHash);
    ok &= aOk;

    /* B: cooked-only (source files absent) */
    if (PSP_COOKED_ASSETS == 1)
    {
        int bOk = 0;
        unsigned int bHash = renderScene(ROOT "cooked/hero.png", ROOT "cooked/cube.obj", &bOk);
        int same = (bOk && (bHash == aHash));
        printf("PROBE B cooked-only ok=%d hash=%08x same=%d\n", bOk, bHash, same);
        ok &= same;
    }
    else
    {
        int bOk = 0;
        unsigned int bHash = renderScene(ROOT "cooked/hero.png", ROOT "cooked/cube.obj", &bOk);
        printf("PROBE B cooked-only switch=0 ok=%d hash=%08x SKIP\n", bOk, bHash);
        ok &= (bOk == 0);
    }

    /* C: invalid sibling -> zeroed handles, no crash */
    {
        Texture2D badTex = LoadTexture(ROOT "invalid/hero.png");
        Model badModel = LoadModel(ROOT "invalid/cube.obj");
        int cOk = (badTex.id == 0) && (badModel.meshCount == 0);
        printf("PROBE C invalid texId=%u meshCount=%d %s\n", badTex.id, badModel.meshCount, cOk? "PASS" : "FAIL");
        ok &= cOk;
    }

    /* D: explicit Sprint 137 loaders */
    {
        Texture2D tex = PSP_LoadTextureCooked(ROOT "cooked/hero.png.pspa");
        Mesh mesh = PSP_LoadCookedMesh(ROOT "cooked/cube.obj.pspa");
        int dOk = (tex.id != 0) && (tex.width == 64) && (tex.height == 64) &&
                  (mesh.vertexCount > 0) && (mesh.triangleCount > 0);
        printf("PROBE D explicit tex=%u %dx%d mesh vc=%d tc=%d %s\n",
               tex.id, tex.width, tex.height, mesh.vertexCount, mesh.triangleCount, dOk? "PASS" : "FAIL");
        if (mesh.vertexCount > 0) UnloadMesh(mesh);
        if (tex.id != 0) UnloadTexture(tex);
        ok &= dOk;
    }

    /* E: 50 cycles of standard loaders on cooked-only assets */
    if (PSP_COOKED_ASSETS == 1)
    {
        SetTraceLogLevel(LOG_WARNING);
        int heap0 = heapUsed();
        int res0 = 0, res1 = 0, e1 = 0, r1 = 0, f1 = 0;
        PSP_GetResidencyStats(&res0, &e1, &r1, &f1);
        int cyclesOk = 1;
        for (int i = 0; i < 50; i++)
        {
            Texture2D tex = LoadTexture(ROOT "cooked/hero.png");
            Model model = LoadModel(ROOT "cooked/cube.obj");
            if ((tex.id == 0) || (model.meshCount < 1)) cyclesOk = 0;
            if (model.meshCount > 0) UnloadModel(model);
            if (tex.id != 0) UnloadTexture(tex);
        }
        int heap1 = heapUsed();
        PSP_GetResidencyStats(&res1, &e1, &r1, &f1);
        int delta = heap1 - heap0;
        int eOk = (cyclesOk && (delta <= 1024) && (delta >= -1024));
        printf("PROBE E cycles=50 heap=%d delta=%d resident=%d->%d %s\n",
               heap1 - heap0, delta, res0, res1, eOk? "PASS" : "FAIL");
        ok &= eOk;
        SetTraceLogLevel(LOG_INFO);
    }
    else
    {
        printf("PROBE E cycles=50 switch=0 SKIP\n");
    }

    /* F: load time, raw vs cooked (microseconds, 5 loads averaged) */
    {
        const int sizes[3] = { 64, 128, 256 };
        SetTraceLogLevel(LOG_WARNING);
        for (int s = 0; s < 3; s++)
        {
            char rawPath[64], cookedPath[64];
            snprintf(rawPath, sizeof(rawPath), ROOT "src/t%d.png", sizes[s]);
            snprintf(cookedPath, sizeof(cookedPath), ROOT "cooked/t%d.png", sizes[s]);

            long long t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Texture2D t = LoadTexture(rawPath); if (t.id) UnloadTexture(t); }
            long long raw = (sceKernelGetSystemTimeWide() - t0) / 5;

            long long cooked = -1;
            if (PSP_COOKED_ASSETS == 1)
            {
                t0 = sceKernelGetSystemTimeWide();
                for (int i = 0; i < 5; i++) { Texture2D t = LoadTexture(cookedPath); if (t.id) UnloadTexture(t); }
                cooked = (sceKernelGetSystemTimeWide() - t0) / 5;
            }
            printf("PROBE F tex %d raw=%lldus cooked=%lldus\n", sizes[s], raw, cooked);
        }

        long long t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++) { Model m = LoadModel(ROOT "src/cube.obj"); if (m.meshCount) UnloadModel(m); }
        long long raw = (sceKernelGetSystemTimeWide() - t0) / 5;

        long long cooked = -1;
        if (PSP_COOKED_ASSETS == 1)
        {
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Model m = LoadModel(ROOT "cooked/cube.obj"); if (m.meshCount) UnloadModel(m); }
            cooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        }
        printf("PROBE F mesh raw=%lldus cooked=%lldus\n", raw, cooked);
        SetTraceLogLevel(LOG_INFO);
    }

    /* G: FileExists microbenchmark (sibling probe cost) */
    {
        SetTraceLogLevel(LOG_WARNING);
        int hits = 0;
        long long t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 1000; i++) if (FileExists(ROOT "src/hero.png.pspa")) hits++;
        long long miss = sceKernelGetSystemTimeWide() - t0;
        t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 1000; i++) if (FileExists(ROOT "cooked/hero.png.pspa")) hits++;
        long long hit = sceKernelGetSystemTimeWide() - t0;
        printf("PROBE G FileExists miss=%lldus hit=%lldus per1000 hits=%d\n", miss, hit, hits);
        SetTraceLogLevel(LOG_INFO);
    }

    printf("COOKED_LOADER_PROBE %s (switch=%d)\n", ok? "PASS" : "FAIL", PSP_COOKED_ASSETS);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
