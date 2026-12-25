/*******************************************************************************************
*
*   raylib [shapes] example - double pendulum (PSP port, P13-S9)
*
*   Ported from examples/shapes/shapes_double_pendulum.c.
*   Screen adapted to 480x272 (direct coordinates, 0.6 of the upstream 800x450).
*   The 800x450 trail target cannot fit (pad 1024x512); it is created at 240x136
*   (pads 256x256: 8888 colour 262,144 B + depth 139,264 B = 401,408 B) and
*   displayed 2x. The trail fade draws a 1%-alpha black rectangle into the
*   target, which relies on normal alpha blending (targets are opaque RGB);
*   verify the decay in the capture. Physics uses a fixed 1/60 step instead of
*   GetFrameTime(); source rectangle positive height. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

#define SIMULATION_STEPS 30
#define G 9.81f

PSP_MODULE_INFO("double_pendulum", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static Vector2 CalculatePendulumEndPoint(float l, float theta)
{
    return (Vector2){ 10*l*sinf(theta), 10*l*cosf(theta) };
}

static Vector2 CalculateDoublePendulumEndPoint(float l1, float theta1, float l2, float theta2)
{
    Vector2 endpoint1 = CalculatePendulumEndPoint(l1, theta1);
    Vector2 endpoint2 = CalculatePendulumEndPoint(l2, theta2);
    return (Vector2){ endpoint1.x + endpoint2.x, endpoint1.y + endpoint2.y };
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shapes] example - double pendulum");

    // Simulation parameters (upstream units: lengths in 10*l pixels on 800x450)
    float l1 = 15.0f, m1 = 0.2f, theta1 = DEG2RAD*170, w1 = 0;
    float l2 = 15.0f, m2 = 0.1f, theta2 = DEG2RAD*0, w2 = 0;
    float lengthScaler = 0.1f;
    float totalM = m1 + m2;

    const float screenScale = 0.6f;                 // 480x272 / 800x450
    const float canvasScale = 0.3f;                 // 240x136 target = 0.3 x upstream
    const float canvasCx = 400.0f*canvasScale;      // 120
    const float canvasCy = 125.0f*canvasScale;      // 37.5 (upstream height/2 - 100)

    Vector2 previousPosition = CalculateDoublePendulumEndPoint(l1, theta1, l2, theta2);
    Vector2 previousCanvas = { previousPosition.x*canvasScale + canvasCx, previousPosition.y*canvasScale + canvasCy };

    float L1 = l1*lengthScaler;
    float L2 = l2*lengthScaler;

    float lineThick = 20.0f * screenScale;          // 12
    float trailThick = 1.0f;
    float lifeAlpha = 0.01f;                        // fade-black per frame

    RenderTexture2D target = LoadRenderTexture(240, 136);
    TraceLog(LOG_INFO, "RT double_pendulum %ix%i id=%u tex=%u depth=%u",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Update physics: fixed 1/60 step (upstream uses GetFrameTime())
        const float dt = 1.0f/60.0f;
        const float step = dt/SIMULATION_STEPS, step2 = step*step;

        for (int i = 0; i < SIMULATION_STEPS; i++)
        {
            float delta = theta1 - theta2;
            float sinD = sinf(delta), cosD = cosf(delta), cos2D = cosf(2*delta);
            float ww1 = w1*w1, ww2 = w2*w2;

            float a1 = (-G*(2*m1 + m2)*sinf(theta1)
                         - m2*G*sinf(theta1 - 2*theta2)
                         - 2*sinD*m2*(ww2*L2 + ww1*L1*cosD))
                        /(L1*(2*m1 + m2 - m2*cos2D));

            float a2 = (2*sinD*(ww1*L1*totalM
                         + G*totalM*cosf(theta1)
                         + ww2*L2*m2*cosD))
                        /(L2*(2*m1 + m2 - m2*cos2D));

            theta1 += w1*step + 0.5f*a1*step2;
            theta2 += w2*step + 0.5f*a2*step2;

            w1 += a1*step;
            w2 += a2*step;
        }

        Vector2 currentPosition = CalculateDoublePendulumEndPoint(l1, theta1, l2, theta2);
        Vector2 currentCanvas = { currentPosition.x*canvasScale + canvasCx, currentPosition.y*canvasScale + canvasCy };

        // Draw to the trail target
        BeginTextureMode(target);
            DrawRectangle(0, 0, 240, 136, Fade(BLACK, lifeAlpha));
            DrawCircleV(previousCanvas, trailThick, RED);
            DrawLineEx(previousCanvas, currentCanvas, trailThick*2, RED);
        EndTextureMode();

        previousPosition = currentPosition;
        previousCanvas = currentCanvas;

        // Screen coordinates of the pendulum
        const float screenCx = 400.0f*screenScale;          // 240
        const float screenCy = 125.0f*screenScale;          // 75

        BeginDrawing();
            ClearBackground(BLACK);

            DrawTexturePro(target.texture,
                (Rectangle){ 0, 0, (float)target.texture.width, (float)target.texture.height },
                (Rectangle){ 0, 0, (float)screenWidth, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawRectanglePro((Rectangle){ screenCx, screenCy, 10*l1*screenScale, lineThick },
                (Vector2){ 0, lineThick*0.5f }, 90 - RAD2DEG*theta1, RAYWHITE);

            Vector2 endpoint1 = CalculatePendulumEndPoint(l1, theta1);
            DrawRectanglePro((Rectangle){ screenCx + endpoint1.x*screenScale, screenCy + endpoint1.y*screenScale, 10*l2*screenScale, lineThick },
                (Vector2){ 0, lineThick*0.5f }, 90 - RAD2DEG*theta2, RAYWHITE);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i theta %.3f %.3f fps %i", frame + 1, theta1, theta2, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
