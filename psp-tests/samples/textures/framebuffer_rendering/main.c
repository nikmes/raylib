/*******************************************************************************************
*
*   raylib [textures] example - framebuffer rendering (PSP port, P13-S10)
*
*   Ported from examples/textures/textures_framebuffer_rendering.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The two 400x450 targets are created at 180x204 (0.45x) in 5650 with depth:
*   two targets cost 2 x (131,072 + 139,264) = 540,672 B and fit the VRAM budget.
*   Each view is drawn with a 3D camera (upstream DrawCube/DrawCubeWires are the
*   native 2D-batch 3D shapes whose per-object transforms are not applied, so
*   the scene uses GenMeshCube + DrawMesh and world-space line edges instead).
*   Cameras: the observer's CAMERA_FREE is not frozen on PSP (the core mouse
*   delta is non-zero from the nub/first poll and rotates the target away from
*   the scene), so the observer stays at its initial pose (the upstream idle
*   state); the subject's CAMERA_ORBITAL evolves with wall-clock GetFrameTime,
*   so it is a manual fixed 1/60 orbit at CAMERA_ORBITAL_SPEED (0.5 rad/s).
*   Source rectangles use a POSITIVE height (PSP targets are top-down, the
*   upstream negative-height flip would invert them). Text in the targets is
*   scaled 0.45x. Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "psp_input.h"

#define TEX_W 180
#define TEX_H 204

PSP_MODULE_INFO("framebuffer_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static Mesh meshCube;
static Material matGold;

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

// Upstream DrawCameraPrism: unproject the 4 NDC corners at the target distance
static void DrawCameraPrism(Camera3D camera, float aspect, Color color)
{
    float length = Vector3Distance(camera.position, camera.target);
    Vector3 planeNDC[4] = {
        { -1.0f, -1.0f, 1.0f },
        {  1.0f, -1.0f, 1.0f },
        {  1.0f,  1.0f, 1.0f },
        { -1.0f,  1.0f, 1.0f }
    };

    Matrix view = GetCameraMatrix(camera);
    Matrix proj = MatrixPerspective(camera.fovy * DEG2RAD, aspect, 0.05f, length);
    Matrix viewProj = MatrixMultiply(view, proj);
    Matrix inverseViewProj = MatrixInvert(viewProj);

    Vector3 corners[4];
    for (int i = 0; i < 4; i++)
    {
        float x = planeNDC[i].x;
        float y = planeNDC[i].y;
        float z = planeNDC[i].z;

        float vx = inverseViewProj.m0*x + inverseViewProj.m4*y + inverseViewProj.m8*z + inverseViewProj.m12;
        float vy = inverseViewProj.m1*x + inverseViewProj.m5*y + inverseViewProj.m9*z + inverseViewProj.m13;
        float vz = inverseViewProj.m2*x + inverseViewProj.m6*y + inverseViewProj.m10*z + inverseViewProj.m14;
        float vw = inverseViewProj.m3*x + inverseViewProj.m7*y + inverseViewProj.m11*z + inverseViewProj.m15;

        corners[i] = (Vector3){ vx/vw, vy/vw, vz/vw };
    }

    DrawLine3D(corners[0], corners[1], color);
    DrawLine3D(corners[1], corners[2], color);
    DrawLine3D(corners[2], corners[3], color);
    DrawLine3D(corners[3], corners[0], color);

    for (int i = 0; i < 4; i++) DrawLine3D(camera.position, corners[i], color);
}

int main(void)
{
    const int screenWidth = 800;    // upstream virtual frame
    const int screenHeight = 450;
    const int splitWidth = screenWidth/2;

    InitWindow(480, 272, "raylib [textures] example - framebuffer rendering");

    meshCube = GenMeshCube(2.0f, 2.0f, 2.0f);
    matGold = LoadMaterialDefault();
    matGold.maps[MATERIAL_MAP_DIFFUSE].color = GOLD;

    // Camera to look at the 3D world
    Camera3D subjectCamera = { 0 };
    subjectCamera.position = (Vector3){ 5.0f, 5.0f, 5.0f };
    subjectCamera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    subjectCamera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    subjectCamera.fovy = 45.0f;
    subjectCamera.projection = CAMERA_PERSPECTIVE;

    // Camera to observe the subject camera and 3D world
    Camera3D observerCamera = { 0 };
    observerCamera.position = (Vector3){ 10.0f, 10.0f, 10.0f };
    observerCamera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    observerCamera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    observerCamera.fovy = 45.0f;
    observerCamera.projection = CAMERA_PERSPECTIVE;

    // Targets at 0.45x (180x204 pads 256x256), 5650 with depth
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D rtObserver = LoadRenderTextureEx(TEX_W, TEX_H, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    RenderTexture2D rtSubject = LoadRenderTextureEx(TEX_W, TEX_H, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);

    RenderTexture2D *rts[2] = { &rtObserver, &rtSubject };
    for (int i = 0; i < 2; i++)
        TraceLog(LOG_INFO, "RT framebuffer_rendering%s %ix%i id=%u tex=%u depth=%u",
                 (i == 0)? "_observer" : "_subject",
                 rts[i]->texture.width, rts[i]->texture.height, rts[i]->id, rts[i]->texture.id, rts[i]->depth.id);

    const float textureAspectRatio = (float)rtSubject.texture.width/(float)rtSubject.texture.height;

    // Capture-crop geometry: upstream 128 px on a 400 px-wide target -> 0.45x = 58 px
    const int captureSize = 58;
    const int captureX = (TEX_W - captureSize)/2;
    const int captureY = (TEX_H - captureSize)/2;
    Rectangle cropSource = { (float)captureX, (float)captureY, (float)captureSize, (float)captureSize };
    Rectangle cropDest = { splitWidth + 20.0f, 20.0f, 128.0f, 128.0f };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Observer camera stays fixed (no input in the upstream idle state; CAMERA_FREE
        // is not frozen on PSP because the core mouse delta is non-zero).
        // Subject camera: manual fixed 1/60 orbit at CAMERA_ORBITAL_SPEED (0.5 rad/s).
        Vector3 subjectOffset = Vector3Subtract(subjectCamera.position, subjectCamera.target);
        subjectOffset = Vector3Transform(subjectOffset, MatrixRotate((Vector3){ 0.0f, 1.0f, 0.0f }, 0.5f/60.0f));
        subjectCamera.position = Vector3Add(subjectCamera.target, subjectOffset);

        if (IsKeyPressed(KEY_R)) observerCamera.target = (Vector3){ 0.0f, 0.0f, 0.0f };

        // Build LHS observer view texture
        BeginTextureMode(rtObserver);
            ClearBackground(RAYWHITE);

            BeginMode3D(observerCamera);
                DrawGrid(10, 1.0f);
                DrawMesh(meshCube, matGold, MatrixIdentity());
                DrawCubeWires3D((Vector3){ 0.0f, 0.0f, 0.0f }, 2.0f, 2.0f, 2.0f, PINK);
                DrawCameraPrism(subjectCamera, textureAspectRatio, GREEN);
            EndMode3D();

            DrawText("Observer View", 4, TEX_H - 13, 9, BLACK);
            DrawText("WASD + Mouse to Move", 4, 4, 9, DARKGRAY);
            DrawText("Scroll to Zoom", 4, 13, 9, DARKGRAY);
            DrawText("R to Reset Observer Target", 4, 22, 9, DARKGRAY);
        EndTextureMode();

        // Build RHS subject view texture
        BeginTextureMode(rtSubject);
            ClearBackground(RAYWHITE);

            BeginMode3D(subjectCamera);
                DrawMesh(meshCube, matGold, MatrixIdentity());
                DrawCubeWires3D((Vector3){ 0.0f, 0.0f, 0.0f }, 2.0f, 2.0f, 2.0f, PINK);
                DrawGrid(10, 1.0f);
            EndMode3D();

            DrawRectangleLines(captureX, captureY, captureSize, captureSize, GREEN);
            DrawText("Subject View", 4, TEX_H - 13, 9, BLACK);
        EndTextureMode();

        // Draw
        BeginDrawing();
            ClearBackground(BLACK);

            BeginMode2D(PspSceneCamera());
                // Draw observer texture LHS and subject texture RHS (positive source height)
                DrawTexturePro(rtObserver.texture,
                    (Rectangle){ 0, 0, (float)rtObserver.texture.width, (float)rtObserver.texture.height },
                    (Rectangle){ 0, 0, (float)splitWidth, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawTexturePro(rtSubject.texture,
                    (Rectangle){ 0, 0, (float)rtSubject.texture.width, (float)rtSubject.texture.height },
                    (Rectangle){ (float)splitWidth, 0, (float)splitWidth, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

                // Small crop overlay on top
                DrawTexturePro(rtSubject.texture, cropSource, cropDest, (Vector2){ 0, 0 }, 0.0f, WHITE);
                DrawRectangleLinesEx(cropDest, 2, BLACK);

                // Split screen divider line
                DrawLine(splitWidth, 0, splitWidth, screenHeight, BLACK);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0)
            TraceLog(LOG_INFO, "FRAME %i observer %.2f,%.2f,%.2f subject %.2f,%.2f,%.2f fps %i", frame + 1,
                     observerCamera.position.x, observerCamera.position.y, observerCamera.position.z,
                     subjectCamera.position.x, subjectCamera.position.y, subjectCamera.position.z, GetFPS());
    }

    UnloadRenderTexture(rtObserver);
    UnloadRenderTexture(rtSubject);
    UnloadMesh(meshCube);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
