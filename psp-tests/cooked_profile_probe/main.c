/*
 * cooked_profile_probe - P15-S5 (sprint 152) T2/T3/T4 verification.
 *
 * One deterministic cooked-only scene, built against either:
 *   standard library + PSP_COOKED_ASSETS=1 (control)
 *   PSP_COOKED_ONLY=1 profile (runtime decoders compiled out)
 * The final frame hash must match; profile-only checks confirm raw decoders are
 * absent, missing/invalid assets return zero handles, file I/O callbacks work,
 * and the frame/load budgets are recorded.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include "raylib.h"
#include "raymath.h"
#include "platforms/rlpsp_asset.h"

#ifndef PSP_COOKED_ASSETS
    #define PSP_COOKED_ASSETS 0
#endif
#ifndef PSP_COOKED_ONLY
    #define PSP_COOKED_ONLY 0
#endif

PSP_MODULE_INFO("cooked_profile_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define ROOT "host0:/"

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static int heapUsed(void)
{
    struct mallinfo mi = mallinfo();
    return (int)mi.uordblks;
}

static int cbHits = 0;
static unsigned char *probeLoadCallback(const char *fileName, int *dataSize)
{
    if ((fileName != NULL) && (strcmp(fileName, "callback:magic") == 0))
    {
        unsigned char *p = (unsigned char *)MemAlloc(4);
        if (p != NULL)
        {
            p[0] = 0x50; p[1] = 0x53; p[2] = 0x50; p[3] = 0x41;
            *dataSize = 4;
            cbHits++;
        }
        return p;
    }
    *dataSize = 0;
    return NULL;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    unsigned long long t0 = sceKernelGetSystemTimeWide();
    InitWindow(480, 272, "cooked profile probe");
    unsigned long long bootUs = sceKernelGetSystemTimeWide() - t0;
    SetTargetFPS(0);
    InitAudioDevice();

    unsigned long long f0 = sceKernelGetSystemTimeWide();
    BeginDrawing();
        ClearBackground((Color){ 8, 12, 20, 255 });
    EndDrawing();
    unsigned long long firstFrameUs = sceKernelGetSystemTimeWide() - f0;

    int ok = 1;
    int heap0 = heapUsed();
    int res0 = 0, e0 = 0, r0 = 0, f0r = 0;
    PSP_GetResidencyStats(&res0, &e0, &r0, &f0r);

    /* transparent cooked paths (source files absent) */
    unsigned long long l0 = sceKernelGetSystemTimeWide();
    Texture2D tex = LoadTexture(ROOT "p15s2/cooked/hero.png");
    unsigned long long texUs = sceKernelGetSystemTimeWide() - l0;
    l0 = sceKernelGetSystemTimeWide();
    Model meshModel = LoadModel(ROOT "p15s2/cooked/cube.obj");
    unsigned long long meshUs = sceKernelGetSystemTimeWide() - l0;
    l0 = sceKernelGetSystemTimeWide();
    Model v2Model = LoadModel(ROOT "p15s4/model/cooked/model.glb");
    unsigned long long modelUs = sceKernelGetSystemTimeWide() - l0;
    l0 = sceKernelGetSystemTimeWide();
    Wave wave = LoadWave(ROOT "p15s3/cooked/sound.wav");
    unsigned long long waveUs = sceKernelGetSystemTimeWide() - l0;
    l0 = sceKernelGetSystemTimeWide();
    Sound sound = LoadSound(ROOT "p15s3/cooked/sound.wav");
    unsigned long long soundUs = sceKernelGetSystemTimeWide() - l0;
    l0 = sceKernelGetSystemTimeWide();
    Font font = LoadFontEx(ROOT "p15s3/cooked/KAISG.ttf", 32, NULL, 0);
    unsigned long long fontUs = sceKernelGetSystemTimeWide() - l0;
    Font fontShort = LoadFont(ROOT "p15s3/cooked/KAISG.ttf");

    int texOk = (tex.id != 0) && (tex.width == 64) && (tex.height == 64);
    int meshOk = (meshModel.meshCount > 0) && (meshModel.meshes != NULL);
    int v2Ok = (v2Model.meshCount == 2) && (v2Model.materialCount >= 1);
    int waveOk = (wave.data != NULL) && (wave.sampleRate == 44100) && (wave.sampleSize == 16);
    int soundOk = IsSoundValid(sound) && (sound.frameCount > 0);
    int fontOk = (font.texture.id != 0) && (font.baseSize == 32) && (font.glyphCount == 95);
    int fontShortOk = (fontShort.texture.id != 0) && (fontShort.baseSize == 32);
    printf("PROFILE loads tex=%d mesh=%d modelv2=%d wave=%d sound=%d font=%d font_short=%d\n",
           texOk, meshOk, v2Ok, waveOk, soundOk, fontOk, fontShortOk);
    printf("PROFILE load_us tex=%llu mesh=%llu modelv2=%llu wave=%llu sound=%llu font=%llu\n",
           texUs, meshUs, modelUs, waveUs, soundUs, fontUs);
    ok &= texOk && meshOk && v2Ok && waveOk && soundOk && fontOk && fontShortOk;

    /* explicit cooked APIs */
    Texture2D tileset = PSP_LoadTextureCooked(ROOT "p15s4/tileset.pspa");
    PspTileMap map = PSP_LoadCookedTileMap(ROOT "p15s4/map.tmj.pspa");
    Model modelExp = PSP_LoadCookedModel(ROOT "p15s4/model/cooked/model.glb.pspa");
    Mesh meshExp = PSP_LoadCookedMesh(ROOT "p15s2/cooked/cube.obj.pspa");
    int expOk = (tileset.id != 0) && (map.tiles != NULL) && (map.mapWidth > 0) &&
                (modelExp.meshCount == 2) && (meshExp.vertexCount > 0);
    printf("PROFILE explicit tilemap=%08x tileset=%u model=%d mesh_vc=%d %s\n",
           map.tiles != NULL, tileset.id, modelExp.meshCount, meshExp.vertexCount,
           expOk ? "PASS" : "FAIL");
    ok &= expOk;
    if (meshExp.vertexCount > 0) PSP_UnloadCookedMesh(meshExp);

    /* missing / invalid cooked assets -> zero handles */
    Texture2D badTex1 = LoadTexture(ROOT "p15s2/cooked/missing.png");
    Texture2D badTex2 = LoadTexture(ROOT "p15s2/invalid/hero.png");
    Model badMesh1 = LoadModel(ROOT "p15s2/cooked/missing.obj");
    Model badMesh2 = LoadModel(ROOT "p15s2/invalid/cube.obj");
    Model badModel = LoadModel(ROOT "p15s4/model/invalid/model.glb");
    Wave badWave = LoadWave(ROOT "p15s3/cooked/missing.wav");
    Font badFont = LoadFontEx(ROOT "p15s3/cooked/missing.ttf", 32, NULL, 0);
    PspTileMap badMap = PSP_LoadCookedTileMap(ROOT "p15s4/bad_tilemap_magic.pspa");
    Model badExp = PSP_LoadCookedModel(ROOT "p15s4/model/invalid/model.glb.pspa");
    Mesh badMeshExp = PSP_LoadCookedMesh(ROOT "p15s2/invalid/cube.obj.pspa");
    int negOk = (badTex1.id == 0) && (badTex2.id == 0) &&
                (badMesh1.meshCount == 0) && (badMesh2.meshCount == 0) && (badModel.meshCount == 0) &&
                (badWave.data == NULL) && (badFont.texture.id == 0) &&
                (badMap.tiles == NULL) && (badExp.meshCount == 0) && (badMeshExp.vertexCount == 0);
    printf("PROFILE negative missing/invalid %s\n", negOk ? "PASS" : "FAIL");
    ok &= negOk;

#if PSP_COOKED_ONLY == 1
    /* profile: raw decoders must be absent; procedural GenImageColor remains */
    Image rawImg = LoadImage(ROOT "loadpath/logo.png");
    Texture2D rawTex = LoadTexture(ROOT "p15s2/src/hero.png");
    Wave rawWave = LoadWave(ROOT "p15s3/src/sound.wav");
    Font rawFont = LoadFontEx(ROOT "loadpath/pixantiqua.ttf", 32, NULL, 0);
    Model rawModel = LoadModel(ROOT "p15s2/src/cube.obj");
    Image gen = GenImageColor(8, 8, RED);
    int rawOk = (rawImg.data == NULL) && (rawTex.id == 0) && (rawWave.data == NULL) &&
                (rawFont.texture.id == 0) && (rawModel.meshCount == 0) && (gen.data != NULL);
    printf("PROFILE decoders-absent raw_image=%d raw_texture=%d raw_wave=%d raw_font=%d raw_model=%d gen=%d %s\n",
           rawImg.data != NULL, rawTex.id, rawWave.data != NULL, rawFont.texture.id,
           rawModel.meshCount, gen.data != NULL, rawOk ? "PASS" : "FAIL");
    if (rawImg.data) UnloadImage(rawImg);
    if (gen.data) UnloadImage(gen);
    ok &= rawOk;
#endif

    /* deterministic scene: texture + cooked font + tilemap + v2 model */
    Camera cam = { 0 };
    cam.position = (Vector3){ 2.5f, 2.0f, 3.5f };
    cam.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    for (int fr = 0; fr < 4; fr++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            DrawTexture(tex, 8, 8, WHITE);
            DrawTextEx(font, "The quick brown fox 0123456789", (Vector2){ 80.0f, 10.0f }, 32.0f, 1.0f, RAYWHITE);
            DrawTextEx(font, "jumps over the lazy dog! @#%&", (Vector2){ 80.0f, 48.0f }, 32.0f, 1.0f, RAYWHITE);
            PSP_DrawCookedTileMap(map, tileset, 20, 100);
            BeginMode3D(cam);
                DrawModel(modelExp, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
            EndMode3D();
        EndDrawing();
    }
    Image shot = LoadImageFromScreen();
    unsigned int sceneHash = (shot.data != NULL) ? hashImage(shot) : 0;
    if (shot.data != NULL) UnloadImage(shot);
    printf("PROFILE scene_hash=%08x\n", sceneHash);
    ok &= (sceneHash != 0);

    /* file I/O and callback path stay available */
    const unsigned char magic[4] = { 0x50, 0x53, 0x50, 0x41 };
    int saveOk = SaveFileData(ROOT "p15s5_save.bin", magic, 4);
    int sz = 0;
    unsigned char *rd = LoadFileData(ROOT "p15s5_save.bin", &sz);
    int ioOk = saveOk && (rd != NULL) && (sz == 4) && (memcmp(rd, magic, 4) == 0);
    if (rd != NULL) UnloadFileData(rd);

    SetLoadFileDataCallback(probeLoadCallback);
    int cbSize = 0;
    unsigned char *cbData = LoadFileData("callback:magic", &cbSize);
    int cbOk = (cbData != NULL) && (cbSize == 4) && (cbData[0] == 0x50) && (cbHits == 1);
    if (cbData != NULL) UnloadFileData(cbData);
    SetLoadFileDataCallback(NULL);
    printf("PROFILE fileio save=%d callback_hits=%d %s\n", saveOk, cbHits, (ioOk && cbOk) ? "PASS" : "FAIL");
    ok &= (ioOk && cbOk);

    /* memory accounting after unloading all loaded assets */
    UnloadTexture(tex);
    UnloadModel(meshModel);
    PSP_UnloadCookedModel(v2Model);
    PSP_UnloadCookedModel(modelExp);
    UnloadWave(wave);
    UnloadSound(sound);
    UnloadFont(font);
    UnloadFont(fontShort);
    UnloadTexture(tileset);
    PSP_UnloadCookedTileMap(map);
    int heap1 = heapUsed();
    int res1 = 0, e1 = 0, r1 = 0, f1 = 0;
    PSP_GetResidencyStats(&res1, &e1, &r1, &f1);
    // one-time text glyph cache is allocated on first DrawTextEx; a repeated
    // cooked texture+font load/unload cycle must then be flat.
    int heapA = heapUsed();
    for (int i = 0; i < 4; i++)
    {
        Texture2D t = LoadTexture(ROOT "p15s2/cooked/hero.png");
        if (t.id != 0) UnloadTexture(t);
        Font f = LoadFontEx(ROOT "p15s3/cooked/KAISG.ttf", 32, NULL, 0);
        if (f.texture.id != 0) UnloadFont(f);
    }
    int heapB = heapUsed();
    int cycleDelta = heapB - heapA;
    int memOk = ((heap1 - heap0) <= 8192) && ((heap1 - heap0) >= -1024) &&
                (cycleDelta <= 1024) && (cycleDelta >= -1024);
    printf("PROFILE boot_us=%llu first_frame_us=%llu heap_base=%d heap_after=%d delta=%d cycle=%d resident=%d->%d evict=%d reload=%d fail=%d %s\n",
           bootUs, firstFrameUs, heap0, heap1, heap1 - heap0, cycleDelta, res0, res1, e1, r1, f1,
           memOk ? "PASS" : "FAIL");
    ok &= memOk;

    printf("COOKED_PROFILE_PROBE %s (cooked_only=%d)\n", ok ? "PASS" : "FAIL", PSP_COOKED_ONLY);
    CloseAudioDevice();
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return ok ? 0 : 1;
}
