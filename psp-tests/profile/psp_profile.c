#include "psp_profile.h"

#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"

#define PSP_PROFILE_RING 1024
#define PSP_PROFILE_LOADS 8

typedef struct {
    unsigned int samples[PSP_PROFILE_RING];
    int count;                 // samples written (wraps at the ring size)
    int used;                  // samples stored, <= PSP_PROFILE_RING
    unsigned long long open;
} ProfileZone;

static ProfileZone zones[PSP_ZONE_COUNT];
static unsigned int frameSamples[PSP_PROFILE_RING];
static int frameCount, frameUsed;
static unsigned long long frameOpen;

static struct { const char *name; unsigned long long us; } loads[PSP_PROFILE_LOADS];
static int loadCount;

unsigned long long PspProfileNow(void)
{
    return (unsigned long long)sceKernelGetSystemTimeWide();
}

static unsigned int elapsedMicros(unsigned long long since)
{
    unsigned long long d = PspProfileNow() - since;
    return (d > 0xFFFFFFFFull)? 0xFFFFFFFFu : (unsigned int)d;
}

static int compareU32(const void *a, const void *b)
{
    unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
    return (x > y) - (x < y);
}

static void addSample(unsigned int *ring, int *count, int *used, unsigned int v)
{
    ring[*count] = v;
    *count = (*count + 1) % PSP_PROFILE_RING;
    if (*used < PSP_PROFILE_RING) (*used)++;
}

// Median and p95 of a ring, in place over a copy. p95 is the smallest sample at or above
// the 95th percentile index, never an interpolation: the samples are integers.
static void summarise(const unsigned int *ring, int used, unsigned int *med, unsigned int *p95)
{
    static unsigned int sorted[PSP_PROFILE_RING];

    *med = 0; *p95 = 0;
    if (used <= 0) return;

    memcpy(sorted, ring, (size_t)used*sizeof(unsigned int));
    qsort(sorted, (size_t)used, sizeof(unsigned int), compareU32);
    *med = sorted[used/2];
    *p95 = sorted[(used*95)/100];
}

void PspProfileBegin(int zone)
{
    if ((zone < 0) || (zone >= PSP_ZONE_COUNT)) return;
    zones[zone].open = (unsigned long long)sceKernelGetSystemTimeWide();
}

void PspProfileEnd(int zone)
{
    if ((zone < 0) || (zone >= PSP_ZONE_COUNT)) return;
    if (zones[zone].open == 0) return;      // no matching begin: do not invent a sample

    addSample(zones[zone].samples, &zones[zone].count, &zones[zone].used, elapsedMicros(zones[zone].open));
    zones[zone].open = 0;
}

void PspProfileFrameStart(void)
{
    frameOpen = (unsigned long long)sceKernelGetSystemTimeWide();
}

void PspProfileFrameEnd(void)
{
    if (frameOpen == 0) return;
    addSample(frameSamples, &frameCount, &frameUsed, elapsedMicros(frameOpen));
    frameOpen = 0;
}

void PspProfileLoad(const char *name, unsigned long long microseconds)
{
    if (loadCount >= PSP_PROFILE_LOADS) return;
    loads[loadCount].name = name;
    loads[loadCount].us = microseconds;
    loadCount++;
}

void PspProfileDump(const char *tag)
{
    unsigned int med = 0, p95 = 0, min = 0, max = 0;
    unsigned long long updateSum = 0, drawSum = 0;
    int i;

    TraceLog(LOG_INFO, "PROFILE %s frames=%d", tag, frameUsed);

    for (i = 0; i < PSP_ZONE_COUNT; i++)
    {
        summarise(zones[i].samples, zones[i].used, &med, &p95);

        if (zones[i].used > 0)
        {
            int k;
            min = zones[i].samples[0]; max = min;
            for (k = 1; k < zones[i].used; k++)
            {
                unsigned int v = zones[i].samples[k];
                if (v < min) min = v;
                if (v > max) max = v;
            }
        }

        TraceLog(LOG_INFO, "ZONE %s n=%d med=%uus p95=%uus min=%uus max=%uus",
                 (i == PSP_ZONE_UPDATE)? "update" : "draw",
                 zones[i].used, med, p95, min, max);
    }

    for (i = 0; i < zones[PSP_ZONE_UPDATE].used; i++) updateSum += zones[PSP_ZONE_UPDATE].samples[i];
    for (i = 0; i < zones[PSP_ZONE_DRAW].used; i++) drawSum += zones[PSP_ZONE_DRAW].samples[i];

    summarise(frameSamples, frameUsed, &med, &p95);
    if (frameUsed > 0)
    {
        int k;
        min = frameSamples[0]; max = min;
        for (k = 1; k < frameUsed; k++)
        {
            unsigned int v = frameSamples[k];
            if (v < min) min = v;
            if (v > max) max = v;
        }
    }

    TraceLog(LOG_INFO, "FRAME n=%d med=%uus p95=%uus min=%uus max=%uus", frameUsed, med, p95, min, max);

    if (frameUsed > 0)
    {
        unsigned long long frameSum = 0;
        for (i = 0; i < frameUsed; i++) frameSum += frameSamples[i];
        // Residual per frame, signed: frame - (update + draw). Swap, present and the loop's
        // bookkeeping live here. Printed in microseconds; a negative value means a zone ran
        // outside [frame start, frame end] and is a harness bug, not a fast frame.
        {
            long long resid = (long long)(frameSum/frameUsed) - (long long)((updateSum + drawSum)/frameUsed);
            TraceLog(LOG_INFO, "RESIDUAL med=%lldus", resid);
        }
    }

    for (i = 0; i < loadCount; i++)
        TraceLog(LOG_INFO, "LOAD %s us=%llu", loads[i].name, loads[i].us);
}
