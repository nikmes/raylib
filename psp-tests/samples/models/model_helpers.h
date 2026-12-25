#ifndef PSP_MODEL_HELPERS_H
#define PSP_MODEL_HELPERS_H

// Shared helpers for the Phase 13 models ports (P13-S15).
//
// - Local analytic mesh generators (plane/sphere/hemisphere/cylinder/torus/knot):
//   the raylib GenMesh* generators go through par_shapes, whose welded-normal path
//   allocates normals uninitialised and trips the PSP FPU IUV exception.
// - Draw helpers for the 3D primitives whose raylib implementation pushes a matrix
//   and emits relative vertices: on the native batch the matrix does not reach the
//   vertices, so those primitives land at the origin. These draw world-space meshes
//   (GenMeshCube + DrawMesh) or lines.
// - CPU-skinning animation workaround: UpdateModelAnimation computes
//   mesh.animVertices but UpdateMeshBuffer is needed to drop the stale pspGe bake
//   on textured meshes (no library change).
// - Fixed-step camera orbit matching UpdateCamera(CAMERA_ORBITAL) at 1/60.

#include <math.h>
#include "raylib.h"
#include "raymath.h"

#define PSP_HELPERS_PI 3.14159265358979323846f

static inline void PspDrawMeshTint(Mesh mesh, Vector3 pos, Vector3 scale, Color color)
{
    static Material mat = { 0 };
    if (mat.maps == NULL) mat = LoadMaterialDefault();
    mat.maps[MATERIAL_MAP_DIFFUSE].color = color;
    Matrix t = MatrixMultiply(MatrixScale(scale.x, scale.y, scale.z), MatrixTranslate(pos.x, pos.y, pos.z));
    DrawMesh(mesh, mat, t);
}

static inline void PspDrawMeshTransform(Mesh mesh, Matrix transform, Color color)
{
    static Material mat = { 0 };
    if (mat.maps == NULL) mat = LoadMaterialDefault();
    mat.maps[MATERIAL_MAP_DIFFUSE].color = color;
    DrawMesh(mesh, mat, transform);
}

//--------------------------------------------------------------------
// Local analytic meshes (unindexed triangle lists, outward winding)
//--------------------------------------------------------------------

static inline void PspMeshFinish(Mesh *mesh, int maxTris)
{
    if (mesh->vertexCount > 0) UploadMesh(mesh, false);
    (void)maxTris;
}

static inline Mesh PspLocalMeshPlane(float width, float length, int resX, int resZ)
{
    Mesh mesh = { 0 };
    if ((resX < 2) || (resZ < 2)) return mesh;
    const int verts = resX*resZ;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(verts*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(verts*sizeof(Vector2)));

    for (int z = 0; z < resZ; z++)
    {
        for (int x = 0; x < resX; x++)
        {
            const int i = x + z*resX;
            pts[i] = (Vector3){ -width/2 + (float)x*width/(resX - 1), 0.0f, -length/2 + (float)z*length/(resZ - 1) };
            uvs[i] = (Vector2){ (float)x/(resX - 1), (float)z/(resZ - 1) };
        }
    }

    const int tris = (resX - 1)*(resZ - 1)*2;
    mesh.vertices = (float *)MemAlloc((unsigned int)(tris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(tris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(tris*3*2*sizeof(float)));
    int v = 0;
    for (int z = 0; z < resZ - 1; z++)
    {
        for (int x = 0; x < resX - 1; x++)
        {
            const int a = x + z*resX;
            const int b = a + 1;
            const int c = a + resX;
            const int d = c + 1;
            const int tri[6] = { a, b, d, a, d, c };
            for (int k = 0; k < 6; k++)
            {
                const int i = tri[k];
                mesh.vertices[v*3 + 0] = pts[i].x;
                mesh.vertices[v*3 + 1] = pts[i].y;
                mesh.vertices[v*3 + 2] = pts[i].z;
                mesh.normals[v*3 + 0] = 0.0f;
                mesh.normals[v*3 + 1] = 1.0f;
                mesh.normals[v*3 + 2] = 0.0f;
                mesh.texcoords[v*2 + 0] = uvs[i].x;
                mesh.texcoords[v*2 + 1] = uvs[i].y;
                v++;
            }
        }
    }
    mesh.vertexCount = v;
    mesh.triangleCount = tris;
    MemFree(pts);
    MemFree(uvs);
    PspMeshFinish(&mesh, tris);
    return mesh;
}

static inline Mesh PspLocalMeshSphere(float radius, int rings, int slices)
{
    Mesh mesh = { 0 };
    if ((rings < 3) || (slices < 3)) return mesh;
    const int rows = rings + 1;
    const int cols = slices + 1;
    const int npoints = rows*cols;
    const int maxTris = 2*rings*slices;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector3 *nrm = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(npoints*sizeof(Vector2)));

    for (int st = 0; st < rows; st++)
    {
        const float phi = ((float)st/(float)rings)*PSP_HELPERS_PI;
        for (int sl = 0; sl < cols; sl++)
        {
            const float theta = ((float)sl/(float)slices)*2.0f*PSP_HELPERS_PI;
            const int idx = st*cols + sl;
            const Vector3 n = { cosf(theta)*sinf(phi), cosf(phi), sinf(theta)*sinf(phi) };
            pts[idx] = (Vector3){ n.x*radius, n.y*radius, n.z*radius };
            nrm[idx] = n;
            uvs[idx] = (Vector2){ (float)sl/(float)slices, (float)st/(float)rings };
        }
    }

    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));
    int vert = 0;
    int triCount = 0;
    for (int st = 0; st < rings; st++)
    {
        for (int sl = 0; sl < slices; sl++)
        {
            const int a = st*cols + sl;
            const int b = a + 1;
            const int c = a + cols;
            const int d = c + 1;
            const int tri[6] = { a, b, c, b, d, c };
            for (int t = 0; t < 2; t++)
            {
                const int i0 = tri[t*3 + 0], i1 = tri[t*3 + 1], i2 = tri[t*3 + 2];
                const float e1x = pts[i1].x - pts[i0].x, e1y = pts[i1].y - pts[i0].y, e1z = pts[i1].z - pts[i0].z;
                const float e2x = pts[i2].x - pts[i0].x, e2y = pts[i2].y - pts[i0].y, e2z = pts[i2].z - pts[i0].z;
                const float cx = e1y*e2z - e1z*e2y, cy = e1z*e2x - e1x*e2z, cz = e1x*e2y - e1y*e2x;
                if ((cx*cx + cy*cy + cz*cz) <= 1e-12f) continue;
                const int ids[3] = { i0, i1, i2 };
                for (int k = 0; k < 3; k++)
                {
                    const int i = ids[k];
                    mesh.vertices[vert*3 + 0] = pts[i].x;
                    mesh.vertices[vert*3 + 1] = pts[i].y;
                    mesh.vertices[vert*3 + 2] = pts[i].z;
                    mesh.normals[vert*3 + 0] = nrm[i].x;
                    mesh.normals[vert*3 + 1] = nrm[i].y;
                    mesh.normals[vert*3 + 2] = nrm[i].z;
                    mesh.texcoords[vert*2 + 0] = uvs[i].x;
                    mesh.texcoords[vert*2 + 1] = uvs[i].y;
                    vert++;
                }
                triCount++;
            }
        }
    }
    mesh.vertexCount = vert;
    mesh.triangleCount = triCount;
    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);
    PspMeshFinish(&mesh, triCount);
    return mesh;
}

static inline Mesh PspLocalMeshHemiSphere(float radius, int rings, int slices)
{
    Mesh mesh = { 0 };
    if ((rings < 2) || (slices < 3)) return mesh;
    // Upper hemisphere (y >= 0), no bottom cap.
    const int rows = rings + 1;
    const int cols = slices + 1;
    const int npoints = rows*cols;
    const int maxTris = 2*rings*slices;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector3 *nrm = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(npoints*sizeof(Vector2)));
    for (int st = 0; st < rows; st++)
    {
        const float phi = ((float)st/(float)rings)*(PSP_HELPERS_PI*0.5f);
        for (int sl = 0; sl < cols; sl++)
        {
            const float theta = ((float)sl/(float)slices)*2.0f*PSP_HELPERS_PI;
            const int idx = st*cols + sl;
            const Vector3 n = { cosf(theta)*sinf(phi), cosf(phi), sinf(theta)*sinf(phi) };
            pts[idx] = (Vector3){ n.x*radius, n.y*radius, n.z*radius };
            nrm[idx] = n;
            uvs[idx] = (Vector2){ (float)sl/(float)slices, (float)st/(float)rings };
        }
    }
    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));
    int vert = 0;
    int triCount = 0;
    for (int st = 0; st < rings; st++)
    {
        for (int sl = 0; sl < slices; sl++)
        {
            const int a = st*cols + sl;
            const int b = a + 1;
            const int c = a + cols;
            const int d = c + 1;
            const int tri[6] = { a, b, c, b, d, c };
            for (int t = 0; t < 2; t++)
            {
                const int i0 = tri[t*3 + 0], i1 = tri[t*3 + 1], i2 = tri[t*3 + 2];
                const float e1x = pts[i1].x - pts[i0].x, e1y = pts[i1].y - pts[i0].y, e1z = pts[i1].z - pts[i0].z;
                const float e2x = pts[i2].x - pts[i0].x, e2y = pts[i2].y - pts[i0].y, e2z = pts[i2].z - pts[i0].z;
                const float cx = e1y*e2z - e1z*e2y, cy = e1z*e2x - e1x*e2z, cz = e1x*e2y - e1y*e2x;
                if ((cx*cx + cy*cy + cz*cz) <= 1e-12f) continue;
                const int ids[3] = { i0, i1, i2 };
                for (int k = 0; k < 3; k++)
                {
                    const int i = ids[k];
                    mesh.vertices[vert*3 + 0] = pts[i].x;
                    mesh.vertices[vert*3 + 1] = pts[i].y;
                    mesh.vertices[vert*3 + 2] = pts[i].z;
                    mesh.normals[vert*3 + 0] = nrm[i].x;
                    mesh.normals[vert*3 + 1] = nrm[i].y;
                    mesh.normals[vert*3 + 2] = nrm[i].z;
                    mesh.texcoords[vert*2 + 0] = uvs[i].x;
                    mesh.texcoords[vert*2 + 1] = uvs[i].y;
                    vert++;
                }
                triCount++;
            }
        }
    }
    mesh.vertexCount = vert;
    mesh.triangleCount = triCount;
    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);
    PspMeshFinish(&mesh, triCount);
    return mesh;
}

static inline Mesh PspLocalMeshCylinder(float radius, float height, int slices)
{
    Mesh mesh = { 0 };
    if (slices < 3) return mesh;
    const int npoints = (slices + 1)*2;
    const int maxTris = slices*4;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector3 *nrm = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(npoints*sizeof(Vector2)));
    for (int sl = 0; sl <= slices; sl++)
    {
        const float a = ((float)sl/(float)slices)*2.0f*PSP_HELPERS_PI;
        const float x = sinf(a), z = cosf(a);
        pts[sl] = (Vector3){ x*radius, 0, z*radius };
        nrm[sl] = (Vector3){ x, 0, z };
        uvs[sl] = (Vector2){ (float)sl/(float)slices, 1.0f };
        pts[slices + 1 + sl] = (Vector3){ x*radius, height, z*radius };
        nrm[slices + 1 + sl] = (Vector3){ x, 0, z };
        uvs[slices + 1 + sl] = (Vector2){ (float)sl/(float)slices, 0.0f };
    }
    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));
    int vert = 0, triCount = 0;
    for (int sl = 0; sl < slices; sl++)
    {
        const int b0 = sl, b1 = sl + 1;
        const int t0 = slices + 1 + sl, t1 = slices + 2 + sl;
        const int tri[12] = { b0, t0, b1, b1, t0, t1, t0, t1, b0, b0, t1, b1 };
        // Side only first 6; caps below use centre points with separate normals.
        for (int k = 0; k < 6; k++)
        {
            const int i = tri[k];
            mesh.vertices[vert*3 + 0] = pts[i].x;
            mesh.vertices[vert*3 + 1] = pts[i].y;
            mesh.vertices[vert*3 + 2] = pts[i].z;
            mesh.normals[vert*3 + 0] = nrm[i].x;
            mesh.normals[vert*3 + 1] = nrm[i].y;
            mesh.normals[vert*3 + 2] = nrm[i].z;
            mesh.texcoords[vert*2 + 0] = uvs[i].x;
            mesh.texcoords[vert*2 + 1] = uvs[i].y;
            vert++;
        }
        triCount += 2;
        // Bottom cap (normal -Y)
        const Vector3 btm[3] = { { 0, 0, 0 }, pts[b1], pts[b0] };
        for (int k = 0; k < 3; k++)
        {
            mesh.vertices[vert*3 + 0] = btm[k].x;
            mesh.vertices[vert*3 + 1] = btm[k].y;
            mesh.vertices[vert*3 + 2] = btm[k].z;
            mesh.normals[vert*3 + 0] = 0.0f;
            mesh.normals[vert*3 + 1] = -1.0f;
            mesh.normals[vert*3 + 2] = 0.0f;
            mesh.texcoords[vert*2 + 0] = 0.5f;
            mesh.texcoords[vert*2 + 1] = 0.5f;
            vert++;
        }
        triCount++;
        // Top cap (normal +Y)
        const Vector3 top[3] = { { 0, height, 0 }, pts[t0], pts[t1] };
        for (int k = 0; k < 3; k++)
        {
            mesh.vertices[vert*3 + 0] = top[k].x;
            mesh.vertices[vert*3 + 1] = top[k].y;
            mesh.vertices[vert*3 + 2] = top[k].z;
            mesh.normals[vert*3 + 0] = 0.0f;
            mesh.normals[vert*3 + 1] = 1.0f;
            mesh.normals[vert*3 + 2] = 0.0f;
            mesh.texcoords[vert*2 + 0] = 0.5f;
            mesh.texcoords[vert*2 + 1] = 0.5f;
            vert++;
        }
        triCount++;
    }
    mesh.vertexCount = vert;
    mesh.triangleCount = triCount;
    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);
    PspMeshFinish(&mesh, triCount);
    return mesh;
}

static inline Mesh PspLocalMeshTorus(float radius, float size, int radSeg, int sides)
{
    Mesh mesh = { 0 };
    if ((sides < 3) || (radSeg < 3)) return mesh;
    if (radius > 1.0f) radius = 1.0f;
    else if (radius < 0.1f) radius = 0.1f;
    const float minor = radius;
    const float scale = size*0.5f;
    const int rows = radSeg + 1;
    const int cols = sides + 1;
    const int npoints = rows*cols;
    const int maxTris = 2*radSeg*sides;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector3 *nrm = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(npoints*sizeof(Vector2)));
    for (int st = 0; st < rows; st++)
    {
        const float v = (float)st/(float)radSeg;
        const float theta = v*2.0f*PSP_HELPERS_PI;
        for (int sl = 0; sl < cols; sl++)
        {
            const float u = (float)sl/(float)sides;
            const float phi = u*2.0f*PSP_HELPERS_PI;
            const float beta = 1.0f + minor*cosf(phi);
            const int idx = st*cols + sl;
            pts[idx] = (Vector3){ cosf(theta)*beta*scale, sinf(theta)*beta*scale, sinf(phi)*minor*scale };
            nrm[idx] = (Vector3){ cosf(phi)*cosf(theta), cosf(phi)*sinf(theta), sinf(phi) };
            uvs[idx] = (Vector2){ v, u };
        }
    }
    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));
    int vert = 0;
    for (int st = 0; st < radSeg; st++)
    {
        for (int sl = 0; sl < sides; sl++)
        {
            const int a = st*cols + sl;
            const int b = a + 1;
            const int c = a + cols;
            const int d = c + 1;
            const int tri[6] = { c, b, a, c, d, b };
            for (int k = 0; k < 6; k++)
            {
                const int i = tri[k];
                mesh.vertices[vert*3 + 0] = pts[i].x;
                mesh.vertices[vert*3 + 1] = pts[i].y;
                mesh.vertices[vert*3 + 2] = pts[i].z;
                mesh.normals[vert*3 + 0] = nrm[i].x;
                mesh.normals[vert*3 + 1] = nrm[i].y;
                mesh.normals[vert*3 + 2] = nrm[i].z;
                mesh.texcoords[vert*2 + 0] = uvs[i].x;
                mesh.texcoords[vert*2 + 1] = uvs[i].y;
                vert++;
            }
        }
    }
    mesh.vertexCount = vert;
    mesh.triangleCount = maxTris;
    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);
    PspMeshFinish(&mesh, maxTris);
    return mesh;
}

static inline Mesh PspLocalMeshKnot(float radius, float size, int radSeg, int sides)
{
    Mesh mesh = { 0 };
    if ((sides < 3) || (radSeg < 3)) return mesh;
    // Trefoil knot: centre curve around the torus, tube radius proportional to 'radius'.
    if (radius > 3.0f) radius = 3.0f;
    else if (radius < 0.5f) radius = 0.5f;
    const float tube = radius*0.12f;
    const int rows = radSeg + 1;
    const int cols = sides + 1;
    const int npoints = rows*cols;
    const int maxTris = 2*radSeg*sides;
    Vector3 *pts = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector3 *nrm = (Vector3 *)MemAlloc((unsigned int)(npoints*sizeof(Vector3)));
    Vector2 *uvs = (Vector2 *)MemAlloc((unsigned int)(npoints*sizeof(Vector2)));
    for (int st = 0; st < rows; st++)
    {
        const float u = (float)st/(float)radSeg;
        const float t = u*2.0f*PSP_HELPERS_PI;
        const float p = 2.0f, q = 3.0f;
        const float r = cosf(q*t) + 2.0f;
        const Vector3 c = (Vector3){ r*cosf(p*t), r*sinf(p*t), -sinf(q*t) };
        // Approximate tangent and frame.
        const float dt = 1e-3f;
        const float r2 = cosf(q*(t + dt)) + 2.0f;
        const Vector3 c2 = (Vector3){ r2*cosf(p*(t + dt)), r2*sinf(p*(t + dt)), -sinf(q*(t + dt)) };
        Vector3 tan = Vector3Normalize(Vector3Subtract(c2, c));
        Vector3 nor = Vector3Normalize(Vector3CrossProduct(tan, (Vector3){ 0.0f, 0.0f, 1.0f }));
        if (Vector3Length(nor) < 0.01f) nor = (Vector3){ 1.0f, 0.0f, 0.0f };
        Vector3 bin = Vector3Normalize(Vector3CrossProduct(tan, nor));
        for (int sl = 0; sl < cols; sl++)
        {
            const float v = (float)sl/(float)sides;
            const float a = v*2.0f*PSP_HELPERS_PI;
            const Vector3 n = (Vector3){
                cosf(a)*nor.x + sinf(a)*bin.x,
                cosf(a)*nor.y + sinf(a)*bin.y,
                cosf(a)*nor.z + sinf(a)*bin.z
            };
            const Vector3 pnt = Vector3Add(c, Vector3Scale(n, tube));
            const int idx = st*cols + sl;
            pts[idx] = (Vector3){ pnt.x*size, pnt.y*size, pnt.z*size };
            nrm[idx] = n;
            uvs[idx] = (Vector2){ u, v };
        }
    }
    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));
    int vert = 0;
    for (int st = 0; st < radSeg; st++)
    {
        for (int sl = 0; sl < sides; sl++)
        {
            const int a = st*cols + sl;
            const int b = a + 1;
            const int c = a + cols;
            const int d = c + 1;
            const int tri[6] = { a, b, c, b, d, c };
            for (int k = 0; k < 6; k++)
            {
                const int i = tri[k];
                mesh.vertices[vert*3 + 0] = pts[i].x;
                mesh.vertices[vert*3 + 1] = pts[i].y;
                mesh.vertices[vert*3 + 2] = pts[i].z;
                mesh.normals[vert*3 + 0] = nrm[i].x;
                mesh.normals[vert*3 + 1] = nrm[i].y;
                mesh.normals[vert*3 + 2] = nrm[i].z;
                mesh.texcoords[vert*2 + 0] = uvs[i].x;
                mesh.texcoords[vert*2 + 1] = uvs[i].y;
                vert++;
            }
        }
    }
    mesh.vertexCount = vert;
    mesh.triangleCount = maxTris;
    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);
    PspMeshFinish(&mesh, maxTris);
    return mesh;
}

//--------------------------------------------------------------------
// Draw helpers (world-space meshes/lines)
//--------------------------------------------------------------------

static inline Mesh PspUnitCubeMesh(void)
{
    static Mesh m = { 0 };
    if (m.vertexCount == 0) m = GenMeshCube(1.0f, 1.0f, 1.0f);
    return m;
}

static inline Mesh PspUnitSphereMesh(void)
{
    static Mesh m = { 0 };
    if (m.vertexCount == 0) m = PspLocalMeshSphere(1.0f, 16, 16);
    return m;
}

static inline void PspDrawCubeAt(Vector3 pos, float w, float h, float l, Color color)
{
    PspDrawMeshTint(PspUnitCubeMesh(), pos, (Vector3){ w, h, l }, color);
}

static inline void PspDrawSphereAt(Vector3 pos, float radius, Color color)
{
    PspDrawMeshTint(PspUnitSphereMesh(), pos, (Vector3){ radius, radius, radius }, color);
}

static inline void PspDrawCubeWireAt(Vector3 pos, float w, float h, float l, Color color)
{
    const float x0 = pos.x - w/2, x1 = pos.x + w/2;
    const float y0 = pos.y - h/2, y1 = pos.y + h/2;
    const float z0 = pos.z - l/2, z1 = pos.z + l/2;
    const Vector3 p[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 },
        { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 }
    };
    const int e[24] = { 0,1, 1,2, 2,3, 3,0, 4,5, 5,6, 6,7, 7,4, 0,4, 1,5, 2,6, 3,7 };
    for (int i = 0; i < 24; i += 2) DrawLine3D(p[e[i]], p[e[i + 1]], color);
}

static inline void PspDrawSphereWireAt(Vector3 pos, float radius, int rings, int slices, Color color)
{
    if (rings < 3) rings = 3;
    if (slices < 3) slices = 3;
    // Latitude rings
    for (int st = 1; st < rings; st++)
    {
        const float phi = ((float)st/(float)rings)*PSP_HELPERS_PI;
        const float y = cosf(phi)*radius;
        const float r = sinf(phi)*radius;
        Vector3 prev = { pos.x + r, pos.y + y, pos.z };
        for (int sl = 1; sl <= slices; sl++)
        {
            const float a = ((float)sl/(float)slices)*2.0f*PSP_HELPERS_PI;
            Vector3 cur = { pos.x + cosf(a)*r, pos.y + y, pos.z + sinf(a)*r };
            DrawLine3D(prev, cur, color);
            prev = cur;
        }
    }
    // Longitude meridians
    for (int sl = 0; sl < slices; sl++)
    {
        const float a = ((float)sl/(float)slices)*2.0f*PSP_HELPERS_PI;
        Vector3 prev = { pos.x + cosf(a)*sinf(0.001f)*radius, pos.y + radius, pos.z + sinf(a)*sinf(0.001f)*radius };
        for (int st = 1; st <= rings; st++)
        {
            const float phi = ((float)st/(float)rings)*PSP_HELPERS_PI;
            Vector3 cur = { pos.x + cosf(a)*sinf(phi)*radius, pos.y + cosf(phi)*radius, pos.z + sinf(a)*sinf(phi)*radius };
            DrawLine3D(prev, cur, color);
            prev = cur;
        }
    }
}

//--------------------------------------------------------------------
// Cameras / animation
//--------------------------------------------------------------------

// Separate model animation: UpdateModelAnimation computes the CPU pose; on the native
// backend UpdateMeshBuffer drops the stale pspGe bake so DrawMesh uses animVertices.
static inline void PspUpdateAnimation(Model model, ModelAnimation anim, float frame)
{
    UpdateModelAnimation(model, anim, frame);
    for (int m = 0; m < model.meshCount; m++)
    {
        Mesh *mm = &model.meshes[m];
        if (mm->animVertices != NULL)
            UpdateMeshBuffer(*mm, 0, mm->animVertices, mm->vertexCount*3*(int)sizeof(float), 0);
        if ((mm->normals != NULL) && (mm->animNormals != NULL))
            UpdateMeshBuffer(*mm, 2, mm->animNormals, mm->vertexCount*3*(int)sizeof(float), 0);
    }
}

static inline void PspUpdateAnimationEx(Model model, ModelAnimation animA, float frameA, ModelAnimation animB, float frameB, float blend)
{
    UpdateModelAnimationEx(model, animA, frameA, animB, frameB, blend);
    for (int m = 0; m < model.meshCount; m++)
    {
        Mesh *mm = &model.meshes[m];
        if (mm->animVertices != NULL)
            UpdateMeshBuffer(*mm, 0, mm->animVertices, mm->vertexCount*3*(int)sizeof(float), 0);
        if ((mm->normals != NULL) && (mm->animNormals != NULL))
            UpdateMeshBuffer(*mm, 2, mm->animNormals, mm->vertexCount*3*(int)sizeof(float), 0);
    }
}

// Fixed 1/60 orbit matching UpdateCamera(CAMERA_ORBITAL) (0.5 rad/s around world up).
static inline void PspOrbitCamera(Camera *camera, Vector3 initialPosition, float timeSeconds)
{
    Vector3 view = Vector3Subtract(initialPosition, camera->target);
    view = Vector3Transform(view, MatrixRotate((Vector3){ 0.0f, 1.0f, 0.0f }, 0.5f*timeSeconds));
    camera->position = Vector3Add(camera->target, view);
}

static inline Vector3 PspInitialCameraPosition(const Camera *camera) { return camera->position; }

#endif
