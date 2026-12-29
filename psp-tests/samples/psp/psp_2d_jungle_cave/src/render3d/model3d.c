#include "cave.h"
#include "model3d.h"

#if CAVE_RENDER3D

void r3d_buf_init(R3DBuf *b)
{
    b->verts = NULL;
    b->count = 0;
    b->cap = 0;
}

void r3d_buf_free(R3DBuf *b)
{
    if (b->verts != NULL) free(b->verts);
    b->verts = NULL;
    b->count = 0;
    b->cap = 0;
}

static int r3d_buf_reserve(R3DBuf *b, int extra)
{
    int need = b->count + extra;
    if (need <= b->cap) return 1;
    int cap = (b->cap > 0)? b->cap : 256;
    while (cap < need) cap *= 2;
    Hal3DVertex *nv = (Hal3DVertex *)realloc(b->verts, (size_t)cap*(int)sizeof(Hal3DVertex));
    if (nv == NULL) return 0;
    b->verts = nv;
    b->cap = cap;
    return 1;
}

Matrix r3d_mat_identity(void)
{
    Matrix m = { 0 };
    m.m0 = 1.0f; m.m5 = 1.0f; m.m10 = 1.0f; m.m15 = 1.0f;
    return m;
}

Matrix r3d_mat_translate(float x, float y, float z)
{
    Matrix m = r3d_mat_identity();
    m.m12 = x; m.m13 = y; m.m14 = z;
    return m;
}

Matrix r3d_mat_scale(float x, float y, float z)
{
    Matrix m = { 0 };
    m.m0 = x; m.m5 = y; m.m10 = z; m.m15 = 1.0f;
    return m;
}

Matrix r3d_mat_rot_z(float rad)
{
    Matrix m = r3d_mat_identity();
    float c = cosf(rad), s = sinf(rad);
    m.m0 = c; m.m1 = s; m.m4 = -s; m.m5 = c;
    return m;
}

Matrix r3d_mat_mul(Matrix a, Matrix b)
{
    Matrix r = { 0 };
    r.m0 = a.m0*b.m0 + a.m1*b.m4 + a.m2*b.m8 + a.m3*b.m12;
    r.m1 = a.m0*b.m1 + a.m1*b.m5 + a.m2*b.m9 + a.m3*b.m13;
    r.m2 = a.m0*b.m2 + a.m1*b.m6 + a.m2*b.m10 + a.m3*b.m14;
    r.m3 = a.m0*b.m3 + a.m1*b.m7 + a.m2*b.m11 + a.m3*b.m15;
    r.m4 = a.m4*b.m0 + a.m5*b.m4 + a.m6*b.m8 + a.m7*b.m12;
    r.m5 = a.m4*b.m1 + a.m5*b.m5 + a.m6*b.m9 + a.m7*b.m13;
    r.m6 = a.m4*b.m2 + a.m5*b.m6 + a.m6*b.m10 + a.m7*b.m14;
    r.m7 = a.m4*b.m3 + a.m5*b.m7 + a.m6*b.m11 + a.m7*b.m15;
    r.m8 = a.m8*b.m0 + a.m9*b.m4 + a.m10*b.m8 + a.m11*b.m12;
    r.m9 = a.m8*b.m1 + a.m9*b.m5 + a.m10*b.m9 + a.m11*b.m13;
    r.m10 = a.m8*b.m2 + a.m9*b.m6 + a.m10*b.m10 + a.m11*b.m14;
    r.m11 = a.m8*b.m3 + a.m9*b.m7 + a.m10*b.m11 + a.m11*b.m15;
    r.m12 = a.m12*b.m0 + a.m13*b.m4 + a.m14*b.m8 + a.m15*b.m12;
    r.m13 = a.m12*b.m1 + a.m13*b.m5 + a.m14*b.m9 + a.m15*b.m13;
    r.m14 = a.m12*b.m2 + a.m13*b.m6 + a.m14*b.m10 + a.m15*b.m14;
    r.m15 = a.m12*b.m3 + a.m13*b.m7 + a.m14*b.m11 + a.m15*b.m15;
    return r;
}

static unsigned char r3d_shade8(unsigned char c, float f, float shade)
{
    float v = (float)c * f * shade;
    if (v < 0.0f) v = 0.0f;
    if (v > 255.0f) v = 255.0f;
    return (unsigned char)(v + 0.5f);
}

static Color r3d_shade_color(Color c, float f, float shade)
{
    Color o = c;
    o.r = r3d_shade8(c.r, f, shade);
    o.g = r3d_shade8(c.g, f, shade);
    o.b = r3d_shade8(c.b, f, shade);
    return o;
}

static float r3d_wrap16(float v)
{
    v = fmodf(v, 16.0f);
    if (v < 0.0f) v += 16.0f;
    return v;
}

/* axis: 0 = front/back (x,y), 1 = top/bottom (x,z), 2 = side (z,y) */
static void r3d_push_vert(R3DBuf *b, float x, float y, float z, float nx, float ny, float nz,
                          float u, float v, int mat, Color c)
{
    Hal3DVertex *out = &b->verts[b->count++];
    int tx = (mat & 3)*16;
    int ty = ((mat >> 2) & 3)*16;
    out->x = x; out->y = y; out->z = z;
    out->nx = nx; out->ny = ny; out->nz = nz;
    out->u = ((float)tx + r3d_wrap16(u))/64.0f;
    out->v = ((float)ty + r3d_wrap16(v))/64.0f;
    out->color = c;
}

static void r3d_face_uv(const float p[3], int axis, float *u, float *v)
{
    if (axis == 1) { *u = p[0]; *v = p[2] + p[1]*0.35f; }
    else if (axis == 2) { *u = p[2]; *v = p[1]; }
    else { *u = p[0] + p[2]*0.35f; *v = p[1]; }
}

static void r3d_quad(R3DBuf *b, const float p[4][3], Color c, float faceShade, float shade,
                     int mat, int axis, float nx, float ny, float nz)
{
    if (!r3d_buf_reserve(b, 6)) return;
    Color fc = r3d_shade_color(c, faceShade, shade);
    float u[4], v[4];
    for (int i = 0; i < 4; i++) r3d_face_uv(p[i], axis, &u[i], &v[i]);
    static const int tri[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k = 0; k < 6; k++)
    {
        int i = tri[k];
        r3d_push_vert(b, p[i][0], p[i][1], p[i][2], nx, ny, nz, u[i], v[i], mat, fc);
    }
}

/* Stylised PBR-inspired face response: emissive flame, glossier metal/skin, rougher
 * rock/cloth/wood. Base factors keep the original pixel-art contrast; materials modulate it. */
static float r3d_mat_faceshade(int mat, int fidx)
{
    static const float def[6] = { 1.00f, 1.16f, 0.78f, 0.88f, 0.55f, 0.55f };
    static const float metal[6] = { 1.06f, 1.32f, 0.70f, 0.84f, 0.50f, 0.50f };
    static const float flame[6] = { 1.00f, 1.04f, 0.94f, 0.96f, 0.90f, 0.90f };
    static const float cliff[6] = { 0.96f, 1.10f, 0.76f, 0.86f, 0.52f, 0.52f };
    static const float skin[6] = { 1.00f, 1.10f, 0.84f, 0.90f, 0.62f, 0.62f };
    if (mat == R3D_MAT_METAL) return metal[fidx];
    if (mat == R3D_MAT_FLAME) return flame[fidx];
    if (mat == R3D_MAT_CLIFF) return cliff[fidx];
    if (mat == R3D_MAT_SKIN) return skin[fidx];
    return def[fidx];
}

static void r3d_box_impl(R3DBuf *b, float x, float y, float z, float w, float h, float d,
                         float rotRad, int mat, Color base, float shade, int allFaces)
{
    float hx = w*0.5f, hy = h*0.5f, hz = d*0.5f;
    float cs = cosf(rotRad), sn = sinf(rotRad);
    float p[8][3];
    static const float sx[8] = { -1, 1, 1, -1, -1, 1, 1, -1 };
    static const float sy[8] = { -1, -1, 1, 1, -1, -1, 1, 1 };
    static const float sz[8] = { -1, -1, -1, -1, 1, 1, 1, 1 };
    for (int i = 0; i < 8; i++)
    {
        float lx = sx[i]*hx, ly = sy[i]*hy;
        p[i][0] = x + lx*cs - ly*sn;
        p[i][1] = y + lx*sn + ly*cs;
        p[i][2] = z + sz[i]*hz;
    }
    float q[4][3];
    /* front +z */
    for (int i = 0; i < 4; i++) { q[i][0] = p[4 + i][0]; q[i][1] = p[4 + i][1]; q[i][2] = p[4 + i][2]; }
    r3d_quad(b, q, base, r3d_mat_faceshade(mat, 0), shade, mat, 0, 0.0f, 0.0f, 1.0f);
    if (allFaces)
    {
        /* back -z */
        for (int i = 0; i < 4; i++) { q[i][0] = p[(1 - i + 4) % 4 + 0][0]; q[i][1] = p[(1 - i + 4) % 4][1]; q[i][2] = p[(1 - i + 4) % 4][2]; }
        r3d_quad(b, q, base, r3d_mat_faceshade(mat, 5), shade, mat, 0, 0.0f, 0.0f, -1.0f);
    }
    /* top +y */
    {
        static const int ti[4] = { 7, 6, 2, 3 };
        for (int i = 0; i < 4; i++) { q[i][0] = p[ti[i]][0]; q[i][1] = p[ti[i]][1]; q[i][2] = p[ti[i]][2]; }
        r3d_quad(b, q, base, r3d_mat_faceshade(mat, 1), shade, mat, 1, 0.0f, 1.0f, 0.0f);
    }
    if (allFaces)
    {
        /* bottom -y */
        static const int bi[4] = { 0, 1, 5, 4 };
        for (int i = 0; i < 4; i++) { q[i][0] = p[bi[i]][0]; q[i][1] = p[bi[i]][1]; q[i][2] = p[bi[i]][2]; }
        r3d_quad(b, q, base, r3d_mat_faceshade(mat, 4), shade, mat, 1, 0.0f, -1.0f, 0.0f);
    }
    /* right +x */
    {
        static const int ri[4] = { 5, 6, 2, 1 };
        for (int i = 0; i < 4; i++) { q[i][0] = p[ri[i]][0]; q[i][1] = p[ri[i]][1]; q[i][2] = p[ri[i]][2]; }
        r3d_quad(b, q, base, r3d_mat_faceshade(mat, 2), shade, mat, 2, 1.0f, 0.0f, 0.0f);
    }
    if (allFaces)
    {
        /* left -x */
        static const int li[4] = { 4, 7, 3, 0 };
        for (int i = 0; i < 4; i++) { q[i][0] = p[li[i]][0]; q[i][1] = p[li[i]][1]; q[i][2] = p[li[i]][2]; }
        r3d_quad(b, q, base, r3d_mat_faceshade(mat, 3), shade, mat, 2, -1.0f, 0.0f, 0.0f);
    }
}

void r3d_box_m(R3DBuf *b, float x, float y, float z, float w, float h, float d,
               float rotRad, int mat, Color base, float shade)
{
    r3d_box_impl(b, x, y, z, w, h, d, rotRad, mat, base, shade, 1);
}

void r3d_box_vis_m(R3DBuf *b, float x, float y, float z, float w, float h, float d,
                   float rotRad, int mat, Color base, float shade)
{
    r3d_box_impl(b, x, y, z, w, h, d, rotRad, mat, base, shade, 0);
}

void r3d_box_screen_m(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                      float rotDeg, int mat, Color base, float shade)
{
    r3d_box_m(b, sx, 272.0f - sy, z, w, h, d, -rotDeg*DEG2RAD, mat, base, shade);
}

void r3d_box_screen_vis_m(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                          float rotDeg, int mat, Color base, float shade)
{
    r3d_box_vis_m(b, sx, 272.0f - sy, z, w, h, d, -rotDeg*DEG2RAD, mat, base, shade);
}

void r3d_box(R3DBuf *b, float x, float y, float z, float w, float h, float d,
             float rotRad, Color base, float shade)
{
    r3d_box_m(b, x, y, z, w, h, d, rotRad, R3D_MAT_ROCK, base, shade);
}

void r3d_box_vis(R3DBuf *b, float x, float y, float z, float w, float h, float d,
                 float rotRad, Color base, float shade)
{
    r3d_box_vis_m(b, x, y, z, w, h, d, rotRad, R3D_MAT_ROCK, base, shade);
}

void r3d_box_screen(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                    float rotDeg, Color base, float shade)
{
    r3d_box_screen_m(b, sx, sy, z, w, h, d, rotDeg, R3D_MAT_ROCK, base, shade);
}

void r3d_box_screen_vis(R3DBuf *b, float sx, float sy, float z, float w, float h, float d,
                        float rotDeg, Color base, float shade)
{
    r3d_box_screen_vis_m(b, sx, sy, z, w, h, d, rotDeg, R3D_MAT_ROCK, base, shade);
}

int r3d_buf_mesh(R3DBuf *b, int tex)
{
    if ((b == NULL) || (b->verts == NULL) || (b->count <= 0)) return 0;
    Hal3DMeshDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.verts = b->verts;
    desc.vertexCount = b->count;
    desc.indices = NULL;
    desc.indexCount = 0;
    desc.texture = tex;
    desc.lit = 0;
    return hal3d_mesh_create(&desc);
}

#endif /* CAVE_RENDER3D */
