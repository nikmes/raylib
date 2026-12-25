/*******************************************************************************************
*
*   raylib [text] example - input box (PSP port, P13-S14)
*
*   Ported from examples/text/text_input_box.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The nub pointer rests over the text box (virtual centre 400,225 is inside
*   (300,180)-(525,230)), so the box is focused. PSP has no text keyboard:
*   GetCharPressed() returns 0, so a deterministic queue feeds the same character
*   path ("raylib PS" at frames 60..76, one char every 2 frames; BACKSPACE at
*   frame 220). SetMouseCursor is only called on hover changes (it warns per call
*   on PSP). Default font only; bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <string.h>
#include "raylib.h"
#include "psp_input.h"

#define MAX_INPUT_CHARS     9

PSP_MODULE_INFO("text_input_box", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    const int screenWidth = 800;

    InitWindow(480, 272, "raylib [text] example - input box");

    char name[MAX_INPUT_CHARS + 1] = "\0";
    int letterCount = 0;
    Rectangle textBox = { screenWidth/2.0f - 100, 180, 225, 50 };
    bool mouseOnText = false;
    int framesCounter = 0;

    const char *scheduled = "raylib PS";     // 9 chars = MAX_INPUT_CHARS
    int schedIndex = 0;
    bool lastMouseOnText = false;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (CheckCollisionPointRec(GetMousePosition(), textBox)) mouseOnText = true;
        else mouseOnText = false;

        if (mouseOnText != lastMouseOnText)
        {
            SetMouseCursor(mouseOnText? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_DEFAULT);
            lastMouseOnText = mouseOnText;
        }

        if (mouseOnText)
        {
            // Get char pressed (unicode character) on the queue; PSP feed is scheduled
            int key = GetCharPressed();
            if ((key == 0) && (schedIndex < (int)strlen(scheduled)) && (frame >= 60) && (((frame - 60)%2) == 0))
                key = (unsigned char)scheduled[schedIndex++];

            while (key > 0)
            {
                if ((key >= 32) && (key <= 125) && (letterCount < MAX_INPUT_CHARS))
                {
                    name[letterCount] = (char)key;
                    name[letterCount+1] = '\0';
                    letterCount++;
                }
                key = GetCharPressed();
            }

            bool backspace = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP) || (frame == 220);
            if (backspace)
            {
                letterCount--;
                if (letterCount < 0) letterCount = 0;
                name[letterCount] = '\0';
            }
        }

        if (mouseOnText) framesCounter++;
        else framesCounter = 0;

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawText("PLACE MOUSE OVER INPUT BOX!", 240, 140, 20, GRAY);
                DrawRectangleRec(textBox, LIGHTGRAY);
                if (mouseOnText) DrawRectangleLines((int)textBox.x, (int)textBox.y, (int)textBox.width, (int)textBox.height, RED);
                else DrawRectangleLines((int)textBox.x, (int)textBox.y, (int)textBox.width, (int)textBox.height, DARKGRAY);

                DrawText(name, (int)textBox.x + 5, (int)textBox.y + 8, 40, MAROON);
                DrawText(TextFormat("INPUT CHARS: %i/%i", letterCount, MAX_INPUT_CHARS), 315, 250, 20, DARKGRAY);
                if (mouseOnText)
                {
                    if (letterCount < MAX_INPUT_CHARS)
                    {
                        if (((framesCounter/20)%2) == 0) DrawText("_", (int)textBox.x + 8 + MeasureText(name, 40), (int)textBox.y + 12, 40, MAROON);
                    }
                    else DrawText("Press BACKSPACE to delete chars...", 230, 300, 20, GRAY);
                }
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i chars %i name [%s] fps %i", frame + 1, letterCount, name, GetFPS());
    }

    TraceLog(LOG_INFO, "INPUTBOX final chars=%i name=[%s]", letterCount, name);
    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
