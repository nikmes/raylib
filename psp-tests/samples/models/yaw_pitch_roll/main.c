/*******************************************************************************************
*
*   raylib [models] example - yaw pitch roll (PSP port)
*
*   Ported from examples/models/models_yaw_pitch_roll.c.
*   Screen adapted to 480x272. Controls: D-pad Up/Down pitch, D-pad Left/Right roll,
*   Square/Circle yaw. The plane diffuse texture is staged offline at 256x256 (the
*   upstream 1024x1024 image does not fit PSP VRAM). plane.obj (10,858 lines) relies on
*   the automatic heap; refreshed for P13-S15 (2026-12-25).
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"        // Required for: MatrixRotateXYZ()
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

PSP_MODULE_INFO("yaw_pitch_roll", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    // Initialization
    //--------------------------------------------------------------------------------------
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [models] example - yaw pitch roll");

    Camera camera = { 0 };
    camera.position = (Vector3){ 0.0f, 50.0f, -120.0f };// Camera position perspective
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };      // Camera looking at point
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };          // Camera up vector (rotation towards target)
    camera.fovy = 30.0f;                                // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;             // Camera type

    Model model = LoadModel("host0:/resources/models/obj/plane.obj");                  // Load model
    Texture2D texture = LoadTexture("host0:/resources/models/obj/plane_diffuse.png");  // Load model texture

    SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);       // Force Repeat to avoid issue on Web version

    model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texture;            // Set map diffuse texture
    TraceLog(LOG_INFO, "MODEL yaw_pitch_roll mesh=%i verts=%i tex=%ix%i", model.meshCount,
             model.meshCount > 0 ? model.meshes[0].vertexCount : -1, texture.width, texture.height);

    float pitch = 0.0f;
    float roll = 0.0f;
    float yaw = 0.0f;

    SetTargetFPS(60);               // Set our game to run at 60 frames-per-second
    //--------------------------------------------------------------------------------------

    // Main game loop (bounded for a clean host-driven run)
    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update
        //----------------------------------------------------------------------------------
        // Plane pitch (x-axis) controls: D-pad Up/Down
        if (IsKeyDown(KEY_DOWN)) pitch += 0.6f;
        else if (IsKeyDown(KEY_UP)) pitch -= 0.6f;
        else
        {
            if (pitch > 0.3f) pitch -= 0.3f;
            else if (pitch < -0.3f) pitch += 0.3f;
        }

        // Plane yaw (y-axis) controls: Square / Circle
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) yaw -= 1.0f;
        else if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) yaw += 1.0f;
        else
        {
            if (yaw > 0.0f) yaw -= 0.5f;
            else if (yaw < 0.0f) yaw += 0.5f;
        }

        // Plane roll (z-axis) controls: D-pad Left/Right
        if (IsKeyDown(KEY_LEFT)) roll -= 1.0f;
        else if (IsKeyDown(KEY_RIGHT)) roll += 1.0f;
        else
        {
            if (roll > 0.0f) roll -= 0.5f;
            else if (roll < 0.0f) roll += 0.5f;
        }

        // Transformation matrix for rotations
        model.transform = MatrixRotateXYZ((Vector3){ DEG2RAD*pitch, DEG2RAD*yaw, DEG2RAD*roll });
        //----------------------------------------------------------------------------------

        // Draw
        //----------------------------------------------------------------------------------
        BeginDrawing();

            ClearBackground(RAYWHITE);

            // Draw 3D model (recommended to draw 3D always before 2D)
            BeginMode3D(camera);

                DrawModel(model, (Vector3){ 0.0f, -8.0f, 0.0f }, 1.0f, WHITE);   // Draw 3d model with texture
                DrawGrid(10, 10.0f);

            EndMode3D();

            // Draw controls info
            DrawRectangle(12, 180, 260, 66, Fade(GREEN, 0.5f));
            DrawRectangleLines(12, 180, 260, 66, Fade(DARKGREEN, 0.5f));
            DrawText("Pitch: D-pad Up / Down", 22, 188, 10, DARKGRAY);
            DrawText("Roll: D-pad Left / Right", 22, 204, 10, DARKGRAY);
            DrawText("Yaw: Square / Circle", 22, 220, 10, DARKGRAY);

            const char *credit = "(c) WWI Plane Model created by GiaHanLam";
            DrawText(credit, screenWidth - MeasureText(credit, 10) - 8, screenHeight - 16, 10, DARKGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
        //----------------------------------------------------------------------------------
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
