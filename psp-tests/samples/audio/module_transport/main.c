/* S15p bounded raylib module transport sample: duration, seek, volume, pan. */
#include <pspkernel.h>
#include <string.h>
#include "raylib.h"

#ifndef MODULE_FILE
#define MODULE_FILE "resources/mini1111.xm"
#endif

PSP_MODULE_INFO("audio_module_transport", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    Music music;

    InitWindow(480, 272, "raylib [audio] example - module transport");
    InitAudioDevice();

    music = LoadMusicStream(MODULE_FILE);
    music.looping = true;
    TraceLog(LOG_INFO, "TRANSPORT loaded file=%s valid=%d ctx=%d length=%.3f",
             MODULE_FILE, (int)IsMusicValid(music), (int)music.ctxType,
             (double)GetMusicTimeLength(music));

    PlayMusicStream(music);
    SetMusicVolume(music, 0.5f);
    SetMusicPan(music, -1.0f);

    SetTargetFPS(60);
    for (int frame = 0; frame < 300; frame++)
    {
        UpdateMusicStream(music);

        if (frame == 120)
        {
            SeekMusicStream(music, 2.0f);
            TraceLog(LOG_INFO, "TRANSPORT seek=2.000 time=%.3f",
                     (double)GetMusicTimePlayed(music));
        }
        if (frame == 180)
        {
            SetMusicPan(music, 1.0f);
            SetMusicVolume(music, 0.25f);
        }
        if ((frame == 60) || (frame == 120) || (frame == 180) ||
            (frame == 240) || (frame == 299))
        {
            TraceLog(LOG_INFO, "TRANSPORT frame=%d playing=%d time=%.3f length=%.3f",
                     frame, (int)IsMusicStreamPlaying(music),
                     (double)GetMusicTimePlayed(music),
                     (double)GetMusicTimeLength(music));
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawText("module transport (S15p)", 20, 20, 16, DARKGRAY);
            DrawText(TextFormat("time %.3f / %.3f",
                     (double)GetMusicTimePlayed(music),
                     (double)GetMusicTimeLength(music)), 20, 50, 16, MAROON);
        EndDrawing();
    }

    UnloadMusicStream(music);
    CloseAudioDevice();
    TraceLog(LOG_INFO, "TRANSPORT done");
    sceKernelExitGame();
    return 0;
}
