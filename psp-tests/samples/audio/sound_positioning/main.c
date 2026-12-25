/*******************************************************************************************
*
*   raylib [audio] example - sound positioning (PSP port, P13-S18 follow-up)
*
*   Ported from examples/audio/audio_sound_positioning.c.
*   The 3D sphere is drawn with the world-space local sphere mesh helper (native
*   DrawSphere uses a matrix transform the batch does not apply); the camera is fixed
*   at the upstream listener position (CAMERA_FREE reads wall-clock/mouse input); time
*   is frame/60; `resources/coin.wav` staged under host0:. Audio pan/volume go through
*   the working SetSoundVolume/SetSoundPan path. 480x272; bounded 600 frames.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "model_helpers.h"

PSP_MODULE_INFO("sound_positioning", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static void SetSoundPosition(Camera listener, Sound sound, Vector3 position, float maxDist);

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [audio] example - sound positioning");

    InitAudioDevice();

    Sound sound = LoadSound("host0:/resources/coin.wav");
    TraceLog(LOG_INFO, "MODEL sound_positioning soundValid=%i", IsSoundValid(sound));

    Camera camera = {
        .position = (Vector3){ 0, 5, 5 },
        .target = (Vector3){ 0, 0, 0 },
        .up = (Vector3){ 0, 1, 0 },
        .fovy = 60,
        .projection = CAMERA_PERSPECTIVE
    };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        float th = (float)frame/60.0f;
        Vector3 spherePos = { .x = 5.0f*cosf(th), .y = 0.0f, .z = 5.0f*sinf(th) };

        SetSoundPosition(camera, sound, spherePos, 1.0f);
        if (!IsSoundPlaying(sound)) PlaySound(sound);

        BeginDrawing();
            ClearBackground(RAYWHITE);
            BeginMode3D(camera);
                DrawGrid(10, 2);
                PspDrawSphereAt(spherePos, 0.5f, RED);
            EndMode3D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    UnloadSound(sound);
    CloseAudioDevice();
    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();
    return 0;
}

static void SetSoundPosition(Camera listener, Sound sound, Vector3 position, float maxDist)
{
    Vector3 direction = Vector3Subtract(position, listener.position);
    float distance = Vector3Length(direction);

    float attenuation = 1.0f/(1.0f + (distance/maxDist));
    attenuation = Clamp(attenuation, 0.0f, 1.0f);

    Vector3 normalizedDirection = Vector3Normalize(direction);
    Vector3 forward = Vector3Normalize(Vector3Subtract(listener.target, listener.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, listener.up));

    float dotProduct = Vector3DotProduct(forward, normalizedDirection);
    if (dotProduct < 0.0f) attenuation *= (1.0f + dotProduct*0.5f);

    float pan = Vector3DotProduct(normalizedDirection, right);

    SetSoundVolume(sound, attenuation);
    SetSoundPan(sound, pan);
}
