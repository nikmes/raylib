#include "rlpsp_asset.h"
#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)
#include <string.h>
#include <stdlib.h>
#include "raylib.h"

static unsigned int rd16(const unsigned char *p) { return (unsigned int)p[0] | ((unsigned int)p[1] << 8); }
static unsigned int rd32(const unsigned char *p)
{ return (unsigned int)p[0] | ((unsigned int)p[1]<<8) | ((unsigned int)p[2]<<16) | ((unsigned int)p[3]<<24); }
static int pad16(int n) { return (n + 15) & ~15; }

Mesh PSP_LoadCookedMesh(const char *path)
{
    Mesh mesh = { 0 };
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if ((data == NULL) || (size < 32 + 64)) { if (data) UnloadFileData(data); return mesh; }
    if (memcmp(data, "PSPA1\0\0\0", 8) != 0 || rd16(data + 8) != 1 || data[10] != 2 || data[11] != 0)
    { UnloadFileData(data); return mesh; }
    unsigned int payload = rd32(data + 12);
    for (int i = 16; i < 32; i++) if (data[i]) { UnloadFileData(data); return mesh; }
    if ((payload % 16) || ((unsigned int)size != 32 + payload)) { UnloadFileData(data); return mesh; }
    const unsigned char *q = data + 32;
    unsigned int vc = rd32(q), ic = rd32(q + 4), flags = rd16(q + 8), rsv = rd16(q + 10), tc = rd32(q + 12);
    if (rsv || rd16(q + 10) != 0 || (flags & 7) != 7 || vc < 1 || vc > 65535 || ic == 0 || (ic % 3) || ic > 196605 || tc != ic / 3)
    { UnloadFileData(data); return mesh; }
    for (int i = 0; i < 8; i++) if (q[56 + i]) { UnloadFileData(data); return mesh; }
    int posOff = 64, norOff = posOff + pad16((int)vc * 12), uvOff = norOff + pad16((int)vc * 12);
    int idxOff = uvOff + pad16((int)vc * 8), end = idxOff + pad16((int)ic * 2);
    if ((unsigned int)end > payload) { UnloadFileData(data); return mesh; }
    float *verts = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
    float *norms = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
    float *uvs = (float *)RL_MALLOC((size_t)vc * 2 * sizeof(float));
    unsigned short *indices = (unsigned short *)RL_MALLOC((size_t)ic * sizeof(unsigned short));
    if (!verts || !norms || !uvs || !indices)
    {
        if (verts) RL_FREE(verts); if (norms) RL_FREE(norms); if (uvs) RL_FREE(uvs); if (indices) RL_FREE(indices);
        UnloadFileData(data); return mesh;
    }
    memcpy(verts, q + posOff, (size_t)vc * 12);
    memcpy(norms, q + norOff, (size_t)vc * 12);
    memcpy(uvs, q + uvOff, (size_t)vc * 8);
    memcpy(indices, q + idxOff, (size_t)ic * 2);
    for (unsigned int i = 0; i < ic; i++) if (indices[i] >= vc)
    {
        RL_FREE(verts); RL_FREE(norms); RL_FREE(uvs); RL_FREE(indices);
        UnloadFileData(data); return mesh;
    }
    mesh.vertexCount = (int)vc; mesh.triangleCount = (int)tc;
    mesh.vertices = verts; mesh.normals = norms; mesh.texcoords = uvs; mesh.indices = indices;
    mesh.vboId = NULL;
    UnloadFileData(data);
    return mesh;
}

void PSP_UnloadCookedMesh(Mesh mesh) { UnloadMesh(mesh); }
#ifndef PSP_ASSET_PATH_MAX
    #ifdef MAX_FILEPATH_LENGTH
        #define PSP_ASSET_PATH_MAX MAX_FILEPATH_LENGTH
    #else
        #define PSP_ASSET_PATH_MAX 1024
    #endif
#endif

// P15-S2: transparent sibling resolution. 0 = no sibling (fall through), 1 = loaded,
// -1 = sibling present but invalid (caller returns zeroed object, no source fallback).
static int pspSiblingPath(const char *path, char *out, size_t cap)
{
    size_t n = strlen(path);
    if ((n >= 5) && (strcmp(path + n - 5, ".pspa") == 0))
    {
        if (n + 1 > cap) return -1;
        memcpy(out, path, n + 1);
        return 1;
    }
    if (n + 5 + 1 > cap) return -1;
    memcpy(out, path, n);
    memcpy(out + n, ".pspa", 6);
    return 1;
}

int PSP_TryLoadCookedTexture(const char *path, Texture2D *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    if (!FileExists(buf)) return 0;
    Texture2D t = PSP_LoadTextureCooked(buf);
    if (t.id == 0) { TraceLog(LOG_WARNING, "ASSET: invalid cooked texture sibling [%s]", buf); return -1; }
    TraceLog(LOG_INFO, "ASSET: cooked texture [%s]", buf);
    *out = t;
    return 1;
}

int PSP_TryLoadCookedMesh(const char *path, Model *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    if (!FileExists(buf)) return 0;
    Mesh mesh = PSP_LoadCookedMesh(buf);
    if (mesh.vertexCount == 0) { TraceLog(LOG_WARNING, "ASSET: invalid cooked mesh sibling [%s]", buf); return -1; }
    Model model = LoadModelFromMesh(mesh);
    UploadMesh(&model.meshes[0], false);
    TraceLog(LOG_INFO, "ASSET: cooked mesh [%s]", buf);
    *out = model;
    return 1;
}
#endif
