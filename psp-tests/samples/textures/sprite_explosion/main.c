/*******************************************************************************************
*
*   raylib [textures] example - sprite explosion (PSP port, P13-S11)
*
*   Ported from examples/textures/textures_sprite_explosion.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The upstream 1024x1024 explosion sheet was staged at 256x256 (0.25x,
*   premultiplied LANCZOS, P13-S8) and is uploaded at 8888 (262,144 B, alpha
*   preserved; free VRAM after the font is 916,992 B). boom.wav is the
*   unchanged upstream resource. The nub maps to the virtual pointer through
*   psp_input.h; a LEFT click is scheduled at frame 60 (psp_input's press
*   window) and again at frame 560, so the last frame (599) is mid-animation
*   (25 frames at a 3-frame step = 75 frames; the 560 click is active at 599).
*   Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define NUM_FRAMES_PER_LINE     5
#define NUM_LINES               5

PSP_MODULE_INFO("textures_sprite_explosion", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    InitWindow(480, 272, "raylib [textures] example - sprite explosion");

    InitAudioDevice();

    // Load explosion sound
    Sound fxBoom = LoadSound("resources/boom.wav");

    // Load explosion texture (256x256 RGBA staged; 8888 keeps alpha, 262,144 B)
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    Texture2D texExplosion = LoadTexture("resources/explosion.png");
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "EXPLOSION tex=%u %ix%i frames=%i", texExplosion.id,
             texExplosion.width, texExplosion.height, fxBoom.frameCount);

    // Init variables for animation
    float frameWidth = (float)texExplosion.width/NUM_FRAMES_PER_LINE;   // Sprite one frame rectangle width
    float frameHeight = (float)texExplosion.height/NUM_LINES;           // Sprite one frame rectangle height
    int currentFrame = 0;
    int currentLine = 0;

    Rectangle frameRec = { 0, 0, frameWidth, frameHeight };
    Vector2 position = { 0.0f, 0.0f };

    bool active = false;
    int framesCounter = 0;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Check for mouse button pressed and activate explosion (if not active);
        // psp_input schedules a LEFT press at frame 60, the capture needs another at 560
        bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || (frame == 560);
        if (click && !active)
        {
            position = GetMousePosition();
            active = true;

            position.x -= frameWidth/2.0f;
            position.y -= frameHeight/2.0f;

            PlaySound(fxBoom);
            TraceLog(LOG_INFO, "EXPLOSION frame=%i click at %.0f,%.0f", frame, position.x + frameWidth/2.0f, position.y + frameHeight/2.0f);
        }

        // Compute explosion animation frames
        if (active)
        {
            framesCounter++;

            if (framesCounter > 2)
            {
                currentFrame++;

                if (currentFrame >= NUM_FRAMES_PER_LINE)
                {
                    currentFrame = 0;
                    currentLine++;

                    if (currentLine >= NUM_LINES)
                    {
                        currentLine = 0;
                        active = false;
                    }
                }

                framesCounter = 0;
            }
        }

        frameRec.x = frameWidth*currentFrame;
        frameRec.y = frameHeight*currentLine;

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                // Draw explosion required frame rectangle
                if (active) DrawTextureRec(texExplosion, frameRec, position, WHITE);
                DrawText("P13 textures/sprite_explosion", 8, 8, 10, GRAY);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0)
            TraceLog(LOG_INFO, "FRAME %i active %i frame %i,%i fps %i", frame + 1, active? 1 : 0, currentFrame, currentLine, GetFPS());
    }

    // De-Initialization
    UnloadTexture(texExplosion);
    UnloadSound(fxBoom);
    CloseAudioDevice();

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}
