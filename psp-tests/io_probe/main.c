/*
 * io_probe - sprint 058 (P11-S7): what an open, a read and a close cost.
 *
 * Times sceIoOpen/sceIoRead/sceIoClose and the stdio equivalents on host0:/iodev/ at
 * 1 KiB, 16 KiB, 256 KiB and 2 MiB. The first open after reset is reported separately
 * from 100 warm opens; one read per size gives the throughput knee.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PSP_MODULE_INFO("io_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef IO_BASE
    #define IO_BASE "host0:/iodev"
#endif

static unsigned long long Now(void)
{
    return (unsigned long long)sceKernelGetSystemTimeWide();
}

static void ProbeSceIo(const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), IO_BASE "/%s", name);

    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) { printf("IO sceio %s stat failed\n", name); return; }
    int size = (int)st.st_size;

    unsigned long long t0 = Now();
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    unsigned long long coldOpen = Now() - t0;
    if (fd >= 0) sceIoClose(fd);

    t0 = Now();
    for (int i = 0; i < 100; i++)
    {
        SceUID f = sceIoOpen(path, PSP_O_RDONLY, 0777);
        if (f >= 0) sceIoClose(f);
    }
    unsigned long long warmOpen = (Now() - t0)/100;

    void *buf = malloc((size_t)size);
    if (buf == NULL) { printf("IO sceio %s malloc failed\n", name); return; }

    t0 = Now();
    fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    unsigned long long openUs = Now() - t0;
    unsigned long long readStart = Now();
    int total = 0, n = 0;
    while ((n = sceIoRead(fd, (char *)buf + total, size - total)) > 0) total += n;
    unsigned long long readUs = Now() - readStart;
    unsigned long long closeStart = Now();
    sceIoClose(fd);
    unsigned long long closeUs = Now() - closeStart;

    printf("IO sceio %s size=%d cold_open_us=%llu warm_open_us=%llu open_us=%llu read_us=%llu close_us=%llu bytes=%d\n",
           name, size, coldOpen, warmOpen, openUs, readUs, closeUs, total);
    free(buf);
}

static void ProbeStdio(const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), IO_BASE "/%s", name);

    unsigned long long t0 = Now();
    FILE *f = fopen(path, "rb");
    unsigned long long coldOpen = Now() - t0;
    if (f == NULL) { printf("IO stdio %s open failed\n", name); return; }
    fclose(f);

    t0 = Now();
    for (int i = 0; i < 100; i++)
    {
        FILE *g = fopen(path, "rb");
        if (g != NULL) fclose(g);
    }
    unsigned long long warmOpen = (Now() - t0)/100;

    t0 = Now();
    f = fopen(path, "rb");
    unsigned long long openUs = Now() - t0;
    fseek(f, 0, SEEK_END);
    int size = (int)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc((size_t)size);
    if (buf == NULL) { fclose(f); return; }

    unsigned long long readStart = Now();
    size_t got = fread(buf, 1, (size_t)size, f);
    unsigned long long readUs = Now() - readStart;
    unsigned long long closeStart = Now();
    fclose(f);
    unsigned long long closeUs = Now() - closeStart;

    printf("IO stdio %s size=%d cold_open_us=%llu warm_open_us=%llu open_us=%llu read_us=%llu close_us=%llu bytes=%u\n",
           name, size, coldOpen, warmOpen, openUs, readUs, closeUs, (unsigned)got);
    free(buf);
}

// T3: ten whole-file reads, reopening each time vs one handle reused.
static void ProbeHandle(const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), IO_BASE "/%s", name);

    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return;
    int size = (int)st.st_size;
    void *buf = malloc((size_t)size);
    if (buf == NULL) return;

    unsigned long long t0 = Now();
    for (int i = 0; i < 10; i++)
    {
        SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
        if (fd < 0) continue;
        int total = 0, n;
        while ((n = sceIoRead(fd, (char *)buf + total, size - total)) > 0) total += n;
        sceIoClose(fd);
    }
    unsigned long long reopen = Now() - t0;

    t0 = Now();
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    for (int i = 0; i < 10; i++)
    {
        sceIoLseek(fd, 0, PSP_SEEK_SET);
        int total = 0, n;
        while ((n = sceIoRead(fd, (char *)buf + total, size - total)) > 0) total += n;
    }
    sceIoClose(fd);
    unsigned long long handle = Now() - t0;

    printf("IO handle %s reads=10 reopen_us=%llu single_handle_us=%llu saved_us=%llu\n",
           name, reopen, handle, reopen - handle);
    free(buf);
}

// T4: does a chunk cache pay for a sequential whole-file read? Read 256k.bin in 8 KiB
// chunks with a 64 KiB MRU (8 chunks): pass 1 (cold) and pass 2 (revisit). A sequential
// stream should hit zero; a revisit pattern should hit the cache. This measures the
// economics, not a library feature.
#define CACHE_CHUNKS 8
#define CACHE_CHUNK_BYTES 8192
static void ProbeCache(const char *name)
{
    char path[128];
    snprintf(path, sizeof(path), IO_BASE "/%s", name);

    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return;
    int size = (int)st.st_size;
    int chunks = (size + CACHE_CHUNK_BYTES - 1)/CACHE_CHUNK_BYTES;

    unsigned char *cacheData = malloc((size_t)CACHE_CHUNKS*CACHE_CHUNK_BYTES);
    int cacheTag[CACHE_CHUNKS];
    for (int i = 0; i < CACHE_CHUNKS; i++) cacheTag[i] = -1;

    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0 || cacheData == NULL) return;

    long long hits = 0, misses = 0, bytesRead = 0;
    unsigned long long t0 = Now();
    for (int pass = 0; pass < 2; pass++)
    {
        for (int c = 0; c < chunks; c++)
        {
            int slot = -1;
            for (int i = 0; i < CACHE_CHUNKS; i++) if (cacheTag[i] == c) { slot = i; break; }
            if (slot >= 0) { hits++; continue; }
            misses++;
            int idx = c % CACHE_CHUNKS;
            cacheTag[idx] = c;
            sceIoLseek(fd, c*CACHE_CHUNK_BYTES, PSP_SEEK_SET);
            int want = (size - c*CACHE_CHUNK_BYTES < CACHE_CHUNK_BYTES)? (size - c*CACHE_CHUNK_BYTES) : CACHE_CHUNK_BYTES;
            int got = sceIoRead(fd, cacheData + idx*CACHE_CHUNK_BYTES, want);
            if (got > 0) bytesRead += got;
        }
    }
    unsigned long long us = Now() - t0;
    sceIoClose(fd);
    free(cacheData);

    printf("IO cache %s chunks=%d chunk=%d cache=%d hits=%lld misses=%lld bytes=%lld us=%llu\n",
           name, chunks, CACHE_CHUNK_BYTES, CACHE_CHUNKS, hits, misses, bytesRead, us);
}

int main(void)
{
    static const char *names[] = { "1k.bin", "16k.bin", "256k.bin", "2m.bin" };

    printf("IO probe base=%s\n", IO_BASE);
    for (int i = 0; i < 4; i++) ProbeSceIo(names[i]);
    for (int i = 0; i < 4; i++) ProbeStdio(names[i]);
    ProbeHandle("16k.bin");
    ProbeHandle("256k.bin");
    ProbeCache("256k.bin");
    ProbeCache("2m.bin");
    printf("IO DONE\n");
    sceKernelSleepThread();
    return 0;
}
