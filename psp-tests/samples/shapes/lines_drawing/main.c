/*******************************************************************************************
*
*   raylib [shapes] example - lines drawing (PSP port, P13-S9)
*
*   Ported from examples/shapes/shapes_lines_drawing.c.
*   Screen adapted to 480x272 (direct coordinates, 0.6 of the upstream 800x450).
*   The 800x450 canvas target cannot fit (pad 1024x512); the canvas is created
*   at 240x136 (pads 256x256: 8888 colour 262,144 B + depth 139,264 B = 401,408 B)
*   and displayed 2x. Mouse input uses the nub (PspMousePosition) with a
*   deterministic stroke/erase/clear schedule so the headless capture draws;
*   the mouse-wheel thickness step is scaled to the canvas. Source rectangle
*   positive height. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

#define CANVAS_W 240
#define CANVAS_H 136

PSP_MODULE_INFO("lines_drawing", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static Vector2 ClampMouse(Vector2 p)
{
    if (p.x < 0.0f) p.x = 0.0f; else if (p.x > 480.0f) p.x = 480.0f;
    if (p.y < 0.0f) p.y = 0.0f; else if (p.y > 272.0f) p.y = 272.0f;
    return p;
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shapes] example - lines drawing");

    bool startText = true;
    Vector2 mousePositionPrevious = { 240.0f, 136.0f };

    RenderTexture2D canvas = LoadRenderTexture(CANVAS_W, CANVAS_H);
    TraceLog(LOG_INFO, "RT lines_drawing_canvas %ix%i id=%u tex=%u depth=%u",
             canvas.texture.width, canvas.texture.height, canvas.id, canvas.texture.id, canvas.depth.id);

    float lineThickness = 2.4f;     // upstream 8 px at 0.3 canvas scale
    float lineHue = 0.0f;

    BeginTextureMode(canvas);
        ClearBackground(RAYWHITE);
    EndTextureMode();

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Nub mouse + pad buttons; deterministic stroke schedule for the capture
        Vector2 mousePosition = PspMousePosition();
        bool leftButtonDown = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        bool rightButtonDown = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        bool middlePressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);

        if ((frame >= 60) && (frame <= 150))
        {
            const float u = (float)(frame - 60)/90.0f;
            leftButtonDown = true;
            mousePosition = (Vector2){ 50.0f + u*220.0f, 136.0f + sinf((float)(frame - 60)*0.14f)*90.0f };
        }
        else if ((frame >= 200) && (frame <= 260))
        {
            const float u = (float)(frame - 200)/60.0f;
            rightButtonDown = true;
            mousePosition = (Vector2){ 80.0f + u*220.0f, 60.0f + u*20.0f };
        }
        else if ((frame >= 320) && (frame <= 380))
        {
            const float u = (float)(frame - 320)/60.0f;
            leftButtonDown = true;
            mousePosition = (Vector2){ 380.0f - u*220.0f, 200.0f - u*40.0f + sinf((float)(frame - 320)*0.2f)*25.0f };
        }
        else if (frame == 420)
        {
            middlePressed = true;
        }
        else if ((frame >= 440) && (frame <= 560))
        {
            const float u = (float)(frame - 440)/120.0f;
            leftButtonDown = true;
            mousePosition = (Vector2){ 60.0f + u*360.0f, 100.0f + sinf((float)(frame - 440)*0.11f)*70.0f };
        }
        mousePosition = ClampMouse(mousePosition);

        // Disable the hint text once the first stroke starts
        if (leftButtonDown && startText) startText = false;

        // Clear the canvas (middle click / SQUARE)
        if (middlePressed)
        {
            BeginTextureMode(canvas);
                ClearBackground(RAYWHITE);
            EndTextureMode();
        }

        // Start strokes without a connecting line from the previous position
        static bool prevLeft = false, prevRight = false;
        if ((leftButtonDown && !prevLeft) || (rightButtonDown && !prevRight)) mousePositionPrevious = mousePosition;

        if (leftButtonDown || rightButtonDown)
        {
            Color drawColor = WHITE;

            if (leftButtonDown)
            {
                lineHue += Vector2Distance(mousePositionPrevious, mousePosition)/3.0f;
                while (lineHue >= 360.0f) lineHue -= 360.0f;
                drawColor = ColorFromHSV(lineHue, 1.0f, 1.0f);
            }
            else if (rightButtonDown) drawColor = RAYWHITE;

            Vector2 prevC = { mousePositionPrevious.x*0.5f, mousePositionPrevious.y*0.5f };
            Vector2 curC = { mousePosition.x*0.5f, mousePosition.y*0.5f };

            BeginTextureMode(canvas);
                DrawCircleV(prevC, lineThickness/2.0f, drawColor);
                DrawCircleV(curC, lineThickness/2.0f, drawColor);
                DrawLineEx(prevC, curC, lineThickness, drawColor);
            EndTextureMode();
        }
        prevLeft = leftButtonDown;
        prevRight = rightButtonDown;

        // Line thickness: wheel step scaled to the half-res canvas
        lineThickness += PspMouseWheel()*0.5f;
        lineThickness = Clamp(lineThickness, 1.0f, 500.0f);

        mousePositionPrevious = mousePosition;

        BeginDrawing();
            ClearBackground(RAYWHITE);

            DrawTexturePro(canvas.texture,
                (Rectangle){ 0, 0, (float)canvas.texture.width, (float)canvas.texture.height },
                (Rectangle){ 0, 0, (float)screenWidth, (float)screenHeight }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            if (!leftButtonDown) DrawCircleLinesV(mousePosition, lineThickness, (Color){ 127, 127, 127, 127 });

            if (startText) DrawText("try clicking and dragging!", 165, 129, 12, LIGHTGRAY);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i mouse %.0f,%.0f thick %.1f hue %.1f fps %i", frame + 1, mousePosition.x, mousePosition.y, lineThickness, lineHue, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
