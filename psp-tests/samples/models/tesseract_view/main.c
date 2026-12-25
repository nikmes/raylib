/*******************************************************************************************
*
*   raylib [models] example - tesseract view (PSP port, P13-S15)
*
*   Ported from examples/models/models_tesseract_view.c.
*   DrawSphere -> world-space local analytic sphere mesh (model_helpers.h); GetTime ->
*   frame/60; static camera; 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

PSP_MODULE_INFO("tesseract_view", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - tesseract view");

    Camera camera = { 0 };
    camera.position = (Vector3){ 4.0f, 4.0f, 4.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 0.0f, 1.0f };
    camera.fovy = 50.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    Vector4 tesseract[16] = {
        {  1,  1,  1, 1 }, {  1,  1,  1, -1 },
        {  1,  1, -1, 1 }, {  1,  1, -1, -1 },
        {  1, -1,  1, 1 }, {  1, -1,  1, -1 },
        {  1, -1, -1, 1 }, {  1, -1, -1, -1 },
        { -1,  1,  1, 1 }, { -1,  1,  1, -1 },
        { -1,  1, -1, 1 }, { -1,  1, -1, -1 },
        { -1, -1,  1, 1 }, { -1, -1,  1, -1 },
        { -1, -1, -1, 1 }, { -1, -1, -1, -1 },
    };

    float rotation = 0.0f;
    Vector3 transformed[16] = { 0 };
    float wValues[16] = { 0 };

    TraceLog(LOG_INFO, "MODEL tesseract_view spheres=16 lines=32");
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        rotation = DEG2RAD*45.0f*((float)frame/60.0f);

        for (int i = 0; i < 16; i++)
        {
            Vector4 p = tesseract[i];
            Vector2 rotXW = Vector2Rotate((Vector2){ p.x, p.w }, rotation);
            p.x = rotXW.x;
            p.w = rotXW.y;
            float c = 3.0f/(3.0f - p.w);
            p.x = c*p.x;
            p.y = c*p.y;
            p.z = c*p.z;
            transformed[i] = (Vector3){ p.x, p.y, p.z };
            wValues[i] = p.w;
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                for (int i = 0; i < 16; i++)
                {
                    PspDrawSphereAt(transformed[i], fabsf(wValues[i]*0.1f), RED);
                    for (int j = 0; j < 16; j++)
                    {
                        Vector4 v1 = tesseract[i];
                        Vector4 v2 = tesseract[j];
                        int diff = (int)(v1.x == v2.x) + (int)(v1.y == v2.y) + (int)(v1.z == v2.z) + (int)(v1.w == v2.w);
                        if (diff == 3 && i < j) DrawLine3D(transformed[i], transformed[j], MAROON);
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
