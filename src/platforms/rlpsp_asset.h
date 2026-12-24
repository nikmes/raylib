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
#endif
