/**********************************************************************************************
*
*   raudio_psp - PSP miniaudio backend
*
*   Included by src/raudio.c under PLATFORM_PSP.
*   P9-S1 installed the silent sink; P9-S2 drives one regular 1024-frame channel with two
*   alternating aligned PCM buffers and an explicit cache writeback before each output call.
*
**********************************************************************************************/

#include <limits.h>
#include <pspaudio.h>
#include <pspthreadman.h>
#include <psputils.h>
#include <stdint.h>
#include <string.h>

// P14-S5 T2: block depth. At 1024 frames (23 ms at 44.1 kHz) a worker wakeup 40 ms late
// drains the channel; 2048 (46 ms) covers that without touching the mixing path.
#ifndef PSP_AUDIO_BLOCK_FRAMES
    #define PSP_AUDIO_BLOCK_FRAMES 1024
#endif
#define RAUDIO_PSP_FRAMES PSP_AUDIO_BLOCK_FRAMES
#define RAUDIO_PSP_CHANNEL_FRAMES PSP_AUDIO_SAMPLE_ALIGN(RAUDIO_PSP_FRAMES)

static int16_t raudioPspPcm[2][RAUDIO_PSP_FRAMES*2] __attribute__((aligned(64)));
static int raudioPspPcmIndex = 0;
static int raudioPspChannel = -1;

static unsigned int raudioPspCallbacks = 0;
static unsigned int raudioPspErrors = 0;
static SceInt64 raudioPspFirstWrite = 0;
static SceInt64 raudioPspLastWrite = 0;
static SceUID raudioPspThreadId = -1;
static int raudioPspRestMin = INT_MAX;
static int raudioPspRestMax = 0;
static unsigned int raudioPspUnderruns = 0;

// P14-S5 T0: the counter above cannot tell a real starvation from the boundary case of a
// blocking design (the channel drains exactly as the worker refills it). Log every event
// with the gap since the previous submit so the difference is visible.
#ifndef PSP_AUDIO_UNDERRUN_LOG
    #define PSP_AUDIO_UNDERRUN_LOG 0
#endif
#ifndef PSP_AUDIO_STALL_MS
    #define PSP_AUDIO_STALL_MS 0
#endif
// P14-S5 T2b: raise the device worker at its first callback instead of after two slow gaps.
// 0 keeps the adaptive rule; a value is a PSP priority (lower number = higher priority).
#ifndef PSP_AUDIO_WORKER_PRIO
    #define PSP_AUDIO_WORKER_PRIO 0
#endif
static unsigned long long raudioPspFirstWriteUs = 0;

// P14-S6: where the callback time goes. The mixer runs in the same device thread as the
// write; timing them separately says whether to make the mix cheaper or move it.
#if (PSP_AUDIO_PROFILE == 1)
unsigned long long raudioPspMixUs = 0, raudioPspMixMaxUs = 0;
unsigned int raudioPspMixCount = 0;
unsigned long long raudioPspWriteUs = 0, raudioPspWriteMaxUs = 0;

unsigned long long raudioPspReadUs = 0, raudioPspReadMaxUs = 0;
unsigned long long raudioPspMixFnUs = 0, raudioPspMixFnMaxUs = 0;
unsigned long long raudioPspReadStreamUs = 0, raudioPspReadStreamMaxUs = 0;
unsigned long long raudioPspReadStaticUs = 0, raudioPspReadStaticMaxUs = 0;
unsigned int raudioPspReadStreamCalls = 0, raudioPspReadStaticCalls = 0;

// Wall time around a callback on a low-priority worker is mostly preemption, so also read
// the thread's own run clocks: that is the CPU the mix actually costs.
unsigned long long raudioPspMixCpuUs = 0, raudioPspMixCpuMaxUs = 0;

static unsigned long long raudioPspThreadRunClocks(void)
{
    SceKernelThreadRunStatus status;
    memset(&status, 0, sizeof(status));
    status.size = sizeof(status);
    if (raudioPspThreadId < 0) return 0;
    if (sceKernelReferThreadRunStatus(raudioPspThreadId, &status) != 0) return 0;
    return ((unsigned long long)status.runClocks.hi << 32) | status.runClocks.low;
}

void raudioPspMixCpuProbe(unsigned long long us)
{
    raudioPspMixCpuUs += us;
    if (us > raudioPspMixCpuMaxUs) raudioPspMixCpuMaxUs = us;
}

unsigned int raudioPspReadFastCalls = 0;
unsigned int raudioPspReadSlowCalls = 0;
#endif

static float raudioPspSampleToFloat(ma_format format, const void *sample)
{
    switch (format)
    {
        case ma_format_u8: return ((float)*(const ma_uint8 *)sample - 128.0f)*(1.0f/128.0f);
        case ma_format_s16: return (float)*(const short *)sample*(1.0f/32768.0f);
        case ma_format_f32: return *(const float *)sample;
        default: return 0.0f;
    }
}

// P14-S6: miniaudio's converter runs every stage through a function pointer per frame, which
// costs about a microsecond per output frame on Allegrex even when the conversion is the
// identity. Buffers that need no rate change (identity, mono->stereo, s16/u8->f32) are
// converted here in one tight loop; everything else returns 0xFFFFFFFF and keeps the generic
// converter, so pitch shifting and resampling still work.
static ma_uint32 raudioPspReadFast(AudioBuffer *audioBuffer, float *framesOut, ma_uint32 frameCount)
{
    ma_format formatIn = audioBuffer->converter.formatIn;
    ma_uint32 channelsIn = audioBuffer->converter.channelsIn;
    ma_uint32 rateIn = audioBuffer->converter.resampler.sampleRateIn;
    ma_uint32 rateOut = audioBuffer->converter.resampler.sampleRateOut;

    ma_uint32 channelsOut = audioBuffer->converter.channelsOut;

    if (channelsOut != AUDIO_DEVICE_CHANNELS) return 0xFFFFFFFFu;

    if (rateIn != rateOut) return 0xFFFFFFFFu;

    if ((formatIn != ma_format_f32) && (formatIn != ma_format_s16) && (formatIn != ma_format_u8)) return 0xFFFFFFFFu;

    // Mono at the device rate: the sample is duplicated into both channels.
    if (channelsIn == 1)
    {
        ma_uint8 raw[2048];
        ma_uint32 frameSize = ma_get_bytes_per_frame(formatIn, 1);
        ma_uint32 want = frameCount;
        if (want*frameSize > sizeof(raw)) want = (ma_uint32)(sizeof(raw)/frameSize);

        ma_uint32 gotMono = ReadAudioBufferFramesInInternalFormat(audioBuffer, raw, want);

        for (ma_uint32 i = 0; i < gotMono; i++)
        {
            float v = raudioPspSampleToFloat(formatIn, raw + i*frameSize);
            framesOut[i*AUDIO_DEVICE_CHANNELS] = v;
            framesOut[i*AUDIO_DEVICE_CHANNELS + 1] = v;
        }

        if (gotMono < frameCount)
        {
            memset(framesOut + gotMono*AUDIO_DEVICE_CHANNELS, 0, (frameCount - gotMono)*AUDIO_DEVICE_CHANNELS*sizeof(float));
            if (audioBuffer->usage != AUDIO_BUFFER_USAGE_STATIC) gotMono = frameCount;
        }

#if defined(PLATFORM_PSP) && (PSP_AUDIO_PROFILE == 1)
        raudioPspReadFastCalls++;
#endif
        return gotMono;
    }

    if (channelsIn != AUDIO_DEVICE_CHANNELS) return 0xFFFFFFFFu;

    ma_uint32 got = 0;

    if (formatIn == AUDIO_DEVICE_FORMAT)
    {
        got = ReadAudioBufferFramesInInternalFormat(audioBuffer, framesOut, frameCount);
    }
    else
    {
        float scratch[1024];
        ma_uint32 want = frameCount;
        if (want > 1024/AUDIO_DEVICE_CHANNELS) want = 1024/AUDIO_DEVICE_CHANNELS;

        got = ReadAudioBufferFramesInInternalFormat(audioBuffer, scratch, want);

        if (formatIn == ma_format_s16)
        {
            const short *in = (const short *)scratch;
            for (ma_uint32 i = 0; i < got*AUDIO_DEVICE_CHANNELS; i++) framesOut[i] = (float)in[i]*(1.0f/32768.0f);
        }
        else
        {
            const unsigned char *in = (const unsigned char *)scratch;
            for (ma_uint32 i = 0; i < got*AUDIO_DEVICE_CHANNELS; i++) framesOut[i] = ((float)in[i] - 128.0f)*(1.0f/128.0f);
        }
    }

    if (got < frameCount)
    {
        memset(framesOut + got*AUDIO_DEVICE_CHANNELS, 0, (frameCount - got)*AUDIO_DEVICE_CHANNELS*sizeof(float));
        if (audioBuffer->usage != AUDIO_BUFFER_USAGE_STATIC) got = frameCount;
    }

#if defined(PLATFORM_PSP) && (PSP_AUDIO_PROFILE == 1)
    raudioPspReadFastCalls++;
#endif
    return got;
}

#if (PSP_AUDIO_PROFILE == 1)

void raudioPspReadProbe(unsigned long long us)
{
    raudioPspReadUs += us;
    if (us > raudioPspReadMaxUs) raudioPspReadMaxUs = us;
}

void raudioPspReadProbeClass(int isStream, unsigned long long us)
{
    if (isStream)
    {
        raudioPspReadStreamUs += us;
        raudioPspReadStreamCalls++;
        if (us > raudioPspReadStreamMaxUs) raudioPspReadStreamMaxUs = us;
    }
    else
    {
        raudioPspReadStaticUs += us;
        raudioPspReadStaticCalls++;
        if (us > raudioPspReadStaticMaxUs) raudioPspReadStaticMaxUs = us;
    }
}

void raudioPspMixFnProbe(unsigned long long us)
{
    raudioPspMixFnUs += us;
    if (us > raudioPspMixFnMaxUs) raudioPspMixFnMaxUs = us;
}

void raudioPspMixProbe(unsigned long long us)
{
    raudioPspMixUs += us;
    if (us > raudioPspMixMaxUs) raudioPspMixMaxUs = us;
    raudioPspMixCount++;
}
#endif
static int raudioPspHighPriority = 0;
static int raudioPspSlowGaps = 0;
static SceInt64 raudioPspPrevWrite = 0;
static SceInt64 raudioPspMaxGap = 0;

static ma_result OnPspContextInit(ma_context *context, const ma_context_config *config, ma_backend_callbacks *callbacks)
{
    (void)context;
    (void)config;
    (void)callbacks;
    return MA_SUCCESS;
}

static ma_result OnPspContextUninit(ma_context *context)
{
    (void)context;
    return MA_SUCCESS;
}

static ma_result OnPspDeviceInit(ma_device *device, const ma_device_config *config, ma_device_descriptor *playback, ma_device_descriptor *capture)
{
    (void)device;
    (void)config;
    (void)capture;

    playback->format = ma_format_s16;
    playback->channels = 2;
    playback->sampleRate = 44100;
    playback->periodSizeInFrames = RAUDIO_PSP_FRAMES;
    playback->periodCount = 2;

    return MA_SUCCESS;
}

static ma_result OnPspDeviceStart(ma_device *device)
{
    (void)device;

    if (raudioPspChannel < 0)
    {
        int channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, RAUDIO_PSP_CHANNEL_FRAMES, PSP_AUDIO_FORMAT_STEREO);
        if (channel < 0)
        {
            TRACELOG(LOG_ERROR, "AUDIO: sceAudioChReserve failed 0x%08X", (unsigned int)channel);
            return MA_ERROR;
        }

        raudioPspChannel = channel;
        raudioPspCallbacks = 0;
        raudioPspErrors = 0;
        raudioPspFirstWrite = 0;
        raudioPspLastWrite = 0;
        raudioPspRestMin = INT_MAX;
        raudioPspRestMax = 0;
        raudioPspUnderruns = 0;
        raudioPspHighPriority = 0;
        raudioPspSlowGaps = 0;
        raudioPspPrevWrite = 0;
        raudioPspMaxGap = 0;
        TRACELOG(LOG_INFO, "AUDIO: PSP channel=%d frames=%d", raudioPspChannel, RAUDIO_PSP_FRAMES);
    }

    return MA_SUCCESS;
}

static ma_result OnPspDeviceStop(ma_device *device)
{
    (void)device;
    return MA_SUCCESS;
}

static ma_result OnPspDeviceUninit(ma_device *device)
{
    (void)device;

    if (raudioPspChannel >= 0)
    {
        int result = sceAudioChRelease(raudioPspChannel);
        if (result < 0) TRACELOG(LOG_WARNING, "AUDIO: sceAudioChRelease failed 0x%08X", (unsigned int)result);
        raudioPspChannel = -1;
    }

    return MA_SUCCESS;
}

static ma_result OnPspDeviceWrite(ma_device *device, const void *frames, ma_uint32 frameCount, ma_uint32 *framesWritten)
{
    (void)device;

    if (framesWritten != NULL) *framesWritten = 0;
    if ((frames == NULL) || (frameCount == 0)) return MA_SUCCESS;
    if (raudioPspChannel < 0) return MA_ERROR;

    SceInt64 now = sceKernelGetSystemTimeWide();
    SceInt64 writeGap = (raudioPspPrevWrite != 0)? (now - raudioPspPrevWrite) : 0;
    if (writeGap > raudioPspMaxGap) raudioPspMaxGap = writeGap;
    raudioPspPrevWrite = now;

    if (raudioPspCallbacks == 0)
    {
#if (PSP_AUDIO_WORKER_PRIO > 0)
        sceKernelChangeThreadPriority(sceKernelGetThreadId(), PSP_AUDIO_WORKER_PRIO);
        raudioPspHighPriority = 1;
        TRACELOG(LOG_INFO, "AUDIO: worker pinned to 0x%02X at first callback", PSP_AUDIO_WORKER_PRIO);
#endif
        raudioPspFirstWrite = now;
        raudioPspFirstWriteUs = (unsigned long long)now;
        raudioPspThreadId = sceKernelGetThreadId();
    }

    const int16_t *source = (const int16_t *)frames;
    ma_uint32 remaining = frameCount;
    ma_uint32 written = 0;

    while (remaining > 0)
    {
        ma_uint32 blockFrames = (remaining > RAUDIO_PSP_FRAMES)? RAUDIO_PSP_FRAMES : remaining;
        int16_t *destination = raudioPspPcm[raudioPspPcmIndex];

        memcpy(destination, source, blockFrames*2*sizeof(int16_t));

        // The channel is reserved for a full block; zero-fill a short tail so stale
        // samples are never played back.
        if (blockFrames < RAUDIO_PSP_FRAMES)
        {
            memset(destination + blockFrames*2, 0, (RAUDIO_PSP_FRAMES - blockFrames)*2*sizeof(int16_t));
        }

        sceKernelDcacheWritebackRange(destination, RAUDIO_PSP_FRAMES*2*sizeof(int16_t));

        if (raudioPspCallbacks > 0)
        {
#if (PSP_AUDIO_STALL_MS > 0)
            // Mutation: the stall must precede the rest-length read, or it cannot trip the
            // counter — an early version injected it after the read and read zero.
            if (raudioPspCallbacks == 500)
            {
                sceKernelDelayThread(PSP_AUDIO_STALL_MS*1000);
                TRACELOG(LOG_INFO, "AUDIO: injected %d ms stall at callback 500", PSP_AUDIO_STALL_MS);
            }
#endif
            int preRest = sceAudioGetChannelRestLength(raudioPspChannel);
            if (preRest == 0)
            {
                raudioPspUnderruns++;
#if PSP_AUDIO_UNDERRUN_LOG
                {
                    unsigned long long t = (raudioPspFirstWriteUs != 0)?
                        (unsigned long long)((now - (SceInt64)raudioPspFirstWriteUs)/1000) : 0;
                    TRACELOG(LOG_INFO, "AUDIO: underrun #%u t=%llums gap=%lldus block=%u rest=%d prio=%s",
                             raudioPspUnderruns, t, (long long)writeGap, blockFrames, preRest,
                             raudioPspHighPriority? "0x1E" : "default");
                }
#endif
            }


            // miniaudio creates this worker at PSP priority 60, below the 0x20 game thread.
            // At 60 fps the block pacing is ~23 ms and the frame gaps are enough. A frame
            // longer than one block pushes the gap to ~33 ms and starves the worker; raise
            // it above the frame loop only after two consecutive slow gaps, so a single
            // load hitch does not raise a 60 fps workload. One-way: once raised it stays, so
            // 60 fps and slow scenes each keep their correct policy.
            if (writeGap > 28000) raudioPspSlowGaps++;
            else raudioPspSlowGaps = 0;

            if (!raudioPspHighPriority && (raudioPspSlowGaps >= 2))
            {
                sceKernelChangeThreadPriority(raudioPspThreadId, 0x1E);
                raudioPspHighPriority = 1;
                raudioPspSlowGaps = 0;
                TRACELOG(LOG_INFO, "AUDIO: PSP worker raised to 0x1E (gap=%lld us)", (long long)writeGap);
            }
        }

        int result = sceAudioOutputPannedBlocking(raudioPspChannel, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, destination);
        if (result < 0)
        {
            raudioPspErrors++;
            if (raudioPspErrors == 1) TRACELOG(LOG_ERROR, "AUDIO: sceAudioOutputPannedBlocking failed 0x%08X", (unsigned int)result);
            if (framesWritten != NULL) *framesWritten = written;
            return MA_ERROR;
        }

        int rest = sceAudioGetChannelRestLength(raudioPspChannel);
        if (rest >= 0)
        {
            if (rest < raudioPspRestMin) raudioPspRestMin = rest;
            if (rest > raudioPspRestMax) raudioPspRestMax = rest;
        }

        raudioPspCallbacks++;
#if (PSP_AUDIO_PROFILE == 1)
        {
            unsigned long long end = (unsigned long long)sceKernelGetSystemTimeWide();
            unsigned long long dur = end - (unsigned long long)now;
            raudioPspWriteUs += dur;
            if (dur > raudioPspWriteMaxUs) raudioPspWriteMaxUs = dur;
        }
#endif
        raudioPspLastWrite = (SceInt64)sceKernelGetSystemTimeWide();
        raudioPspPcmIndex ^= 1;

        source += blockFrames*2;
        remaining -= blockFrames;
        written += blockFrames;
    }

    if (framesWritten != NULL) *framesWritten = written;
    return MA_SUCCESS;
}

static ma_backend_callbacks raudioPspBackend = {
    OnPspContextInit,
    OnPspContextUninit,
    NULL,
    NULL,
    OnPspDeviceInit,
    OnPspDeviceUninit,
    OnPspDeviceStart,
    OnPspDeviceStop,
    NULL,
    OnPspDeviceWrite,
    NULL,
    NULL,
    NULL
};

const ma_backend_callbacks *raudio_psp_get_backend_callbacks(void)
{
    return &raudioPspBackend;
}

void raudio_psp_log_stats(void)
{
    if (raudioPspCallbacks == 0)
    {
        TRACELOG(LOG_WARNING, "AUDIO: PSP output saw no writes (errors=%u)", raudioPspErrors);
        return;
    }

    SceKernelThreadRunStatus status;
    memset(&status, 0, sizeof(status));
    status.size = sizeof(status);

    unsigned long long runClocks = 0;
    if (raudioPspThreadId >= 0 && sceKernelReferThreadRunStatus(raudioPspThreadId, &status) == 0)
    {
        runClocks = ((unsigned long long)status.runClocks.hi << 32) | status.runClocks.low;
    }

    SceInt64 elapsed = raudioPspLastWrite - raudioPspFirstWrite;
    unsigned int callbacksPerSec = (elapsed > 0)? (unsigned int)(((unsigned long long)raudioPspCallbacks * 1000000ULL) / (unsigned long long)elapsed) : 0;

    if (raudioPspRestMin == INT_MAX) raudioPspRestMin = 0;

    TRACELOG(LOG_INFO, "AUDIO: PSP callbacks=%u callbacks_per_sec=%u rest_min=%d rest_max=%d underruns=%u max_gap_us=%lld errors=%u runClocks=%llu elapsed_us=%lld",
             raudioPspCallbacks, callbacksPerSec, raudioPspRestMin, raudioPspRestMax, raudioPspUnderruns,
             (long long)raudioPspMaxGap, raudioPspErrors, runClocks, (long long)elapsed);

#if (PSP_AUDIO_PROFILE == 1)
    TRACELOG(LOG_INFO, "AUDIO: mixfn avg=%lluus max=%lluus | read avg=%lluus max=%lluus",
             raudioPspMixFnUs/(raudioPspMixCount? raudioPspMixCount : 1), raudioPspMixFnMaxUs,
             raudioPspReadUs/(raudioPspMixCount? raudioPspMixCount : 1), raudioPspReadMaxUs);
    TRACELOG(LOG_INFO, "AUDIO: read stream avg=%lluus max=%lluus n=%u | static avg=%lluus max=%lluus n=%u",
             raudioPspReadStreamUs/(raudioPspReadStreamCalls? raudioPspReadStreamCalls : 1), raudioPspReadStreamMaxUs, raudioPspReadStreamCalls,
             raudioPspReadStaticUs/(raudioPspReadStaticCalls? raudioPspReadStaticCalls : 1), raudioPspReadStaticMaxUs, raudioPspReadStaticCalls);
    TRACELOG(LOG_INFO, "AUDIO: readfast hits=%u slow=%u",
             raudioPspReadFastCalls, raudioPspReadSlowCalls);
    TRACELOG(LOG_INFO, "AUDIO: mixcpu avg=%lluus max=%lluus total=%llums n=%u",
             raudioPspMixCpuUs/(raudioPspMixCount? raudioPspMixCount : 1), raudioPspMixCpuMaxUs,
             raudioPspMixCpuUs/1000, raudioPspMixCount);
    TRACELOG(LOG_INFO, "AUDIO: mix avg=%lluus max=%lluus n=%u | write avg=%lluus max=%lluus",
             raudioPspMixUs/(raudioPspMixCount? raudioPspMixCount : 1), raudioPspMixMaxUs, raudioPspMixCount,
             raudioPspWriteUs/(raudioPspCallbacks? raudioPspCallbacks : 1), raudioPspWriteMaxUs);
#endif
}

/* P10-S25 T4: the music decoder, moved here so raudio.c carries call sites only. It needs
   AUDIO, the upload helper and the codec libraries, which this textual include can see. */

typedef struct PspMusicDecoder PspMusicDecoder;
struct PspMusicDecoder {
    Music music;
    SceUID thread;
    volatile int stop;
    unsigned int pcmFrames;
    unsigned char *pcm;
    PspMusicDecoder *next;
};
static PspMusicDecoder *pspMusicDecoders = NULL;
static bool PspMusicDecoderExists(Music music);
static void PspMusicDecoderSync(Music music);
static void PspMusicDecoderCreate(Music music);
static void PspMusicDecoderDestroy(Music music);

#if defined(PLATFORM_PSP)
// Decode/synthesise ahead of the mixer without holding AUDIO.System.lock on the main thread.
static int PspMusicDecoderThread(SceSize args, void *argp)
{
    (void)args;
    PspMusicDecoder *decoder = *(PspMusicDecoder **)argp;
    Music *music = &decoder->music;

    while (!decoder->stop)
    {
        if ((music->stream.buffer == NULL) || !music->stream.buffer->playing)
        {
            sceKernelDelayThread(5000);
            continue;
        }

        ma_mutex_lock(&AUDIO.System.lock);
        bool freeSubBuffer = music->stream.buffer->isSubBufferProcessed[0] || music->stream.buffer->isSubBufferProcessed[1];
        ma_mutex_unlock(&AUDIO.System.lock);

        if (!freeSubBuffer)
        {
            sceKernelDelayThread(2000);
            continue;
        }

        unsigned int frames = 0;

        if (music->ctxType == MUSIC_AUDIO_OGG)
        {
            frames = (unsigned int)stb_vorbis_get_samples_short_interleaved((stb_vorbis *)music->ctxData,
                music->stream.channels, (short *)decoder->pcm,
                (int)(decoder->pcmFrames*music->stream.channels));
        }
#if SUPPORT_FILEFORMAT_WAV
        else if (music->ctxType == MUSIC_AUDIO_WAV)
        {
            drwav *wav = (drwav *)music->ctxData;
            if (music->stream.sampleSize == 16)
            {
                frames = (unsigned int)drwav_read_pcm_frames_s16(wav, decoder->pcmFrames, (drwav_int16 *)decoder->pcm);
            }
            else
            {
                frames = (unsigned int)drwav_read_pcm_frames(wav, decoder->pcmFrames, decoder->pcm);
            }
        }
#endif
#if SUPPORT_FILEFORMAT_MP3
        else if (music->ctxType == MUSIC_AUDIO_MP3)
        {
            frames = (unsigned int)drmp3_read_pcm_frames_f32((drmp3 *)music->ctxData,
                decoder->pcmFrames, (float *)decoder->pcm);
        }
#endif
#if SUPPORT_FILEFORMAT_QOA
        else if (music->ctxType == MUSIC_AUDIO_QOA)
        {
            // qoaplay_decode() loops to the first frame at EOF and always fills the request
            frames = qoaplay_decode((qoaplay_desc *)music->ctxData, (float *)decoder->pcm, (int)decoder->pcmFrames);
        }
#endif
#if SUPPORT_FILEFORMAT_XM
        else if (music->ctxType == MUSIC_MODULE_XM)
        {
            if (music->stream.sampleSize == 32) jar_xm_generate_samples((jar_xm_context_t *)music->ctxData, (float *)decoder->pcm, decoder->pcmFrames);
            else if (music->stream.sampleSize == 16) jar_xm_generate_samples_16bit((jar_xm_context_t *)music->ctxData, (short *)decoder->pcm, decoder->pcmFrames);
            else jar_xm_generate_samples_8bit((jar_xm_context_t *)music->ctxData, (char *)decoder->pcm, decoder->pcmFrames);
            frames = decoder->pcmFrames;
        }
#endif
#if SUPPORT_FILEFORMAT_MOD
        else if (music->ctxType == MUSIC_MODULE_MOD)
        {
            jar_mod_fillbuffer((jar_mod_context_t *)music->ctxData, (short *)decoder->pcm, decoder->pcmFrames, 0);
            frames = decoder->pcmFrames;
        }
#endif

        if (frames == 0)
        {
            if (music->looping)
            {
                if (music->ctxType == MUSIC_AUDIO_OGG) stb_vorbis_seek_start((stb_vorbis *)music->ctxData);
#if SUPPORT_FILEFORMAT_WAV
                else if (music->ctxType == MUSIC_AUDIO_WAV) drwav_seek_to_first_pcm_frame((drwav *)music->ctxData);
#endif
#if SUPPORT_FILEFORMAT_MP3
                else if (music->ctxType == MUSIC_AUDIO_MP3) drmp3_seek_to_start_of_stream((drmp3 *)music->ctxData);
#endif
                continue;
            }

            // Non-looping: once the queued sub-buffers drain, stop like UpdateMusicStream does
            ma_mutex_lock(&AUDIO.System.lock);
            bool drained = music->stream.buffer->isSubBufferProcessed[0] && music->stream.buffer->isSubBufferProcessed[1];
            if (drained)
            {
                music->stream.buffer->playing = false;
                music->stream.buffer->frameCursorPos = 0;
                music->stream.buffer->framesProcessed = 0;
            }
            ma_mutex_unlock(&AUDIO.System.lock);

            sceKernelDelayThread(5000);
            continue;
        }

        ma_mutex_lock(&AUDIO.System.lock);
        UpdateAudioStreamInLockedState(music->stream, decoder->pcm, (int)frames);
        ma_mutex_unlock(&AUDIO.System.lock);
    }

    return 0;
}

static bool PspMusicDecoderExists(Music music)
{
    for (PspMusicDecoder *decoder = pspMusicDecoders; decoder != NULL; decoder = decoder->next)
    {
        if (decoder->music.stream.buffer == music.stream.buffer) return true;
    }

    return false;
}

// Keep the decoder thread's view of user-editable fields (looping) current
static void PspMusicDecoderSync(Music music)
{
    for (PspMusicDecoder *decoder = pspMusicDecoders; decoder != NULL; decoder = decoder->next)
    {
        if (decoder->music.stream.buffer == music.stream.buffer) { decoder->music = music; return; }
    }
}

static void PspMusicDecoderCreate(Music music)
{
    if (music.stream.buffer == NULL) return;
    if ((music.ctxType != MUSIC_AUDIO_OGG) && (music.ctxType != MUSIC_AUDIO_WAV) &&
        (music.ctxType != MUSIC_AUDIO_MP3) && (music.ctxType != MUSIC_AUDIO_QOA) &&
        (music.ctxType != MUSIC_MODULE_XM) && (music.ctxType != MUSIC_MODULE_MOD)) return;

    PspMusicDecoder *decoder = (PspMusicDecoder *)RL_CALLOC(1, sizeof(PspMusicDecoder));
    if (decoder == NULL) return;

    decoder->music = music;
    decoder->pcmFrames = music.stream.buffer->sizeInFrames/2;
    size_t pcmBytes = decoder->pcmFrames*music.stream.channels*(music.stream.sampleSize/8);

    decoder->pcm = (unsigned char *)RL_CALLOC(1, pcmBytes);
    decoder->thread = sceKernelCreateThread("music_decoder", PspMusicDecoderThread, 0x40, 0x10000, PSP_THREAD_ATTR_VFPU, NULL);

    if ((decoder->pcm == NULL) || (decoder->thread < 0))
    {
        TRACELOG(LOG_WARNING, "AUDIO: PSP music decoder thread could not start");
        if (decoder->pcm != NULL) RL_FREE(decoder->pcm);
        if (decoder->thread >= 0) sceKernelDeleteThread(decoder->thread);
        RL_FREE(decoder);
        return;
    }

    decoder->next = pspMusicDecoders;
    pspMusicDecoders = decoder;
    sceKernelStartThread(decoder->thread, sizeof(decoder), &decoder);
    TRACELOG(LOG_INFO, "AUDIO: PSP music decoder thread started (%u frames x %u ch/%u bit)",
        decoder->pcmFrames, music.stream.channels, music.stream.sampleSize);
}

static void PspMusicDecoderDestroy(Music music)
{
    PspMusicDecoder **link = &pspMusicDecoders;

    while (*link != NULL)
    {
        PspMusicDecoder *decoder = *link;

        if (decoder->music.stream.buffer == music.stream.buffer)
        {
            *link = decoder->next;
            decoder->stop = 1;
            sceKernelWaitThreadEnd(decoder->thread, NULL);
            sceKernelDeleteThread(decoder->thread);
            RL_FREE(decoder->pcm);
            RL_FREE(decoder);
            return;
        }

        link = &decoder->next;
    }
}
#endif
