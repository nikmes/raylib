#include "rlpsp_asset.h"
#if defined(PLATFORM_PSP) && defined(GRAPHICS_API_OPENGL_11)
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pspiofilemgr.h>
#include "raylib.h"
#include "rlpsp_mem.h"
#include "config.h"

static unsigned int rd16(const unsigned char *p) { return (unsigned int)p[0] | ((unsigned int)p[1] << 8); }
static unsigned int rd32(const unsigned char *p)
{ return (unsigned int)p[0] | ((unsigned int)p[1]<<8) | ((unsigned int)p[2]<<16) | ((unsigned int)p[3]<<24); }
static int pad16(int n) { return (n + 15) & ~15; }

// P18-S3: single-open sibling read with present/invalid distinction (open fail = missing).
extern unsigned char *pspReadFileStatus(const char *fileName, int *dataSize, int *present);
extern Texture2D pspTextureFromCookedData(const unsigned char *data, int size);

#if SUPPORT_MODULE_RMODELS
static Mesh pspMeshFromCookedData(const unsigned char *data, int size)
{
    Mesh mesh = { 0 };
    if ((data == NULL) || (size < 32 + 64)) return mesh;
    if (memcmp(data, "PSPA1\0\0\0", 8) != 0 || rd16(data + 8) != 1 || data[10] != 2 || data[11] != 0)
    { return mesh; }
    unsigned int payload = rd32(data + 12);
    for (int i = 16; i < 32; i++) if (data[i]) return mesh;
    if ((payload % 16) || ((unsigned int)size != 32 + payload)) return mesh;
    const unsigned char *q = data + 32;
    unsigned int vc = rd32(q), ic = rd32(q + 4), flags = rd16(q + 8), rsv = rd16(q + 10), tc = rd32(q + 12);
    if (rsv || rd16(q + 10) != 0 || (flags & 7) != 7 || vc < 1 || vc > 65535 || ic == 0 || (ic % 3) || ic > 196605 || tc != ic / 3)
    { return mesh; }
    for (int i = 0; i < 8; i++) if (q[56 + i]) return mesh;
    int posOff = 64, norOff = posOff + pad16((int)vc * 12), uvOff = norOff + pad16((int)vc * 12);
    int idxOff = uvOff + pad16((int)vc * 8), end = idxOff + pad16((int)ic * 2);
    if ((unsigned int)end > payload) return mesh;
    float *verts = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
    float *norms = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
    float *uvs = (float *)RL_MALLOC((size_t)vc * 2 * sizeof(float));
    unsigned short *indices = (unsigned short *)RL_MALLOC((size_t)ic * sizeof(unsigned short));
    if (!verts || !norms || !uvs || !indices)
    {
        if (verts) RL_FREE(verts);
        if (norms) RL_FREE(norms);
        if (uvs) RL_FREE(uvs);
        if (indices) RL_FREE(indices);
        return mesh;
    }
    memcpy(verts, q + posOff, (size_t)vc * 12);
    memcpy(norms, q + norOff, (size_t)vc * 12);
    memcpy(uvs, q + uvOff, (size_t)vc * 8);
    memcpy(indices, q + idxOff, (size_t)ic * 2);
    for (unsigned int i = 0; i < ic; i++) if (indices[i] >= vc)
    {
        RL_FREE(verts); RL_FREE(norms); RL_FREE(uvs); RL_FREE(indices);
        return mesh;
    }
    mesh.vertexCount = (int)vc; mesh.triangleCount = (int)tc;
    mesh.vertices = verts; mesh.normals = norms; mesh.texcoords = uvs; mesh.indices = indices;
    mesh.vboId = NULL;
    return mesh;
}

Mesh PSP_LoadCookedMesh(const char *path)
{
    Mesh mesh = { 0 };
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (data != NULL)
    {
        mesh = pspMeshFromCookedData(data, size);
        UnloadFileData(data);
    }
    return mesh;
}

void PSP_UnloadCookedMesh(Mesh mesh) { UnloadMesh(mesh); }
#endif // SUPPORT_MODULE_RMODELS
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
    int size = 0, present = 0;
    unsigned char *data = pspReadFileStatus(buf, &size, &present);
    if (!present) return 0;
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked texture sibling [%s]", buf);
        return -1;
    }
    Texture2D t = pspTextureFromCookedData(data, size);
    UnloadFileData(data);
    if (t.id == 0) { TraceLog(LOG_WARNING, "ASSET: invalid cooked texture sibling [%s]", buf); return -1; }
    TraceLog(LOG_INFO, "ASSET: cooked texture [%s]", buf);
    *out = t;
    return 1;
}

#if SUPPORT_MODULE_RMODELS
int PSP_TryLoadCookedMesh(const char *path, Model *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    int size = 0, present = 0;
    unsigned char *data = pspReadFileStatus(buf, &size, &present);
    if (!present) return 0;
    if (data == NULL) { TraceLog(LOG_WARNING, "ASSET: invalid cooked mesh sibling [%s]", buf); return -1; }
    Mesh mesh = pspMeshFromCookedData(data, size);
    UnloadFileData(data);
    if (mesh.vertexCount == 0) { TraceLog(LOG_WARNING, "ASSET: invalid cooked mesh sibling [%s]", buf); return -1; }
    Model model = LoadModelFromMesh(mesh);
    UploadMesh(&model.meshes[0], false);
    TraceLog(LOG_INFO, "ASSET: cooked mesh [%s]", buf);
    *out = model;
    return 1;
}
#endif // SUPPORT_MODULE_RMODELS

// P15-S3: PSPA1 kind 3 audio and kind 5 bitmap fonts, plus the transparent hooks.
static float rdf32(const unsigned char *p)
{
    unsigned int u = rd32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static int rdi32(const unsigned char *p)
{
    return (int)rd32(p);
}

static void wr32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static Wave pspLoadCookedWaveEx(const char *path, int *present)
{
    Wave wave = { 0 };
    unsigned char hdr[48];
    SceUID fd;
    int got = 0;

    if (present != NULL) *present = 0;
    if (path == NULL) return wave;
    fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return wave;      // missing sibling: caller falls back to raw
    if (present != NULL) *present = 1;
    SceOff fileSize = sceIoLseek(fd, 0, SEEK_END);
    if ((fileSize <= 0) || (fileSize > 0x7FFFFFFF) || (sceIoLseek(fd, 0, SEEK_SET) != 0))
    {
        sceIoClose(fd);
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked wave [%s]", path);
        return wave;
    }
    while (got < (int)sizeof(hdr))
    {
        int n = sceIoRead(fd, hdr + got, (unsigned int)((int)sizeof(hdr) - got));
        if (n <= 0) break;
        got += n;
    }
    if (got != (int)sizeof(hdr))
    {
        sceIoClose(fd);
        TraceLog(LOG_WARNING, "ASSET: invalid cooked wave [%s]", path);
        return wave;
    }

    int bad = 0;
    unsigned int payload = 0;
    if ((memcmp(hdr, "PSPA1\0\0\0", 8) != 0) || (rd16(hdr + 8) != 1) ||
        (hdr[10] != 3) || (hdr[11] != 0)) bad = 1;
    if (!bad)
    {
        payload = rd32(hdr + 12);
        for (int i = 16; i < 32; i++) if (hdr[i]) bad = 1;
    }
    unsigned int ch = hdr[32], bits = hdr[33], rsv = rd16(hdr + 34);
    unsigned int rate = rd32(hdr + 36), frames = rd32(hdr + 40), dbytes = rd32(hdr + 44);
    if (!bad)
    {
        if ((payload % 16u) || ((ch != 1u) && (ch != 2u)) || (bits != 16u) ||
            (rsv != 0u) || (rate != 44100u) || (frames == 0u) || (frames % 64u) ||
            (dbytes != frames * ch * 2u) || (payload != 16u + dbytes) ||
            ((unsigned long long)fileSize != (unsigned long long)(32u + payload))) bad = 1;
    }
    if (bad)
    {
        sceIoClose(fd);
        TraceLog(LOG_WARNING, "ASSET: invalid cooked wave [%s]", path);
        return wave;
    }

    unsigned char *pcm = (unsigned char *)rlpspAllocAligned(dbytes, 64);
    if (pcm == NULL)
    {
        sceIoClose(fd);
        return wave;
    }
    got = 0;
    while (got < (int)dbytes)
    {
        int n = sceIoRead(fd, pcm + got, dbytes - (unsigned int)got);
        if (n <= 0) break;
        got += n;
    }
    sceIoClose(fd);
    if (got != (int)dbytes)
    {
        RL_FREE(pcm);
        TraceLog(LOG_WARNING, "ASSET: invalid cooked wave [%s]", path);
        return wave;
    }

    wave.frameCount = (int)frames;
    wave.sampleRate = 44100;
    wave.sampleSize = 16;
    wave.channels = (int)ch;
    wave.data = pcm;
    return wave;
}

Wave PSP_LoadCookedWave(const char *path)
{
    int present = 0;
    Wave wave = pspLoadCookedWaveEx(path, &present);
    if ((path != NULL) && !present) TraceLog(LOG_WARNING, "ASSET: cannot read cooked wave [%s]", path);
    return wave;
}

int PSP_TryLoadCookedWave(const char *path, Wave *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    int present = 0;
    Wave w = pspLoadCookedWaveEx(buf, &present);
    if (!present) return 0;
    if (w.data == NULL) return -1;
    TraceLog(LOG_INFO, "ASSET: cooked wave [%s]", buf);
    *out = w;
    return 1;
}

typedef struct {
    unsigned int baseSize, glyphCount, glyphPadding;
    const unsigned char *atlas;
    const unsigned char *glyphs;
    unsigned int atlasBytes, glyphsOff;
    unsigned int atlasW, atlasH;
} PSP_COOKED_FONT_VIEW;

static int pspParseFontBlob(const unsigned char *data, int size, PSP_COOKED_FONT_VIEW *v)
{
    if ((data == NULL) || (size < 64)) return 0;
    if ((memcmp(data, "PSPA1\0\0\0", 8) != 0) || (rd16(data + 8) != 1) ||
        (data[10] != 5) || (data[11] != 0)) return 0;
    unsigned int payload = rd32(data + 12);
    if ((payload % 16) || ((unsigned int)size != 32u + payload)) return 0;
    for (int i = 16; i < 32; i++) if (data[i]) return 0;
    const unsigned char *q = data + 32;
    unsigned int base = rd16(q), count = rd16(q + 2), pad = rd16(q + 4), rsv = rd16(q + 6);
    unsigned int atlasOff = rd32(q + 8), atlasBytes = rd32(q + 12);
    unsigned int glyphsOff = rd32(q + 16), rsv2 = rd32(q + 20);
    if ((base < 1) || (base > 128) || (count < 1) || (count > 512) || (pad > 16)) return 0;
    if (rsv || rsv2) return 0;
    for (int i = 24; i < 32; i++) if (q[i]) return 0;
    if (atlasOff != 32) return 0;
    if ((atlasBytes == 0) || (atlasBytes % 16) || (glyphsOff % 16)) return 0;
    if (glyphsOff != atlasOff + atlasBytes) return 0;
    unsigned int end = glyphsOff + count * 32u;
    if ((end > payload) || (payload != ((end + 15u) & ~15u))) return 0;

    const unsigned char *atlas = q + atlasOff;
    unsigned int aw = rd16(atlas), ah = rd16(atlas + 2), tbw = rd16(atlas + 4);
    unsigned int fmt = atlas[6], lv = atlas[7], ent = rd16(atlas + 8), rsvt = rd16(atlas + 10);
    if ((aw < 8) || (ah < 8) || (aw > 512) || (ah > 512) ||
        (aw & (aw - 1)) || (ah & (ah - 1)) || (tbw != aw)) return 0;
    if (fmt > 5) return 0;
    if (fmt >= 4) { if ((lv < 1) || (lv > 8) || (ent != ((fmt == 4)? 16u : 256u))) return 0; }
    else { if ((lv != 1) || (ent != 0)) return 0; }
    if (rsvt) return 0;
    for (int i = 44; i < 56; i++) if (atlas[i]) return 0;
    unsigned int total = 64 + ent * 4;
    for (unsigned int i = 0; i < lv; i++)
    {
        unsigned int lb = rd32(atlas + 12 + i * 4);
        if ((lb == 0) || (lb % 16)) return 0;
        total += lb;
    }
    for (unsigned int i = lv; i < 8; i++) if (rd32(atlas + 12 + i * 4)) return 0;
    if (total != atlasBytes) return 0;

    const unsigned char *glyphs = q + glyphsOff;
    int prev = 0;
    for (unsigned int i = 0; i < count; i++)
    {
        const unsigned char *e = glyphs + i * 32;
        int value = rdi32(e);
        if ((i > 0) && (value <= prev)) return 0;
        prev = value;
        float rx = rdf32(e + 16), ry = rdf32(e + 20), rw = rdf32(e + 24), rh = rdf32(e + 28);
        if ((rx < 0.0f) || (ry < 0.0f) || (rw < 0.0f) || (rh < 0.0f)) return 0;
        if ((rx + rw) > (float)aw + 0.001f) return 0;
        if ((ry + rh) > (float)ah + 0.001f) return 0;
        (void)value;
    }

    v->baseSize = base;
    v->glyphCount = count;
    v->glyphPadding = pad;
    v->atlas = atlas;
    v->atlasBytes = atlasBytes;
    v->glyphs = glyphs;
    v->glyphsOff = glyphsOff;
    v->atlasW = aw;
    v->atlasH = ah;
    return 1;
}

static int pspFontHasGlyph(const PSP_COOKED_FONT_VIEW *v, int cp)
{
    unsigned int lo = 0, hi = v->glyphCount;
    while (lo < hi)
    {
        unsigned int mid = (lo + hi) / 2;
        int val = rdi32(v->glyphs + mid * 32);
        if (val < cp) lo = mid + 1;
        else if (val > cp) hi = mid;
        else return 1;
    }
    return 0;
}

static int pspFontCovers(const PSP_COOKED_FONT_VIEW *v, const int *codepoints, int codepointCount)
{
    if (codepoints == NULL)
    {
        int n = (codepointCount > 0)? codepointCount : 95;
        if ((n <= 0) || (n > 512)) return 0;
        for (int i = 0; i < n; i++) if (!pspFontHasGlyph(v, 32 + i)) return 0;
        return 1;
    }
    if (codepointCount <= 0)
    {
        for (int cp = 32; cp <= 126; cp++) if (!pspFontHasGlyph(v, cp)) return 0;
        return 1;
    }
    if (codepointCount > 512) return 0;
    for (int i = 0; i < codepointCount; i++) if (!pspFontHasGlyph(v, codepoints[i])) return 0;
    return 1;
}

static int pspBuildFontFromBlob(const PSP_COOKED_FONT_VIEW *v, Font *out)
{
    extern unsigned int pspguLoadCookedTexture(const void *blob, unsigned int bytes);
    unsigned int atlasBytes = v->atlasBytes;
    unsigned char *tmp = (unsigned char *)RL_MALLOC(32 + atlasBytes);
    if (tmp == NULL) return 0;
    memset(tmp, 0, 32);
    memcpy(tmp, "PSPA1\0\0\0", 8);
    tmp[8] = 1; tmp[9] = 0; tmp[10] = 1; tmp[11] = 0;
    wr32(tmp + 12, atlasBytes);
    memcpy(tmp + 32, v->atlas, atlasBytes);
    unsigned int id = pspguLoadCookedTexture(tmp, (unsigned int)(32 + atlasBytes));
    RL_FREE(tmp);
    if (id == 0) return 0;

    Texture2D tex = { 0 };
    tex.id = id;
    tex.width = (int)v->atlasW;
    tex.height = (int)v->atlasH;
    tex.mipmaps = (int)v->atlas[7];
    switch (v->atlas[6])
    {
        case 0: tex.format = PIXELFORMAT_UNCOMPRESSED_R5G6B5; break;
        case 1: tex.format = PIXELFORMAT_UNCOMPRESSED_R5G5B5A1; break;
        case 2: tex.format = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4; break;
        default: tex.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; break;
    }

    Font f = { 0 };
    f.baseSize = (int)v->baseSize;
    f.glyphCount = (int)v->glyphCount;
    f.glyphPadding = (int)v->glyphPadding;
    f.texture = tex;
    f.recs = (Rectangle *)RL_CALLOC(v->glyphCount, sizeof(Rectangle));
    f.glyphs = (GlyphInfo *)RL_CALLOC(v->glyphCount, sizeof(GlyphInfo));
    if ((f.recs == NULL) || (f.glyphs == NULL))
    {
        if (f.recs) RL_FREE(f.recs);
        if (f.glyphs) RL_FREE(f.glyphs);
        UnloadTexture(tex);
        return 0;
    }
    for (unsigned int i = 0; i < v->glyphCount; i++)
    {
        const unsigned char *e = v->glyphs + i * 32;
        f.glyphs[i].value = rdi32(e);
        f.glyphs[i].offsetX = rdi32(e + 4);
        f.glyphs[i].offsetY = rdi32(e + 8);
        f.glyphs[i].advanceX = rdi32(e + 12);
        f.glyphs[i].image = (Image){ 0 };
        f.recs[i] = (Rectangle){ rdf32(e + 16), rdf32(e + 20), rdf32(e + 24), rdf32(e + 28) };
    }
    *out = f;
    return 1;
}

Font PSP_LoadCookedFont(const char *path)
{
    Font font = { 0 };
    if (path == NULL) return font;
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked font [%s]", path);
        return font;
    }
    PSP_COOKED_FONT_VIEW v;
    if (!pspParseFontBlob(data, size, &v))
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked font [%s]", path);
    }
    else if (!pspBuildFontFromBlob(&v, &font))
    {
        TraceLog(LOG_WARNING, "ASSET: could not build cooked font [%s]", path);
        font = (Font){ 0 };
    }
    UnloadFileData(data);
    return font;
}

int PSP_TryLoadCookedFont(const char *path, int fontSize, const int *codepoints, int codepointCount, Font *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    int size = 0, present = 0;
    unsigned char *data = pspReadFileStatus(buf, &size, &present);
    if (!present) return 0;
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked font sibling [%s]", buf);
        return -1;
    }
    PSP_COOKED_FONT_VIEW v;
    if (!pspParseFontBlob(data, size, &v))
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked font sibling [%s]", buf);
        UnloadFileData(data);
        return -1;
    }
    if ((fontSize != (int)v.baseSize) || !pspFontCovers(&v, codepoints, codepointCount))
    {
        UnloadFileData(data);
        return 0;
    }
    Font font = { 0 };
    if (!pspBuildFontFromBlob(&v, &font))
    {
        TraceLog(LOG_WARNING, "ASSET: could not build cooked font sibling [%s]", buf);
        UnloadFileData(data);
        return -1;
    }
    UnloadFileData(data);
    TraceLog(LOG_INFO, "ASSET: cooked font [%s]", buf);
    *out = font;
    return 1;
}

// P15-S4: PSPA1 v1 kind 4 tilemaps and v2 kind 6 multi-material models.
#if SUPPORT_MODULE_RMODELS
static int pspEndsWithCI(const char *s, const char *suffix)
{
    if ((s == NULL) || (suffix == NULL)) return 0;
    size_t n = strlen(s), m = strlen(suffix);
    if (n < m) return 0;
    for (size_t i = 0; i < m; i++)
    {
        char a = s[n - m + i];
        char b = suffix[i];
        if ((a >= 'A') && (a <= 'Z')) a = (char)(a + 32);
        if ((b >= 'A') && (b <= 'Z')) b = (char)(b + 32);
        if (a != b) return 0;
    }
    return 1;
}

int PSP_IsCookedModelV2Path(const char *path)
{
    return pspEndsWithCI(path, ".gltf") || pspEndsWithCI(path, ".glb") ||
           pspEndsWithCI(path, ".gltf.pspa") || pspEndsWithCI(path, ".glb.pspa");
}
#endif // SUPPORT_MODULE_RMODELS

static int pspValidateTexturePayload(const unsigned char *a, unsigned int bytes,
                                     unsigned int *outW, unsigned int *outH,
                                     unsigned int *outFmt, unsigned int *outLevels)
{
    if ((a == NULL) || (bytes < 64)) return 0;
    unsigned int w = rd16(a), h = rd16(a + 2), tbw = rd16(a + 4);
    unsigned int fmt = a[6], lv = a[7], ent = rd16(a + 8), rsv = rd16(a + 10);
    if ((w < 8) || (h < 8) || (w > 512) || (h > 512) || (w & (w - 1)) || (h & (h - 1)) || (tbw != w)) return 0;
    if (fmt > 5) return 0;
    if (fmt >= 4) { if ((lv < 1) || (lv > 8) || (ent != ((fmt == 4)? 16u : 256u))) return 0; }
    else { if ((lv != 1) || (ent != 0)) return 0; }
    if (rsv) return 0;
    for (int i = 44; i < 56; i++) if (a[i]) return 0;
    unsigned int total = 64 + ent * 4;
    for (unsigned int i = 0; i < lv; i++)
    {
        unsigned int lb = rd32(a + 12 + i * 4);
        if ((lb == 0) || (lb % 16)) return 0;
        total += lb;
    }
    for (unsigned int i = lv; i < 8; i++) if (rd32(a + 12 + i * 4)) return 0;
    if (total != bytes) return 0;
    if (outW) *outW = w;
    if (outH) *outH = h;
    if (outFmt) *outFmt = fmt;
    if (outLevels) *outLevels = lv;
    return 1;
}

static Texture2D pspUploadTexturePayload(const unsigned char *a, unsigned int bytes)
{
    Texture2D t = { 0 };
    unsigned int w = 0, h = 0, fmt = 0, lv = 0;
    if (!pspValidateTexturePayload(a, bytes, &w, &h, &fmt, &lv)) return t;
    unsigned char *tmp = (unsigned char *)RL_MALLOC(32 + bytes);
    if (tmp == NULL) return t;
    memset(tmp, 0, 32);
    memcpy(tmp, "PSPA1\0\0\0", 8);
    tmp[8] = 1; tmp[9] = 0; tmp[10] = 1; tmp[11] = 0;
    wr32(tmp + 12, bytes);
    memcpy(tmp + 32, a, bytes);
    extern unsigned int pspguLoadCookedTexture(const void *blob, unsigned int bytes);
    unsigned int id = pspguLoadCookedTexture(tmp, (unsigned int)(32 + bytes));
    RL_FREE(tmp);
    if (id == 0) return t;
    t.id = id;
    t.width = (int)w;
    t.height = (int)h;
    t.mipmaps = (int)lv;
    switch (fmt)
    {
        case 0: t.format = PIXELFORMAT_UNCOMPRESSED_R5G6B5; break;
        case 1: t.format = PIXELFORMAT_UNCOMPRESSED_R5G5B5A1; break;
        case 2: t.format = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4; break;
        default: t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; break;
    }
    return t;
}

static int pspParseTilemapBlob(const unsigned char *data, int size, PspTileMap *m)
{
    if ((data == NULL) || (size < 64)) return 0;
    if ((memcmp(data, "PSPA1\0\0\0", 8) != 0) || (rd16(data + 8) != 1) ||
        (data[10] != 4) || (data[11] != 0)) return 0;
    unsigned int payload = rd32(data + 12);
    if ((payload % 16) || ((unsigned int)size != 32u + payload)) return 0;
    for (int i = 16; i < 32; i++) if (data[i]) return 0;
    if (payload < 32) return 0;
    const unsigned char *q = data + 32;
    unsigned int mw = rd16(q), mh = rd16(q + 2), tw = rd16(q + 4), th = rd16(q + 6);
    unsigned int lc = rd16(q + 8), cols = rd16(q + 10), first = rd16(q + 12), flags = rd16(q + 14);
    if ((mw < 1) || (mw > 256) || (mh < 1) || (mh > 256)) return 0;
    if ((tw < 8) || (tw > 64) || (th < 8) || (th > 64)) return 0;
    if ((lc < 1) || (lc > 8) || (cols < 1) || (cols > 256)) return 0;
    if ((first < 1) || (first > 65535) || (flags != 0)) return 0;
    const unsigned char *name = q + 16;
    int nz = -1;
    for (int i = 0; i < 16; i++) { if (name[i] == 0) { nz = i; break; } }
    if (nz >= 0) { for (int i = nz; i < 16; i++) if (name[i]) return 0; }
    unsigned int dataBytes = lc * mw * mh * 2u;
    if (payload != ((32u + dataBytes + 15u) & ~15u)) return 0;
    const unsigned char *td = q + 32;
    for (unsigned int i = 0; i < dataBytes / 2u; i++)
    {
        unsigned int id = rd16(td + i * 2);
        if ((id != 0) && (id < first)) return 0;
    }
    for (unsigned int i = 32u + dataBytes; i < payload; i++) if (q[i]) return 0;
    unsigned short *tiles = (unsigned short *)RL_MALLOC(dataBytes);
    if (tiles == NULL) return 0;
    memcpy(tiles, td, dataBytes);
    memset(m, 0, sizeof(*m));
    m->mapWidth = (int)mw; m->mapHeight = (int)mh;
    m->tileWidth = (int)tw; m->tileHeight = (int)th;
    m->layerCount = (int)lc; m->tilesetColumns = (int)cols;
    m->tilesetFirstGid = (int)first;
    int copy = (nz >= 0)? nz : 16;
    memcpy(m->tilesetName, name, (size_t)copy);
    m->tilesetName[copy] = 0;
    m->tiles = tiles;
    return 1;
}

PspTileMap PSP_LoadCookedTileMap(const char *path)
{
    PspTileMap m;
    memset(&m, 0, sizeof(m));
    if (path == NULL) return m;
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked tilemap [%s]", path);
        return m;
    }
    if (!pspParseTilemapBlob(data, size, &m))
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked tilemap [%s]", path);
        memset(&m, 0, sizeof(m));
    }
    UnloadFileData(data);
    return m;
}

void PSP_UnloadCookedTileMap(PspTileMap map)
{
    if (map.tiles != NULL) RL_FREE(map.tiles);
}

#if defined(PSP_BATCH) && (PSP_BATCH == 1)
extern void rlpspDrawTextureQuadsEx(Texture2D tex, const Rectangle *src, const Rectangle *dst,
                                    const Color *tints, int count, Color tint);
#endif

static void pspDrawTileQuads(Texture2D tileset, const Rectangle *src, const Rectangle *dst, int count)
{
#if defined(PSP_BATCH) && (PSP_BATCH == 1)
    rlpspDrawTextureQuadsEx(tileset, src, dst, NULL, count, WHITE);
#else
    for (int i = 0; i < count; i++)
        DrawTextureRec(tileset, src[i], (Vector2){ dst[i].x, dst[i].y }, WHITE);
#endif
}

void PSP_DrawCookedTileMap(PspTileMap map, Texture2D tileset, int originX, int originY)
{
    if ((map.tiles == NULL) || (tileset.id == 0)) return;
    if ((map.mapWidth <= 0) || (map.mapHeight <= 0) || (map.layerCount <= 0)) return;
    if ((map.tileWidth <= 0) || (map.tileHeight <= 0) || (map.tilesetColumns <= 0)) return;
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Rectangle src[128], dst[128];
    int n = 0;
    int layerSize = map.mapWidth * map.mapHeight;
    for (int l = 0; l < map.layerCount; l++)
    {
        for (int ty = 0; ty < map.mapHeight; ty++)
        {
            for (int tx = 0; tx < map.mapWidth; tx++)
            {
                unsigned short id = map.tiles[l * layerSize + ty * map.mapWidth + tx];
                if (id == 0) continue;
                int idx = (int)id - map.tilesetFirstGid;
                if (idx < 0) continue;
                int dx = originX + tx * map.tileWidth;
                int dy = originY + ty * map.tileHeight;
                if ((sw > 0) && (sh > 0))
                {
                    if ((dx + map.tileWidth <= 0) || (dy + map.tileHeight <= 0) ||
                        (dx >= sw) || (dy >= sh)) continue;
                }
                int col = idx % map.tilesetColumns;
                int row = idx / map.tilesetColumns;
                float sx = (float)(col * map.tileWidth);
                float sy = (float)(row * map.tileHeight);
                if ((sx + map.tileWidth) > (float)tileset.width) continue;
                if ((sy + map.tileHeight) > (float)tileset.height) continue;
                src[n] = (Rectangle){ sx, sy, (float)map.tileWidth, (float)map.tileHeight };
                dst[n] = (Rectangle){ (float)dx, (float)dy, (float)map.tileWidth, (float)map.tileHeight };
                n++;
                if (n == 128)
                {
                    pspDrawTileQuads(tileset, src, dst, n);
                    n = 0;
                }
            }
        }
    }
    if (n > 0) pspDrawTileQuads(tileset, src, dst, n);
}

#if SUPPORT_MODULE_RMODELS
typedef struct {
    unsigned int vc, ic, material;
    unsigned int posOff, norOff, uvOff, idxOff;
} PspCookedMeshDesc;

typedef struct {
    unsigned char rgba[4];
    int texture;
    unsigned int alphaMode;
    float cutoff;
} PspCookedMatDesc;

typedef struct {
    unsigned int off, bytes, w, h, fmt, levels;
} PspCookedTexDesc;

static int pspValidateModelBlob(const unsigned char *data, int size,
                                PspCookedMeshDesc *meshes, PspCookedMatDesc *mats,
                                PspCookedTexDesc *texs, unsigned int *outMc,
                                unsigned int *outMatc, unsigned int *outTc,
                                const unsigned char **outQ)
{
    if ((data == NULL) || (size < 64)) return 0;
    if ((memcmp(data, "PSPA1\0\0\0", 8) != 0) || (rd16(data + 8) != 2) ||
        (data[10] != 6) || (data[11] != 0)) return 0;
    unsigned int payload = rd32(data + 12);
    if ((payload % 16) || ((unsigned int)size != 32u + payload)) return 0;
    for (int i = 16; i < 32; i++) if (data[i]) return 0;
    if (payload < 64) return 0;
    const unsigned char *q = data + 32;
    unsigned int flags = rd32(q);
    unsigned int mc = rd16(q + 4), matc = rd16(q + 6), tc = rd16(q + 8), rsv = rd16(q + 10);
    unsigned int meshOff = rd32(q + 12), matOff = rd32(q + 16), texOff = rd32(q + 20);
    unsigned int dataOff = rd32(q + 24), rsv2 = rd32(q + 28);
    if (flags || rsv || rsv2) return 0;
    for (int i = 32; i < 64; i++) if (q[i]) return 0;
    if ((mc < 1) || (mc > 32) || (matc < 1) || (matc > 16) || (tc > 16)) return 0;
    if (meshOff != 64) return 0;
    if (matOff != 64 + mc * 32) return 0;
    if (texOff != matOff + matc * 32) return 0;
    unsigned int dataExpected = (texOff + tc * 16 + 15u) & ~15u;
    if (dataOff != dataExpected) return 0;
    if (dataOff > payload) return 0;
    for (unsigned int i = texOff + tc * 16; i < dataOff; i++) if (q[i]) return 0;

    for (unsigned int i = 0; i < mc; i++)
    {
        const unsigned char *e = q + meshOff + i * 32;
        unsigned int vc = rd32(e), ic = rd32(e + 4), fl = rd16(e + 8), mi = rd16(e + 10);
        unsigned int r0 = rd16(e + 12), r1 = rd16(e + 14);
        if ((fl != 7) || (vc < 1) || (vc > 65535) || (ic == 0) || (ic % 3) || (ic > 196605)) return 0;
        if (mi >= matc || r0 || r1) return 0;
        for (int k = 16; k < 32; k++) if (e[k]) return 0;
        meshes[i].vc = vc; meshes[i].ic = ic; meshes[i].material = mi;
    }
    for (unsigned int i = 0; i < matc; i++)
    {
        const unsigned char *e = q + matOff + i * 32;
        int ti = rdi32(e + 4);
        unsigned int am = rd32(e + 8), r0 = rd32(e + 12);
        float cut = rdf32(e + 16);
        if ((ti < -1) || (ti >= (int)tc) || (am > 2) || r0) return 0;
        for (int k = 20; k < 32; k++) if (e[k]) return 0;
        if (!((cut >= 0.0f) && (cut <= 1.0f))) return 0;
        mats[i].rgba[0] = e[0]; mats[i].rgba[1] = e[1]; mats[i].rgba[2] = e[2]; mats[i].rgba[3] = e[3];
        mats[i].texture = ti; mats[i].alphaMode = am; mats[i].cutoff = cut;
    }
    unsigned int cursor = dataOff;
    for (unsigned int i = 0; i < tc; i++)
    {
        const unsigned char *e = q + texOff + i * 16;
        unsigned int off = rd32(e), bytes = rd32(e + 4), r0 = rd32(e + 8), r1 = rd32(e + 12);
        if (r0 || r1) return 0;
        if ((off != cursor) || (off % 16) || (bytes < 64) || (bytes % 16)) return 0;
        if ((off > payload) || (bytes > payload - off)) return 0;
        unsigned int w = 0, h = 0, fmt = 0, lv = 0;
        if (!pspValidateTexturePayload(q + off, bytes, &w, &h, &fmt, &lv)) return 0;
        texs[i].off = off; texs[i].bytes = bytes; texs[i].w = w; texs[i].h = h;
        texs[i].fmt = fmt; texs[i].levels = lv;
        cursor += bytes;
    }
    for (unsigned int i = 0; i < mc; i++)
    {
        unsigned int vc = meshes[i].vc, ic = meshes[i].ic;
        unsigned int ppos = (vc * 12u + 15u) & ~15u;
        unsigned int pnor = ppos;
        unsigned int puv = (vc * 8u + 15u) & ~15u;
        unsigned int pidx = (ic * 2u + 15u) & ~15u;
        unsigned int posOff = cursor;
        unsigned int norOff = posOff + ppos;
        unsigned int uvOff = norOff + pnor;
        unsigned int idxOff = uvOff + puv;
        unsigned int end = idxOff + pidx;
        if ((end < cursor) || (end > payload)) return 0;
        const unsigned char *ip = q + idxOff;
        for (unsigned int k = 0; k < ic; k++) if (rd16(ip + k * 2) >= vc) return 0;
        meshes[i].posOff = posOff; meshes[i].norOff = norOff;
        meshes[i].uvOff = uvOff; meshes[i].idxOff = idxOff;
        cursor = end;
    }
    if (cursor != payload) return 0;
    *outMc = mc; *outMatc = matc; *outTc = tc; *outQ = q;
    return 1;
}

static int pspBuildCookedModel(const unsigned char *blob, int size, Model *out)
{
    PspCookedMeshDesc md[32];
    PspCookedMatDesc matd[16];
    PspCookedTexDesc td[16];
    unsigned int mc = 0, matc = 0, tc = 0;
    const unsigned char *q = NULL;
    if (!pspValidateModelBlob(blob, size, md, matd, td, &mc, &matc, &tc, &q)) return 0;

    Texture2D tex[16];
    memset(tex, 0, sizeof(tex));
    unsigned int texLoaded = 0;
    for (unsigned int i = 0; i < tc; i++)
    {
        tex[i] = pspUploadTexturePayload(q + td[i].off, td[i].bytes);
        if (tex[i].id == 0) goto fail;
        texLoaded++;
    }

    Model m;
    memset(&m, 0, sizeof(m));
    m.transform = (Matrix){ 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
    m.meshCount = (int)mc;
    m.materialCount = (int)matc;
    m.meshes = (Mesh *)RL_CALLOC(mc, sizeof(Mesh));
    m.materials = (Material *)RL_CALLOC(matc, sizeof(Material));
    m.meshMaterial = (int *)RL_CALLOC(mc, sizeof(int));
    if ((m.meshes == NULL) || (m.materials == NULL) || (m.meshMaterial == NULL)) goto fail;

    unsigned int meshAlloc = 0, matAlloc = 0;
    for (unsigned int i = 0; i < mc; i++)
    {
        Mesh *mesh = &m.meshes[i];
        unsigned int vc = md[i].vc, ic = md[i].ic;
        mesh->vertexCount = (int)vc;
        mesh->triangleCount = (int)(ic / 3);
        mesh->vertices = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
        mesh->normals = (float *)RL_MALLOC((size_t)vc * 3 * sizeof(float));
        mesh->texcoords = (float *)RL_MALLOC((size_t)vc * 2 * sizeof(float));
        mesh->indices = (unsigned short *)RL_MALLOC((size_t)ic * sizeof(unsigned short));
        if (!mesh->vertices || !mesh->normals || !mesh->texcoords || !mesh->indices) goto fail_model;
        memcpy(mesh->vertices, q + md[i].posOff, (size_t)vc * 12);
        memcpy(mesh->normals, q + md[i].norOff, (size_t)vc * 12);
        memcpy(mesh->texcoords, q + md[i].uvOff, (size_t)vc * 8);
        memcpy(mesh->indices, q + md[i].idxOff, (size_t)ic * 2);
        mesh->vboId = NULL;
        m.meshMaterial[i] = (int)md[i].material;
        meshAlloc++;
    }
    for (unsigned int i = 0; i < matc; i++)
    {
        m.materials[i] = LoadMaterialDefault();
        if (m.materials[i].maps == NULL) goto fail_model;
        matAlloc++;
        MaterialMap *dm = &m.materials[i].maps[MATERIAL_MAP_DIFFUSE];
        dm->color = (Color){ matd[i].rgba[0], matd[i].rgba[1], matd[i].rgba[2], matd[i].rgba[3] };
        dm->value = matd[i].cutoff;
        dm->texture = (matd[i].texture >= 0)? tex[(int)matd[i].texture] : (Texture2D){ 0 };
    }
    for (unsigned int i = 0; i < mc; i++) UploadMesh(&m.meshes[i], false);
    *out = m;
    return 1;

fail_model:
    if (m.meshes != NULL)
    {
        for (unsigned int i = 0; i < meshAlloc; i++)
        {
            RL_FREE(m.meshes[i].vertices); RL_FREE(m.meshes[i].normals);
            RL_FREE(m.meshes[i].texcoords); RL_FREE(m.meshes[i].indices);
        }
        RL_FREE(m.meshes);
    }
    if (m.materials != NULL)
    {
        for (unsigned int i = 0; i < matAlloc; i++) RL_FREE(m.materials[i].maps);
        RL_FREE(m.materials);
    }
    RL_FREE(m.meshMaterial);
fail:
    for (unsigned int i = 0; i < texLoaded; i++) if (tex[i].id) UnloadTexture(tex[i]);
    return 0;
}

Model PSP_LoadCookedModel(const char *path)
{
    Model model;
    memset(&model, 0, sizeof(model));
    if (path == NULL) return model;
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked model [%s]", path);
        return model;
    }
    if (!pspBuildCookedModel(data, size, &model))
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked model [%s]", path);
        memset(&model, 0, sizeof(model));
    }
    UnloadFileData(data);
    return model;
}

int PSP_TryLoadCookedModel(const char *path, Model *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    int size = 0, present = 0;
    unsigned char *data = pspReadFileStatus(buf, &size, &present);
    if (!present) return 0;
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked model sibling [%s]", buf);
        return -1;
    }
    Model model;
    memset(&model, 0, sizeof(model));
    int ok = pspBuildCookedModel(data, size, &model);
    UnloadFileData(data);
    if (!ok)
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked model sibling [%s]", buf);
        return -1;
    }
    TraceLog(LOG_INFO, "ASSET: cooked model [%s]", buf);
    *out = model;
    return 1;
}

void PSP_UnloadCookedModel(Model model)
{
    unsigned int ids[16];
    int n = 0;
    if ((model.materials != NULL) && (model.materialCount > 0))
    {
        for (int i = 0; i < model.materialCount; i++)
        {
            if (model.materials[i].maps == NULL) continue;
            unsigned int id = model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture.id;
            if (id == 0) continue;
            int seen = 0;
            for (int k = 0; k < n; k++) if (ids[k] == id) { seen = 1; break; }
            if (!seen && n < 16) ids[n++] = id;
        }
    }
    for (int i = 0; i < n; i++) UnloadTexture((Texture2D){ .id = ids[i] });
    UnloadModel(model);
}
#endif // SUPPORT_MODULE_RMODELS
#endif
