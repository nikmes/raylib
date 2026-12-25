/*******************************************************************************************
*
*   raylib [models] example - mesh uv painting (PSP port, P13-S15)
*
*   Ported from examples/models/models_mesh_uv_painting.c.
*   Rewrite: GenMeshSphere/Cylinder/Torus -> local analytic meshes (model_helpers.h);
*   512x512 canvas uploaded at 5650 (524,288 B; 8888 would be 1,048,576 > 916,992) with
*   UpdateTexture (native texsubimage converts RGBA8 -> 5650); UI panel relaid out for
*   480x272; fixed camera; scheduled left-click paints; 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

#include <math.h>
#include <stddef.h>

PSP_MODULE_INFO("mesh_uv_painting", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define CANVAS_SIZE     512
#define PALETTE_COUNT   8

typedef enum { TOOL_PAINT = 0, TOOL_PICKER } ToolMode;
typedef enum { SHAPE_SPHERE = 0, SHAPE_CUBE, SHAPE_CYLINDER, SHAPE_TORUS } ShapeType;

static void ChangeShape(Model *model, BoundingBox *bbox, ShapeType *currentShape, ShapeType newShape, Texture2D canvasTexture);
static bool GetMeshHitUV(Ray ray, Model model, BoundingBox bbox, Vector2 *outUV);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - mesh uv painting");

    Camera3D camera = { 0 };
    camera.position = (Vector3){ 0.0f, 3.5f, 6.5f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Image imCanvas = GenImageColor(CANVAS_SIZE, CANVAS_SIZE, RAYWHITE);
    int prevFmt = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Texture2D texCanvas = LoadTextureFromImage(imCanvas);
    PSP_SetTextureFormat(prevFmt);
    SetTextureFilter(texCanvas, TEXTURE_FILTER_BILINEAR);

    Model model = { 0 };
    BoundingBox modelBBox = { 0 };
    ShapeType currentShape = SHAPE_SPHERE;
    ChangeShape(&model, &modelBBox, &currentShape, SHAPE_SPHERE, texCanvas);
    TraceLog(LOG_INFO, "MODEL mesh_uv_painting canvas=512 (5650) mesh=%i verts=%i", model.meshCount, model.meshes[0].vertexCount);

    ToolMode currentTool = TOOL_PAINT;
    Color activeColor = RED;
    int brushRadius = 12;
    Vector2 lastHitUV = { 0 };
    bool hasLastHit = false;

    Color palette[PALETTE_COUNT] = { RED, ORANGE, GOLD, LIME, SKYBLUE, PURPLE, DARKGRAY, WHITE };
    Rectangle uiPanelRec = { 5.0f, 5.0f, 165.0f, 262.0f };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        Vector2 mousePos = GetMousePosition();
        bool isMouseOverUI = CheckCollisionPointRec(mousePos, uiPanelRec);

        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) UpdateCamera(&camera, CAMERA_THIRD_PERSON);

        if (!isMouseOverUI && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        {
            Ray ray = GetScreenToWorldRay(mousePos, camera);
            Vector2 hitUV = { 0 };
            if (GetMeshHitUV(ray, model, modelBBox, &hitUV))
            {
                int px = (int)(hitUV.x * CANVAS_SIZE);
                int py = (int)(hitUV.y * CANVAS_SIZE);
                if (currentTool == TOOL_PAINT)
                {
                    if (hasLastHit && (fabsf(hitUV.x - lastHitUV.x) < 0.25f) && (fabsf(hitUV.y - lastHitUV.y) < 0.25f))
                    {
                        int lastPx = (int)(lastHitUV.x * CANVAS_SIZE);
                        int lastPy = (int)(lastHitUV.y * CANVAS_SIZE);
                        float dist = Vector2Distance((Vector2){ (float)lastPx, (float)lastPy }, (Vector2){ (float)px, (float)py });
                        int steps = (int)(dist / 2.0f) + 1;
                        for (int i = 0; i <= steps; i++)
                        {
                            float t = (float)i / (float)steps;
                            ImageDrawCircle(&imCanvas, (int)Lerp((float)lastPx, (float)px, t),
                                (int)Lerp((float)lastPy, (float)py, t), brushRadius, activeColor);
                        }
                    }
                    else ImageDrawCircle(&imCanvas, px, py, brushRadius, activeColor);

                    UpdateTexture(texCanvas, imCanvas.data);
                    lastHitUV = hitUV;
                    hasLastHit = true;
                }
                else
                {
                    activeColor = GetImageColor(imCanvas, px, py);
                    currentTool = TOOL_PAINT;
                    hasLastHit = false;
                }
            }
            else hasLastHit = false;
        }
        else hasLastHit = false;

        BeginDrawing();
            ClearBackground((Color){ 30, 32, 40, 255 });

            BeginMode3D(camera);
                DrawModel(model, Vector3Zero(), 1.0f, WHITE);
                DrawGrid(10, 1.0f);
            EndMode3D();

            DrawRectangleRec(uiPanelRec, Fade(BLACK, 0.8f));
            DrawRectangleLinesEx(uiPanelRec, 2.0f, DARKGRAY);
            DrawText("MESH UV PAINTER", 12, 8, 12, GOLD);

            bool paintActive = (currentTool == TOOL_PAINT);
            bool pickerActive = (currentTool == TOOL_PICKER);
            if (GuiToggle((Rectangle){ 12, 26, 72, 18 }, "PAINT", &paintActive)) currentTool = TOOL_PAINT;
            if (GuiToggle((Rectangle){ 88, 26, 72, 18 }, "PICKER", &pickerActive)) currentTool = TOOL_PICKER;

            DrawText("Mesh Shape:", 12, 52, 10, LIGHTGRAY);
            bool sphereActive = (currentShape == SHAPE_SPHERE);
            bool cubeActive = (currentShape == SHAPE_CUBE);
            bool cylinderActive = (currentShape == SHAPE_CYLINDER);
            bool torusActive = (currentShape == SHAPE_TORUS);
            if (GuiToggle((Rectangle){ 12, 66, 72, 16 }, "SPHERE", &sphereActive))
                ChangeShape(&model, &modelBBox, &currentShape, SHAPE_SPHERE, texCanvas);
            if (GuiToggle((Rectangle){ 88, 66, 72, 16 }, "CUBE", &cubeActive))
                ChangeShape(&model, &modelBBox, &currentShape, SHAPE_CUBE, texCanvas);
            if (GuiToggle((Rectangle){ 12, 86, 72, 16 }, "CYLINDER", &cylinderActive))
                ChangeShape(&model, &modelBBox, &currentShape, SHAPE_CYLINDER, texCanvas);
            if (GuiToggle((Rectangle){ 88, 86, 72, 16 }, "TORUS", &torusActive))
                ChangeShape(&model, &modelBBox, &currentShape, SHAPE_TORUS, texCanvas);

            DrawText("Active Color:", 12, 110, 10, LIGHTGRAY);
            DrawRectangle(94, 108, 56, 14, activeColor);
            DrawRectangleLines(94, 108, 56, 14, WHITE);

            DrawText("Palette:", 12, 130, 10, LIGHTGRAY);
            for (int i = 0; i < PALETTE_COUNT; i++)
            {
                Rectangle swatchRec = { 12.0f + (i%4)*38, 144.0f + (i/4)*24, 32.0f, 20.0f };
                DrawRectangleRec(swatchRec, palette[i]);
                DrawRectangleLinesEx(swatchRec, 1.0f, WHITE);
                if (CheckCollisionPointRec(mousePos, swatchRec) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) activeColor = palette[i];
            }

            DrawText(TextFormat("Brush Size: %dpx", brushRadius), 12, 198, 10, LIGHTGRAY);
            if (GuiButton((Rectangle){ 12, 212, 72, 18 }, "SIZE -") && (brushRadius > 2)) brushRadius -= 2;
            if (GuiButton((Rectangle){ 88, 212, 72, 18 }, "SIZE +") && (brushRadius < 64)) brushRadius += 2;
            if (GuiButton((Rectangle){ 12, 236, 72, 18 }, "CLEAR"))
            {
                ImageClearBackground(&imCanvas, RAYWHITE);
                UpdateTexture(texCanvas, imCanvas.data);
            }
            if (GuiButton((Rectangle){ 88, 236, 72, 18 }, "FILL"))
            {
                ImageClearBackground(&imCanvas, activeColor);
                UpdateTexture(texCanvas, imCanvas.data);
            }

            DrawText("Left click: paint  |  Right drag: orbit", 185, screenHeight - 14, 10, RAYWHITE);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}

static void ChangeShape(Model *model, BoundingBox *bbox, ShapeType *currentShape, ShapeType newShape, Texture2D canvasTexture)
{
    UnloadModel(*model);

    Mesh mesh = { 0 };
    switch (newShape)
    {
        case SHAPE_SPHERE:   mesh = PspLocalMeshSphere(1.5f, 32, 32); break;
        case SHAPE_CUBE:     mesh = GenMeshCube(2.2f, 2.2f, 2.2f); break;
        case SHAPE_CYLINDER: mesh = PspLocalMeshCylinder(1.2f, 2.5f, 24); break;
        case SHAPE_TORUS:    mesh = PspLocalMeshTorus(0.6f, 1.6f, 24, 36); break;
        default:             mesh = PspLocalMeshSphere(1.5f, 32, 32); break;
    }

    *model = LoadModelFromMesh(mesh);
    if (newShape == SHAPE_CYLINDER) model->transform = MatrixTranslate(0.0f, -1.25f, 0.0f);
    model->materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = canvasTexture;

    BoundingBox box = GetMeshBoundingBox(model->meshes[0]);
    box.min = Vector3Transform(box.min, model->transform);
    box.max = Vector3Transform(box.max, model->transform);
    *bbox = box;
    *currentShape = newShape;
}

static bool GetMeshHitUV(Ray ray, Model model, BoundingBox bbox, Vector2 *outUV)
{
    if (!GetRayCollisionBox(ray, bbox).hit) return false;

    Mesh mesh = model.meshes[0];
    float closestDistance = 1e9f;
    bool found = false;
    Vector2 hitUV = { 0 };

    for (int tri = 0; tri < mesh.triangleCount; tri++)
    {
        int i0, i1, i2;
        if (mesh.indices != NULL)
        {
            i0 = mesh.indices[3*tri + 0];
            i1 = mesh.indices[3*tri + 1];
            i2 = mesh.indices[3*tri + 2];
        }
        else { i0 = 3*tri; i1 = 3*tri + 1; i2 = 3*tri + 2; }

        Vector3 a = Vector3Transform((Vector3){ mesh.vertices[3*i0], mesh.vertices[3*i0 + 1], mesh.vertices[3*i0 + 2] }, model.transform);
        Vector3 b = Vector3Transform((Vector3){ mesh.vertices[3*i1], mesh.vertices[3*i1 + 1], mesh.vertices[3*i1 + 2] }, model.transform);
        Vector3 c = Vector3Transform((Vector3){ mesh.vertices[3*i2], mesh.vertices[3*i2 + 1], mesh.vertices[3*i2 + 2] }, model.transform);

        RayCollision hit = GetRayCollisionTriangle(ray, a, b, c);
        if (hit.hit && (hit.distance < closestDistance))
        {
            closestDistance = hit.distance;
            found = true;
            Vector2 uvA = { mesh.texcoords[2*i0], mesh.texcoords[2*i0 + 1] };
            Vector2 uvB = { mesh.texcoords[2*i1], mesh.texcoords[2*i1 + 1] };
            Vector2 uvC = { mesh.texcoords[2*i2], mesh.texcoords[2*i2 + 1] };
            Vector3 w = Vector3Barycenter(hit.point, a, b, c);
            hitUV.x = w.x*uvA.x + w.y*uvB.x + w.z*uvC.x;
            hitUV.y = w.x*uvA.y + w.y*uvB.y + w.z*uvC.y;
            hitUV.x -= floorf(hitUV.x);
            hitUV.y -= floorf(hitUV.y);
        }
    }
    if (found && (outUV != NULL)) *outUV = hitUV;
    return found;
}
