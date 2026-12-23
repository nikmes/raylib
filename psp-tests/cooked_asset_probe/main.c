#include <pspkernel.h>
#include <stdio.h>
#include "raylib.h"
#include "rlgl.h"
PSP_MODULE_INFO("cooked_asset_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
int main(void)
{
    InitWindow(480, 272, "cooked asset probe");
    SetTargetFPS(0);
    const char *texs[3] = { "host0:/pa_8888.pspa", "host0:/pa_5650.pspa", "host0:/pa_t8.pspa" };
    int ok = 1;
    Texture2D t[3];
    for (int i = 0; i < 3; i++)
    {
        t[i] = PSP_LoadTextureCooked(texs[i]);
        printf("PSPA1 tex%d id=%u %dx%d mip=%d fmt=%d\n", i, t[i].id, t[i].width, t[i].height, t[i].mipmaps, t[i].format);
        if (t[i].id == 0 || t[i].width != 16 || t[i].height != 16) ok = 0;
    }
    Mesh m = PSP_LoadCookedMesh("host0:/cube.pspa");
    printf("PSPA1 mesh vc=%d tc=%d v=%p n=%p uv=%p idx=%p\n", m.vertexCount, m.triangleCount,
           (void *)m.vertices, (void *)m.normals, (void *)m.texcoords, (void *)m.indices);
    if (m.vertexCount <= 0 || m.triangleCount <= 0 || !m.vertices || !m.indices) ok = 0;
    Mesh bad = PSP_LoadCookedMesh("host0:/missing.pspa");
    if (bad.vertexCount != 0 || bad.vertices != NULL) ok = 0;
    BeginDrawing(); ClearBackground(BLACK);
    for (int i = 0; i < 3; i++) if (t[i].id) DrawTexture(t[i], 20 + i*40, 20, WHITE);
    EndDrawing();
    printf("COOKED_ASSET_PROBE %s\n", ok? "PASS" : "FAIL");
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
