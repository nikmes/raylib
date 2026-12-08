/*******************************************************************************************
*
*   sky_viewmodel - P10-S39 recipes: a pitch-driven gradient sky and a depth-cleared
*   first-person viewmodel, both expressible with stock raylib except the depth-only clear.
*
*   Arms (make SKY= VIEWMODEL= PITCH=):
*     SKY=0 VIEWMODEL=0   baseline: flat clear, the viewmodel is clipped by the world
*     SKY=1 VIEWMODEL=0   the sky, still clipped
*     SKY=1 VIEWMODEL=1   the sky, weapon drawn after a scissored depth-only clear
*
*   Scene: a low wall with sky above it, a tall pillar, and two identical bars that poke
*   *through* the wall and pillar. The bottom bar is inside the cleared rectangle; the top
*   bar is not, and must stay hidden — that is what proves the clear is scissored.
*
********************************************************************************************/

#include "raylib.h"
#include "rlgl.h"
#include "psp_counters.h"
#include <pspkernel.h>
#include <pspthreadman.h>
#include <math.h>

PSP_MODULE_INFO("sky_viewmodel", 0, 1, 1);

#ifndef FRAMES
    #define FRAMES 6
#endif
#ifndef SKY
    #define SKY 1
#endif
#ifndef VIEWMODEL
    #define VIEWMODEL 0
#endif
#ifndef PITCH
    #define PITCH -6.0f
#endif

#define DEG2RAD (PI/180.0f)

// The two ends of the gradient. The horizon is warm, the zenith cold, so a captured frame
// tells at a glance which end of the mix is dominating.
static const Color SKY_HORIZON = { 232, 196, 148, 255 };
static const Color SKY_ZENITH  = {  38,  92, 198, 255 };

// The viewmodel clear covers the bottom band only: the bottom bar lives here, the top bar
// does not, and a clear that leaked outside this rectangle would pop the top bar out of the
// pillar behind it.
#define VM_X 0
#define VM_Y 120
#define VM_W 480
#define VM_H 152

// Reference (openstrike sky.rs): t = sin(elevation), soft knee pow(t, 0.65), then a mix
// between horizon and zenith. Two colours a frame, so no attempt at a fast path.
static Color skyColour(float elevation)
{
    float t = sinf(elevation);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float s = powf(t, 0.65f);

    return (Color){
        (unsigned char)(SKY_HORIZON.r + (SKY_ZENITH.r - SKY_HORIZON.r)*s),
        (unsigned char)(SKY_HORIZON.g + (SKY_ZENITH.g - SKY_HORIZON.g)*s),
        (unsigned char)(SKY_HORIZON.b + (SKY_ZENITH.b - SKY_HORIZON.b)*s),
        255
    };
}

int main(void)
{
    InitWindow(480, 272, "sky viewmodel");
    SetTargetFPS(60);

    float pitch = PITCH*DEG2RAD;

    // The sample owns yaw/pitch: raylib's Camera has no pitch field, so the target is
    // derived from them and the same pitch feeds the gradient.
    Vector3 position = { 0.0f, 1.55f, -3.2f };
    Vector3 forward = { 0.0f, sinf(pitch), cosf(pitch) };
    Vector3 target = { position.x + forward.x, position.y + forward.y, position.z + forward.z };

    Camera cam = { 0 };
    cam.position = position;
    cam.target = target;
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    float halfFov = cam.fovy*DEG2RAD*0.5f;
    Color skyTop = skyColour(pitch + halfFov);       // top edge of the field of view
    Color skyBottom = skyColour(pitch - halfFov);    // bottom edge

    TraceLog(LOG_INFO, "SKY pitch=%.1f top=(%d,%d,%d) bottom=(%d,%d,%d) sky=%d viewmodel=%d",
             (double)PITCH, skyTop.r, skyTop.g, skyTop.b,
             skyBottom.r, skyBottom.g, skyBottom.b, SKY, VIEWMODEL);

    PspCountersReset();

    for (int frame = 0; frame < FRAMES; frame++)
    {
        BeginDrawing();

        ClearBackground(SKY_HORIZON);       // colour + depth; depth goes to far by the driver

#if SKY
        // The backdrop is not geometry: drawn first, in 2D, with the depth test off so it
        // neither tests nor writes. BeginMode3D turns the test back on for the world.
        rlDisableDepthTest();
        Camera2D screen = { 0 };        // zoom must be 1: a zero zoom collapses the matrix
        screen.zoom = 1.0f;
        BeginMode2D(screen);
            DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), skyTop, skyBottom);
        EndMode2D();
#endif

        BeginMode3D(cam);
            // The floor is a slab that starts in front of the camera. A single huge quad
            // reaching behind it has vertices outside the GE's 4096-px window and the whole
            // primitive is dropped - the floor then vanishes and the clear colour shows.
            DrawCube((Vector3){ 0.0f, -0.05f, 3.75f }, 8.0f, 0.1f, 10.5f, (Color){ 96, 96, 92, 255 });
            DrawCube((Vector3){ 0.0f, 0.7f, 1.2f }, 10.0f, 1.4f, 0.3f, (Color){ 150, 148, 140, 255 });
            // Tall pillar: the top bar's occluder, and the scissor's witness.
            DrawCube((Vector3){ -0.45f, 1.5f, 1.1f }, 0.9f, 3.0f, 0.5f, (Color){ 130, 128, 122, 255 });
            // A wall edge 1.1 m in front of the eye, covering the left of the frame. The
            // weapon is behind it - the "standing too close to a wall" case the depth clear
            // exists for. (Facing +z, world +x is on screen-left.)
            DrawCube((Vector3){ 0.55f, 1.0f, -2.4f }, 1.2f, 2.0f, 0.6f, (Color){ 118, 116, 110, 255 });

            // The weapon, inside the cleared region.
            DrawCube((Vector3){ 0.55f, 1.05f, -0.9f }, 0.25f, 0.25f, 3.6f, (Color){ 60, 62, 70, 255 });
            // Top bar, outside it: must stay behind the pillar.
            DrawCube((Vector3){ -0.45f, 2.2f, -0.5f }, 0.16f, 0.16f, 3.8f, (Color){ 60, 62, 70, 255 });

#if VIEWMODEL
            PSP_ClearDepthRegion(VM_X, VM_Y, VM_W, VM_H);
            // The weapon again, now over everything inside the rectangle.
            DrawCube((Vector3){ 0.55f, 1.05f, -0.9f }, 0.25f, 0.25f, 3.6f, (Color){ 60, 62, 70, 255 });
#endif
        EndMode3D();

        EndDrawing();
    }

    PspCountersDump("done", FRAMES);
    TraceLog(LOG_INFO, "DONE frames %i sky=%d viewmodel=%d pitch=%.1f", FRAMES, SKY, VIEWMODEL,
             (double)PITCH);

    sceKernelSleepThread();
    return 0;
}
