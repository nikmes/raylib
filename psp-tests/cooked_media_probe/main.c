/*
 * cooked_media_probe - P15-S3 (sprint 139) T3/T4/T5.
 *
 * Arms:
 *   A source-only fallback (WAV/TTF)
 *   B cooked-only via transparent LoadWave/LoadSound/LoadFontEx (source absent)
 *   C invalid siblings fail with zero handles (no source fallback)
 *   D explicit PSP_LoadCookedWave / PSP_LoadCookedFont
 *   E font size/coverage mismatch falls through to TTF
 *   F 50-cycle sound/font leak checks
 *   G raw vs cooked load times
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "raylib.h"
#include "rlgl.h"
#include "platforms/rlpsp_asset.h"

#ifndef PSP_COOKED_ASSETS
    #define PSP_COOKED_ASSETS 0
#endif

PSP_MODULE_INFO("cooked_media_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define ROOT "host0:/p15s3/"
#define SOUND_FRAMES 24384u
#define SOUND_PCM_FNV 0xccd8638fu
#define COIN_FRAMES 36160u
#define COIN_PCM_FNV 0x0935e146u
#define FONT_GLYPHS 95

static unsigned int fnvBytes(const unsigned char *p, int n)
{
    unsigned int h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

static unsigned int waveFnv(Wave w)
{
    if (!w.data) return 0;
    return fnvBytes((const unsigned char *)w.data, (int)(w.frameCount * w.channels * 2));
}

static unsigned int hashImage(Image img)
{
    unsigned int h = 2166136261u;
    const unsigned char *d = (const unsigned char *)img.data;
    int bytes = img.width * img.height * 4;
    for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}

static int nonBlack(Image img)
{
    const unsigned char *d = (const unsigned char *)img.data;
    int n = 0;
    for (int i = 0; i < img.width * img.height; i++)
        if ((d[i * 4] > 128) && (d[i * 4 + 1] > 128) && (d[i * 4 + 2] > 128)) n++;
    return n;
}

static unsigned int drawTextHash(Font f, int *nonblack)
{
    for (int fr = 0; fr < 4; fr++)
    {
        BeginDrawing();
            ClearBackground((Color){ 10, 20, 30, 255 });
            DrawTextEx(f, "The quick brown fox 0123456789", (Vector2){ 10.0f, 20.0f }, 32.0f, 1.0f, RAYWHITE);
            DrawTextEx(f, "jumps over the lazy dog! @#%&", (Vector2){ 10.0f, 64.0f }, 32.0f, 1.0f, RAYWHITE);
        EndDrawing();
    }
    Image img = LoadImageFromScreen();
    unsigned int h = img.data ? hashImage(img) : 0;
    if (nonblack && img.data) *nonblack = nonBlack(img);
    if (img.data) UnloadImage(img);
    return h;
}

static int heapUsed(void) { struct mallinfo mi = mallinfo(); return (int)mi.uordblks; }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    InitWindow(480, 272, "cooked media probe");
    SetTargetFPS(0);
    InitAudioDevice();
    int ok = 1;

    /* A: source-only fallback */
    {
        Wave w = LoadWave(ROOT "src/sound.wav");
        int aOk = (w.data != NULL) && (w.sampleRate == 44100) && (w.channels == 1);
        printf("PROBE A wave src frames=%u rate=%u bits=%u ch=%u %s\n",
               w.frameCount, w.sampleRate, w.sampleSize, w.channels, aOk? "PASS" : "FAIL");
        if (w.data) UnloadWave(w);
        Sound s = LoadSound(ROOT "src/sound.wav");
        int sOk = IsSoundValid(s);
        printf("PROBE A sound src valid=%d %s\n", sOk, sOk? "PASS" : "FAIL");
        if (sOk) UnloadSound(s);
        Font f = LoadFontEx(ROOT "src/KAISG.ttf", 32, NULL, 0);
        int fOk = (f.texture.id != 0) && (f.glyphCount > 0) && (f.baseSize == 32);
        printf("PROBE A font src id=%u base=%d glyphs=%d %s\n",
               f.texture.id, f.baseSize, f.glyphCount, fOk? "PASS" : "FAIL");
        if (f.texture.id) UnloadFont(f);
        ok &= aOk && sOk && fOk;
    }

    /* B: cooked-only transparent path */
    if (PSP_COOKED_ASSETS == 1)
    {
        Wave w = LoadWave(ROOT "cooked/sound.wav");
        unsigned int h = waveFnv(w);
        int wOk = (w.data != NULL) && (w.frameCount == SOUND_FRAMES) && (w.sampleRate == 44100) &&
                  (w.sampleSize == 16) && (w.channels == 1) && (h == SOUND_PCM_FNV);
        printf("PROBE B wave cooked frames=%u rate=%u bits=%u ch=%u fnv=%08x %s\n",
               w.frameCount, w.sampleRate, w.sampleSize, w.channels, h, wOk? "PASS" : "FAIL");
        if (w.data) UnloadWave(w);
        ok &= wOk;

        Wave cw = LoadWave(ROOT "cooked/coin.wav");
        unsigned int ch = waveFnv(cw);
        int cOk = (cw.data != NULL) && (cw.frameCount == COIN_FRAMES) && (cw.channels == 1) &&
                  (cw.sampleSize == 16) && (ch == COIN_PCM_FNV);
        printf("PROBE B wave coin frames=%u fnv=%08x %s\n", cw.frameCount, ch, cOk? "PASS" : "FAIL");
        if (cw.data) UnloadWave(cw);
        ok &= cOk;

        Sound s = LoadSound(ROOT "cooked/sound.wav");
        int sOk = IsSoundValid(s) && (s.frameCount > 0);
        if (sOk)
        {
            PlaySound(s);
            for (int fr = 0; fr < 60; fr++)
            {
                BeginDrawing();
                    ClearBackground(BLACK);
                EndDrawing();
            }
            StopSound(s);
            UnloadSound(s);
        }
        printf("PROBE B sound cooked valid=%d frames=%u %s\n", sOk, s.frameCount, sOk? "PASS" : "FAIL");
        ok &= sOk;

        Font f = LoadFontEx(ROOT "cooked/KAISG.ttf", 32, NULL, 0);
        int glyphsOk = (f.glyphCount == FONT_GLYPHS) && (f.glyphs != NULL) && (f.recs != NULL);
        if (glyphsOk)
        {
            for (int i = 0; i < f.glyphCount; i++)
            {
                if (f.glyphs[i].value != 32 + i) { glyphsOk = 0; break; }
                float x = f.recs[i].x, y = f.recs[i].y, rw = f.recs[i].width, rh = f.recs[i].height;
                if (x < 0 || y < 0 || rw < 0 || rh < 0 ||
                    x + rw > (float)f.texture.width || y + rh > (float)f.texture.height) { glyphsOk = 0; break; }
            }
        }
        Vector2 ts = MeasureTextEx(f, "The quick brown fox", 32.0f, 1.0f);
        int nb = 0;
        unsigned int fh = (f.texture.id != 0) ? drawTextHash(f, &nb) : 0;
        int fOk = (f.texture.id != 0) && (f.baseSize == 32) && (f.glyphPadding == 4) &&
                  glyphsOk && (ts.x > 0.0f) && (ts.y > 0.0f) && (nb > 100);
        printf("PROBE B font cooked id=%u %dx%d base=%d glyphs=%d pad=%d measure=%.1fx%.1f hash=%08x nonblack=%d %s\n",
               f.texture.id, f.texture.width, f.texture.height, f.baseSize, f.glyphCount, f.glyphPadding,
               ts.x, ts.y, fh, nb, fOk? "PASS" : "FAIL");
        ok &= fOk;
        if (f.texture.id) UnloadFont(f);
    }
    else
    {
        Wave w = LoadWave(ROOT "cooked/sound.wav");
        Font f = LoadFontEx(ROOT "cooked/KAISG.ttf", 32, NULL, 0);
        int skipOk = (w.data == NULL) && (f.texture.id == 0);
        printf("PROBE B switch=0 cooked-only unavailable %s SKIP\n", skipOk? "PASS" : "FAIL");
        if (w.data) UnloadWave(w);
        if (f.texture.id) UnloadFont(f);
        ok &= skipOk;
    }

    /* C: invalid siblings fail with zero handle, no fallback */
    if (PSP_COOKED_ASSETS == 1)
    {
        Font bad = LoadFontEx(ROOT "invalid/KAISG.ttf", 32, NULL, 0);
        int c1 = (bad.texture.id == 0) && (bad.recs == NULL) && (bad.glyphs == NULL);
        printf("PROBE C font invalid id=%u glyphs=%d %s\n", bad.texture.id, bad.glyphCount, c1? "PASS" : "FAIL");
        if (bad.texture.id) UnloadFont(bad);
        Wave bw = LoadWave(ROOT "invalid/sound.wav");
        int c2 = (bw.data == NULL);
        printf("PROBE C wave invalid data=%p %s\n", bw.data, c2? "PASS" : "FAIL");
        if (bw.data) UnloadWave(bw);
        ok &= c1 && c2;
    }
    else printf("PROBE C switch=0 invalid-sibling SKIP\n");

    /* D: explicit loaders */
    {
        Wave w = PSP_LoadCookedWave(ROOT "cooked/sound.wav.pspa");
        int dOk = (w.data != NULL) && (w.frameCount == SOUND_FRAMES) && (waveFnv(w) == SOUND_PCM_FNV);
        printf("PROBE D explicit wave frames=%u fnv=%08x %s\n", w.frameCount, waveFnv(w), dOk? "PASS" : "FAIL");
        if (w.data) UnloadWave(w);
        Font f = PSP_LoadCookedFont(ROOT "cooked/KAISG.ttf.pspa");
        int fOk = (f.texture.id != 0) && (f.baseSize == 32) && (f.glyphCount == FONT_GLYPHS);
        printf("PROBE D explicit font id=%u base=%d glyphs=%d %s\n",
               f.texture.id, f.baseSize, f.glyphCount, fOk? "PASS" : "FAIL");
        if (f.texture.id) UnloadFont(f);
        ok &= dOk && fOk;
    }

    /* E: size and coverage mismatch fall through to TTF */
    {
        Font f24 = LoadFontEx(ROOT "both/KAISG.ttf", 24, NULL, 0);
        int e1 = (f24.texture.id != 0) && (f24.baseSize == 24) && (f24.glyphCount > 0);
        printf("PROBE E size-mismatch fallback id=%u base=%d glyphs=%d %s\n",
               f24.texture.id, f24.baseSize, f24.glyphCount, e1? "PASS" : "FAIL");
        if (f24.texture.id) UnloadFont(f24);
        int cp = 233;
        Font fe = LoadFontEx(ROOT "both/KAISG.ttf", 32, &cp, 1);
        int e2 = (fe.texture.id != 0) && (fe.baseSize == 32) && (fe.glyphCount == 1) &&
                 (fe.glyphs != NULL) && (fe.glyphs[0].value == 233);
        printf("PROBE E coverage-mismatch fallback id=%u base=%d glyphs=%d %s\n",
               fe.texture.id, fe.baseSize, fe.glyphCount, e2? "PASS" : "FAIL");
        if (fe.texture.id) UnloadFont(fe);
        ok &= e1 && e2;
    }

    /* F: 50-cycle leak checks */
    if (PSP_COOKED_ASSETS == 1)
    {
        int res0 = 0, ev0 = 0, rel0 = 0, fail0 = 0;
        PSP_GetResidencyStats(&res0, &ev0, &rel0, &fail0);
        SetTraceLogLevel(LOG_WARNING);
        int h0 = heapUsed();
        int eOk = 1;
        for (int i = 0; i < 50; i++)
        {
            Wave w = LoadWave(ROOT "cooked/sound.wav");
            if (!w.data) eOk = 0;
            if (w.data) UnloadWave(w);
        }
        int dWave = heapUsed() - h0;
        int h1 = heapUsed();
        for (int i = 0; i < 50; i++)
        {
            Font f = LoadFontEx(ROOT "cooked/KAISG.ttf", 32, NULL, 0);
            if (f.texture.id == 0) eOk = 0;
            if (f.texture.id) UnloadFont(f);
        }
        int dFont = heapUsed() - h1;
        int res1 = 0, ev1 = 0, rel1 = 0, fail1 = 0;
        PSP_GetResidencyStats(&res1, &ev1, &rel1, &fail1);
        int leakOk = (dWave <= 1024) && (dWave >= -1024) && (dFont <= 1024) && (dFont >= -1024);
        printf("PROBE F cycles=50 waveDelta=%d fontDelta=%d resident=%d->%d %s\n",
               dWave, dFont, res0, res1, (eOk && leakOk)? "PASS" : "FAIL");
        ok &= eOk && leakOk;
        SetTraceLogLevel(LOG_INFO);
    }
    else printf("PROBE F switch=0 leak cycles SKIP\n");

    /* G: raw vs cooked load times */
    {
        SetTraceLogLevel(LOG_WARNING);
        long long t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++) { Wave w = LoadWave(ROOT "src/sound.wav"); if (w.data) UnloadWave(w); }
        long long wRaw = (sceKernelGetSystemTimeWide() - t0) / 5;
        long long wCooked = -1;
        if (PSP_COOKED_ASSETS == 1)
        {
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Wave w = LoadWave(ROOT "cooked/sound.wav"); if (w.data) UnloadWave(w); }
            wCooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        }

        t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++) { Sound s = LoadSound(ROOT "src/sound.wav"); if (IsSoundValid(s)) UnloadSound(s); }
        long long sRaw = (sceKernelGetSystemTimeWide() - t0) / 5;
        long long sCooked = -1;
        if (PSP_COOKED_ASSETS == 1)
        {
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Sound s = LoadSound(ROOT "cooked/sound.wav"); if (IsSoundValid(s)) UnloadSound(s); }
            sCooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        }

        t0 = sceKernelGetSystemTimeWide();
        for (int i = 0; i < 5; i++) { Font f = LoadFontEx(ROOT "src/KAISG.ttf", 32, NULL, 0); if (f.texture.id) UnloadFont(f); }
        long long fRaw = (sceKernelGetSystemTimeWide() - t0) / 5;
        long long fCooked = -1;
        if (PSP_COOKED_ASSETS == 1)
        {
            t0 = sceKernelGetSystemTimeWide();
            for (int i = 0; i < 5; i++) { Font f = LoadFontEx(ROOT "cooked/KAISG.ttf", 32, NULL, 0); if (f.texture.id) UnloadFont(f); }
            fCooked = (sceKernelGetSystemTimeWide() - t0) / 5;
        }
        printf("PROBE G wave raw=%lldus cooked=%lldus\n", wRaw, wCooked);
        printf("PROBE G sound raw=%lldus cooked=%lldus\n", sRaw, sCooked);
        printf("PROBE G font raw=%lldus cooked=%lldus\n", fRaw, fCooked);
        SetTraceLogLevel(LOG_INFO);
    }

    /* leave a cooked-font text frame for visual capture */
    {
        Font show = LoadFontEx((PSP_COOKED_ASSETS == 1)? ROOT "cooked/KAISG.ttf" : ROOT "src/KAISG.ttf", 32, NULL, 0);
        for (int f = 0; f < 2; f++)
        {
            BeginDrawing();
                ClearBackground((Color){ 10, 20, 30, 255 });
                if (show.texture.id)
                {
                    DrawTextEx(show, "The quick brown fox 0123456789", (Vector2){ 10.0f, 60.0f }, 32.0f, 1.0f, RAYWHITE);
                    DrawTextEx(show, "jumps over the lazy dog! @#%&", (Vector2){ 10.0f, 110.0f }, 32.0f, 1.0f, RAYWHITE);
                }
            EndDrawing();
        }
        /* keep the final-frame font/texture resident until the host resets the module */
    }

    printf("COOKED_MEDIA_PROBE %s (switch=%d)\n", ok? "PASS" : "FAIL", PSP_COOKED_ASSETS);
    TraceLog(LOG_INFO, "DONE");
    sceKernelSleepThread();
    return 0;
}
