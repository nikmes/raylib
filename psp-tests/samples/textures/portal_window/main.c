/*******************************************************************************************
*
*   raylib [textures] example - portal window (PSP port, P13-S10)
*
*   Ported from examples/textures/textures_portal_window.c.
*   Screen 480x272 direct for the 3D world; the HUD keeps the upstream 800x450
*   layout through the 0.6 virtual camera.
*   The 480x640 portal target cannot fit (pad 512x1024); it is created at
*   240x320 in 5650 (pad 256x512: colour 262,144 B + depth 262,144 B = 524,288 B;
*   attach peak 786,432 B fits the 916,992 B budget), same 0.75 aspect.
*   The two native 2D-batch 3D shape traps are avoided: DrawCube/DrawSphere/
*   DrawCubeWires/DrawSphereWires are replaced with GenMeshCube + DrawMesh, a
*   local analytic sphere mesh (the par_shapes GenMeshSphere traps with FPU IUV)
*   and world-space line helpers. The oblique-projection primitives exist on the
*   native backend (rlMatrixMode/PushMatrix/SetMatrixProjection/MultMatrixf/
*   EnableDepthTest in src/platforms/rl_native.c).
*   GE render targets are top-down, so the portal quad swaps v (bottom v=1,
*   top v=0); the upstream v=0 bottom-left would render the view flipped.
*   Camera: upstream UpdateCamera(CAMERA_FREE) reads the core mouse delta, which
*   is non-zero on PSP (nub/first poll) and would drift the view; the camera is
*   fixed (the upstream idle pose). time = frame/60.
*   Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "psp_input.h"

#define TEX_W 240
#define TEX_H 320
#define LOCAL_PI 3.14159265358979323846f

PSP_MODULE_INFO("portal_window", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static Mesh meshCube, meshSphere;
static Material matPurple, matLime, matMaroon, matDarkGray;

// Analytic sphere (no par_shapes): same construction as shaders/mesh_local.h
static Mesh BuildSphereMesh(float radius, int rings, int slices)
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
                // Skip the degenerate pole triangles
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

// Draw the 12 edges of a world-space box with DrawLine3D (no matrix transforms)
static void DrawCubeWires3D(Vector3 center, float w, float h, float d, Color color)
{
    const float x = w/2.0f;
    const float y = h/2.0f;
    const float z = d/2.0f;
    Vector3 c[8] = {
        { center.x - x, center.y - y, center.z - z },
        { center.x + x, center.y - y, center.z - z },
        { center.x + x, center.y + y, center.z - z },
        { center.x - x, center.y + y, center.z - z },
        { center.x - x, center.y - y, center.z + z },
        { center.x + x, center.y - y, center.z + z },
        { center.x + x, center.y + y, center.z + z },
        { center.x - x, center.y + y, center.z + z }
    };

    DrawLine3D(c[0], c[1], color); DrawLine3D(c[1], c[2], color);
    DrawLine3D(c[2], c[3], color); DrawLine3D(c[3], c[0], color);
    DrawLine3D(c[4], c[5], color); DrawLine3D(c[5], c[6], color);
    DrawLine3D(c[6], c[7], color); DrawLine3D(c[7], c[4], color);
    DrawLine3D(c[0], c[4], color); DrawLine3D(c[1], c[5], color);
    DrawLine3D(c[2], c[6], color); DrawLine3D(c[3], c[7], color);
}

// World-space wire sphere in place of the batched DrawSphereWires
static void DrawSphereWires3D(Vector3 center, float radius, int rings, int slices, Color color)
{
    rlBegin(RL_LINES);
    rlColor4ub(color.r, color.g, color.b, color.a);

    for (int i = 1; i < rings; i++)
    {
        const float phi = ((float)i/(float)rings)*LOCAL_PI;
        const float y = cosf(phi)*radius;
        const float r = sinf(phi)*radius;
        for (int j = 0; j < slices; j++)
        {
            const float a0 = ((float)j/(float)slices)*2.0f*LOCAL_PI;
            const float a1 = ((float)(j + 1)/(float)slices)*2.0f*LOCAL_PI;
            rlVertex3f(center.x + cosf(a0)*r, center.y + y, center.z + sinf(a0)*r);
            rlVertex3f(center.x + cosf(a1)*r, center.y + y, center.z + sinf(a1)*r);
        }
    }

    for (int j = 0; j < slices; j += 2)
    {
        const float a = ((float)j/(float)slices)*2.0f*LOCAL_PI;
        for (int i = 0; i < 16; i++)
        {
            const float p0 = ((float)i/16.0f)*LOCAL_PI;
            const float p1 = ((float)(i + 1)/16.0f)*LOCAL_PI;
            rlVertex3f(center.x + cosf(a)*sinf(p0)*radius, center.y + cosf(p0)*radius, center.z + sinf(a)*sinf(p0)*radius);
            rlVertex3f(center.x + cosf(a)*sinf(p1)*radius, center.y + cosf(p1)*radius, center.z + sinf(a)*sinf(p1)*radius);
        }
    }

    rlEnd();
}

// Draw a solid axis-aligned box with the shared unit cube mesh
static void DrawCubeMesh3D(Vector3 center, float w, float h, float d, Material material)
{
    Matrix m = MatrixMultiply(MatrixScale(w, h, d), MatrixTranslate(center.x, center.y, center.z));
    DrawMesh(meshCube, material, m);
}

//----------------------------------------------------------------------------------
// Portal oblique-frustum mode (copied from the upstream sample)
//----------------------------------------------------------------------------------
static void BeginPortalMode3D(Vector3 eye, Vector3 bottomLeft, Vector3 bottomRight, Vector3 topLeft, float nearPlane, float farPlane)
{
    Vector3 right = Vector3Normalize(Vector3Subtract(bottomRight, bottomLeft));
    Vector3 up = Vector3Normalize(Vector3Subtract(topLeft, bottomLeft));
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(right, up));

    Vector3 toBL = Vector3Subtract(bottomLeft, eye);
    Vector3 toBR = Vector3Subtract(bottomRight, eye);
    Vector3 toTL = Vector3Subtract(topLeft, eye);

    float dist = -Vector3DotProduct(toBL, normal);
    if (dist < 0.01f) dist = 0.01f;

    float scale = nearPlane/dist;

    rlDrawRenderBatchActive();

    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    // Upstream calls rlSetMatrixProjection(MatrixFrustum(...)); on the native backend that
    // helper passes RL_PROJECTION (0x1701) to sceGumMatrixMode (GU values 0/2) and leaves
    // GUM's matrix pointer NULL, so sceGumLoadMatrix faults. rlLoadIdentity + rlFrustum
    // builds the same asymmetric frustum through the supported GUM path.
    rlLoadIdentity();
    rlFrustum(
        Vector3DotProduct(right, toBL)*scale, Vector3DotProduct(right, toBR)*scale,
        Vector3DotProduct(up, toBL)*scale, Vector3DotProduct(up, toTL)*scale,
        nearPlane, farPlane);

    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlMultMatrixf(MatrixToFloat(MatrixLookAt(eye, Vector3Subtract(eye, normal), up)));

    rlEnableDepthTest();
}

static void EndPortalMode3D(void)
{
    rlDrawRenderBatchActive();

    rlMatrixMode(RL_PROJECTION);
    rlPopMatrix();

    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();

    rlDisableDepthTest();
}

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    InitWindow(480, 272, "raylib [textures] example - portal window");

    meshCube = GenMeshCube(1.0f, 1.0f, 1.0f);
    meshSphere = BuildSphereMesh(1.2f, 16, 16);

    matPurple = LoadMaterialDefault();   matPurple.maps[MATERIAL_MAP_DIFFUSE].color = PURPLE;
    matLime = LoadMaterialDefault();     matLime.maps[MATERIAL_MAP_DIFFUSE].color = LIME;
    matMaroon = LoadMaterialDefault();   matMaroon.maps[MATERIAL_MAP_DIFFUSE].color = MAROON;
    matDarkGray = LoadMaterialDefault(); matDarkGray.maps[MATERIAL_MAP_DIFFUSE].color = DARKGRAY;

    // Camera to navigate the "real world" (Dimension A)
    Camera3D camera = { 0 };
    camera.position = (Vector3){ 0.0f, 2.5f, 7.0f };
    camera.target = (Vector3){ 0.0f, 1.8f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    // The archway opening, in Dimension A world space
    Vector3 archBottomLeft  = { -1.5f, 0.0f, 0.0f };
    Vector3 archBottomRight = {  1.5f, 0.0f, 0.0f };
    Vector3 archTopLeft     = { -1.5f, 4.0f, 0.0f };

    Vector3 portalA = { 0.0f, 0.0f, 0.0f };
    Vector3 portalB = { 0.0f, 0.0f, -60.0f };

    // Portal target at 0.5x (240x320, pad 256x512), 5650 with depth
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D rtPortalView = LoadRenderTextureEx(TEX_W, TEX_H, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "RT portal_view %ix%i id=%u tex=%u depth=%u (5650)",
             rtPortalView.texture.width, rtPortalView.texture.height, rtPortalView.id,
             rtPortalView.texture.id, rtPortalView.depth.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // CAMERA_FREE is not frozen on PSP (non-zero core mouse delta): fixed camera.
        float time = (float)frame/60.0f;     // upstream GetTime()

        Vector3 offset = Vector3Subtract(portalB, portalA);
        Vector3 eyeInB = Vector3Add(camera.position, offset);
        Vector3 blInB = Vector3Add(archBottomLeft, offset);
        Vector3 brInB = Vector3Add(archBottomRight, offset);
        Vector3 tlInB = Vector3Add(archTopLeft, offset);

        // Render Dimension B into the portal target with the oblique projection
        BeginTextureMode(rtPortalView);
            ClearBackground((Color){ 10, 5, 20, 255 });

            BeginPortalMode3D(eyeInB, blInB, brInB, tlInB, 0.05f, 100.0f);
                DrawGrid(30, 0.8f);

                // Floating pulsing core sphere
                Vector3 corePos = Vector3Add(portalB, (Vector3){ 0.0f, 2.0f + sinf(time * 2.5f) * 0.4f, -4.0f });
                DrawMesh(meshSphere, matPurple, MatrixTranslate(corePos.x, corePos.y, corePos.z));
                DrawSphereWires3D(corePos, 1.25f, 16, 16, MAGENTA);

                // Orbiting cubes
                for (int i = 0; i < 4; i++)
                {
                    float angle = time * 1.5f + i * (PI / 2.0f);
                    Vector3 pos = Vector3Add(portalB, (Vector3){
                        sinf(angle) * 2.5f,
                        2.0f + cosf(time * 3.0f + i) * 0.5f,
                        -4.0f + cosf(angle) * 2.5f });

                    DrawCubeMesh3D(pos, 0.5f, 0.5f, 0.5f, matLime);
                    DrawCubeWires3D(pos, 0.52f, 0.52f, 0.52f, DARKGREEN);
                }
            EndPortalMode3D();
        EndTextureMode();

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode3D(camera);
                DrawGrid(20, 1.0f);

                // Side pillars
                DrawCubeMesh3D((Vector3){ -3.5f, 2.0f, 0.0f }, 0.8f, 4.0f, 0.8f, matDarkGray);
                DrawCubeWires3D((Vector3){ -3.5f, 2.0f, 0.0f }, 0.8f, 4.0f, 0.8f, ORANGE);
                DrawCubeMesh3D((Vector3){ 3.5f, 2.0f, 0.0f }, 0.8f, 4.0f, 0.8f, matDarkGray);
                DrawCubeWires3D((Vector3){ 3.5f, 2.0f, 0.0f }, 0.8f, 4.0f, 0.8f, ORANGE);

                // Golden archway frame and solid base
                DrawCubeWires3D((Vector3){ 0.0f, 2.0f, 0.0f }, 3.2f, 4.2f, 0.2f, GOLD);
                DrawCubeMesh3D((Vector3){ 0.0f, 0.05f, 0.0f }, 3.4f, 0.1f, 0.6f, matMaroon);

                // Solid backing wall
                DrawCubeMesh3D((Vector3){ 0.0f, 2.0f, -0.05f }, 3.1f, 4.1f, 0.05f, matMaroon);

                // The portal opening: raw quad textured with the Dimension B target.
                // GE targets are top-down -> swap v (bottom v=1, top v=0).
                rlSetTexture(rtPortalView.texture.id);
                rlBegin(RL_QUADS);
                    rlColor4ub(255, 255, 255, 255);
                    rlNormal3f(0.0f, 0.0f, 1.0f);
                    rlTexCoord2f(0.0f, 1.0f); rlVertex3f(archBottomLeft.x, archBottomLeft.y, archBottomLeft.z);
                    rlTexCoord2f(1.0f, 1.0f); rlVertex3f(archBottomRight.x, archBottomRight.y, archBottomRight.z);
                    rlTexCoord2f(1.0f, 0.0f); rlVertex3f(archBottomRight.x, 4.0f, archBottomRight.z);
                    rlTexCoord2f(0.0f, 0.0f); rlVertex3f(archTopLeft.x, archTopLeft.y, archTopLeft.z);
                rlEnd();
                rlSetTexture(0);

            EndMode3D();

            // HUD overlay (upstream 800x450 coordinates via the 0.6 virtual camera)
            BeginMode2D(PspSceneCamera());
                DrawRectangle(15, 15, 520, 100, Fade(BLACK, 0.75f));
                DrawRectangleLines(15, 15, 520, 100, GOLD);
                DrawText("PORTAL WINDOW", 28, 25, 20, GOLD);
                DrawText("Look through the golden arch into Dimension B", 28, 52, 20, RAYWHITE);
                DrawText("Controls: Mouse to look | WASD to move", 28, 80, 20, GRAY);
            EndMode2D();

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i time %.2f fps %i", frame + 1, time, GetFPS());
    }

    UnloadRenderTexture(rtPortalView);
    UnloadMesh(meshCube);
    UnloadMesh(meshSphere);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
