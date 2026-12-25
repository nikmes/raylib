/*******************************************************************************************
*
*   raylib [audio] example - spectrum visualizer — PSP port (P13-S11)
*
*   Ported from examples/audio/audio_spectrum_visualizer.c.
*   480x272 direct (the upstream draws full-screen bars; no layout to preserve).
*   G9 shader-policy rewrite: the CPU FFT in the sample is kept (Cooley-Tukey,
*   Blackman window, dB mapping, smoothing, 44-row history); the fft.fs shader,
*   the 800x450 rtBufferA (cannot fit: pad 1024x512; 5650 colour 524,288 B +
*   depth 524,288 B, peak over the budget) and the 512x1 FFT texture are
*   dropped. The bars are drawn with DrawRectangle: the shader's 512 bins
*   (cellWidth 1.5625, barWidth 0.5625 at 800x450) are folded in pairs into
*   256 one-pixel bars at 1.875 px pitch on the 480-wide screen (white
*   background, black bars rising from the bottom) — fidelity note.
*   Audio: LoadWave("resources/country_6s.mp3") (a 6 s excerpt from the start
*   of the unchanged examples/audio/resources/country.mp3, same encoding:
*   ffmpeg -i country.mp3 -t 6 -c copy; the full 93.60 s track decodes to
*   33 MB stereo f32 + 8.3 MB mono s16 = ~41 MB peak, impossible on Lane A),
*   WaveFormat(44100, 16, 1), AudioStream playback via IsAudioStreamProcessed
*   / UpdateAudioStream for audible output, CloseAudioDevice stats line.
*   Determinism: the FFT window advances 735 samples/frame (44100/60) from the
*   wave independently of the real-time stream refills; GetTime() ->
*   frame/60; tapback 0.01 fixed. Heap 8192 KB covers the excerpt decode
*   (~2.8 MB peak). Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "raymath.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MONO                           1
#define SAMPLE_RATE                    44100
#define SAMPLE_RATE_F                  44100.0f
#define FFT_WINDOW_SIZE                1024
#define BUFFER_SIZE                    512
#define PER_SAMPLE_BIT_DEPTH           16
#define AUDIO_STREAM_RING_BUFFER_SIZE  (FFT_WINDOW_SIZE*2)
#define EFFECTIVE_SAMPLE_RATE          (SAMPLE_RATE_F*0.5f)
#define WINDOW_TIME                    ((double)FFT_WINDOW_SIZE/(double)EFFECTIVE_SAMPLE_RATE)
#define FFT_HISTORICAL_SMOOTHING_DUR   2.0f
#define MIN_DECIBELS                   (-100.0f)
#define MAX_DECIBELS                   (-30.0f)
#define INVERSE_DECIBEL_RANGE          (1.0f/(MAX_DECIBELS - MIN_DECIBELS))
#define DB_TO_LINEAR_SCALE             (20.0f/2.302585092994046f)
#define SMOOTHING_TIME_CONSTANT        0.8f
#define UNUSED_CHANNEL                 0.0f
#define FFT_STEP                       (SAMPLE_RATE/60)      // 735 samples/frame
#define NUM_BARS                       (BUFFER_SIZE/2)       // 256 one-pixel bars

PSP_MODULE_INFO("audio_spectrum_visualizer", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(8192);

typedef struct FFTComplex { float real, imaginary; } FFTComplex;

typedef struct FFTData {
    FFTComplex *spectrum;
    FFTComplex *workBuffer;
    float *prevMagnitudes;
    float (*fftHistory)[BUFFER_SIZE];
    int fftHistoryLen;
    int historyPos;
    double lastFftTime;
    float tapbackPos;
} FFTData;

static void CaptureFrame(FFTData *fftData, const float *audioSamples, double frameTime);
static void CooleyTukeyFFTSlow(FFTComplex *spectrum, int n);

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [audio] example - spectrum visualizer");

    InitAudioDevice();
    SetAudioStreamBufferSizeDefault(AUDIO_STREAM_RING_BUFFER_SIZE);

    Wave wave = LoadWave("resources/country_6s.mp3");
    WaveFormat(&wave, SAMPLE_RATE, PER_SAMPLE_BIT_DEPTH, MONO);

    AudioStream audioStream = LoadAudioStream(SAMPLE_RATE, PER_SAMPLE_BIT_DEPTH, MONO);
    PlayAudioStream(audioStream);

    int fftHistoryLen = (int)ceilf(FFT_HISTORICAL_SMOOTHING_DUR/WINDOW_TIME) + 1;

    FFTData fft = {
        .spectrum = RL_CALLOC(sizeof(FFTComplex), FFT_WINDOW_SIZE),
        .workBuffer = RL_CALLOC(sizeof(FFTComplex), FFT_WINDOW_SIZE),
        .prevMagnitudes = RL_CALLOC(BUFFER_SIZE, sizeof(float)),
        .fftHistory = RL_CALLOC(fftHistoryLen, sizeof(float[BUFFER_SIZE])),
        .fftHistoryLen = fftHistoryLen,
        .historyPos = 0,
        .lastFftTime = 0.0,
        .tapbackPos = 0.01f
    };

    TraceLog(LOG_INFO, "SPECTRUM wave %u frames %i Hz %i bit %i ch history %i",
             wave.frameCount, wave.sampleRate, wave.sampleSize, wave.channels, fft.fftHistoryLen);

    unsigned int streamCursor = 0;          // real-time stream feed (audible)
    unsigned int visCursor = 0;             // deterministic FFT cursor (capture)
    const short *wavPCM16 = (const short *)wave.data;   // mono after WaveFormat

    static short chunkSamples[AUDIO_STREAM_RING_BUFFER_SIZE];
    static short visWindow[FFT_WINDOW_SIZE];
    static float audioSamples[FFT_WINDOW_SIZE];

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        // Feed the AudioStream for real-time playback (upstream path)
        while (IsAudioStreamProcessed(audioStream))
        {
            for (int i = 0; i < AUDIO_STREAM_RING_BUFFER_SIZE; i++)
            {
                short v = wavPCM16[streamCursor];
                chunkSamples[i] = v;
                if (++streamCursor >= wave.frameCount) streamCursor = 0;
            }
            UpdateAudioStream(audioStream, chunkSamples, AUDIO_STREAM_RING_BUFFER_SIZE);
        }

        // Deterministic FFT input: advance the 1024-sample window by 735 samples
        // (44100/60) per frame regardless of stream refill timing.
        memmove(visWindow, visWindow + FFT_STEP, (FFT_WINDOW_SIZE - FFT_STEP)*sizeof(short));
        for (int i = 0; i < FFT_STEP; i++)
        {
            visWindow[FFT_WINDOW_SIZE - FFT_STEP + i] = wavPCM16[visCursor];
            if (++visCursor >= wave.frameCount) visCursor = 0;
        }
        for (int i = 0; i < FFT_WINDOW_SIZE; i++) audioSamples[i] = (float)visWindow[i]/32767.0f;

        CaptureFrame(&fft, audioSamples, (double)frame/60.0);

        // Latest history row (tapback 0.01 -> framesSinceTapback 0)
        float framesSinceTapback = floorf((float)(fft.tapbackPos/WINDOW_TIME));
        framesSinceTapback = Clamp(framesSinceTapback, 0.0f, (float)(fft.fftHistoryLen - 1));
        int historyPosition = (fft.historyPos - 1 - (int)framesSinceTapback)%fft.fftHistoryLen;
        if (historyPosition < 0) historyPosition += fft.fftHistoryLen;
        const float *amplitude = fft.fftHistory[historyPosition];

        BeginDrawing();
            ClearBackground(RAYWHITE);

            // Spectrum bars: 512 FFT bins folded in pairs into 256 1-px bars
            for (int bar = 0; bar < NUM_BARS; bar++)
            {
                float amp = amplitude[bar*2];
                if (amplitude[bar*2 + 1] > amp) amp = amplitude[bar*2 + 1];
                int h = (int)(amp*(float)screenHeight);
                if (h <= 0) continue;
                if (h > screenHeight) h = screenHeight;
                int x = (int)((float)bar*(float)screenWidth/(float)NUM_BARS);
                DrawRectangle(x, screenHeight - h, 1, h, BLACK);
            }
        EndDrawing();

        if (((frame + 1)%60) == 0)
        {
            float peak = 0.0f;
            for (int i = 0; i < BUFFER_SIZE; i++) if (amplitude[i] > peak) peak = amplitude[i];
            TraceLog(LOG_INFO, "FRAME %i peak %.3f fps %i", frame + 1, peak, GetFPS());
        }
    }

    // De-Initialization
    UnloadAudioStream(audioStream);
    UnloadWave(wave);
    CloseAudioDevice();

    RL_FREE(fft.spectrum);
    RL_FREE(fft.workBuffer);
    RL_FREE(fft.prevMagnitudes);
    RL_FREE(fft.fftHistory);

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

// Cooley–Tukey FFT https://en.wikipedia.org/wiki/Cooley%E2%80%93Tukey_FFT_algorithm
static void CooleyTukeyFFTSlow(FFTComplex *spectrum, int n)
{
    int j = 0;
    for (int i = 1; i < n - 1; i++)
    {
        int bit = n >> 1;
        while (j >= bit)
        {
            j -= bit;
            bit >>= 1;
        }
        j += bit;
        if (i < j)
        {
            FFTComplex temp = spectrum[i];
            spectrum[i] = spectrum[j];
            spectrum[j] = temp;
        }
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        float angle = -2.0f*PI/len;
        FFTComplex twiddleUnit = { cosf(angle), sinf(angle) };
        for (int i = 0; i < n; i += len)
        {
            FFTComplex twiddleCurrent = { 1.0f, 0.0f };
            for (int j = 0; j < len/2; j++)
            {
                FFTComplex even = spectrum[i + j];
                FFTComplex odd = spectrum[i + j + len/2];
                FFTComplex twiddledOdd = {
                    odd.real*twiddleCurrent.real - odd.imaginary*twiddleCurrent.imaginary,
                    odd.real*twiddleCurrent.imaginary + odd.imaginary*twiddleCurrent.real
                };

                spectrum[i + j].real = even.real + twiddledOdd.real;
                spectrum[i + j].imaginary = even.imaginary + twiddledOdd.imaginary;
                spectrum[i + j + len/2].real = even.real - twiddledOdd.real;
                spectrum[i + j + len/2].imaginary = even.imaginary - twiddledOdd.imaginary;

                float twiddleRealNext = twiddleCurrent.real*twiddleUnit.real - twiddleCurrent.imaginary*twiddleUnit.imaginary;
                twiddleCurrent.imaginary = twiddleCurrent.real*twiddleUnit.imaginary + twiddleCurrent.imaginary*twiddleUnit.real;
                twiddleCurrent.real = twiddleRealNext;
            }
        }
    }
}

static void CaptureFrame(FFTData *fftData, const float *audioSamples, double frameTime)
{
    for (int i = 0; i < FFT_WINDOW_SIZE; i++)
    {
        float x = (2.0f*PI*i)/(FFT_WINDOW_SIZE - 1.0f);
        float blackmanWeight  = 0.42f - 0.5f*cosf(x) + 0.08f*cosf(2.0f*x); // Blackman window
        fftData->workBuffer[i].real = audioSamples[i]*blackmanWeight;
        fftData->workBuffer[i].imaginary = 0.0f;
    }

    CooleyTukeyFFTSlow(fftData->workBuffer, FFT_WINDOW_SIZE);
    memcpy(fftData->spectrum, fftData->workBuffer, sizeof(FFTComplex)*FFT_WINDOW_SIZE);

    float smoothedSpectrum[BUFFER_SIZE];

    for (int bin = 0; bin < BUFFER_SIZE; bin++)
    {
        float re = fftData->workBuffer[bin].real;
        float im = fftData->workBuffer[bin].imaginary;
        float linearMagnitude = sqrtf(re*re + im*im)/FFT_WINDOW_SIZE;

        float smoothedMagnitude = SMOOTHING_TIME_CONSTANT*fftData->prevMagnitudes[bin] + (1.0f - SMOOTHING_TIME_CONSTANT)*linearMagnitude;
        fftData->prevMagnitudes[bin] = smoothedMagnitude;

        float db = logf(fmaxf(smoothedMagnitude, 1e-40f))*DB_TO_LINEAR_SCALE;
        float normalized = (db - MIN_DECIBELS)*INVERSE_DECIBEL_RANGE;
        smoothedSpectrum[bin] = Clamp(normalized, 0.0f, 1.0f);
    }

    fftData->lastFftTime = frameTime;
    memcpy(fftData->fftHistory[fftData->historyPos], smoothedSpectrum, sizeof(smoothedSpectrum));
    fftData->historyPos = (fftData->historyPos + 1)%fftData->fftHistoryLen;
}
