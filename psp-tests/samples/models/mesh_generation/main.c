/*******************************************************************************************
*
*   raylib [models] example - mesh generation (PSP port, P13-S15)
*
*   Ported from examples/models/models_mesh_generation.c.
*   Rewrite: GenMeshPlane/Sphere/HemiSphere/Cylinder/Torus/Knot go through par_shapes
*   (uninitialised welded normals -> FPU IUV on PSP); replaced by the local analytic
*   generators in model_helpers.h. GenMeshCube/Poly and the sample-local GenMeshCustom
*   are kept. CAMERA_ORBITAL -> fixed 1/60 orbit; mouse/arrow schedule; 480x272.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("mesh_generation", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define NUM_MODELS  9

static Mesh GenMeshCustom(void);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - mesh generation");

    Image checked = GenImageChecked(2, 2, 1, 1, RED, GREEN);
    Texture2D texture = LoadTextureFromImage(checked);
    UnloadImage(checked);

    Model models[NUM_MODELS] = { 0 };
    models[0] = LoadModelFromMesh(PspLocalMeshPlane(2, 2, 4, 3));
    models[1] = LoadModelFromMesh(GenMeshCube(2.0f, 1.0f, 2.0f));
    models[2] = LoadModelFromMesh(PspLocalMeshSphere(2, 32, 32));
    models[3] = LoadModelFromMesh(PspLocalMeshHemiSphere(2, 16, 16));
    models[4] = LoadModelFromMesh(PspLocalMeshCylinder(1, 2, 16));
    models[5] = LoadModelFromMesh(PspLocalMeshTorus(0.25f, 4.0f, 16, 32));
    models[6] = LoadModelFromMesh(PspLocalMeshKnot(1.0f, 2.0f, 16, 128));
    models[7] = LoadModelFromMesh(GenMeshPoly(5, 2.0f));
    models[8] = LoadModelFromMesh(GenMeshCustom());

    for (int i = 0; i < NUM_MODELS; i++) models[i].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    TraceLog(LOG_INFO, "MODEL mesh_generation models=%i", NUM_MODELS);

    Camera camera = { { 5.0f, 5.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 45.0f, 0 };
    Vector3 camInit = camera.position;
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    int currentModel = 0;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) currentModel = (currentModel + 1)%NUM_MODELS;
        if (IsKeyPressed(KEY_RIGHT)) { currentModel++; if (currentModel >= NUM_MODELS) currentModel = 0; }
        else if (IsKeyPressed(KEY_LEFT)) { currentModel--; if (currentModel < 0) currentModel = NUM_MODELS - 1; }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(models[currentModel], position, 1.0f, WHITE);
                DrawGrid(10, 1.0);
            EndMode3D();

            DrawRectangle(10, 238, 300, 24, Fade(SKYBLUE, 0.5f));
            DrawRectangleLines(10, 238, 300, 24, Fade(DARKBLUE, 0.5f));
            DrawText("MOUSE LEFT BUTTON to CYCLE PROCEDURAL MODELS", 18, 244, 10, BLUE);

            switch (currentModel)
            {
                case 0: DrawText("PLANE", 340, 10, 15, DARKBLUE); break;
                case 1: DrawText("CUBE", 340, 10, 15, DARKBLUE); break;
                case 2: DrawText("SPHERE", 340, 10, 15, DARKBLUE); break;
                case 3: DrawText("HEMISPHERE", 320, 10, 15, DARKBLUE); break;
                case 4: DrawText("CYLINDER", 340, 10, 15, DARKBLUE); break;
                case 5: DrawText("TORUS", 340, 10, 15, DARKBLUE); break;
                case 6: DrawText("KNOT", 340, 10, 15, DARKBLUE); break;
                case 7: DrawText("POLY", 340, 10, 15, DARKBLUE); break;
                case 8: DrawText("Custom (triangle)", 320, 10, 15, DARKBLUE); break;
                default: break;
            }
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i model %i", frame + 1, GetFPS(), currentModel);
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}

static Mesh GenMeshCustom(void)
{
    Mesh mesh = { 0 };
    mesh.triangleCount = 1;
    mesh.vertexCount = mesh.triangleCount*3;
    mesh.vertices = (float *)MemAlloc(mesh.vertexCount*3*sizeof(float));
    mesh.texcoords = (float *)MemAlloc(mesh.vertexCount*2*sizeof(float));
    mesh.normals = (float *)MemAlloc(mesh.vertexCount*3*sizeof(float));

    mesh.vertices[0] = 0; mesh.vertices[1] = 0; mesh.vertices[2] = 0;
    mesh.normals[0] = 0; mesh.normals[1] = 1; mesh.normals[2] = 0;
    mesh.texcoords[0] = 0; mesh.texcoords[1] = 0;

    mesh.vertices[3] = 1; mesh.vertices[4] = 0; mesh.vertices[5] = 2;
    mesh.normals[3] = 0; mesh.normals[4] = 1; mesh.normals[5] = 0;
    mesh.texcoords[2] = 0.5f; mesh.texcoords[3] = 1.0f;

    mesh.vertices[6] = 2; mesh.vertices[7] = 0; mesh.vertices[8] = 0;
    mesh.normals[6] = 0; mesh.normals[7] = 1; mesh.normals[8] = 0;
    mesh.texcoords[4] = 1; mesh.texcoords[5] = 0;

    UploadMesh(&mesh, false);
    return mesh;
}
