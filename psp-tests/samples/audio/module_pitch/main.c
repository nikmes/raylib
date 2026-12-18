/* S15q bounded raylib module pitch sample. */
#include <pspkernel.h>
#include <string.h>
#include "raylib.h"

#ifndef MODULE_FILE
#define MODULE_FILE "resources/mini1111.xm"
#endif

PSP_MODULE_INFO("audio_module_pitch", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    Music music;

    InitWindow(480, 272, "raylib [audio] example - module pitch");
    InitAudioDevice();

    music = LoadMusicStream(MODULE_FILE);
    music.looping = true;
    TraceLog(LOG_INFO, "PITCH loaded file=%s valid=%d ctx=%d length=%.3f",
             MODULE_FILE, (int)IsMusicValid(music), (int)music.ctxType,
             (double)GetMusicTimeLength(music));

    PlayMusicStream(music);
    SetTargetFPS(60);
    for (int frame = 0; frame < 300; frame++)
    {
        UpdateMusicStream(music);

        if (frame == 60)
        {
            SetMusicPitch(music, 1.5f);
            SetMusicVolume(music, 0.5f);
            SetMusicPan(music, -0.5f);
        }
        if (frame == 120)
        {
            PauseMusicStream(music);
            SeekMusicStream(music, 2.0f);
            ResumeMusicStream(music);
        }
        if (frame == 180)
        {
            SetMusicPitch(music, 1.0f);
            SetMusicVolume(music, 1.0f);
            SetMusicPan(music, 0.0f);
        }
        if ((frame == 60) || (frame == 120) || (frame == 150) ||
            (frame == 180) || (frame == 240) || (frame == 299))
        {
            TraceLog(LOG_INFO, "PITCH frame=%d playing=%d time=%.3f length=%.3f",
                     frame, (int)IsMusicStreamPlaying(music),
                     (double)GetMusicTimePlayed(music),
                     (double)GetMusicTimeLength(music));
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);
            DrawText("module pitch (S15q)", 20, 20, 16, DARKGRAY);
            DrawText(TextFormat("%.3f / %.3f",
                     (double)GetMusicTimePlayed(music),
                     (double)GetMusicTimeLength(music)), 20, 50, 16, MAROON);
        EndDrawing();
    }

    UnloadMusicStream(music);
    CloseAudioDevice();
    TraceLog(LOG_INFO, "PITCH done");
    sceKernelExitGame();
    return 0;
}
