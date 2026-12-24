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

static int pspParseAudioBlob(const unsigned char *data, int size, Wave *out)
{
    if ((data == NULL) || (size < 48)) return 0;
    if ((memcmp(data, "PSPA1\0\0\0", 8) != 0) || (rd16(data + 8) != 1) ||
        (data[10] != 3) || (data[11] != 0)) return 0;
    unsigned int payload = rd32(data + 12);
    if ((payload % 16) || ((unsigned int)size != 32u + payload)) return 0;
    for (int i = 16; i < 32; i++) if (data[i]) return 0;
    const unsigned char *q = data + 32;
    unsigned int ch = q[0], bits = q[1], rsv = rd16(q + 2);
    unsigned int rate = rd32(q + 4), frames = rd32(q + 8), dbytes = rd32(q + 12);
    if ((ch != 1) && (ch != 2)) return 0;
    if ((bits != 16) || (rsv != 0) || (rate != 44100)) return 0;
    if ((frames == 0) || (frames % 64) || (dbytes != frames * ch * 2)) return 0;
    if (payload != 16 + dbytes) return 0;
    unsigned char *pcm = (unsigned char *)RL_MALLOC(dbytes);
    if (pcm == NULL) return 0;
    memcpy(pcm, q + 16, dbytes);
    out->frameCount = frames;
    out->sampleRate = 44100;
    out->sampleSize = 16;
    out->channels = ch;
    out->data = pcm;
    return 1;
}

Wave PSP_LoadCookedWave(const char *path)
{
    Wave wave = { 0 };
    if (path == NULL) return wave;
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (data == NULL)
    {
        TraceLog(LOG_WARNING, "ASSET: cannot read cooked wave [%s]", path);
        return wave;
    }
    if (!pspParseAudioBlob(data, size, &wave))
    {
        TraceLog(LOG_WARNING, "ASSET: invalid cooked wave [%s]", path);
        wave = (Wave){ 0 };
    }
    UnloadFileData(data);
    return wave;
}

int PSP_TryLoadCookedWave(const char *path, Wave *out)
{
    char buf[PSP_ASSET_PATH_MAX];
    if ((path == NULL) || (out == NULL)) return 0;
    int sr = pspSiblingPath(path, buf, sizeof(buf));
    if (sr == 0) return 0;
    if (sr < 0) { TraceLog(LOG_WARNING, "ASSET: path too long for cooked sibling [%s]", path); return -1; }
    if (!FileExists(buf)) return 0;
    Wave w = PSP_LoadCookedWave(buf);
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
    if (!FileExists(buf)) return 0;
    int size = 0;
    unsigned char *data = LoadFileData(buf, &size);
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
#endif
