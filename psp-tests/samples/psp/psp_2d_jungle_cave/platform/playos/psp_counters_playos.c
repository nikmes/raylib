/*
 * PlayOS replacement for the PSP link-time counter harness (psp_counters.c).
 * main.c only calls PspCountersReset/Dump/SwapCalls/SwapSeconds; raylib 6.0 exposes no
 * public draw-counter API, so the PlayOS shim reports frame count and zeros.
 */
#include <string.h>

#include "raylib.h"
#include "../psp/psp_counters.h"

PspCounters pspCounters = { 0 };

void PspCountersReset(void)
{
    memset(&pspCounters, 0, sizeof(pspCounters));
}

double PspCountersSwapSeconds(void)
{
    return 0.0;
}

unsigned int PspCountersSwapCalls(void)
{
    return 0u;
}

void PspCountersDump(const char *tag, int frames)
{
    TraceLog(LOG_INFO, "COUNT %s frames=%d playos=1", (tag != NULL) ? tag : "?", frames);
}
