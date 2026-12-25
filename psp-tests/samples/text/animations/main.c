/*******************************************************************************************
*
*   raylib [text] example - animations (PSP port, P13-S14)
*
*   Ported from examples/text/text_animations.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   Default font only; the key set S/W/A/D/Z/X/Q/E is driven by a deterministic
*   frame schedule (pad buttons still work): S40 W70 A100 D130 Z160 X190 Q260
*   E300, E360 (Waving -> Flashing -> Shaking). GetRandomValue is seeded for
*   the shake effect. reasings.h is the shared copy in samples/text/. Bounded
*   600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "reasings.h"       // Required for: Easing functions
#include "raymath.h"        // Required for: Clamp()
#include "psp_input.h"

#define MAX_TEXT_LENGTH     64
#define TEXT_SPACING         4

typedef struct {
    char str[MAX_TEXT_LENGTH];
    Vector2 position;
    float delta;
    float offset;
    float duration;
} AnimatedText;

PSP_MODULE_INFO("text_animations", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "raylib [text] example - animations");

    char animations[3][MAX_TEXT_LENGTH] = { "Waving", "Flashing", "Shaking" };
    int animationsSize = sizeof(animations)/sizeof(animations[0]);
    int currentAnimation = 0;

    AnimatedText text = { "This is an animated text!", { 200, 250 }, 24.0f, 6, 60 };
    int frameCount = 0;

    Vector2 glyphPosition[MAX_TEXT_LENGTH] = { 0 };
    Vector2 glyphDelta[MAX_TEXT_LENGTH] = { 0 };
    unsigned char glyphAlpha[MAX_TEXT_LENGTH] = { 0 };

    SetRandomSeed(0x5EED);
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        frameCount++;

        bool kS = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || (frame == 40);
        bool kW = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP) || (frame == 70);
        bool kA = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT) || (frame == 100);
        bool kD = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || (frame == 130);
        bool kZ = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || (frame == 160);
        bool kX = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || (frame == 190);
        bool kQ = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP) || (frame == 260);
        bool kE = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || (frame == 300) || (frame == 360);

        if (kS) text.delta = Clamp(text.delta - 2.0f, 10.0f, 60.0f);
        else if (kW) text.delta = Clamp(text.delta + 2.0f, 10.0f, 60.0f);

        if (kA) text.duration = (int) Clamp((float) text.duration - 5.0f, 10.0f, 120.0f);
        else if (kD) text.duration = (int) Clamp((float) text.duration + 5.0f, 10.0f, 120.0f);

        if (kZ) text.offset = Clamp(text.offset - 1.0f, 0.0f, 15.0f);
        else if (kX) text.offset = Clamp(text.offset + 1.0f, 0.0f, 15.0f);

        if (kQ) currentAnimation = currentAnimation? currentAnimation - 1 : animationsSize - 1;
        else if (kE) currentAnimation = (currentAnimation + 1)%animationsSize;

        for (unsigned int i = 0, offsetX = 0; i < TextLength(text.str); i++)
        {
            glyphPosition[i] = (Vector2) { text.position.x + offsetX, text.position.y };
            glyphAlpha[i] = 255U;
            offsetX += (MeasureText(TextSubtext(text.str, i, 1), 30) + TEXT_SPACING);
        }

        switch (currentAnimation)
        {
            case 0: // Waving animation
            {
                for (unsigned int i = 0; i < TextLength(text.str); i++)
                {
                    float time = (int) (frameCount + i*text.offset)%(int)text.duration;
                    if (time < text.duration/2) glyphPosition[i].y = EaseSineIn(time, text.position.y, text.delta, text.duration);
                    else glyphPosition[i].y = EaseSineOut(time, text.position.y + text.delta, -text.delta, text.duration);
                }
            } break;
            case 1: // Flashing animation
            {
                for (unsigned int i = 0; i < TextLength(text.str); i++)
                {
                    float time = (int) (frameCount + i*text.offset)%(int)text.duration;
                    glyphAlpha[i] = (unsigned char) EaseSineInOut(time, 255.0f, -255.0f, text.duration);
                }
            } break;
            case 2: // Shaking animation
            {
                for (unsigned int i = 0; i < TextLength(text.str); i++)
                {
                    float time = (int) (frameCount + i*text.offset)%(int)text.duration;
                    if (time <= 1.0f)
                    {
                        glyphDelta[i].x = (float) GetRandomValue(-text.delta/10, text.delta/10);
                        glyphDelta[i].y = (float) GetRandomValue(-text.delta/10, text.delta/10);
                    }
                    if (time < (text.duration/2))
                    {
                        glyphPosition[i].x = EaseLinearNone(time, glyphPosition[i].x, glyphDelta[i].x, text.duration/2);
                        glyphPosition[i].y = EaseLinearNone(time, text.position.y, glyphDelta[i].y, text.duration/2);
                    }
                    else
                    {
                        glyphPosition[i].x = EaseLinearNone(time - text.duration/2, glyphPosition[i].x + glyphDelta[i].x, -glyphDelta[i].x, text.duration/2);
                        glyphPosition[i].y = EaseLinearNone(time - text.duration/2, text.position.y + glyphDelta[i].y, -glyphDelta[i].y, text.duration/2);
                    }
                }
            } break;
            default: break;
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawText(TextFormat("Duration (A | D): %d", (int)text.duration), 20, 20, 20, GRAY);
                DrawText(TextFormat("Delta (W | S): %.1f", text.delta), 20, 50, 20, GRAY);
                DrawText(TextFormat("Offset (Z | X): %.1f", text.offset), 20, 80, 20, GRAY);
                DrawText(TextFormat("Current Animation (Q | E): %s", animations[currentAnimation]), 20, 110, 20, GRAY);

                for (unsigned int i = 0; i < TextLength(text.str); i++)
                {
                    DrawTextEx(GetFontDefault(), TextSubtext(text.str, i, 1), glyphPosition[i],
                        GetFontDefault().baseSize*3.0f, 0, (Color) { 200U, 122U, 255U, glyphAlpha[i] });
                }
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i animation %i duration %d delta %.1f offset %.1f fps %i",
                                            frame + 1, currentAnimation, (int)text.duration, text.delta, text.offset, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
