/*******************************************************************************************
*
*   raylib [shaders] example - rounded rectangle — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_rounded_rectangle.c (Anstro Pleuton).
*   PSP adaptation: 480x272 window with the upstream 800x450 virtual frame
*   (psp_input.h, 0.6 camera), bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): the upstream fragment
*   shader is an SDF rounded rectangle with per-corner radii, a blurred shadow
*   and an inner border. The rewrite uses the native DrawRectangleRounded /
*   DrawRectangleRoundedLinesEx primitives with the same colours and boxes.
*   Fidelity: uniform corner radius instead of the per-corner 5/10/15/20 px
*   radii; the shadow is an offset, 0.95-scaled rounded rectangle instead of
*   the SDF blur.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

static const Color rectangleColor = BLUE;
static const Color shadowColor = DARKBLUE;
static const Color borderColor = SKYBLUE;

static Rectangle ShadowRec(Rectangle rec)
{
    const float cx = rec.x + rec.width*0.5f;
    const float cy = rec.y + rec.height*0.5f - 5.0f;   // upstream shadowOffset (0,-5) in Y-up
    const float w = rec.width*0.95f;
    const float h = rec.height*0.95f;
    return (Rectangle){ cx - w*0.5f, cy - h*0.5f, w, h };
}

void sample_shaders_rounded_rectangle(void)
{
    const int screenWidth = 800;
    const int screenHeight = 450;

SetTargetFPS(60);

    for (int frame = 0; !IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) && !WindowShouldClose(); frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(RAYWHITE);

            // Only rectangle color
            Rectangle rec = { 50, 70, 110, 60 };
            DrawRectangleLines((int)rec.x - 20, (int)rec.y - 20, (int)rec.width + 40, (int)rec.height + 40, DARKGRAY);
            DrawText("Rounded rectangle", (int)rec.x - 20, (int)rec.y - 35, 10, DARKGRAY);
            DrawRectangleRounded(rec, 0.35f, 8, rectangleColor);

            // Only shadow color
            rec = (Rectangle){ 50, 200, 110, 60 };
            DrawRectangleLines((int)rec.x - 20, (int)rec.y - 20, (int)rec.width + 40, (int)rec.height + 40, DARKGRAY);
            DrawText("Rounded rectangle shadow", (int)rec.x - 20, (int)rec.y - 35, 10, DARKGRAY);
            DrawRectangleRounded(ShadowRec(rec), 0.35f, 8, shadowColor);

            // Only border color
            rec = (Rectangle){ 50, 330, 110, 60 };
            DrawRectangleLines((int)rec.x - 20, (int)rec.y - 20, (int)rec.width + 40, (int)rec.height + 40, DARKGRAY);
            DrawText("Rounded rectangle border", (int)rec.x - 20, (int)rec.y - 35, 10, DARKGRAY);
            DrawRectangleRoundedLinesEx(rec, 0.35f, 8, 5.0f, borderColor);

            // All three colors combined
            rec = (Rectangle){ 240, 80, 500, 300 };
            DrawRectangleLines((int)rec.x - 30, (int)rec.y - 30, (int)rec.width + 60, (int)rec.height + 60, DARKGRAY);
            DrawText("Rectangle with all three combined", (int)rec.x - 30, (int)rec.y - 45, 10, DARKGRAY);
            DrawRectangleRounded(ShadowRec(rec), 0.35f, 8, shadowColor);
            DrawRectangleRounded(rec, 0.35f, 8, rectangleColor);
            DrawRectangleRoundedLinesEx(rec, 0.35f, 8, 5.0f, borderColor);

            DrawText("(c) Rounded rectangle SDF by Iñigo Quilez. MIT License.", screenWidth - 300, screenHeight - 20, 10, BLACK);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }
    ;

    return;
}
