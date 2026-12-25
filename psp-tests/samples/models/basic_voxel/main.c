/*******************************************************************************************
*
*   raylib [models] example - basic voxel (PSP port, P13-S15)
*
*   Ported from examples/models/models_basic_voxel.c.
*   Rewrite: DrawCubeWires -> world-space wire helper; CAMERA_FIRST_PERSON driven by the
*   pad schedule (nub rest = zero mouse delta); left click removes a voxel at frame 60.
*   480x272; bounded 600 frames.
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

PSP_MODULE_INFO("basic_voxel", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define WORLD_SIZE 8

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - basic voxel");

    Camera3D camera = { 0 };
    camera.position = (Vector3){ -2.0f, 0.0f, -2.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Mesh meshCube = GenMeshCube(1.0f, 1.0f, 1.0f);
    Model modelCube = LoadModelFromMesh(meshCube);
    modelCube.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = BEIGE;
    TraceLog(LOG_INFO, "MODEL basic_voxel grid=%i", WORLD_SIZE);

    bool voxels[WORLD_SIZE][WORLD_SIZE][WORLD_SIZE] = { false };
    for (int x = 0; x < WORLD_SIZE; x++)
        for (int y = 0; y < WORLD_SIZE; y++)
            for (int z = 0; z < WORLD_SIZE; z++) voxels[x][y][z] = true;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        UpdateCamera(&camera, CAMERA_FIRST_PERSON);

        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        {
            Vector2 screenCenter = { GetScreenWidth()/2.0f, GetScreenHeight()/2.0f };
            Ray ray = GetScreenToWorldRay(screenCenter, camera);
            float closestDistance = 99999.0f;
            Vector3 closestVoxelPosition = { -1, -1, -1 };
            bool voxelFound = false;
            for (int x = 0; x < WORLD_SIZE; x++)
            {
                for (int y = 0; y < WORLD_SIZE; y++)
                {
                    for (int z = 0; z < WORLD_SIZE; z++)
                    {
                        if (!voxels[x][y][z]) continue;
                        Vector3 position = { (float)x, (float)y, (float)z };
                        BoundingBox box = {
                            (Vector3){ position.x - 0.5f, position.y - 0.5f, position.z - 0.5f },
                            (Vector3){ position.x + 0.5f, position.y + 0.5f, position.z + 0.5f }
                        };
                        RayCollision collision = GetRayCollisionBox(ray, box);
                        if (collision.hit && (collision.distance < closestDistance))
                        {
                            closestDistance = collision.distance;
                            closestVoxelPosition = position;
                            voxelFound = true;
                        }
                    }
                }
            }
            if (voxelFound)
                voxels[(int)closestVoxelPosition.x][(int)closestVoxelPosition.y][(int)closestVoxelPosition.z] = false;
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawGrid(10, 1.0f);
                for (int x = 0; x < WORLD_SIZE; x++)
                {
                    for (int y = 0; y < WORLD_SIZE; y++)
                    {
                        for (int z = 0; z < WORLD_SIZE; z++)
                        {
                            if (!voxels[x][y][z]) continue;
                            Vector3 position = { (float)x, (float)y, (float)z };
                            DrawModel(modelCube, position, 1.0f, BEIGE);
                            PspDrawCubeWireAt(position, 1.0f, 1.0f, 1.0f, BLACK);
                        }
                    }
                }
            EndMode3D();

            DrawCircle(GetScreenWidth()/2, GetScreenHeight()/2, 4, RED);
            DrawText("Left-click a voxel to remove it!", 10, 10, 15, DARKGRAY);
            DrawText("WASD to move, mouse to look around", 10, 30, 10, GRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
