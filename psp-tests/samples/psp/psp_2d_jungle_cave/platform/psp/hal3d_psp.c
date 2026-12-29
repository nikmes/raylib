/* PSP 3D HAL backend (sprint-016): native PSPGU raylib 3D orthographic meshes/textures.
 * raylib-psp's 3D path is unlit fixed/vertex-colored; GE lighting/fog are explicitly
 * disabled here (full 3D lighting parity is sprint-018). */
#include "hal/hal3d.h"
#include "rlgl.h"

#include <math.h>
#include <string.h>

#define H3_MAX_MESH 32
#define H3_MAX_TEX  8

typedef struct {
    Mesh mesh;
    Material mat;
    int used;
} H3Mesh;

typedef struct {
    Texture2D tex;
    int used;
    int borrowed;
} H3Tex;

static H3Mesh s_meshes[H3_MAX_MESH];
static H3Tex s_texs[H3_MAX_TEX];
static int s_inited = 0;

int hal3d_available(void) { return 1; }

int hal3d_init(void)
{
    memset(s_meshes, 0, sizeof(s_meshes));
    memset(s_texs, 0, sizeof(s_texs));
    s_inited = 1;
    return 1;
}

void hal3d_shutdown(void)
{
    for (int i = 0; i < H3_MAX_MESH; i++)
    {
        if (!s_meshes[i].used) continue;
        UnloadMesh(s_meshes[i].mesh);
        UnloadMaterial(s_meshes[i].mat);
        s_meshes[i].used = 0;
    }
    for (int i = 0; i < H3_MAX_TEX; i++)
    {
        if (!s_texs[i].used) continue;
        if (!s_texs[i].borrowed) UnloadTexture(s_texs[i].tex);
        s_texs[i].used = 0;
        s_texs[i].borrowed = 0;
    }
    s_inited = 0;
}

int hal3d_texture_create(int w, int h, const unsigned char *rgba, int filter_point)
{
    if (!s_inited || (w <= 0) || (h <= 0) || (rgba == NULL)) return 0;
    int slot = -1;
    for (int i = 0; i < H3_MAX_TEX; i++)
    {
        if (!s_texs[i].used) { slot = i; break; }
    }
    if (slot < 0) return 0;
    unsigned int bytes = (unsigned int)(w*h*4);
    Image img = { 0 };
    img.data = MemAlloc(bytes);
    if (img.data == NULL) return 0;
    memcpy(img.data, rgba, bytes);
    img.width = w;
    img.height = h;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    Texture2D tex = LoadTextureFromImage(img);
    MemFree(img.data);
    if (tex.id == 0) return 0;
    SetTextureFilter(tex, filter_point? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    s_texs[slot].tex = tex;
    s_texs[slot].used = 1;
    return slot + 1;
}

void hal3d_texture_destroy(int tex)
{
    int slot = tex - 1;
    if ((slot < 0) || (slot >= H3_MAX_TEX) || !s_texs[slot].used) return;
    if (!s_texs[slot].borrowed) UnloadTexture(s_texs[slot].tex);
    s_texs[slot].used = 0;
    s_texs[slot].borrowed = 0;
}

int hal3d_texture_existing(unsigned int raylibTexId)
{
    if (!s_inited || (raylibTexId == 0u)) return 0;
    int slot = -1;
    for (int i = 0; i < H3_MAX_TEX; i++)
    {
        if (!s_texs[i].used) { slot = i; break; }
    }
    if (slot < 0) return 0;
    Texture2D tex = { 0 };
    tex.id = raylibTexId;
    s_texs[slot].tex = tex;
    s_texs[slot].used = 1;
    s_texs[slot].borrowed = 1;
    return slot + 1;
}

int hal3d_mesh_create(const Hal3DMeshDesc *desc)
{
    if (s_inited == 0) return 0;
    if ((desc == NULL) || (desc->verts == NULL) || (desc->vertexCount <= 0)) return 0;
    int slot = -1;
    for (int i = 0; i < H3_MAX_MESH; i++)
    {
        if (!s_meshes[i].used) { slot = i; break; }
    }
    if (slot < 0) return 0;

    int vc = desc->vertexCount;
    int indexed = (desc->indices != NULL) && (desc->indexCount > 0);
    int ic = indexed? desc->indexCount : 0;
    Mesh m = { 0 };
    m.vertexCount = vc;
    m.triangleCount = (indexed? ic : vc)/3;
    m.vertices = (float *)MemAlloc((unsigned int)(vc*3*(int)sizeof(float)));
    m.texcoords = (float *)MemAlloc((unsigned int)(vc*2*(int)sizeof(float)));
    m.normals = (float *)MemAlloc((unsigned int)(vc*3*(int)sizeof(float)));
    m.colors = (unsigned char *)MemAlloc((unsigned int)(vc*4));
    if (indexed) m.indices = (unsigned short *)MemAlloc((unsigned int)(ic*(int)sizeof(unsigned short)));
    if ((m.vertices == NULL) || (m.texcoords == NULL) || (m.normals == NULL) || (m.colors == NULL) ||
        (indexed && (m.indices == NULL)))
    {
        if (m.vertices) MemFree(m.vertices);
        if (m.texcoords) MemFree(m.texcoords);
        if (m.normals) MemFree(m.normals);
        if (m.colors) MemFree(m.colors);
        if (m.indices) MemFree(m.indices);
        return 0;
    }
    for (int i = 0; i < vc; i++)
    {
        const Hal3DVertex *v = &desc->verts[i];
        m.vertices[i*3 + 0] = v->x; m.vertices[i*3 + 1] = v->y; m.vertices[i*3 + 2] = v->z;
        m.texcoords[i*2 + 0] = v->u; m.texcoords[i*2 + 1] = v->v;
        m.normals[i*3 + 0] = v->nx; m.normals[i*3 + 1] = v->ny; m.normals[i*3 + 2] = v->nz;
        m.colors[i*4 + 0] = v->color.r; m.colors[i*4 + 1] = v->color.g;
        m.colors[i*4 + 2] = v->color.b; m.colors[i*4 + 3] = v->color.a;
    }
    if (indexed) memcpy(m.indices, desc->indices, (size_t)ic*sizeof(unsigned short));
    UploadMesh(&m, false);

    Material mat = LoadMaterialDefault();
    mat.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    if ((desc->texture > 0) && (desc->texture <= H3_MAX_TEX) && s_texs[desc->texture - 1].used)
        mat.maps[MATERIAL_MAP_DIFFUSE].texture = s_texs[desc->texture - 1].tex;
    s_meshes[slot].mesh = m;
    s_meshes[slot].mat = mat;
    s_meshes[slot].used = 1;
    return slot + 1;
}

void hal3d_mesh_destroy(int mesh)
{
    int slot = mesh - 1;
    if ((slot < 0) || (slot >= H3_MAX_MESH) || !s_meshes[slot].used) return;
    UnloadMesh(s_meshes[slot].mesh);
    UnloadMaterial(s_meshes[slot].mat);
    s_meshes[slot].used = 0;
}

void hal3d_mesh_draw(int mesh, const float *m4, Color tint, int flags)
{
    int slot = mesh - 1;
    if ((slot < 0) || (slot >= H3_MAX_MESH) || !s_meshes[slot].used) return;
    Matrix m = { 0 };
    if (m4 != NULL) memcpy(&m, m4, sizeof(Matrix));
    else m = (Matrix){ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    s_meshes[slot].mat.maps[MATERIAL_MAP_DIFFUSE].color = tint;
    int noDepth = (flags & HAL3D_DRAW_NO_DEPTH) != 0;
    if (noDepth) rlDisableDepthTest(); else rlEnableDepthTest();
    int blend = 0;
    if (flags & HAL3D_DRAW_ADDITIVE) blend = 2;
    else if ((flags & HAL3D_DRAW_ALPHA) || (tint.a < 255)) blend = 1;
    if (blend == 2) BeginBlendMode(BLEND_ADDITIVE);
    else if (blend == 1) BeginBlendMode(BLEND_ALPHA);
    DrawMesh(s_meshes[slot].mesh, s_meshes[slot].mat, m);
    if (blend != 0) EndBlendMode();
    if (noDepth) rlEnableDepthTest();
}

void hal3d_begin(const Hal3DCamera *cam)
{
    if (!s_inited || (cam == NULL)) return;
    float cp = cosf(cam->pitch), sp = sinf(cam->pitch);
    float cy = cosf(cam->yaw), sy = sinf(cam->yaw);
    float dist = (cam->dist > 1.0f)? cam->dist : 160.0f;
    Vector3 target = { cam->cx, cam->cy, cam->cz };
    Vector3 pos = { target.x + sy*cp*dist, target.y + sp*dist, target.z + cy*cp*dist };
    Camera3D c = { 0 };
    c.position = pos;
    c.target = target;
    c.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    if (cam->perspective)
    {
        c.fovy = cam->fovy;
        c.projection = CAMERA_PERSPECTIVE;
    }
    else
    {
        c.fovy = cam->fovy;
        c.projection = CAMERA_ORTHOGRAPHIC;
    }
    rlpspEnableLighting(0);
    rlpspEnableFog(0);
    BeginMode3D(c);
    rlDisableBackfaceCulling();
    rlEnableDepthTest();
}

void hal3d_end(void)
{
    if (!s_inited) return;
    rlEnableBackfaceCulling();
    EndMode3D();
    rlDisableDepthTest();
}

void hal3d_depth_test(int enable)
{
    if (enable) rlEnableDepthTest(); else rlDisableDepthTest();
}

void hal3d_depth_write(int enable) { (void)enable; }

void hal3d_blend(int mode) { (void)mode; }
void hal3d_clear_depth(void) { }

void hal3d_lighting(int enable) { (void)enable; }
void hal3d_set_ambient(Color c) { (void)c; }
void hal3d_set_light(int slot, const Hal3DLight *l) { (void)slot; (void)l; }
void hal3d_set_fog(int enable, Color c, float near, float far)
{
    (void)enable; (void)c; (void)near; (void)far;
}
