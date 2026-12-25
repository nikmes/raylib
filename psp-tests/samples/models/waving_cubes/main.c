/*******************************************************************************************
*
*   raylib [models] example - waving cubes (PSP port, P13-S15)
*
*   Ported from examples/models/models_waving_cubes.c.
*   DrawCube (matrix transform not applied by the native batch) -> GenMeshCube + DrawMesh
*   per cube via model_helpers.h; GetTime -> frame/60; grid 8^3 for the PSP frame
*   budget; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "model_helpers.h"

PSP_MODULE_INFO("waving_cubes", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - waving cubes");

    Camera3D camera = { 0 };
    camera.position = (Vector3){ 30.0f, 20.0f, 30.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 70.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    // 8^3 (512 cubes) instead of 15^3 (3375): 3375 per-frame DrawMesh calls run at
    // 5 fps on the PSP; 512 keeps the same geometry, scale and motion at 30 fps.
    const int numBlocks = 8;
    TraceLog(LOG_INFO, "MODEL waving_cubes cubes=%i", numBlocks*numBlocks*numBlocks);
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        double time = (double)frame/60.0;
        float scale = (2.0f + (float)sin(time))*0.7f;

        double cameraTime = time*0.3;
        camera.position.x = (float)cos(cameraTime)*40.0f;
        camera.position.z = (float)sin(cameraTime)*40.0f;

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawGrid(10, 5.0f);
                for (int x = 0; x < numBlocks; x++)
                {
                    for (int y = 0; y < numBlocks; y++)
                    {
                        for (int z = 0; z < numBlocks; z++)
                        {
                            float blockScale = (x + y + z)/30.0f;
                            float scatter = sinf(blockScale*20.0f + (float)(time*4.0f));
                            Vector3 cubePos = {
                                (float)(x - (float)numBlocks/2)*(scale*3.0f) + scatter,
                                (float)(y - (float)numBlocks/2)*(scale*2.0f) + scatter,
                                (float)(z - (float)numBlocks/2)*(scale*3.0f) + scatter
                            };
                            Color cubeColor = ColorFromHSV((float)(((x + y + z)*18)%360), 0.75f, 0.9f);
                            float cubeSize = (2.4f - scale)*blockScale;
                            PspDrawCubeAt(cubePos, cubeSize, cubeSize, cubeSize, cubeColor);
                        }
                    }
                }
            EndMode3D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}
