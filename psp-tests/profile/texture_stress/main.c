/*
 * texture_stress - P10-S55 T1 guarded sampling fixture.
 *
 * Every frame decodes a small embedded PNG, uploads it as a temporary texture, updates a
 * resident texture and draws both. Exercises PNG decode, LoadTextureFromImage, UpdateTexture
 * and resident texture draw with no external asset. PSP_PROFILE_SELF=1 adds the Studio
 * self-report; the default build is a plain probe.
 */

#include <pspkernel.h>
#include <stdio.h>

#include "raylib.h"
#include "psp_selfreport.h"
#include "stress_png.h"

PSP_MODULE_INFO("texture_stress", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef STRESS_VSYNC
    #define STRESS_VSYNC 1
#endif

int main(void)
{
    InitWindow(480, 272, "texture stress");
    PSP_PROFILE_SELF_REPORT("texture_stress");
    PSP_SetVsync(STRESS_VSYNC);
    SetTargetFPS(0);

    Image first = LoadImageFromMemory(".png", stress_png, (int)stress_png_size);
    if (first.data == NULL)
    {
        TraceLog(LOG_ERROR, "texture_stress: embedded PNG decode failed");
        TraceLog(LOG_INFO, "DONE frames 0");
        sceKernelSleepThread();
        return 1;
    }
    Texture2D resident = LoadTextureFromImage(first);
    UnloadImage(first);

    double sum = 0.0;
    int frames = 0;
    while (frames < FRAMES)
    {
        Image img = LoadImageFromMemory(".png", stress_png, (int)stress_png_size);
        if (img.data != NULL)
        {
            Texture2D temp = LoadTextureFromImage(img);
            UpdateTexture(resident, img.data);

            BeginDrawing();
                ClearBackground((Color){ 8, 10, 18, 255 });
                for (int i = 0; i < 12; i++)
                {
                    int x = (frames*3 + i*37) % 480;
                    int y = (frames*2 + i*23) % 272;
                    DrawTexture(resident, x, y, RAYWHITE);
                    DrawTexture(temp, y, x, RAYWHITE);
                }
                DrawText(TextFormat("texture_stress frame %d  fps %d", frames, GetFPS()),
                         10, 10, 12, RAYWHITE);
            EndDrawing();

            UnloadTexture(temp);
            UnloadImage(img);
        }
        else
        {
            BeginDrawing();
                ClearBackground((Color){ 8, 10, 18, 255 });
            EndDrawing();
        }

        sum += GetFrameTime();
        frames++;
    }

    UnloadTexture(resident);

    double avg = (frames > 0)? (sum/frames)*1000.0 : 0.0;
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frames, avg, (avg > 0.0)? 1000.0/avg : 0.0);
    TraceLog(LOG_INFO, "DONE frames %d", frames);
    sceKernelSleepThread();
    return 0;
}
