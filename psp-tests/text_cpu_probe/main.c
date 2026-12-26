/*
 * text_cpu_probe - P18-S2 (sprint 166) text/format/timing probe.
 *
 * Compares TextFormat byte-for-byte against a local vsnprintf reference on a matrix of
 * formats, and times the text/UI plumbing that Sprint 166 targets: TextFormat, DrawFPS,
 * DrawText/MeasureTextEx/GetGlyphIndex cache lookups, GetFPS and GetTime. Also runs an
 * ImageDrawText default-font smoke and prints a hash so lazy glyph images can be compared.
 */

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>
#include <time.h>

#include "raylib.h"

PSP_MODULE_INFO("text_cpu_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef MAX_TEXT_BUFFER_LENGTH
    #define MAX_TEXT_BUFFER_LENGTH 1024
#endif
#ifndef MAX_TEXTFORMAT_BUFFERS
    #define MAX_TEXTFORMAT_BUFFERS 4
#endif

static const char *refTextFormat(const char *text, ...)
{
    static char buffers[MAX_TEXTFORMAT_BUFFERS][MAX_TEXT_BUFFER_LENGTH] = { 0 };
    static int index = 0;

    char *currentBuffer = buffers[index];
    memset(currentBuffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if (text != NULL)
    {
        va_list args;
        va_start(args, text);
        int requiredByteCount = vsnprintf(currentBuffer, MAX_TEXT_BUFFER_LENGTH, text, args);
        va_end(args);

        if (requiredByteCount >= MAX_TEXT_BUFFER_LENGTH)
        {
            char *truncBuffer = buffers[index] + MAX_TEXT_BUFFER_LENGTH - 4;
            snprintf(truncBuffer, 4, "...");
        }

        index += 1;
        if (index >= MAX_TEXTFORMAT_BUFFERS) index = 0;
    }

    return currentBuffer;
}

static unsigned int fnvBytes(const unsigned char *d, int bytes)
{
    unsigned int h = 2166136261u;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static int checkMismatches = 0;
static int checkCount = 0;

static void checkResult(const char *name, const char *got, const char *ref)
{
    checkCount++;
    if (strcmp(got, ref) != 0)
    {
        int diffAt = 0;
        while (got[diffAt] != '\0' && ref[diffAt] != '\0' && got[diffAt] == ref[diffAt]) diffAt++;
        TraceLog(LOG_INFO, "FORMAT FAIL %s diffAt=%d gotLen=%d refLen=%d gotByte=%d refByte=%d",
                 name, diffAt, (int)strlen(got), (int)strlen(ref),
                 (unsigned char)got[diffAt], (unsigned char)ref[diffAt]);
        checkMismatches++;
    }
}

#define CHECK(name, ...) do { \
    const char *fmtGot = TextFormat(__VA_ARGS__); \
    const char *fmtRef = refTextFormat(__VA_ARGS__); \
    checkResult(name, fmtGot, fmtRef); \
} while (0)

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "text cpu probe");
    PSP_SetVsync(0);
    SetTargetFPS(0);

    Font font = GetFontDefault();

    // ------------------------------------------------------------------ TextFormat parity
    char big[1100];
    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';

    CHECK("empty", "%s", "");
    CHECK("literal", "hello world");
    CHECK("percent", "100%% done");
    CHECK("percent-int", "%%%d%%", 42);
    CHECK("d-zero", "%d", 0);
    CHECK("d-pos", "%d", 42);
    CHECK("d-neg", "%d", -42);
    CHECK("d-max", "%d", INT_MAX);
    CHECK("d-min", "%d", INT_MIN);
    CHECK("i-neg", "%i", -12345);
    CHECK("u-zero", "%u", 0u);
    CHECK("u-max", "%u", UINT_MAX);
    CHECK("x-val", "%x", 0x1234abcdu);
    CHECK("X-val", "%X", 0x1234abcdu);
    CHECK("x-zero", "%x", 0u);
    CHECK("x-max", "%x", UINT_MAX);
    CHECK("c-char", "%c", 'A');
    CHECK("s-basic", "%s", "abc");
    CHECK("s-empty", "%s", "");
    CHECK("s-null", "%s", (const char *)NULL);
    CHECK("s-two", "%s/%s", "dir/file", "name.txt");
    CHECK("s-prec", "%.3s", "abcdef");
    CHECK("s-width", "%10s", "abc");
    CHECK("s-left", "%-10s", "abc");
    CHECK("s-zero-width", "%010s", "abc");
    CHECK("w2", "%2i", 7);
    CHECK("w2-multi", "%2i", 123);
    CHECK("w02", "%02d", 7);
    CHECK("w05-neg", "%05d", -7);
    CHECK("w5", "%5d", -7);
    CHECK("w-left", "%-5d", 7);
    CHECK("w-left-zero", "%-05d", 7);
    CHECK("w-plus", "%+d", 7);
    CHECK("w-plus-neg", "%+d", -7);
    CHECK("w-space", "% d", 7);
    CHECK("w-plus-zero", "%+05d", 7);
    CHECK("w-plus-u", "%+u", 7u);
    CHECK("w-space-zero-d", "% 05d", 7);
    CHECK("w08x", "%08x", 0xabcu);
    CHECK("w08X-neg", "%08X", 0xfffffff0u);
    CHECK("hash-x", "%#x", 0xabcu);
    CHECK("prec-int", "%.4d", 7);
    CHECK("long-d", "%ld", 7L);
    CHECK("longlong-d", "%lld", 7LL);
    CHECK("float-f", "%f", 1.5);
    CHECK("float-2f", "%.2f", 1.5);
    CHECK("star-w", "%*d", 5, 7);
    CHECK("multi", "%d bunnies  mode %d  %d fps", 7000, 6, 60);
    CHECK("mixed", "text %d %s %u", -5, "ok", 12u);
    CHECK("five-d", "%d-%d-%d-%d-%d", 1, 2, 3, 4, 5);
    CHECK("big-string", "%s", big);
    CHECK("wide-int", "%1100d", 7);
    CHECK("trailing-pct", "abc%");

    const char *nullOut = TextFormat(NULL);
    checkResult("null-format", nullOut, "");
    checkResult("null-format-2", TextFormat(NULL), "");

    TraceLog(LOG_INFO, "FORMAT_CHECK cases=%d mismatches=%d %s",
             checkCount, checkMismatches, (checkMismatches == 0)? "PASS" : "FAIL");

    // ------------------------------------------------------------------ ImageDrawText smoke
    {
        Image img = GenImageColor(96, 32, BLACK);
        ImageDrawText(&img, "Hi!", 2, 2, 10, WHITE);
        unsigned int h = fnvBytes((const unsigned char *)img.data, img.width*img.height*4);
        int nonblack = 0;
        const unsigned char *p = (const unsigned char *)img.data;
        for (int i = 0; i < img.width*img.height; i++)
            if ((p[i*4] + p[i*4 + 1] + p[i*4 + 2]) > 30) nonblack++;
        UnloadImage(img);
        TraceLog(LOG_INFO, "IMAGE_TEXT hash=%08x nonblack=%d", h, nonblack);
    }

    // ------------------------------------------------------------------ microbench
    {
        const int N = 2000;
        volatile unsigned long long t0, t1;
        volatile int sinkI = 0;
        volatile float sinkF = 0.0f;
        volatile double sinkD = 0.0;

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < N; i++)
        {
            const char *s = TextFormat("text_stress frame %d  fps %d  size %d", i, 60, 12);
            sinkI += (unsigned char)s[0];
        }
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO textFormat3 us=%.3f", (double)(t1 - t0)/(double)N);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < N; i++)
        {
            const char *s = TextFormat("%2i FPS", i);
            sinkI += (unsigned char)s[0];
        }
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO textFormatFps us=%.3f", (double)(t1 - t0)/(double)N);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < N; i++)
        {
            const char *s = TextFormat("%s/%s", "host0:", "file.txt");
            sinkI += (unsigned char)s[0];
        }
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO textFormatStr us=%.3f", (double)(t1 - t0)/(double)N);

        BeginDrawing();
        ClearBackground(BLACK);
        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 1000; i++) DrawFPS(10, 10);
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        EndDrawing();
        TraceLog(LOG_INFO, "MICRO drawFps us=%.3f", (double)(t1 - t0)/1000.0);

        BeginDrawing();
        ClearBackground(BLACK);
        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 500; i++) DrawText("HUD", 10, 10, 10, WHITE);
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        EndDrawing();
        TraceLog(LOG_INFO, "MICRO drawText500 us=%.3f", (double)(t1 - t0)/500.0);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 20000; i++)
        {
            Vector2 m = MeasureTextEx(font, "HUD", 10.0f, 1.0f);
            sinkF += m.x;
        }
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO measureShort us=%.3f", (double)(t1 - t0)/20000.0);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 20000; i++) sinkI += GetGlyphIndex(font, 'A');
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO glyphIndex us=%.3f", (double)(t1 - t0)/20000.0);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 100000; i++) sinkI += GetFPS();
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO getFps us=%.3f", (double)(t1 - t0)/100000.0);

        t0 = (unsigned long long)sceKernelGetSystemTimeWide();
        for (int i = 0; i < 100000; i++) sinkD = GetTime();
        t1 = (unsigned long long)sceKernelGetSystemTimeWide();
        TraceLog(LOG_INFO, "MICRO getTime us=%.3f", (double)(t1 - t0)/100000.0);

        {
            volatile int64_t rawSink = 0;
            struct timespec ts;
            t0 = (unsigned long long)sceKernelGetSystemTimeWide();
            for (int i = 0; i < 100000; i++) rawSink = (int64_t)sceKernelGetSystemTimeWide();
            t1 = (unsigned long long)sceKernelGetSystemTimeWide();
            TraceLog(LOG_INFO, "MICRO rawSysTimeUs=%.3f", (double)(t1 - t0)/100000.0);

            t0 = (unsigned long long)sceKernelGetSystemTimeWide();
            for (int i = 0; i < 100000; i++) { clock_gettime(CLOCK_MONOTONIC, &ts); rawSink += ts.tv_nsec; }
            t1 = (unsigned long long)sceKernelGetSystemTimeWide();
            TraceLog(LOG_INFO, "MICRO rawClockGetTimeUs=%.3f", (double)(t1 - t0)/100000.0);
            sinkD += (double)rawSink;
        }

        TraceLog(LOG_INFO, "SINK i=%d f=%.1f d=%.6f", (int)sinkI, (double)sinkF, (double)sinkD);
    }

    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
