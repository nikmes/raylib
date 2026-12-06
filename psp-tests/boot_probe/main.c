/*
 * boot_probe - sprint 059 (P11-S8): split the road from module launch to the first presented frame.
 *
 * In-app segments: main entry, InitWindow, one asset load (read+decode+upload), InitAudioDevice,
 * first presented frame. The host measures the whole session; the loader/reset segment is the
 * difference. CLOCK_MHZ=0 keeps the firmware clock; 333 sets the documented CFW call.
 *
 *   make CLOCK_MHZ=0      # firmware default
 *   make CLOCK_MHZ=333    # 333/333/166
 */

#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>

#include "raylib.h"

PSP_MODULE_INFO("boot_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef CLOCK_MHZ
    #define CLOCK_MHZ 0
#endif
#ifndef BOOT_ASSET
    #define BOOT_ASSET "host0:/loadpath/logo.png"
#endif

static unsigned long long Now(void)
{
    return (unsigned long long)sceKernelGetSystemTimeWide();
}

int main(void)
{
    unsigned long long tMain = Now();
    unsigned long long clockUs = 0;

#if CLOCK_MHZ > 0
    unsigned long long clockStart = Now();
    int clockResult = scePowerSetClockFrequency(CLOCK_MHZ, CLOCK_MHZ, CLOCK_MHZ/2);
    clockUs = Now() - clockStart;
    TraceLog(LOG_INFO, "BOOT clock_set mhz=%d result=%d clock_us=%llu", CLOCK_MHZ, clockResult, clockUs);
#endif

    unsigned long long tAfterClock = Now();
    InitWindow(480, 272, "boot probe");
    unsigned long long tWindow = Now();

    int size = 0;
    unsigned char *data = LoadFileData(BOOT_ASSET, &size);
    Image image = LoadImageFromMemory(".png", data, size);
    Texture2D texture = LoadTextureFromImage(image);
    UnloadImage(image);
    UnloadFileData(data);
    unsigned long long tLoad = Now();

    InitAudioDevice();
    unsigned long long tAudio = Now();

    BeginDrawing();
        ClearBackground((Color){ 10, 14, 28, 255 });
        DrawTexture(texture, 0, 0, RAYWHITE);
        DrawText("boot probe", 10, 10, 20, RAYWHITE);
    EndDrawing();
    unsigned long long tFirstFrame = Now();

    TraceLog(LOG_INFO, "BOOT mhz=%d cpu=%d tmain_us=%llu clock_us=%llu init_us=%llu load_us=%llu audio_us=%llu first_us=%llu total_us=%llu",
             CLOCK_MHZ, scePowerGetCpuClockFrequencyInt(),
             tMain, clockUs, tWindow - tAfterClock, tLoad - tWindow, tAudio - tLoad,
             tFirstFrame - tAudio, tFirstFrame - tMain);
    TraceLog(LOG_INFO, "POWER online=%d charging=%d battery=%d%% exist=%d",
             scePowerIsPowerOnline(), scePowerIsBatteryCharging(),
             scePowerGetBatteryLifePercent(), scePowerIsBatteryExist());
    TraceLog(LOG_INFO, "BOOT DONE");
    sceKernelSleepThread();
    return 0;
}
