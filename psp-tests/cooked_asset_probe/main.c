/*
 * cooked_asset_probe - P15-S1 (sprint 137) T5 / T3/T4 verification.
 *
 * Covers: all six PSM formats with pixel readback, residency eviction + reload parity,
 * invalid texture/mesh blobs (zero handle + no leak), cooked mesh vs raw OBJ draw
 * parity, 50-cycle load/unload leak checks, and raw-vs-cooked load times.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "raylib.h"
#include "rlgl.h"

PSP_MODULE_INFO("cooked_asset_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define SCR_W 480
#define SCR_H 272
#define QUADS 4

static const Color QUAD_EXPECT[QUADS] = {
    { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 255, 255 }
};

static int colorNear(Color got, Color want, int tol)
{
    int dr = (int)got.r - (int)want.r; if (dr < 0) dr = -dr;
    int dg = (int)got.g - (int)want.g; if (dg < 0) dg = -dg;
    int db = (int)got.b - (int)want.b; if (db < 0) db = -db;
    return (dr <= tol) && (dg <= tol) && (db <= tol);
}

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static unsigned int drawTexHash(Texture2D tex)
{
    for (int f = 0; f < 2; f++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            if (tex.id) DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                                       (Rectangle){ 0, 0, 128, 128 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (img.data) UnloadImage(img);
    return h;
}

static void drawTexFrame(Texture2D tex)
{
    BeginDrawing();
        ClearBackground(BLACK);
        if (tex.id) DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                                   (Rectangle){ 0, 0, 128, 128 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndDrawing();
}

static void idleFrames(int n)
{
    for (int i = 0; i < n; i++)
    {
        BeginDrawing();
            ClearBackground(BLACK);
            DrawRectangle(0, 0, 4, 4, WHITE);
        EndDrawing();
    }
}

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }

static unsigned int drawModelHash(Model model, Texture2D tex)
{
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    Camera cam = { 0 };
    cam.position = (Vector3){ 2.5f, 2.0f, 3.5f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    for (int f = 0; f < 4; f++)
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
    unsigned int h = img.data ? hashImage(img) : 0;
    if (img.data) UnloadImage(img);
    return h;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(SCR_W, SCR_H, "cooked asset probe");
    SetTargetFPS(0);
    int ok = 1;

    /* A: all six PSM formats, pixel readback */
    {
        const char *names[6] = { "8888", "5650", "5551", "4444", "t8", "t4" };
        const char *files[6] = { "pa_8888.pspa", "pa_5650.pspa", "pa_5551.pspa",
                                 "pa_4444.pspa", "pa_t8.pspa", "pa_t4.pspa" };
        Texture2D t[6] = { { 0 } };
        for (int i = 0; i < 6; i++)
        {
            char path[64];
            snprintf(path, sizeof(path), "host0:/%s", files[i]);
            t[i] = PSP_LoadTextureCooked(path);
        }
        for (int i = 0; i < 6; i++)
        {
            int fOk = (t[i].id != 0) && (t[i].width == 32) && (t[i].height == 32);
            int pixOk = 0;
            if (fOk)
            {
                for (int f = 0; f < 2; f++)
                {
                    BeginDrawing();
                        ClearBackground(BLACK);
                        DrawTexturePro(t[i], (Rectangle){ 0, 0, (float)t[i].width, (float)t[i].height },
                                       (Rectangle){ 0, 0, 128, 128 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
                    EndDrawing();
                }
                Image img = LoadImageFromScreen();
                Color c0 = GetImageColor(img, 32, 32);
                Color c1 = GetImageColor(img, 96, 32);
                Color c2 = GetImageColor(img, 32, 96);
                Color c3 = GetImageColor(img, 96, 96);
                UnloadImage(img);
                pixOk = colorNear(c0, QUAD_EXPECT[0], 16) && colorNear(c1, QUAD_EXPECT[1], 16) &&
                        colorNear(c2, QUAD_EXPECT[2], 16) && colorNear(c3, QUAD_EXPECT[3], 16);
                printf("PROBE A %-4s id=%u %dx%d fmt=%d pixels=%d,%d,%d | %d,%d,%d | %d,%d,%d | %d,%d,%d %s\n",
                       names[i], t[i].id, t[i].width, t[i].height, (int)t[i].format,
                       c0.r, c0.g, c0.b, c1.r, c1.g, c1.b, c2.r, c2.g, c2.b, c3.r, c3.g, c3.b,
                       (fOk && pixOk)? "PASS" : "FAIL");
            }
            else printf("PROBE A %-4s id=%u %dx%d FAIL\n", names[i], t[i].id, t[i].width, t[i].height);
            ok &= (fOk && pixOk);
        }
        for (int i = 0; i < 6; i++) if (t[i].id) UnloadTexture(t[i]);
    }

    /* B: residency eviction and reload parity */
    {
        int res0 = 0, ev0 = 0, rel0 = 0, fail0 = 0;
        PSP_GetResidencyStats(&res0, &ev0, &rel0, &fail0);
        Texture2D big[5] = { { 0 } };
        big[0] = PSP_LoadTextureCooked("host0:/pa_big_8888.pspa");
        unsigned int h0 = drawTexHash(big[0]);
        int loadsOk = (big[0].id != 0);
        for (int i = 1; i < 5; i++)
        {
            idleFrames(3);
            big[i] = PSP_LoadTextureCooked("host0:/pa_big_8888.pspa");
            if (big[i].id == 0) loadsOk = 0;
            else drawTexFrame(big[i]);
        }
        idleFrames(3);
        unsigned int h1 = drawTexHash(big[0]);
        int res1 = 0, ev1 = 0, rel1 = 0, fail1 = 0;
        PSP_GetResidencyStats(&res1, &ev1, &rel1, &fail1);
        int rOk = loadsOk && (h0 == h1) && ((rel1 - rel0) > 0) && ((fail1 - fail0) == 0);
        printf("PROBE B reload h0=%08x h1=%08x match=%d resident=%d->%d evict=%d reload=%d fail=%d %s\n",
               h0, h1, h0 == h1, res0, res1, ev1 - ev0, rel1 - rel0, fail1 - fail0, rOk? "PASS" : "FAIL");
        for (int i = 0; i < 5; i++) if (big[i].id) UnloadTexture(big[i]);
        ok &= rOk;
    }

    /* C: invalid texture and mesh blobs return zero handles and leak nothing */
    {
        const char *bt[3] = { "host0:/bad_tex_magic.pspa", "host0:/bad_tex_trunc.pspa", "host0:/bad_tex_kind.pspa" };
        const char *bm[3] = { "host0:/bad_mesh_magic.pspa", "host0:/bad_mesh_trunc.pspa", "host0:/bad_mesh_kind.pspa" };
        SetTraceLogLevel(LOG_WARNING);
        int heap0 = heapUsed();
        int cOk = 1;
        for (int i = 0; i < 3; i++)
        {
            Texture2D t = PSP_LoadTextureCooked(bt[i]);
            Mesh m = PSP_LoadCookedMesh(bm[i]);
            printf("PROBE C %d tex.id=%u mesh.vc=%d\n", i, t.id, m.vertexCount);
            if ((t.id != 0) || (m.vertexCount != 0) || (m.vertices != NULL)) cOk = 0;
            if (m.vertexCount > 0) PSP_UnloadCookedMesh(m);
        }
        int d = heapUsed() - heap0;
        Mesh missing = PSP_LoadCookedMesh("host0:/missing.pspa");
        if ((missing.vertexCount != 0) || (missing.vertices != NULL)) cOk = 0;
        printf("PROBE C invalid heapDelta=%d %s\n", d, (cOk && (d <= 512) && (d >= -512))? "PASS" : "FAIL");
        ok &= cOk && (d <= 512) && (d >= -512);
        SetTraceLogLevel(LOG_INFO);
    }

    /* D: cooked mesh draw parity vs raw OBJ */
    {
        Texture2D tex = PSP_LoadTextureCooked("host0:/pa_8888.pspa");
        Mesh cm = PSP_LoadCookedMesh("host0:/p15s1_cube.pspa");
        int mOk = (cm.vertexCount > 0) && (cm.triangleCount > 0) &&
                  (cm.vertices != NULL) && (cm.normals != NULL) && (cm.texcoords != NULL) && (cm.indices != NULL);
        unsigned int hc = 0, hr = 0;
        if (mOk)
        {
            Model mm = LoadModelFromMesh(cm);
            UploadMesh(&mm.meshes[0], false);
            hc = drawModelHash(mm, tex);
            UnloadModel(mm);

            Model rm = LoadModel("host0:/p15s1_cube.obj");
            if (rm.meshCount > 0) hr = drawModelHash(rm, tex);
            else mOk = 0;
            if (rm.meshCount > 0) UnloadModel(rm);
        }
        int dOk = mOk && (hc != 0) && (hc == hr);
        printf("PROBE D mesh vc=%d tc=%d cooked=%08x raw=%08x match=%d %s\n",
               cm.vertexCount, cm.triangleCount, hc, hr, hc == hr, dOk? "PASS" : "FAIL");
        if (tex.id) UnloadTexture(tex);
        ok &= dOk;
    }

    /* E: 50 load/unload cycles, heap and residency */
    {
        int res0 = 0, ev0 = 0, rel0 = 0, fail0 = 0;
        PSP_GetResidencyStats(&res0, &ev0, &rel0, &fail0);
        SetTraceLogLevel(LOG_WARNING);
        int h0 = heapUsed();
        int eOk = 1;
        for (int i = 0; i < 50; i++)
        {
            Mesh m = PSP_LoadCookedMesh("host0:/p15s1_cube.pspa");
            if (m.vertexCount <= 0) eOk = 0;
            if (m.vertexCount > 0) PSP_UnloadCookedMesh(m);
        }
        int dMesh = heapUsed() - h0;
        int h1 = heapUsed();
        for (int i = 0; i < 50; i++)
        {
            Texture2D t = PSP_LoadTextureCooked("host0:/pa_8888.pspa");
            if (t.id == 0) eOk = 0;
            if (t.id) UnloadTexture(t);
        }
        int dTex = heapUsed() - h1;
        int res1 = 0, ev1 = 0, rel1 = 0, fail1 = 0;
        PSP_GetResidencyStats(&res1, &ev1, &rel1, &fail1);
        int leakOk = (dMesh <= 512) && (dMesh >= -512) && (dTex <= 512) && (dTex >= -512);
        printf("PROBE E cycles=50 meshDelta=%d texDelta=%d resident=%d->%d %s\n",
               dMesh, dTex, res0, res1, (eOk && leakOk)? "PASS" : "FAIL");
        ok &= eOk && leakOk;
        SetTraceLogLevel(LOG_INFO);
    }

    /* F: raw vs cooked load times and RAM deltas */
    {
        const int sizes[3] = { 64, 128, 256 };
        SetTraceLogLevel(LOG_WARNING);
        for (int s = 0; s < 3; s++)
        {
            char rawPath[64], cookedPath[64];
            snprintf(rawPath, sizeof(rawPath), "host0:/p15s1_t%d.png", sizes[s]);
            snprintf(cookedPath, sizeof(cookedPath), "host0:/p15s1_t%d.pspa", sizes[s]);
            long long t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Texture2D t = LoadTexture(rawPath); if (t.id) UnloadTexture(t); }
            long long raw = (sceKernelGetSystemTimeWide() - t0) / 5;
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Texture2D t = PSP_LoadTextureCooked(cookedPath); if (t.id) UnloadTexture(t); }
            long long cooked = (sceKernelGetSystemTimeWide() - t0) / 5;
            int hb = heapUsed();
            Texture2D tr = LoadTexture(rawPath);
            int hRaw = heapUsed() - hb;
            int idOk = (tr.id != 0);
            if (tr.id) UnloadTexture(tr);
            hb = heapUsed();
            Texture2D tc = PSP_LoadTextureCooked(cookedPath);
            int hCooked = heapUsed() - hb;
            if (tc.id == 0) idOk = 0;
            if (tc.id) UnloadTexture(tc);
            printf("PROBE F tex %d raw=%lldus cooked=%lldus ramRaw=%d ramCooked=%d %s\n",
                   sizes[s], raw, cooked, hRaw, hCooked, idOk? "PASS" : "FAIL");
            ok &= idOk;
        }

        long long t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++) { Model m = LoadModel("host0:/p15s1_cube.obj"); if (m.meshCount) UnloadModel(m); }
        long long raw = (sceKernelGetSystemTimeWide() - t0) / 5;
        t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++)
        {
            Mesh m = PSP_LoadCookedMesh("host0:/p15s1_cube.pspa");
            if (m.vertexCount) { UploadMesh(&m, false); UnloadMesh(m); }
        }
        long long cooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        printf("PROBE F mesh raw=%lldus cooked=%lldus\n", raw, cooked);
        SetTraceLogLevel(LOG_INFO);
    }

    printf("COOKED_ASSET_PROBE %s\n", ok? "PASS" : "FAIL");
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
