/*******************************************************************************************
*
*   raylib [models] example - loading (PSP port, P13-S15)
*
*   Ported from examples/models/models_loading.c.
*   castle.obj (12,919 lines) is parsed by tinyobj with the automatic heap (no
*   PSP_HEAP_SIZE_KB override: declaring a small heap makes the OBJ parse OOM).
*   castle_diffuse.png staged 1024x1024 -> 256x256 (gen_assets.py). The drag&drop
*   branch is inert on PSP (IsFileDropped is always false) and kept as-is.
*   DrawBoundingBox -> world-space wire helper (model_helpers.h). CAMERA_ORBITAL ->
*   fixed 1/60 orbit; mouse click schedule; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("loading", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - loading");

    Camera camera = { 0 };
    camera.position = (Vector3){ 50.0f, 50.0f, 50.0f };
    camera.target = (Vector3){ 0.0f, 12.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    Vector3 camInit = camera.position;

    Model model = LoadModel("host0:/resources/models/obj/castle.obj");
    Texture2D texture = LoadTexture("host0:/resources/models/obj/castle_diffuse.png");
    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;
    Vector3 position = { 0.0f, 0.0f, 0.0f };
    BoundingBox bounds = GetMeshBoundingBox(model.meshes[0]);
    TraceLog(LOG_INFO, "MODEL loading mesh=%i verts=%i tex=%ix%i",
             model.meshCount, model.meshCount > 0 ? model.meshes[0].vertexCount : -1, texture.width, texture.height);
    if (model.meshCount == 0) { TraceLog(LOG_ERROR, "MODEL loading failed"); sceKernelSleepThread(); return 0; }

    bool selected = false;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);
        PspOrbitCamera(&camera, camInit, (float)frame/60.0f);

        if (IsFileDropped())
        {
            // Desktop-only branch: IsFileDropped() is always false on PSP.
            FilePathList droppedFiles = LoadDroppedFiles();
            UnloadDroppedFiles(droppedFiles);
        }

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            if (GetRayCollisionBox(GetScreenToWorldRay(GetMousePosition(), camera), bounds).hit) selected = !selected;
            else selected = false;
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawModel(model, position, 1.0f, WHITE);
                DrawGrid(20, 10.0f);
                if (selected)
                {
                    Vector3 size = { bounds.max.x - bounds.min.x, bounds.max.y - bounds.min.y, bounds.max.z - bounds.min.z };
                    Vector3 center = { bounds.min.x + size.x/2.0f, bounds.min.y + size.y/2.0f, bounds.min.z + size.z/2.0f };
                    PspDrawCubeWireAt(center, size.x, size.y, size.z, GREEN);
                }
            EndMode3D();
            DrawText("Drag & drop model to load mesh/texture.", 10, screenHeight - 18, 10, DARKGRAY);
            if (selected) DrawText("MODEL SELECTED", screenWidth - 110, 10, 10, GREEN);
            DrawText("(c) Castle 3D model by Alberto Cano", screenWidth - 200, screenHeight - 18, 10, GRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
