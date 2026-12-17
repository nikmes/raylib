/**********************************************************************************************
*
*   raudio_meaudio - PSP audio backend on libmeaudio (S14 / P9-S9)
*
*   Included by src/raudio.c only when PSP_AUDIO_MEAUDIO is defined. It replaces
*   the miniaudio device/mixer and the PspMusicDecoder sink: the library owns the
*   single sceAudio channel, the voices, the PCM streams and the ME mixer.
*
*   Kept: raylib's public API, its decoders, Sound/Music/AudioStream layout.
*   Removed on this arm: the miniaudio device, OnSendAudioDataToDevice,
*   MixAudioFrames and the music sub-buffer sink.
*
**********************************************************************************************/

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <pspkernel.h>
#include <pspthreadman.h>

#define ME_ADAPTER_STREAM_MIN 1024u
#define ME_ADAPTER_STREAM_MAX 32768u

/* Declared later in raudio.c; the adapter is included before them. */
void TrackAudioBuffer(AudioBuffer *buffer);
void UntrackAudioBuffer(AudioBuffer *buffer);

static me_audio *g_meAudio = NULL;
static float g_masterVolume = 1.0f;

/* Keep the bridge entry points pulled from the self-contained libraylib.a when
 * an application links raylib without separate -Wl,-u flags. */
extern void meLibOnProcess(void);
extern void meLibHandler(void);
__attribute__((used)) void (*const raudioMeEntryPoints[])(void) = {
    meLibOnProcess,
    meLibHandler
};

/* Private test/evidence hook (not in raylib.h): lets audio_smoke read the
 * library scope snapshot for the hardware pan A/B without a second audio API. */
me_audio *raudio_meaudio_debug_handle(void) { return g_meAudio; }
static unsigned int g_streamWrites = 0;
static unsigned int g_streamFrames = 0;

#define ME_ADAPTER_MAX_VOICES 16
#define ME_PI 3.14159265358979323846f

static SceUID g_meAdapterMutex = -1;

int raudioMeMutexInit(ma_mutex *m)
{
    (void)m;
    if (g_meAdapterMutex < 0)
        g_meAdapterMutex = sceKernelCreateSema("raudio_meaudio", 0, 1, 1, NULL);
    return (g_meAdapterMutex < 0)? MA_ERROR : MA_SUCCESS;
}

int raudioMeMutexUninit(ma_mutex *m)
{
    (void)m;
    if (g_meAdapterMutex >= 0)
    {
        sceKernelDeleteSema(g_meAdapterMutex);
        g_meAdapterMutex = -1;
    }
    return MA_SUCCESS;
}

int raudioMeMutexLock(ma_mutex *m)
{
    (void)m;
    if (g_meAdapterMutex >= 0) sceKernelWaitSema(g_meAdapterMutex, 1, NULL);
    return MA_SUCCESS;
}

int raudioMeMutexUnlock(ma_mutex *m)
{
    (void)m;
    if (g_meAdapterMutex >= 0) sceKernelSignalSema(g_meAdapterMutex, 1);
    return MA_SUCCESS;
}

/* PspMusicDecoder: the feeder thread decodes ahead of the main thread and
 * writes into the library stream, mirroring the CPU arm's decoder. */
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

static int PspMusicDecoderThread(SceSize args, void *argp)
{
    (void)args;
    PspMusicDecoder *decoder = *(PspMusicDecoder **)argp;
    Music *music = &decoder->music;

    while (!decoder->stop)
    {
        bool playing = false;
        bool freeSubBuffer = false;

        if (music->stream.buffer == NULL)
        {
            sceKernelDelayThread(5000);
            continue;
        }

        ma_mutex_lock(&AUDIO.System.lock);
        playing = music->stream.buffer->playing;
        if (playing && music->stream.buffer->streamReady && g_meAudio != NULL)
        {
            me_stream_info info;
            memset(&info, 0, sizeof(info));
            info.struct_size = (uint32_t)sizeof(info);
            if (me_stream_status(g_meAudio, music->stream.buffer->stream, &info) == ME_AUDIO_OK)
            {
                freeSubBuffer = info.free_frames >= (music->stream.buffer->sizeInFrames/2u);
                music->stream.buffer->isSubBufferProcessed[0] = freeSubBuffer;
                music->stream.buffer->isSubBufferProcessed[1] = freeSubBuffer;
            }
        }
        ma_mutex_unlock(&AUDIO.System.lock);

        if (!playing)
        {
            sceKernelDelayThread(5000);
            continue;
        }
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

            ma_mutex_lock(&AUDIO.System.lock);
            bool drained = false;
            if ((music->stream.buffer != NULL) && music->stream.buffer->streamReady && g_meAudio != NULL)
            {
                me_stream_info info;
                memset(&info, 0, sizeof(info));
                info.struct_size = (uint32_t)sizeof(info);
                if (me_stream_status(g_meAudio, music->stream.buffer->stream, &info) == ME_AUDIO_OK)
                    drained = (info.queued_frames == 0);
            }
            if (drained && music->stream.buffer != NULL)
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

static void PspMusicDecoderSync(Music music)
{
    for (PspMusicDecoder *decoder = pspMusicDecoders; decoder != NULL; decoder = decoder->next)
    {
        if (decoder->music.stream.buffer == music.stream.buffer) { decoder->music = music; return; }
    }
}

static void PspMusicDecoderCreate(Music music)
{
    if (music.stream.buffer == NULL || g_meAudio == NULL) return;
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

static void PspMusicDecoderDestroyAll(void)
{
    while (pspMusicDecoders != NULL)
    {
        PspMusicDecoder *decoder = pspMusicDecoders;
        pspMusicDecoders = decoder->next;
        decoder->stop = 1;
        sceKernelWaitThreadEnd(decoder->thread, NULL);
        sceKernelDeleteThread(decoder->thread);
        RL_FREE(decoder->pcm);
        RL_FREE(decoder);
    }
}

static void raudio_psp_log_stats(void) { }

static int16_t me_f32_to_s16(float v)
{
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)lrintf(v*32767.0f);
}

static int16_t me_u8_to_s16(unsigned char v)
{
    return (int16_t)(((int)v - 128) << 8);
}

/* Convert one frame of the caller's format to interleaved stereo S16. */
static void me_frame_to_s16(const unsigned char *src, unsigned int channels,
                            unsigned int sampleSize, int16_t out[2])
{
    if (sampleSize == 8)
    {
        out[0] = me_u8_to_s16(src[0]);
        out[1] = (channels > 1u)? me_u8_to_s16(src[1]) : out[0];
    }
    else if (sampleSize == 16)
    {
        const int16_t *s = (const int16_t *)src;
        out[0] = s[0];
        out[1] = (channels > 1u)? s[1] : s[0];
    }
    else
    {
        const float *f = (const float *)src;
        out[0] = me_f32_to_s16(f[0]);
        out[1] = (channels > 1u)? me_f32_to_s16(f[1]) : out[0];
    }
}

static void me_frame_to_f32(const unsigned char *src, unsigned int channels,
                            unsigned int sampleSize, float out[2])
{
    if (sampleSize == 8)
    {
        out[0] = ((float)src[0] - 128.0f)/128.0f;
        out[1] = (channels > 1u)? (((float)src[1] - 128.0f)/128.0f) : out[0];
    }
    else if (sampleSize == 16)
    {
        const int16_t *s = (const int16_t *)src;
        out[0] = (float)s[0]/32768.0f;
        out[1] = (channels > 1u)? ((float)s[1]/32768.0f) : out[0];
    }
    else
    {
        const float *f = (const float *)src;
        out[0] = f[0];
        out[1] = (channels > 1u)? f[1] : f[0];
    }
}

static unsigned int me_bytes_per_frame(unsigned int channels, unsigned int sampleSize)
{
    return channels*(sampleSize/8u);
}

/* raylib pan is linear; libmeaudio is equal-power. Translate exactly so centre
 * is 0.5/0.5 per channel, not 0.707/0.707. */
static void me_params(const AudioBuffer *b, int32_t *gainQ15, int32_t *panQ15,
                      uint32_t *stepQ16)
{
    float volume = b->volume;
    float pan = b->pan;
    float left, right, theta, gain, rate, step;

    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;

    left = volume*(1.0f - pan)*0.5f;
    right = volume*(1.0f + pan)*0.5f;
    theta = atan2f(right, left);
    gain = sqrtf(left*left + right*right);

    *gainQ15 = (int32_t)lrintf(gain*32767.0f);
    *panQ15 = (int32_t)lrintf((4.0f*theta/ME_PI - 1.0f)*32767.0f);
    if (*gainQ15 < 0) *gainQ15 = 0;
    if (*gainQ15 > 32767) *gainQ15 = 32767;
    if (*panQ15 < -32768) *panQ15 = -32768;
    if (*panQ15 > 32767) *panQ15 = 32767;

    rate = (b->meRate != 0u)? (float)b->meRate : 44100.0f;
    step = (rate/44100.0f)*b->pitch*65536.0f;
    if (step < 16384.0f) step = 16384.0f;
    if (step > 262144.0f) step = 262144.0f;
    *stepQ16 = (uint32_t)step;
}

static void me_apply_params(AudioBuffer *b)
{
    int32_t gain, pan;
    uint32_t step;

    if (b == NULL) return;
    me_params(b, &gain, &pan, &step);

    if (b->streamReady)
    {
        (void)me_stream_set_gain(g_meAudio, b->stream, gain);
        (void)me_stream_set_pan(g_meAudio, b->stream, pan);
        (void)me_stream_set_pitch(g_meAudio, b->stream, (int32_t)step);
    }
    for (int i = 0; i < b->voiceCount; i++)
    {
        (void)me_voice_set_gain(g_meAudio, b->voices[i], gain);
        (void)me_voice_set_pan(g_meAudio, b->voices[i], pan);
        (void)me_voice_set_pitch(g_meAudio, b->voices[i], (int32_t)step);
    }
}

#define ME_ADAPTER_MAX_MIXED_PROCESSORS 16

static SceUID g_mixedTapLock = -1;
static AudioCallback g_mixedTapFns[ME_ADAPTER_MAX_MIXED_PROCESSORS];
static unsigned int g_mixedTapCount;
static unsigned int g_mixedTapOverflow;

static void me_mixed_lock_take(void)
{
    if (g_mixedTapLock >= 0) sceKernelWaitSema(g_mixedTapLock, 1, NULL);
}

static void me_mixed_lock_give(void)
{
    if (g_mixedTapLock >= 0) sceKernelSignalSema(g_mixedTapLock, 1);
}

static void me_mixed_output_tap(void *user, int16_t *pcm, uint32_t frames,
                                uint32_t channels, uint32_t sample_rate)
{
    AudioCallback fns[ME_ADAPTER_MAX_MIXED_PROCESSORS];
    unsigned int count;
    uint32_t off = 0;

    (void)user;
    (void)sample_rate;
    if (pcm == NULL || frames == 0u || channels != 2u) return;

    me_mixed_lock_take();
    count = g_mixedTapCount;
    for (unsigned int i = 0; i < count; i++) fns[i] = g_mixedTapFns[i];
    me_mixed_lock_give();
    if (count == 0u) return;

    while (off < frames)
    {
        uint32_t chunk = frames - off;
        if (chunk > 256u) chunk = 256u;
        float fb[256*2];
        const uint32_t ns = chunk*2u;
        const uint32_t base = off*2u;

        for (uint32_t i = 0; i < ns; i++) fb[i] = (float)pcm[base + i]/32768.0f;
        for (unsigned int i = 0; i < count; i++)
        {
            if (fns[i] != NULL) fns[i](fb, (unsigned int)chunk);
        }
        for (uint32_t i = 0; i < ns; i++) pcm[base + i] = me_f32_to_s16(fb[i]);
        off += chunk;
    }
}

static void me_mixed_refresh(void)
{
    AudioCallback snaps[ME_ADAPTER_MAX_MIXED_PROCESSORS];
    unsigned int count = 0;
    unsigned int overflow = 0;

    ma_mutex_lock(&AUDIO.System.lock);
    for (rAudioProcessor *p = AUDIO.mixedProcessor; p != NULL; p = p->next)
    {
        if (count < ME_ADAPTER_MAX_MIXED_PROCESSORS) snaps[count++] = p->process;
        else overflow = 1u;
    }
    ma_mutex_unlock(&AUDIO.System.lock);

    me_mixed_lock_take();
    for (unsigned int i = 0; i < count; i++) g_mixedTapFns[i] = snaps[i];
    g_mixedTapCount = count;
    g_mixedTapOverflow = overflow;
    me_mixed_lock_give();
    if (overflow) TRACELOG(LOG_WARNING, "AUDIO: mixed processor chain truncated to %u", ME_ADAPTER_MAX_MIXED_PROCESSORS);

    if (g_meAudio != NULL)
        (void)me_audio_set_output_tap(g_meAudio, (count != 0u)? me_mixed_output_tap : NULL, NULL);
}

void raudioMeMixedProcessorsChanged(void)
{
    if (g_meAudio == NULL || g_mixedTapLock < 0) return;
    me_mixed_refresh();
}

typedef struct StreamFeeder StreamFeeder;
struct StreamFeeder {
    AudioBuffer *buffer;
    unsigned int channels;
    unsigned int sampleSize;
    unsigned int sampleRate;
    unsigned int frames;
    unsigned char *raw;
    SceUID thread;
    volatile int stop;
    StreamFeeder *next;
};

static StreamFeeder *streamFeeders = NULL;

static void StreamFeederDestroy(AudioBuffer *buffer)
{
    StreamFeeder **link = &streamFeeders;

    while (*link != NULL)
    {
        StreamFeeder *feeder = *link;
        if (feeder->buffer == buffer)
        {
            *link = feeder->next;
            feeder->stop = 1;
            sceKernelWaitThreadEnd(feeder->thread, NULL);
            sceKernelDeleteThread(feeder->thread);
            RL_FREE(feeder->raw);
            RL_FREE(feeder);
            return;
        }
        link = &feeder->next;
    }
}

static void StreamFeederDestroyAll(void)
{
    while (streamFeeders != NULL)
    {
        StreamFeeder *feeder = streamFeeders;
        streamFeeders = feeder->next;
        feeder->stop = 1;
        sceKernelWaitThreadEnd(feeder->thread, NULL);
        sceKernelDeleteThread(feeder->thread);
        RL_FREE(feeder->raw);
        RL_FREE(feeder);
    }
}

static int StreamFeederThread(SceSize args, void *argp)
{
    StreamFeeder *feeder = *(StreamFeeder **)argp;
    (void)args;

    while (!feeder->stop)
    {
        AudioCallback cb = NULL;
        int ready = 0;

        ma_mutex_lock(&AUDIO.System.lock);
        if (!feeder->stop && feeder->buffer != NULL && feeder->buffer->streamReady &&
            g_meAudio != NULL)
        {
            cb = feeder->buffer->callback;
            if (cb != NULL && feeder->buffer->playing && !feeder->buffer->paused)
            {
                me_stream_info info;
                memset(&info, 0, sizeof(info));
                info.struct_size = (uint32_t)sizeof(info);
                if (me_stream_status(g_meAudio, feeder->buffer->stream, &info) == ME_AUDIO_OK &&
                    info.free_frames >= (feeder->buffer->sizeInFrames/2u))
                    ready = 1;
            }
        }
        ma_mutex_unlock(&AUDIO.System.lock);

        if (!ready)
        {
            sceKernelDelayThread(3000);
            continue;
        }

        cb(feeder->raw, feeder->frames);

        ma_mutex_lock(&AUDIO.System.lock);
        if (!feeder->stop && feeder->buffer != NULL && feeder->buffer->streamReady &&
            feeder->buffer->callback != NULL)
        {
            AudioStream st;
            memset(&st, 0, sizeof(st));
            st.buffer = feeder->buffer;
            st.processor = feeder->buffer->processor;
            st.sampleRate = feeder->sampleRate;
            st.sampleSize = feeder->sampleSize;
            st.channels = feeder->channels;
            UpdateAudioStreamInLockedState(st, feeder->raw, (int)feeder->frames);
        }
        ma_mutex_unlock(&AUDIO.System.lock);
    }
    return 0;
}

static void StreamFeederCreate(AudioStream stream)
{
    StreamFeeder *feeder;
    unsigned int bpf;
    size_t rawBytes;

    if (stream.buffer == NULL || !stream.buffer->streamReady || g_meAudio == NULL) return;
    for (feeder = streamFeeders; feeder != NULL; feeder = feeder->next)
        if (feeder->buffer == stream.buffer) return;

    feeder = (StreamFeeder *)RL_CALLOC(1, sizeof(StreamFeeder));
    if (feeder == NULL) return;
    feeder->buffer = stream.buffer;
    feeder->channels = (stream.channels != 0u)? stream.channels : 2u;
    feeder->sampleSize = (stream.sampleSize != 0u)? stream.sampleSize : 16u;
    feeder->sampleRate = (stream.sampleRate != 0u)? stream.sampleRate : 44100u;
    feeder->frames = stream.buffer->sizeInFrames/2u;
    if (feeder->frames < 1u) feeder->frames = 1u;
    bpf = me_bytes_per_frame(feeder->channels, feeder->sampleSize);
    rawBytes = (size_t)feeder->frames*bpf;
    feeder->raw = (unsigned char *)RL_CALLOC(1, rawBytes);
    feeder->thread = sceKernelCreateThread("stream_feeder", StreamFeederThread, 0x40,
                                           0x10000, PSP_THREAD_ATTR_VFPU, NULL);
    if (feeder->raw == NULL || feeder->thread < 0)
    {
        TRACELOG(LOG_WARNING, "AUDIO: stream feeder could not start");
        if (feeder->raw != NULL) RL_FREE(feeder->raw);
        if (feeder->thread >= 0) sceKernelDeleteThread(feeder->thread);
        RL_FREE(feeder);
        return;
    }
    feeder->next = streamFeeders;
    streamFeeders = feeder;
    sceKernelStartThread(feeder->thread, sizeof(feeder), &feeder);
    TRACELOG(LOG_INFO, "AUDIO: stream feeder thread started (%u frames x %u ch/%u bit)",
             feeder->frames, feeder->channels, feeder->sampleSize);
}

void raudioMeStreamCallbackChanged(AudioStream stream)
{
    AudioCallback cb;

    if (stream.buffer == NULL) return;
    ma_mutex_lock(&AUDIO.System.lock);
    cb = stream.buffer->callback;
    ma_mutex_unlock(&AUDIO.System.lock);
    if (cb != NULL) StreamFeederCreate(stream);
    else StreamFeederDestroy(stream.buffer);
}

static bool me_upload_static(AudioBuffer *b)
{
    int16_t *pcm;
    me_pcm_desc desc;
    me_asset asset = 0;
    unsigned int channels;
    unsigned int frames;

    if (b->assetReady) return true;
    if (b->data == NULL || b->sizeInFrames == 0u) return false;

    channels = (b->meChannels != 0u)? b->meChannels : 2u;
    frames = b->sizeInFrames;
    pcm = (int16_t *)RL_CALLOC((size_t)frames*channels, sizeof(int16_t));
    if (pcm == NULL) return false;

    {
        const float *src = (const float *)b->data;
        for (unsigned int i = 0; i < frames; i++)
        {
            for (unsigned int c = 0; c < channels; c++)
                pcm[i*channels + c] = me_f32_to_s16(src[i*channels + c]);
        }
    }

    memset(&desc, 0, sizeof(desc));
    desc.struct_size = (uint32_t)sizeof(desc);
    desc.data = pcm;
    desc.frames = frames;
    desc.sample_rate = b->meRate? b->meRate : 44100u;
    desc.channels = channels;
    desc.format = ME_AUDIO_FORMAT_S16;

    if (me_asset_upload_desc(g_meAudio, &desc, &asset) != ME_AUDIO_OK)
    {
        RL_FREE(pcm);
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio asset upload failed");
        return false;
    }
    RL_FREE(pcm);
    b->asset = asset;
    b->assetReady = true;
    return true;
}

static void me_drop_stale_voices(AudioBuffer *b)
{
    int out = 0;
    for (int i = 0; i < b->voiceCount; i++)
    {
        me_voice_info info;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        if (me_voice_status(g_meAudio, b->voices[i], &info) == ME_AUDIO_OK)
            b->voices[out++] = b->voices[i];
    }
    b->voiceCount = out;
}

/*----------------------------------------------------------------------------------
 * Device lifecycle
 *---------------------------------------------------------------------------------*/
void InitAudioDevice(void)
{
    me_audio_config cfg;

    if (AUDIO.System.isReady) return;

    memset(&cfg, 0, sizeof(cfg));
    cfg.struct_size = (uint32_t)sizeof(cfg);
    cfg.backend = ME_AUDIO_BACKEND_AUTO;
    cfg.block_frames = 0;

    if (me_audio_open(&cfg, &g_meAudio) != ME_AUDIO_OK)
    {
        /* AUTO does not fall back inside the library. Retry CPU only if the ME
         * never started; a channel-reserve failure poisons the session and the
         * retry will fail too. */
        cfg.backend = ME_AUDIO_BACKEND_CPU;
        if (me_audio_open(&cfg, &g_meAudio) != ME_AUDIO_OK)
        {
            TRACELOG(LOG_WARNING, "AUDIO: libmeaudio open failed (ME and CPU)");
            g_meAudio = NULL;
            return;
        }
    }

    if (ma_mutex_init(&AUDIO.System.lock) != MA_SUCCESS)
    {
        me_audio_close(g_meAudio);
        g_meAudio = NULL;
        TRACELOG(LOG_WARNING, "AUDIO: Failed to create mutex");
        return;
    }

    g_mixedTapLock = sceKernelCreateSema("raudio_mixedtap", 0, 1, 1, NULL);
    if (g_mixedTapLock < 0)
    {
        ma_mutex_uninit(&AUDIO.System.lock);
        me_audio_close(g_meAudio);
        g_meAudio = NULL;
        TRACELOG(LOG_WARNING, "AUDIO: Failed to create mixed tap lock");
        return;
    }
    g_mixedTapCount = 0;
    g_mixedTapOverflow = 0;
    memset(g_mixedTapFns, 0, sizeof(g_mixedTapFns));
    if (AUDIO.mixedProcessor != NULL) me_mixed_refresh();

    AUDIO.System.device.sampleRate = 44100;
    AUDIO.System.device.playback.channels = 2;
    AUDIO.System.device.playback.format = ma_format_s16;
    AUDIO.System.isReady = true;
    TRACELOG(LOG_INFO, "AUDIO: libmeaudio backend=%d", (int)me_audio_backend(g_meAudio));
    TRACELOG(LOG_INFO, "AUDIO: one sceAudio channel owned by libmeaudio; 512-frame ring");
}

void CloseAudioDevice(void)
{
    if (!AUDIO.System.isReady) return;

    if (g_meAudio != NULL) (void)me_audio_set_output_tap(g_meAudio, NULL, NULL);
    StreamFeederDestroyAll();
    PspMusicDecoderDestroyAll();

    ma_mutex_lock(&AUDIO.System.lock);
    for (AudioBuffer *b = AUDIO.Buffer.first; b != NULL; b = b->next)
        StopAudioBufferInLockedState(b);
    ma_mutex_unlock(&AUDIO.System.lock);

    {
        me_audio_stats st;
        memset(&st, 0, sizeof(st));
        st.struct_size = (uint32_t)sizeof(st);
        {
            me_result src = me_audio_get_stats(g_meAudio, &st);
            TRACELOG(LOG_INFO, "AUDIO: meaudio stats rc=%d backend=%d blocks=%u underruns=%u clips=%u",
                     (int)src, (int)st.backend, (unsigned)st.blocks,
                     (unsigned)st.underruns, (unsigned)st.clips);
            TRACELOG(LOG_INFO, "AUDIO: stream writes=%u frames=%u", g_streamWrites, g_streamFrames);
        }
    }

    me_audio_close(g_meAudio);
    g_meAudio = NULL;
    if (g_mixedTapLock >= 0)
    {
        sceKernelDeleteSema(g_mixedTapLock);
        g_mixedTapLock = -1;
    }
    g_mixedTapCount = 0;
    ma_mutex_uninit(&AUDIO.System.lock);
    AUDIO.System.isReady = false;
    RL_FREE(AUDIO.System.pcmBuffer);
    AUDIO.System.pcmBuffer = NULL;
    AUDIO.System.pcmBufferSize = 0;
    TRACELOG(LOG_INFO, "AUDIO: libmeaudio device closed");
}

bool IsAudioDeviceReady(void)
{
    return AUDIO.System.isReady;
}

void SetMasterVolume(float volume)
{
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    g_masterVolume = volume;
    if (g_meAudio != NULL)
        (void)me_audio_set_master_gain(g_meAudio, (int32_t)lrintf(volume*32767.0f));
}

float GetMasterVolume(void)
{
    return g_masterVolume;
}

/*----------------------------------------------------------------------------------
 * AudioBuffer mapping
 *---------------------------------------------------------------------------------*/
AudioBuffer *LoadAudioBuffer(ma_format format, ma_uint32 channels, ma_uint32 sampleRate,
                             ma_uint32 sizeInFrames, int usage)
{
    AudioBuffer *b = (AudioBuffer *)RL_CALLOC(1, sizeof(AudioBuffer));
    (void)format;

    if (b == NULL || g_meAudio == NULL) { RL_FREE(b); return NULL; }

    b->volume = 1.0f;
    b->pitch = 1.0f;
    b->pan = 0.0f;
    b->usage = usage;
    b->sizeInFrames = sizeInFrames;
    b->meFrames = sizeInFrames;
    b->meChannels = channels;
    b->meRate = (sampleRate != 0u)? sampleRate : 44100u;
    b->ownsData = true;
    b->isSubBufferProcessed[0] = true;
    b->isSubBufferProcessed[1] = true;

    if (usage == AUDIO_BUFFER_USAGE_STATIC)
    {
        if (sizeInFrames > 0u)
        {
            b->data = (unsigned char *)RL_CALLOC((size_t)sizeInFrames*channels*sizeof(float), 1);
            if (b->data == NULL) { RL_FREE(b); return NULL; }
        }
    }
    else
    {
        me_stream_desc desc;
        uint32_t capacity = sizeInFrames;
        if (capacity < ME_ADAPTER_STREAM_MIN) capacity = ME_ADAPTER_STREAM_MIN;
        if (capacity > ME_ADAPTER_STREAM_MAX) capacity = ME_ADAPTER_STREAM_MAX;

        memset(&desc, 0, sizeof(desc));
        desc.struct_size = (uint32_t)sizeof(desc);
        desc.channels = (channels == 1u)? 1u : 2u;
        desc.sample_rate = b->meRate;
        desc.format = ME_AUDIO_FORMAT_S16;
        desc.capacity_frames = capacity;
        b->meChannels = desc.channels;

        if (me_stream_create(g_meAudio, &desc, &b->stream) != ME_AUDIO_OK)
        {
            RL_FREE(b->data);
            RL_FREE(b);
            TRACELOG(LOG_WARNING, "AUDIO: libmeaudio stream create failed");
            return NULL;
        }
        b->streamReady = true;
        me_apply_params(b);
    }

    TrackAudioBuffer(b);
    return b;
}

void UnloadAudioBuffer(AudioBuffer *buffer)
{
    if (buffer == NULL) return;

    StreamFeederDestroy(buffer);
    UntrackAudioBuffer(buffer);

    if (buffer->streamReady)
    {
        (void)me_stream_close(g_meAudio, buffer->stream);
        buffer->streamReady = false;
    }
    else if (buffer->assetReady)
    {
        ma_mutex_lock(&AUDIO.System.lock);
        for (int i = 0; i < buffer->voiceCount; i++)
            (void)me_voice_stop(g_meAudio, buffer->voices[i]);
        buffer->voiceCount = 0;
        ma_mutex_unlock(&AUDIO.System.lock);

        (void)me_fence_wait(g_meAudio, 250000u);
        if (buffer->ownsData) (void)me_asset_release(g_meAudio, buffer->asset);
        buffer->assetReady = false;
    }

    if (buffer->ownsData) RL_FREE(buffer->data);
    RL_FREE(buffer);
}

bool IsAudioBufferPlayingInLockedState(AudioBuffer *buffer)
{
    if (buffer == NULL) return false;
    if (buffer->streamReady)
    {
        me_stream_info info;
        memset(&info, 0, sizeof(info));
        info.struct_size = (uint32_t)sizeof(info);
        if (me_stream_status(g_meAudio, buffer->stream, &info) != ME_AUDIO_OK) return false;
        return (info.state == ME_STREAM_PLAYING) || (info.state == ME_STREAM_PAUSED);
    }
    me_drop_stale_voices(buffer);
    return buffer->voiceCount > 0;
}

bool IsAudioBufferPlaying(AudioBuffer *buffer)
{
    bool result;
    ma_mutex_lock(&AUDIO.System.lock);
    result = IsAudioBufferPlayingInLockedState(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
    return result;
}

static void me_play_static(AudioBuffer *b)
{
    me_play_params params;
    me_voice_handle voice = 0;
    int32_t gain, pan;
    uint32_t step;

    if (!me_upload_static(b)) return;

    me_params(b, &gain, &pan, &step);
    memset(&params, 0, sizeof(params));
    params.struct_size = (uint32_t)sizeof(params);
    params.asset = b->asset;
    params.gain_q15 = gain;
    params.pan_q15 = pan;
    params.pitch_q16_16 = (int32_t)step;

    if (me_voice_play(g_meAudio, &params, &voice) != ME_AUDIO_OK)
    {
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio voice play failed");
        return;
    }

    me_drop_stale_voices(b);
    if (b->voiceCount < ME_ADAPTER_MAX_VOICES)
        b->voices[b->voiceCount++] = voice;
    else
        (void)me_voice_stop(g_meAudio, voice);
}

void PlayAudioBuffer(AudioBuffer *buffer)
{
    if (buffer == NULL) return;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->playing = true;
    buffer->paused = false;
    buffer->frameCursorPos = 0;
    buffer->framesProcessed = 0;
    buffer->meStreamBase = 0;
    buffer->isSubBufferProcessed[0] = true;
    buffer->isSubBufferProcessed[1] = true;

    if (buffer->streamReady) (void)me_stream_play(g_meAudio, buffer->stream);
    else me_play_static(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void StopAudioBufferInLockedState(AudioBuffer *buffer)
{
    if (buffer == NULL) return;
    if (buffer->streamReady)
    {
        (void)me_stream_stop(g_meAudio, buffer->stream);
        (void)me_stream_reset(g_meAudio, buffer->stream);
    }
    else
    {
        for (int i = 0; i < buffer->voiceCount; i++)
            (void)me_voice_stop(g_meAudio, buffer->voices[i]);
        buffer->voiceCount = 0;
    }
    buffer->playing = false;
    buffer->paused = false;
    buffer->frameCursorPos = 0;
    buffer->framesProcessed = 0;
    buffer->meStreamBase = 0;
    buffer->isSubBufferProcessed[0] = true;
    buffer->isSubBufferProcessed[1] = true;
}

void StopAudioBuffer(AudioBuffer *buffer)
{
    ma_mutex_lock(&AUDIO.System.lock);
    StopAudioBufferInLockedState(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void PauseAudioBuffer(AudioBuffer *buffer)
{
    if (buffer == NULL) return;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->paused = true;
    if (buffer->streamReady) (void)me_stream_pause(g_meAudio, buffer->stream, 1);
    else for (int i = 0; i < buffer->voiceCount; i++)
        (void)me_voice_pause(g_meAudio, buffer->voices[i], 1);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void ResumeAudioBuffer(AudioBuffer *buffer)
{
    if (buffer == NULL) return;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->paused = false;
    if (buffer->streamReady) (void)me_stream_pause(g_meAudio, buffer->stream, 0);
    else for (int i = 0; i < buffer->voiceCount; i++)
        (void)me_voice_pause(g_meAudio, buffer->voices[i], 0);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void SetAudioBufferVolume(AudioBuffer *buffer, float volume)
{
    if (buffer == NULL) return;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->volume = volume;
    me_apply_params(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void SetAudioBufferPitch(AudioBuffer *buffer, float pitch)
{
    if (buffer == NULL || pitch <= 0.0f) return;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->pitch = pitch;
    me_apply_params(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void SetAudioBufferPan(AudioBuffer *buffer, float pan)
{
    if (buffer == NULL) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    ma_mutex_lock(&AUDIO.System.lock);
    buffer->pan = pan;
    me_apply_params(buffer);
    ma_mutex_unlock(&AUDIO.System.lock);
}

void TrackAudioBuffer(AudioBuffer *buffer)
{
    ma_mutex_lock(&AUDIO.System.lock);
    if (AUDIO.Buffer.first == NULL) AUDIO.Buffer.first = buffer;
    else
    {
        AUDIO.Buffer.last->next = buffer;
        buffer->prev = AUDIO.Buffer.last;
    }
    AUDIO.Buffer.last = buffer;
    ma_mutex_unlock(&AUDIO.System.lock);
}

void UntrackAudioBuffer(AudioBuffer *buffer)
{
    ma_mutex_lock(&AUDIO.System.lock);
    if (buffer->prev == NULL) AUDIO.Buffer.first = buffer->next;
    else buffer->prev->next = buffer->next;
    if (buffer->next == NULL) AUDIO.Buffer.last = buffer->prev;
    else buffer->next->prev = buffer->prev;
    buffer->prev = NULL;
    buffer->next = NULL;
    ma_mutex_unlock(&AUDIO.System.lock);
}

void UpdateAudioStreamInLockedState(AudioStream stream, const void *data, int frameCount)
{
    int16_t tmp[1024*2];
    float proc[1024*2];
    unsigned int bpf;
    me_stream_info info;

    if (stream.buffer == NULL || !stream.buffer->streamReady || frameCount <= 0 || data == NULL) return;

    bpf = me_bytes_per_frame(stream.channels, stream.sampleSize);
    for (int i = 0; i < frameCount; i += 1024)
    {
        int chunk = frameCount - i;
        uint32_t accepted = 0;
        if (chunk > 1024) chunk = 1024;

        if (stream.buffer->processor == NULL)
        {
            for (int f = 0; f < chunk; f++)
            {
                const unsigned char *src = (const unsigned char *)data + (size_t)(i + f)*bpf;
                me_frame_to_s16(src, stream.channels, stream.sampleSize, &tmp[f*2]);
            }
        }
        else
        {
            for (int f = 0; f < chunk; f++)
            {
                const unsigned char *src = (const unsigned char *)data + (size_t)(i + f)*bpf;
                me_frame_to_f32(src, stream.channels, stream.sampleSize, &proc[f*2]);
            }
            for (rAudioProcessor *p = stream.buffer->processor; p != NULL; p = p->next)
            {
                if (p->process != NULL) p->process(proc, (unsigned int)chunk);
            }
            for (int f = 0; f < chunk; f++)
            {
                tmp[f*2 + 0] = me_f32_to_s16(proc[f*2 + 0]);
                tmp[f*2 + 1] = me_f32_to_s16(proc[f*2 + 1]);
            }
        }
        if (stream.channels == 1u)
        {
            for (int f = 0; f < chunk; f++) tmp[f] = tmp[f*2];
        }
        if (me_stream_write(g_meAudio, stream.buffer->stream, tmp, (uint32_t)chunk,
                            &accepted) != ME_AUDIO_OK) break;
        stream.buffer->framesProcessed += accepted;
        g_streamWrites++;
        g_streamFrames += accepted;
        if (accepted < (uint32_t)chunk) break;
    }

    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    if (me_stream_status(g_meAudio, stream.buffer->stream, &info) == ME_AUDIO_OK)
    {
        const unsigned int half = stream.buffer->sizeInFrames/2u;
        const bool freeHalf = info.free_frames >= half;
        stream.buffer->isSubBufferProcessed[0] = freeHalf;
        stream.buffer->isSubBufferProcessed[1] = freeHalf;
    }
}

