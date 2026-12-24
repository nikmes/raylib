/*
 * cooked_model_probe - P15-S4 (sprint 142) T5.
 * Runtime glTF control vs cooked PSPA1 v2 kind 6 model (multi-material, textured).
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "raylib.h"
extern void rlpspEnableCulling(int enable);

#ifndef PSP_COOKED_ASSETS
    #define PSP_COOKED_ASSETS 0
#endif

PSP_MODULE_INFO("cooked_model_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static void setupCam(Camera *c)
{
    memset(c, 0, sizeof(*c));
    c->position = (Vector3){ 0.0f, 1.0f, 4.0f };
    c->target = (Vector3){ 0.0f, 0.0f, 0.0f };
    c->up = (Vector3){ 0.0f, 1.0f, 0.0f };
    c->fovy = 45.0f;
    c->projection = CAMERA_PERSPECTIVE;
}

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static int countBright(Image img)
{
    const unsigned char *d = (const unsigned char *)img.data;
    int n = 0;
    for (int i = 0; i < img.width * img.height; i++)
        if (d[i * 4] > 80 || d[i * 4 + 1] > 80 || d[i * 4 + 2] > 80) n++;
    return n;
}

static unsigned int drawModelHash(Model m, int *bright)
{
    Camera cam; setupCam(&cam);
    for (int f = 0; f < 4; f++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            BeginMode3D(cam);
                DrawModel(m, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
            EndMode3D();
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (bright && img.data) *bright = countBright(img);
    if (img.data) UnloadImage(img);
    return h;
}

static int defaultTexId(void)
{
    Material dm = LoadMaterialDefault();
    int id = (int)dm.maps[MATERIAL_MAP_DIFFUSE].texture.id;
    RL_FREE(dm.maps);
    return id;
}

static void unloadControlModel(Model m, int defId)
{
    unsigned int ids[16];
    int n = 0;
    for (int i = 0; i < m.materialCount; i++)
    {
        if (!m.materials[i].maps) continue;
        unsigned int id = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture.id;
        if ((id == 0) || ((int)id == defId)) continue;
        int seen = 0;
        for (int k = 0; k < n; k++) if (ids[k] == id) { seen = 1; break; }
        if (!seen && n < 16) ids[n++] = id;
    }
    for (int i = 0; i < n; i++) UnloadTexture((Texture2D){ .id = ids[i] });
    UnloadModel(m);
}

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "cooked model probe");
    SetTargetFPS(0);
    rlpspEnableCulling(0);
    int ok = 1;
    int defId = defaultTexId();

    unsigned int controlHash = 0;
    {
        Model m = LoadModel("host0:/p15s4/model/src/model.glb");
        int mOk = (m.meshCount > 0) && (m.materialCount > 0) && (m.meshes != NULL);
        int bright = 0;
        if (mOk) controlHash = drawModelHash(m, &bright);
        printf("PROBE A source glTF meshes=%d mats=%d bright=%d hash=%08x %s\n",
               m.meshCount, m.materialCount, bright, controlHash, (mOk && bright > 100)? "PASS" : "FAIL");
        ok &= mOk && (bright > 100);
        if (mOk) unloadControlModel(m, defId);
    }

    if (PSP_COOKED_ASSETS == 1)
    {
        Model m = LoadModel("host0:/p15s4/model/cooked/model.glb");
        int mOk = (m.meshCount == 2) && (m.materialCount == 2) && (m.meshes != NULL);
        int bright = 0;
        unsigned int h = mOk? drawModelHash(m, &bright) : 0;
        int same = mOk && (h == controlHash) && (bright > 100);
        printf("PROBE B cooked-only meshes=%d mats=%d bright=%d hash=%08x match=%d %s\n",
               m.meshCount, m.materialCount, bright, h, h == controlHash, same? "PASS" : "FAIL");
        ok &= same;
        if (m.meshes) PSP_UnloadCookedModel(m);
    }
    else
    {
        Model m = LoadModel("host0:/p15s4/model/cooked/model.glb");
        int skipOk = (m.meshCount == 0) && (m.meshes == NULL);
        printf("PROBE B switch=0 cooked-only unavailable %s SKIP\n", skipOk? "PASS" : "FAIL");
        if (m.meshes) UnloadModel(m);
        ok &= skipOk;
    }

    {
        Model m = PSP_LoadCookedModel("host0:/p15s4/model/cooked/model.glb.pspa");
        int mOk = (m.meshCount == 2) && (m.materialCount == 2) && (m.meshes != NULL);
        int bright = 0;
        unsigned int h = mOk? drawModelHash(m, &bright) : 0;
        int same = mOk && (h == controlHash) && (bright > 100);
        printf("PROBE C explicit meshes=%d mats=%d hash=%08x match=%d %s\n",
               m.meshCount, m.materialCount, h, h == controlHash, same? "PASS" : "FAIL");
        ok &= same;
        if (m.meshes) PSP_UnloadCookedModel(m);
    }

    if (PSP_COOKED_ASSETS == 1)
    {
        Model bad = LoadModel("host0:/p15s4/model/invalid/model.glb");
        int cOk = (bad.meshCount == 0) && (bad.meshes == NULL);
        printf("PROBE D invalid sibling meshes=%d %s\n", bad.meshCount, cOk? "PASS" : "FAIL");
        if (bad.meshes) UnloadModel(bad);
        Model b2 = PSP_LoadCookedModel("host0:/p15s4/model/invalid/model.glb.pspa");
        int c2 = (b2.meshCount == 0);
        printf("PROBE D explicit invalid meshes=%d %s\n", b2.meshCount, c2? "PASS" : "FAIL");
        if (b2.meshes) UnloadModel(b2);
        ok &= cOk && c2;
    }
    else printf("PROBE D switch=0 invalid-sibling SKIP\n");

    if (PSP_COOKED_ASSETS == 1)
    {
        int res0 = 0, e0 = 0, r0 = 0, f0 = 0;
        PSP_GetResidencyStats(&res0, &e0, &r0, &f0);
        SetTraceLogLevel(LOG_WARNING);
        int h0 = heapUsed();
        int eOk = 1;
        for (int i = 0; i < 50; i++)
        {
            Model m = LoadModel("host0:/p15s4/model/cooked/model.glb");
            if ((m.meshCount == 0) || !m.meshes) eOk = 0;
            if (m.meshes) PSP_UnloadCookedModel(m);
        }
        int d = heapUsed() - h0;
        int res1 = 0, e1 = 0, r1 = 0, f1 = 0;
        PSP_GetResidencyStats(&res1, &e1, &r1, &f1);
        int leakOk = eOk && (d <= 1024) && (d >= -1024);
        printf("PROBE E cycles=50 heapDelta=%d resident=%d->%d %s\n",
               d, res0, res1, leakOk? "PASS" : "FAIL");
        ok &= leakOk;
        SetTraceLogLevel(LOG_INFO);
    }
    else printf("PROBE E switch=0 leak cycles SKIP\n");

    {
        SetTraceLogLevel(LOG_WARNING);
        long long t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++)
        {
            Model m = LoadModel("host0:/p15s4/model/src/model.glb");
            if (m.meshes) unloadControlModel(m, defId);
        }
        long long raw = (sceKernelGetSystemTimeWide() - t0) / 5;
        long long cooked = -1;
        if (PSP_COOKED_ASSETS == 1)
        {
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++)
            {
                Model m = LoadModel("host0:/p15s4/model/cooked/model.glb");
                if (m.meshes) PSP_UnloadCookedModel(m);
            }
            cooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        }
        printf("PROBE F model raw=%lldus cooked=%lldus\n", raw, cooked);
        SetTraceLogLevel(LOG_INFO);
    }

    {
        Model show = PSP_LoadCookedModel("host0:/p15s4/model/cooked/model.glb.pspa");
        Camera cam; setupCam(&cam);
        for (int f = 0; f < 2; f++)
        {
            BeginDrawing();
                ClearBackground((Color){ 10, 20, 30, 255 });
                if (show.meshes)
                {
                    BeginMode3D(cam);
                        DrawModel(show, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
                    EndMode3D();
                }
            EndDrawing();
        }
        /* keep final-frame assets resident until the host resets the module */
    }

    printf("COOKED_MODEL_PROBE %s (switch=%d)\n", ok? "PASS" : "FAIL", PSP_COOKED_ASSETS);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
