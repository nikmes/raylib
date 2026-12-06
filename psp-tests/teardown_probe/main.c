/*
 * teardown_probe - sprint 059 (P11-S8): the close order and a double audio close.
 *
 * CloseWindow() ends in ClosePlatform() -> sceKernelExitGame(), so the window cannot be closed
 * twice in one session. The idempotent half is CloseAudioDevice(): call it twice, log the order,
 * then close the window (the exit) and rely on the host reset for the next run.
 */

#include <pspkernel.h>
#include <stdio.h>

#include "raylib.h"

PSP_MODULE_INFO("teardown_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void)
{
    InitWindow(480, 272, "teardown probe");
    InitAudioDevice();

    TraceLog(LOG_INFO, "TEARDOWN order audio1");
    CloseAudioDevice();
    TraceLog(LOG_INFO, "TEARDOWN order audio2");
    CloseAudioDevice();
    TraceLog(LOG_INFO, "TEARDOWN audio_closed_twice");

    TraceLog(LOG_INFO, "TEARDOWN order window");
    CloseWindow();
    TraceLog(LOG_INFO, "TEARDOWN after_window_close (unexpected)");

    sceKernelSleepThread();
    return 0;
}
