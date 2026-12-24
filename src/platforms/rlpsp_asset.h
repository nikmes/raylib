#ifndef RLPSP_ASSET_H
#define RLPSP_ASSET_H
#include "raylib.h"
#ifndef PSP_COOKED_ASSETS
    #define PSP_COOKED_ASSETS 0
#endif
Mesh PSP_LoadCookedMesh(const char *path);
void PSP_UnloadCookedMesh(Mesh mesh);
int PSP_TryLoadCookedTexture(const char *path, Texture2D *out);
int PSP_TryLoadCookedMesh(const char *path, Model *out);
Wave PSP_LoadCookedWave(const char *path);
int PSP_TryLoadCookedWave(const char *path, Wave *out);
Font PSP_LoadCookedFont(const char *path);
int PSP_TryLoadCookedFont(const char *path, int fontSize, const int *codepoints, int codepointCount, Font *out);
int PSP_TryLoadCookedModel(const char *path, Model *out);
int PSP_IsCookedModelV2Path(const char *path);
#endif
