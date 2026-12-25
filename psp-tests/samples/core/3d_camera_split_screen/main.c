/*******************************************************************************************
*
*   raylib [core] example - 3d camera split screen (PSP port, P13-S9)
*
*   Ported from examples/core/core_3d_camera_split_screen.c.
*   Screen adapted to 480x272 (direct coordinates, 0.6 of the upstream 800x450).
*   The two 400x450 targets are created at 180x204 (aspect 0.882, close to
*   upstream 0.889) in 5650 with depth: two targets cost 2 x (131,072+139,264)
*   = 540,672 B and fit. Each view is drawn with a 3D camera (the aspect comes
*   from the current target) and displayed at 240x272 with a POSITIVE source
*   height (PSP targets are top-down). Fixed 1/60 step; movement has a
*   deterministic frame schedule alongside the pad keys. No DrawFPS.
*   NOTE: the upstream DrawPlane/DrawCube calls are 2D-batch 3D shapes whose
*   per-object transforms are not applied per draw in the native build (the
*   GUM matrix stack is not flushed by rlPushMatrix for batched vertices, so
*   the whole scene shares one matrix). The scene is therefore drawn through
*   GenMeshPlane/GenMeshCube + DrawMesh, the supported per-object mesh path.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("3d_camera_split_screen", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static Mesh meshCube, meshPlane;
static Material matBeige, matLime, matBrown, matRed, matBlue;

static void DrawWorld(const Camera *camera, const Camera *cam1, const Camera *cam2,
                      const char *label, Color labelColor)
{
    const int count = 5;
    const float spacing = 4;

    ClearBackground(SKYBLUE);
    BeginMode3D(*camera);

        // Upstream DrawPlane(0, {50,50}) -> GenMeshPlane(50,50) + DrawMesh
        DrawMesh(meshPlane, matBeige, MatrixIdentity());

        for (float x = -count*spacing; x <= count*spacing; x += spacing)
        {
            for (float z = -count*spacing; z <= count*spacing; z += spacing)
            {
                // LIME cube 1x1x1 at y=1.5 (upstream DrawCube(pos,1,1,1))
                DrawMesh(meshCube, matLime, MatrixTranslate(x, 1.5f, z));
                // BROWN trunk 0.25x1x0.25 at y=0.5
                DrawMesh(meshCube, matBrown, MatrixMultiply(MatrixScale(0.25f, 1.0f, 0.25f), MatrixTranslate(x, 0.5f, z)));
            }
        }

        DrawMesh(meshCube, matRed, MatrixTranslate(cam1->position.x, cam1->position.y, cam1->position.z));
        DrawMesh(meshCube, matBlue, MatrixTranslate(cam2->position.x, cam2->position.y, cam2->position.z));

    EndMode3D();

    DrawRectangle(0, 0, 180, 18, Fade(RAYWHITE, 0.8f));
    DrawText(label, 4, 4, 9, labelColor);
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [core] example - 3d camera split screen");

    meshCube = GenMeshCube(1.0f, 1.0f, 1.0f);
    meshPlane = GenMeshPlane(50.0f, 50.0f, 1, 1);
    matBeige = LoadMaterialDefault(); matBeige.maps[MATERIAL_MAP_DIFFUSE].color = BEIGE;
    matLime = LoadMaterialDefault();  matLime.maps[MATERIAL_MAP_DIFFUSE].color = LIME;
    matBrown = LoadMaterialDefault(); matBrown.maps[MATERIAL_MAP_DIFFUSE].color = BROWN;
    matRed = LoadMaterialDefault();   matRed.maps[MATERIAL_MAP_DIFFUSE].color = RED;
    matBlue = LoadMaterialDefault();  matBlue.maps[MATERIAL_MAP_DIFFUSE].color = BLUE;

    Camera cameraPlayer1 = { 0 };
    cameraPlayer1.fovy = 45.0f;
    cameraPlayer1.up.y = 1.0f;
    cameraPlayer1.target.y = 1.0f;
    cameraPlayer1.position.z = -3.0f;
    cameraPlayer1.position.y = 1.0f;

    Camera cameraPlayer2 = { 0 };
    cameraPlayer2.fovy = 45.0f;
    cameraPlayer2.up.y = 1.0f;
    cameraPlayer2.target.y = 3.0f;
    cameraPlayer2.position.x = -3.0f;
    cameraPlayer2.position.y = 3.0f;

    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    RenderTexture2D rtScreenPlayer1 = LoadRenderTextureEx(180, 204, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    RenderTexture2D rtScreenPlayer2 = LoadRenderTextureEx(180, 204, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "RT split_screen_3d %ix%i / %ix%i id=%u/%u tex=%u/%u depth=%u/%u",
             rtScreenPlayer1.texture.width, rtScreenPlayer1.texture.height,
             rtScreenPlayer2.texture.width, rtScreenPlayer2.texture.height,
             rtScreenPlayer1.id, rtScreenPlayer2.id,
             rtScreenPlayer1.texture.id, rtScreenPlayer2.texture.id,
             rtScreenPlayer1.depth.id, rtScreenPlayer2.depth.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Upstream: 10 world units per second; fixed 1/60 step
        const float offsetThisFrame = 10.0f/60.0f;

        bool p1Forward = IsKeyDown(KEY_W) || (frame >= 60 && frame < 120);
        bool p1Back = IsKeyDown(KEY_S) || (frame >= 300 && frame < 360);
        bool p2Plus = IsKeyDown(KEY_UP) || (frame >= 180 && frame < 240);
        bool p2Minus = IsKeyDown(KEY_DOWN) || (frame >= 420 && frame < 480);

        if (p1Forward)
        {
            cameraPlayer1.position.z += offsetThisFrame;
            cameraPlayer1.target.z += offsetThisFrame;
        }
        else if (p1Back)
        {
            cameraPlayer1.position.z -= offsetThisFrame;
            cameraPlayer1.target.z -= offsetThisFrame;
        }

        if (p2Plus)
        {
            cameraPlayer2.position.x += offsetThisFrame;
            cameraPlayer2.target.x += offsetThisFrame;
        }
        else if (p2Minus)
        {
            cameraPlayer2.position.x -= offsetThisFrame;
            cameraPlayer2.target.x -= offsetThisFrame;
        }

        BeginTextureMode(rtScreenPlayer1);
            DrawWorld(&cameraPlayer1, &cameraPlayer1, &cameraPlayer2, "PLAYER1: W/S to move", MAROON);
        EndTextureMode();

        BeginTextureMode(rtScreenPlayer2);
            DrawWorld(&cameraPlayer2, &cameraPlayer1, &cameraPlayer2, "PLAYER2: UP/DOWN to move", DARKBLUE);
        EndTextureMode();

        BeginDrawing();

            ClearBackground(BLACK);

            DrawTexturePro(rtScreenPlayer1.texture,
                (Rectangle){ 0, 0, (float)rtScreenPlayer1.texture.width, (float)rtScreenPlayer1.texture.height },
                (Rectangle){ 0, 0, screenWidth/2.0f, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            DrawTexturePro(rtScreenPlayer2.texture,
                (Rectangle){ 0, 0, (float)rtScreenPlayer2.texture.width, (float)rtScreenPlayer2.texture.height },
                (Rectangle){ screenWidth/2.0f, 0, screenWidth/2.0f, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawRectangle(screenWidth/2 - 2, 0, 4, screenHeight, LIGHTGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i p1z %.2f p2x %.2f fps %i", frame + 1, cameraPlayer1.position.z, cameraPlayer2.position.x, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
