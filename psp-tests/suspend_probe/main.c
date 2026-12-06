/*
 * suspend_probe - sprint 059 (P11-S8): does the state survive HOME/suspend/resume?
 *
 * Holds one file handle open across the suspend and re-reads it every 2 s. On resume the
 * log must show the same handle working, a flat heap, and the frame counter continuing.
 * The user presses HOME, waits a few seconds, and resumes; the gap is visible in the
 * timestamps and is not counted as frame time.
 */

#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psppower.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#include "raylib.h"

PSP_MODULE_INFO("suspend_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static unsigned long long Now(void)
{
    return (unsigned long long)sceKernelGetSystemTimeWide();
}

// The USB link dies with suspend, so also append each line to the card.
static void LogSuspend(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    TraceLog(LOG_INFO, "%s", buf);

    SceUID fd = sceIoOpen("ms0:/suspend.log", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0666);
    if (fd >= 0)
    {
        sceIoWrite(fd, buf, strlen(buf));
        sceIoWrite(fd, "\n", 1);
        sceIoClose(fd);
    }
}

int main(void)
{
    InitWindow(480, 272, "suspend probe");
    SetTargetFPS(60);

    // A card handle: ms0 survives suspend; host0 is USB-backed and does not.
    SceUID fd = sceIoOpen("ms0:/suspend-test.bin", PSP_O_RDWR | PSP_O_CREAT, 0666);
    if (fd >= 0)
    {
        unsigned char seed[64];
        for (int i = 0; i < 64; i++) seed[i] = (unsigned char)(i*7 + 3);
        sceIoLseek(fd, 0, PSP_SEEK_SET);
        sceIoWrite(fd, seed, sizeof(seed));
    }
    LogSuspend("SUSPEND boot fd=%d heap=%d", fd, sceKernelTotalFreeMemSize());
    TraceLog(LOG_INFO, "POWER online=%d charging=%d battery=%d%% exist=%d",
             scePowerIsPowerOnline(), scePowerIsBatteryCharging(),
             scePowerGetBatteryLifePercent(), scePowerIsBatteryExist());

    unsigned long long start = Now();
    unsigned long long nextLog = 2000000ULL;   // 2 s
    int frames = 0;
    char hud[32] = "0 frames";

    while (!WindowShouldClose())
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 14, 28, 255 });
            DrawText("suspend probe: press HOME, wait, resume", 12, 12, 18, RAYWHITE);
            DrawText(hud, 12, 60, 18, (Color){ 120, 220, 160, 255 });
        EndDrawing();
        frames++;

        if ((frames % 60) == 0) scePowerTick(PSP_POWER_TICK_ALL);

        if ((frames % 120) == 0) snprintf(hud, sizeof(hud), "%d frames", frames);

        unsigned long long elapsed = Now() - start;
        if (elapsed >= nextLog)
        {
            int readOk = 0;
            if (fd >= 0)
            {
                char probe[16];
                if (sceIoLseek(fd, 0, PSP_SEEK_SET) == 0) readOk = (sceIoRead(fd, probe, sizeof(probe)) > 0);
            }
            LogSuspend("SUSPEND t_ms=%llu frames=%d heap=%d fd=%d read_ok=%d",
                       elapsed/1000, frames, sceKernelTotalFreeMemSize(), fd, readOk);
            nextLog += 2000000ULL;
        }
    }

    if (fd >= 0) sceIoClose(fd);
    TraceLog(LOG_INFO, "SUSPEND DONE frames=%d", frames);
    sceKernelSleepThread();
    return 0;
}
