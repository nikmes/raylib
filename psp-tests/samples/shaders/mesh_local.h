#ifndef PSP_SHADER_MESH_LOCAL_H
#define PSP_SHADER_MESH_LOCAL_H

// Local torus/sphere mesh generators for the Phase 13 shader rewrites.
//
// GenMeshTorus/GenMeshSphere go through par_shapes, whose
// par_shapes__compute_welded_normals allocates the normals uninitialised and
// then par_shapes_scale normalises them while welding. On PSP recycled heap
// memory often holds a NaN bit pattern, and the FPU raises FPU Exception (IUV)
// on the first compare with that NaN. These generators build the same shapes
// with analytic normals and no par_shapes, then upload the mesh like the
// GenMesh* calls do (unindexed triangle list).

#include <math.h>
#include "raylib.h"

#define LOCAL_PI 3.14159265358979323846f

static Mesh LocalMeshTorus(float radius, float size, int radSeg, int sides)
{
    Mesh mesh = { 0 };

    if ((sides < 3) || (radSeg < 3)) return mesh;
    if (radius > 1.0f) radius = 1.0f;
    else if (radius < 0.1f) radius = 0.1f;

    const float major = 1.0f;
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
        const float theta = v*2.0f*LOCAL_PI;
        for (int sl = 0; sl < cols; sl++)
        {
            const float u = (float)sl/(float)sides;
            const float phi = u*2.0f*LOCAL_PI;
            const float beta = major + minor*cosf(phi);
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
            // Same winding as par_shapes_create_parametric: (c, b, a) and (c, d, b)
            const int tri[6] = { c, b, a, c, d, b };
            for (int k = 0; k < 6; k++)
            {
                const int idx = tri[k];
                mesh.vertices[vert*3 + 0] = pts[idx].x;
                mesh.vertices[vert*3 + 1] = pts[idx].y;
                mesh.vertices[vert*3 + 2] = pts[idx].z;
                mesh.normals[vert*3 + 0] = nrm[idx].x;
                mesh.normals[vert*3 + 1] = nrm[idx].y;
                mesh.normals[vert*3 + 2] = nrm[idx].z;
                mesh.texcoords[vert*2 + 0] = uvs[idx].x;
                mesh.texcoords[vert*2 + 1] = uvs[idx].y;
                vert++;
            }
        }
    }

    mesh.vertexCount = vert;
    mesh.triangleCount = maxTris;

    MemFree(pts);
    MemFree(nrm);
    MemFree(uvs);

    UploadMesh(&mesh, false);
    return mesh;
}

static Mesh LocalMeshSphere(float radius, int rings, int slices)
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
        const float phi = ((float)st/(float)rings)*LOCAL_PI;
        for (int sl = 0; sl < cols; sl++)
        {
            const float theta = ((float)sl/(float)slices)*2.0f*LOCAL_PI;
            const int idx = st*cols + sl;
            const Vector3 n = { cosf(theta)*sinf(phi), sinf(theta)*sinf(phi), cosf(phi) };
            pts[idx] = (Vector3){ n.x*radius, n.y*radius, n.z*radius };
            nrm[idx] = n;
            uvs[idx] = (Vector2){ (float)st/(float)rings, (float)sl/(float)slices };
        }
    }

    mesh.vertices = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(maxTris*3*3*sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(maxTris*3*2*sizeof(float)));

    int triCount = 0;
    int vert = 0;
    for (int st = 0; st < rings; st++)
    {
        for (int sl = 0; sl < slices; sl++)
        {
            const int a = st*cols + sl;
            const int b = a + 1;
            const int c = a + cols;
            const int d = c + 1;
            const int tri[6] = { c, b, a, c, d, b };
            for (int t = 0; t < 2; t++)
            {
                const int i0 = tri[t*3 + 0];
                const int i1 = tri[t*3 + 1];
                const int i2 = tri[t*3 + 2];
                // Skip the degenerate pole triangles (par_shapes_remove_degenerate)
                const float e1x = pts[i1].x - pts[i0].x, e1y = pts[i1].y - pts[i0].y, e1z = pts[i1].z - pts[i0].z;
                const float e2x = pts[i2].x - pts[i0].x, e2y = pts[i2].y - pts[i0].y, e2z = pts[i2].z - pts[i0].z;
                const float cx = e1y*e2z - e1z*e2y;
                const float cy = e1z*e2x - e1x*e2z;
                const float cz = e1x*e2y - e1y*e2x;
                if ((cx*cx + cy*cy + cz*cz) <= 1e-12f) continue;

                const int ids[3] = { i0, i1, i2 };
                for (int k = 0; k < 3; k++)
                {
                    const int idx = ids[k];
                    mesh.vertices[vert*3 + 0] = pts[idx].x;
                    mesh.vertices[vert*3 + 1] = pts[idx].y;
                    mesh.vertices[vert*3 + 2] = pts[idx].z;
                    mesh.normals[vert*3 + 0] = nrm[idx].x;
                    mesh.normals[vert*3 + 1] = nrm[idx].y;
                    mesh.normals[vert*3 + 2] = nrm[idx].z;
                    mesh.texcoords[vert*2 + 0] = uvs[idx].x;
                    mesh.texcoords[vert*2 + 1] = uvs[idx].y;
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

    UploadMesh(&mesh, false);
    return mesh;
}

#endif
