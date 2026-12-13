/*
 * audio_ledger - P9-S4 T8: the heap and stream-buffer ledger for the streaming path.
 *
 * Records, by delta across each step: audio init (device + worker stack), a Music load
 * (decoder + its buffers), an AudioStream load (sub-buffer + struct), 600 streaming frames
 * (must allocate nothing after warm-up), and the unloads.
 *
 * Period is fixed with SetAudioStreamBufferSizeDefault(1024); the sub-buffer is measured by
 * the heap delta, not assumed.
 */
#include "raylib.h"
#include <pspkernel.h>
#include <pspthreadman.h>
#include <malloc.h>
#include <stdio.h>

PSP_MODULE_INFO("audio_ledger", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define FRAMES 600
#define WARMUP 60
#define STREAM_PERIOD 1024

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }
static int sysFree(void)  { return (int)sceKernelTotalFreeMemSize(); }

static int heap0, free0;

static void step(const char *what)
{
    int h = heapUsed(), f = sysFree();
    TraceLog(LOG_WARNING, "LEDGER %s heap=%d d_heap=%d free=%d d_free=%d",
             what, h, h - heap0, f, f - free0);
    heap0 = h; free0 = f;
}

int main(void)
{
    InitWindow(480, 272, "audio ledger");
    SetTargetFPS(60);

    heap0 = heapUsed(); free0 = sysFree();
    TraceLog(LOG_WARNING, "LEDGER start heap=%d free=%d", heap0, free0);

    SetAudioStreamBufferSizeDefault(STREAM_PERIOD);
    InitAudioDevice();
    step("init");

    short silence[STREAM_PERIOD*2] = { 0 };

    Music music = LoadMusicStream("audio/target.ogg");
    step("music_load");

    AudioStream stream = LoadAudioStream(44100, 16, 2);
    step("stream_load");

    PlayMusicStream(music);
    PlayAudioStream(stream);

    int filled = 0;
    for (int f = 0; f < FRAMES; f++)
    {
        UpdateMusicStream(music);
        if (IsAudioStreamProcessed(stream)) { UpdateAudioStream(stream, silence, STREAM_PERIOD); filled++; }
        BeginDrawing(); ClearBackground(BLACK); EndDrawing();

        if (f == WARMUP) step("warmup");
        if (f == FRAMES - 1) step("after_600");
    }

    TraceLog(LOG_WARNING, "LEDGER stream refills=%d rate=%.2f/s", filled, (double)filled/((double)FRAMES/60.0));

    UnloadAudioStream(stream);
    step("stream_unload");
    UnloadMusicStream(music);
    step("music_unload");
    CloseAudioDevice();
    step("device_close");

    TraceLog(LOG_INFO, "DONE audio_ledger period=%d frames=%d", STREAM_PERIOD, FRAMES);
    sceKernelSleepThread();
    return 0;
}
