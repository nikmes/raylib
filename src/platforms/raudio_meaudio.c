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

#include "host/music_input.h"
#include "host/music_wav.h"
#include "shared/me_abi.h"
#include "raudio_meaudio_conv.h"

#ifndef PSP_AUDIO_EVENT_WAKE
#define PSP_AUDIO_EVENT_WAKE 0
#endif
static void me_wake_stream_feeders(void);
static void me_stream_write_locked(AudioStream stream, const void *data, int frameCount, int wakeFeeders);
#if PSP_AUDIO_EVENT_WAKE
static SceUID g_feederWakeSema = -1;
static volatile unsigned int g_feederWakeups = 0;
static volatile unsigned int g_feederTimeouts = 0;
static void me_wake_stream_feeders(void)
{
    if (g_feederWakeSema >= 0) sceKernelSignalSema(g_feederWakeSema, 1);
}
#else
static void me_wake_stream_feeders(void) { }
#endif

#define ME_ADAPTER_STREAM_MIN 1024u
#define ME_ADAPTER_STREAM_MAX 32768u

/* Declared later in raudio.c; the adapter is included before them. */
void TrackAudioBuffer(AudioBuffer *buffer);
void UntrackAudioBuffer(AudioBuffer *buffer);
void UnloadAudioBuffer(AudioBuffer *buffer);

static me_audio *g_meAudio = NULL;
static float g_masterVolume = 1.0f;

#ifndef PSP_AUDIO_ME_POOL_KB
#define PSP_AUDIO_ME_POOL_KB 1024
#endif
static unsigned int g_audioPoolBytes = (unsigned int)PSP_AUDIO_ME_POOL_KB * 1024u;
static unsigned int g_assetGroupSeq = 0u;

/* P9-S10 T4: reusable UpdateSound conversion scratch (main-thread API; freed on close). */
#define ME_UPDATE_SCRATCH_MAX_BYTES (512u*1024u)
static int16_t *g_updateScratch = NULL;
static size_t g_updateScratchBytes = 0;

/* P9-S11 T1: fixed AudioBuffer slot pool (no per-load heap allocation, bounded slots). */
#define ME_ADAPTER_BUFFER_SLOTS 96
static AudioBuffer g_bufferSlots[ME_ADAPTER_BUFFER_SLOTS];
static unsigned char g_slotLive[ME_ADAPTER_BUFFER_SLOTS];
static unsigned int g_slotUsed = 0, g_slotPeak = 0, g_slotAllocs = 0, g_slotFrees = 0;
static unsigned int g_slotExhausted = 0;
static unsigned int g_voicePlays = 0, g_voiceEvictions = 0;
static unsigned int g_routeMeMusic = 0, g_routeMeSeq = 0, g_routeCpu = 0;
static unsigned int g_routeCpuForced = 0, g_routeCpuBusy = 0, g_routeCpuOther = 0;

static AudioBuffer *me_slot_alloc(void)
{
    for (int i = 0; i < ME_ADAPTER_BUFFER_SLOTS; i++)
    {
        if (g_slotLive[i]) continue;
        AudioBuffer *b = &g_bufferSlots[i];
        memset(b, 0, sizeof(*b));
        g_slotLive[i] = 1;
        g_slotUsed++;
        g_slotAllocs++;
        if (g_slotUsed > g_slotPeak) g_slotPeak = g_slotUsed;
        return b;
    }
    if (g_slotExhausted++ == 0u)
        TRACELOG(LOG_WARNING, "AUDIO: buffer slot pool exhausted (%u)", (unsigned)ME_ADAPTER_BUFFER_SLOTS);
    return NULL;
}

static void me_slot_free(AudioBuffer *b)
{
    if (b == NULL) return;
    uintptr_t lo = (uintptr_t)&g_bufferSlots[0];
    uintptr_t hi = (uintptr_t)&g_bufferSlots[ME_ADAPTER_BUFFER_SLOTS];
    uintptr_t p = (uintptr_t)b;
    if ((p < lo) || (p >= hi))
    {
        RL_FREE(b);
        return;
    }
    int idx = (int)(b - &g_bufferSlots[0]);
    if (g_slotLive[idx])
    {
        g_slotLive[idx] = 0;
        if (g_slotUsed > 0u) g_slotUsed--;
        g_slotFrees++;
    }
    memset(b, 0, sizeof(*b));
}

static void me_slots_reset(void)
{
    memset(g_bufferSlots, 0, sizeof(g_bufferSlots));
    memset(g_slotLive, 0, sizeof(g_slotLive));
    g_slotUsed = 0; g_slotPeak = 0; g_slotAllocs = 0; g_slotFrees = 0; g_slotExhausted = 0;
    g_voicePlays = 0; g_voiceEvictions = 0;
    g_routeMeMusic = 0; g_routeMeSeq = 0; g_routeCpu = 0;
    g_routeCpuForced = 0; g_routeCpuBusy = 0; g_routeCpuOther = 0;
}

void raudioMeSetPoolSize(unsigned int bytes)
{
    g_audioPoolBytes = bytes;
}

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
#if PSP_AUDIO_EVENT_WAKE
    SceUID wake;
    volatile unsigned int wakeups;
    volatile unsigned int timeouts;
#endif
};
static PspMusicDecoder *pspMusicDecoders = NULL;

#if PSP_AUDIO_EVENT_WAKE
static void me_decoder_wait(PspMusicDecoder *decoder, SceUInt timeout)
{
    if (decoder->wake < 0) { sceKernelDelayThread(timeout); return; }
    SceUInt t = timeout;
    int r = sceKernelWaitSema(decoder->wake, 1, &t);
    if (r < 0) decoder->timeouts++;
    else decoder->wakeups++;
}
#else
#define me_decoder_wait(d, t) sceKernelDelayThread(t)
#endif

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
            me_decoder_wait(decoder, 5000);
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
            me_decoder_wait(decoder, 5000);
            continue;
        }
        if (!freeSubBuffer)
        {
            me_decoder_wait(decoder, 2000);
            continue;
        }

        unsigned int frames = 0;

#if SUPPORT_FILEFORMAT_OGG
        if (music->ctxType == MUSIC_AUDIO_OGG)
        {
            frames = (unsigned int)stb_vorbis_get_samples_short_interleaved((stb_vorbis *)music->ctxData,
                music->stream.channels, (short *)decoder->pcm,
                (int)(decoder->pcmFrames*music->stream.channels));
        }
#endif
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

        if (frames == 0)
        {
            if (music->looping)
            {
#if SUPPORT_FILEFORMAT_OGG
                if (music->ctxType == MUSIC_AUDIO_OGG) stb_vorbis_seek_start((stb_vorbis *)music->ctxData);
#endif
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

            me_decoder_wait(decoder, 5000);
            continue;
        }

        ma_mutex_lock(&AUDIO.System.lock);
#if PSP_AUDIO_EVENT_WAKE
        me_stream_write_locked(music->stream, decoder->pcm, (int)frames, 0);
#else
        UpdateAudioStreamInLockedState(music->stream, decoder->pcm, (int)frames);
#endif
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
        if (decoder->music.stream.buffer == music.stream.buffer)
        {
            decoder->music = music;
#if PSP_AUDIO_EVENT_WAKE
            if (decoder->wake >= 0) sceKernelSignalSema(decoder->wake, 1);
#endif
            return;
        }
    }
}

static void PspMusicDecoderCreate(Music music)
{
    if (music.stream.buffer == NULL || g_meAudio == NULL) return;
    if ((music.ctxType != MUSIC_AUDIO_OGG) && (music.ctxType != MUSIC_AUDIO_WAV) &&
        (music.ctxType != MUSIC_AUDIO_MP3) && (music.ctxType != MUSIC_AUDIO_QOA)) return;

    PspMusicDecoder *decoder = (PspMusicDecoder *)RL_CALLOC(1, sizeof(PspMusicDecoder));
    if (decoder == NULL) return;

    decoder->music = music;
    decoder->pcmFrames = music.stream.buffer->sizeInFrames/2;
    size_t pcmBytes = decoder->pcmFrames*music.stream.channels*(music.stream.sampleSize/8);

    decoder->pcm = (unsigned char *)RL_CALLOC(1, pcmBytes);
    decoder->thread = sceKernelCreateThread("music_decoder", PspMusicDecoderThread, 0x40, 0x10000, PSP_THREAD_ATTR_VFPU, NULL);
#if PSP_AUDIO_EVENT_WAKE
    decoder->wake = sceKernelCreateSema("music_dec_wake", 0, 0, 1, NULL);
#endif

    if ((decoder->pcm == NULL) || (decoder->thread < 0)
#if PSP_AUDIO_EVENT_WAKE
        || (decoder->wake < 0)
#endif
       )
    {
        TRACELOG(LOG_WARNING, "AUDIO: PSP music decoder thread could not start");
        if (decoder->pcm != NULL) RL_FREE(decoder->pcm);
        if (decoder->thread >= 0) sceKernelDeleteThread(decoder->thread);
#if PSP_AUDIO_EVENT_WAKE
        if (decoder->wake >= 0) sceKernelDeleteSema(decoder->wake);
#endif
        RL_FREE(decoder);
        return;
    }

    decoder->next = pspMusicDecoders;
    pspMusicDecoders = decoder;
    sceKernelStartThread(decoder->thread, sizeof(decoder), &decoder);
#if PSP_AUDIO_EVENT_WAKE
    sceKernelSignalSema(decoder->wake, 1);
#endif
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
#if PSP_AUDIO_EVENT_WAKE
            if (decoder->wake >= 0) sceKernelSignalSema(decoder->wake, 1);
#endif
            sceKernelWaitThreadEnd(decoder->thread, NULL);
            sceKernelDeleteThread(decoder->thread);
#if PSP_AUDIO_EVENT_WAKE
            TRACELOG(LOG_INFO, "AUDIO: decoder wakeups=%u timeouts=%u",
                     (unsigned)decoder->wakeups, (unsigned)decoder->timeouts);
            if (decoder->wake >= 0) sceKernelDeleteSema(decoder->wake);
#endif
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
#if PSP_AUDIO_EVENT_WAKE
        if (decoder->wake >= 0) sceKernelSignalSema(decoder->wake, 1);
#endif
        sceKernelWaitThreadEnd(decoder->thread, NULL);
        sceKernelDeleteThread(decoder->thread);
#if PSP_AUDIO_EVENT_WAKE
        TRACELOG(LOG_INFO, "AUDIO: decoder wakeups=%u timeouts=%u",
                 (unsigned)decoder->wakeups, (unsigned)decoder->timeouts);
        if (decoder->wake >= 0) sceKernelDeleteSema(decoder->wake);
#endif
        RL_FREE(decoder->pcm);
        RL_FREE(decoder);
    }
}

/*----------------------------------------------------------------------------------
 * S15j: raylib module Music on the library sequencer (one-module policy)
 *---------------------------------------------------------------------------------*/
#define PSP_MODULE_MUSIC_MAGIC 0x4D4F4455u /* 'UMOD' little-endian */
#define PSP_MODULE_MAX_BYTES   (4u * 1024u * 1024u)

typedef struct PspModuleMusic {
    uint32_t magic;
    int ctxType;
    bool playing;
    bool paused;
    bool ended;
    bool loop;
    uint32_t rows;
    uint32_t songLength;
    uint32_t patterns;
    uint32_t channels;
    unsigned int warns;
    float lengthSeconds;
    uint32_t initialSpeed;
    uint32_t initialBpm;
    double playedBase;
    double playStart;
    bool timerActive;
    float volume;
    float pan;
    float pitch;
    uint64_t durationFrames;
} PspModuleMusic;

static PspModuleMusic *g_pspModuleMusic = NULL;
static bool g_pspModuleRejectWarned = false;

static PspModuleMusic *PspMusicModuleState(Music music)
{
    PspModuleMusic *m;

    if (music.ctxData == NULL || music.stream.buffer != NULL) return NULL;
    if (music.ctxType != MUSIC_MODULE_XM && music.ctxType != MUSIC_MODULE_MOD) return NULL;
    m = (PspModuleMusic *)music.ctxData;
    if (m->magic != PSP_MODULE_MUSIC_MAGIC) return NULL;
    return m;
}

static bool PspMusicModuleActive(Music music)
{
    return PspMusicModuleState(music) != NULL;
}

static void PspMusicModuleWarn(PspModuleMusic *m, unsigned int bit, const char *what)
{
    if (m == NULL || (m->warns & bit) != 0u) return;
    m->warns |= bit;
    TRACELOG(LOG_WARNING, "AUDIO: %s is unsupported for module Music on the me_seq path", what);
}

static Music PspMusicModuleLoadBytes(const unsigned char *data, uint32_t dataSize,
                                     int ctxType)
{
    Music music = { 0 };
    PspModuleMusic *m;
    me_result rc;
    me_seq_song song;
    double seconds;
    uint32_t init_speed = 6u;
    uint32_t init_bpm = 125u;

    if (g_meAudio == NULL)
    {
        TRACELOG(LOG_WARNING, "AUDIO: module Music requires an open audio device");
        return music;
    }
    if ((data == NULL) || (dataSize == 0u)) return music;
    if (g_pspModuleMusic != NULL)
    {
        if (!g_pspModuleRejectWarned)
        {
            TRACELOG(LOG_WARNING, "AUDIO: module Music rejected: one-module policy (a module is already loaded)");
            g_pspModuleRejectWarned = true;
        }
        return music;
    }
    if (dataSize > PSP_MODULE_MAX_BYTES)
    {
        TRACELOG(LOG_WARNING, "AUDIO: module Music rejected: file exceeds %u bytes",
                 (unsigned)PSP_MODULE_MAX_BYTES);
        return music;
    }

    rc = me_seq_load(g_meAudio, data, dataSize);
    if (rc != ME_AUDIO_OK)
    {
        TRACELOG(LOG_WARNING, "AUDIO: me_seq_load failed rc=%d", (int)rc);
        return music;
    }

    m = (PspModuleMusic *)RL_CALLOC(1, sizeof(PspModuleMusic));
    if (m == NULL)
    {
        (void)me_seq_stop(g_meAudio);
        return music;
    }
    m->magic = PSP_MODULE_MUSIC_MAGIC;
    m->ctxType = ctxType;
    m->loop = true;

    memset(&song, 0, sizeof(song));
    song.struct_size = (uint32_t)sizeof(song);
    if (me_seq_get_song(g_meAudio, &song) == ME_AUDIO_OK)
    {
        m->rows = (song.rows != 0u) ? song.rows : 64u;
        m->songLength = (song.song_length != 0u) ? song.song_length : 1u;
        m->patterns = song.patterns;
        m->channels = song.channels;
    }
    else
    {
        m->rows = 64u;
        m->songLength = 1u;
    }
    if ((ctxType == MUSIC_MODULE_XM) && (dataSize >= 80u) &&
        (memcmp(data, "Extended Module: ", 17u) == 0))
    {
        const uint32_t s = (uint32_t)data[76] | ((uint32_t)data[77] << 8);
        const uint32_t b = (uint32_t)data[78] | ((uint32_t)data[79] << 8);

        if ((s >= 1u) && (s <= 31u)) init_speed = s;
        if ((b >= 32u) && (b <= 255u)) init_bpm = b;
    }
    m->initialSpeed = init_speed;
    m->initialBpm = init_bpm;
    m->volume = 1.0f;
    m->pan = 0.0f;
    m->pitch = 1.0f;
    {
        uint64_t duration_frames = 0u;

        if ((me_seq_get_duration(g_meAudio, &duration_frames) == ME_AUDIO_OK) &&
            (duration_frames > 0u))
        {
            seconds = (double)duration_frames / 44100.0;
            m->durationFrames = duration_frames;
            m->lengthSeconds = (float)seconds;
            music.frameCount = (duration_frames > 0xFFFFFFFFull) ?
                               0xFFFFFFFFu : (unsigned int)duration_frames;
        }
        else
        {
            /* Fallback estimate from initial speed/BPM when the scan fails. */
            seconds = (double)m->songLength * (double)m->rows * (double)init_speed *
                      (2.5 / (double)init_bpm);
            m->lengthSeconds = (float)seconds;
            m->durationFrames = (uint64_t)(seconds * 44100.0);
            music.frameCount = (unsigned int)(seconds * 44100.0);
            if (music.frameCount == 0u) music.frameCount = 1u;
        }
    }
    music.ctxType = ctxType;
    music.ctxData = m;
    music.looping = true;
    music.stream.buffer = NULL;
    music.stream.processor = NULL;
    music.stream.sampleRate = 44100u;
    music.stream.sampleSize = 16u;
    music.stream.channels = 2u;
    g_pspModuleMusic = m;
    g_routeMeSeq++;
    TRACELOG(LOG_INFO, "AUDIO: music fmt=%s path=me_seq",
             (ctxType == MUSIC_MODULE_XM) ? "xm" : "mod");
    return music;
}

static Music PspMusicModuleLoadFile(const char *fileName, int ctxType)
{
    Music music = { 0 };
    FILE *file;
    long size;
    unsigned char *data;
    size_t got;

    if (fileName == NULL) return music;
    file = fopen(fileName, "rb");
    if (file == NULL)
    {
        TRACELOG(LOG_WARNING, "AUDIO: could not open module file [%s]", fileName);
        return music;
    }
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return music; }
    size = ftell(file);
    if (fseek(file, 0, SEEK_SET) != 0) { fclose(file); return music; }
    if (size <= 0 || (unsigned long)size > PSP_MODULE_MAX_BYTES)
    {
        TRACELOG(LOG_WARNING, "AUDIO: module file [%s] rejected (size %ld)", fileName, size);
        fclose(file);
        return music;
    }
    data = (unsigned char *)RL_CALLOC((size_t)size, 1);
    if (data == NULL) { fclose(file); return music; }
    got = fread(data, 1u, (size_t)size, file);
    fclose(file);
    if (got != (size_t)size)
    {
        RL_FREE(data);
        return music;
    }
    music = PspMusicModuleLoadBytes(data, (uint32_t)size, ctxType);
    RL_FREE(data);
    return music;
}

static Music PspMusicModuleLoadMemory(const unsigned char *data, int dataSize,
                                      int ctxType)
{
    Music music = { 0 };

    if (data == NULL || dataSize <= 0) return music;
    return PspMusicModuleLoadBytes(data, (uint32_t)dataSize, ctxType);
}

static void PspMusicModuleFoldTimer(PspModuleMusic *m)
{
    if (m == NULL || !m->timerActive) return;
    m->playedBase += (GetTime() - m->playStart) * (double)m->pitch;
    m->playStart = GetTime();
}

static void PspMusicModulePlay(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    if (m == NULL || g_meAudio == NULL) return;
    (void)me_seq_set_loop(g_meAudio, music.looping ? 1 : 0);
    m->loop = music.looping;
    m->playing = (me_seq_start(g_meAudio) == ME_AUDIO_OK);
    m->paused = false;
    m->ended = false;
    m->playedBase = 0.0;
    m->playStart = GetTime();
    m->timerActive = m->playing;
}

static void PspMusicModuleStop(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    if (m == NULL) return;
    if (g_meAudio != NULL) (void)me_seq_stop(g_meAudio);
    PspMusicModuleFoldTimer(m);
    m->timerActive = false;
    m->playing = false;
    m->paused = false;
    m->ended = false;
}

static void PspMusicModulePause(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    if (m == NULL || !m->playing || m->paused || g_meAudio == NULL) return;
    if (me_seq_pause(g_meAudio, 1) == ME_AUDIO_OK) {
        PspMusicModuleFoldTimer(m);
        m->timerActive = false;
        m->paused = true;
    }
}

static void PspMusicModuleResume(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    if (m == NULL || !m->playing || !m->paused || g_meAudio == NULL) return;
    if (me_seq_pause(g_meAudio, 0) == ME_AUDIO_OK) {
        m->paused = false;
        m->playStart = GetTime();
        m->timerActive = true;
    }
}

static bool PspMusicModuleIsPlaying(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    return (m != NULL) && m->playing && !m->paused && !m->ended;
}

static void PspMusicModuleUpdate(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    me_audio_position pos;

    if (m == NULL || !m->playing || g_meAudio == NULL) return;
    if (music.looping != m->loop)
    {
        (void)me_seq_set_loop(g_meAudio, music.looping ? 1 : 0);
        m->loop = music.looping;
    }
    if (m->paused) return;
    memset(&pos, 0, sizeof(pos));
    pos.struct_size = (uint32_t)sizeof(pos);
    if (me_seq_position(g_meAudio, &pos) != ME_AUDIO_OK) return;
    if (pos.playing == 0u)
    {
        (void)me_seq_stop(g_meAudio);
        PspMusicModuleFoldTimer(m);
        m->timerActive = false;
        m->playing = false;
        m->paused = false;
        m->ended = true;
    }
}

static void PspMusicModuleSeek(Music music, float position)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    uint64_t duration_frames;
    uint64_t target_frames;
    double target_seconds;
    me_result rc;

    if (m == NULL) return;
    if (g_meAudio == NULL) return;
    if (!m->playing || m->ended)
    {
        PspMusicModuleWarn(m, 1u << 0, "SeekMusicStream while stopped");
        return;
    }
    duration_frames = m->durationFrames;
    if (duration_frames == 0u)
    {
        PspMusicModuleWarn(m, 1u << 0, "SeekMusicStream");
        return;
    }
    if (position < 0.0f) position = 0.0f;
    target_frames = (uint64_t)((double)position * 44100.0);
    if (target_frames >= duration_frames) target_frames = duration_frames - 1u;
    PspMusicModuleFoldTimer(m);
    rc = me_seq_seek_frame(g_meAudio, target_frames);
    if (rc != ME_AUDIO_OK)
    {
        PspMusicModuleWarn(m, 1u << 0, "SeekMusicStream");
        return;
    }
    target_seconds = (double)target_frames / 44100.0;
    m->playedBase = target_seconds;
    if (m->timerActive) m->playStart = GetTime();
}

static void PspMusicModuleSetVolume(Music music, float volume)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    int32_t q15;

    if (m == NULL) return;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    m->volume = volume;
    q15 = (int32_t)lrintf(volume * 32767.0f);
    if (q15 < 0) q15 = 0;
    if (q15 > 32767) q15 = 32767;
    if (g_meAudio != NULL) (void)me_seq_set_gain(g_meAudio, q15);
}

static void PspMusicModuleSetPan(Music music, float pan)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    int32_t q15;

    if (m == NULL) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    m->pan = pan;
    q15 = (pan >= 0.0f) ? (int32_t)lrintf(pan * 32767.0f) :
                          (int32_t)lrintf(pan * 32768.0f);
    if (q15 < -32768) q15 = -32768;
    if (q15 > 32767) q15 = 32767;
    if (g_meAudio != NULL) (void)me_seq_set_pan(g_meAudio, q15);
}

static void PspMusicModuleSetPitch(Music music, float pitch)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    int32_t q16;

    if (m == NULL) return;
    if (pitch < 0.25f) pitch = 0.25f;
    if (pitch > 4.0f) pitch = 4.0f;
    PspMusicModuleFoldTimer(m);
    m->pitch = pitch;
    q16 = (int32_t)lrintf(pitch * 65536.0f);
    if (q16 < 16384) q16 = 16384;
    if (q16 > 262144) q16 = 262144;
    if (g_meAudio != NULL) (void)me_seq_set_pitch(g_meAudio, q16);
}

static void PspMusicModuleUnload(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    if (m == NULL) return;
    if (m->playing && g_meAudio != NULL) (void)me_seq_stop(g_meAudio);
    if (g_pspModuleMusic == m)
    {
        g_pspModuleMusic = NULL;
        g_pspModuleRejectWarned = false;
    }
    m->magic = 0u;
    RL_FREE(m);
}

static float PspMusicModuleTimeLength(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);

    return (m != NULL) ? m->lengthSeconds : 0.0f;
}

static float PspMusicModuleTimePlayed(Music music)
{
    PspModuleMusic *m = PspMusicModuleState(music);
    double seconds;

    if (m == NULL) return 0.0f;
    if (m->ended) return (m->lengthSeconds > 0.0f) ? m->lengthSeconds : 0.0f;
    seconds = m->playedBase;
    if (m->timerActive) seconds += (GetTime() - m->playStart) * (double)m->pitch;
    if (seconds < 0.0) seconds = 0.0;
    if ((m->lengthSeconds > 0.0f) && (seconds > (double)m->lengthSeconds)) {
        seconds = (double)m->lengthSeconds;
    }
    return (float)seconds;
}


/*----------------------------------------------------------------------------------
 * S15n: ME-decoded compressed Music (one me_music slot, explicit path routing)
 *---------------------------------------------------------------------------------*/
#define PSP_ME_MUSIC_MAGIC 0x4D454D55u /* 'UMEM' little-endian */
#define PSP_ME_MUSIC_STAGE 4096u
#define PSP_ME_MUSIC_FORMAT_MP3 1u
#define PSP_ME_MUSIC_FORMAT_QOA 2u
#define PSP_ME_MUSIC_FORMAT_OGG 3u
#define PSP_ME_MUSIC_FORMAT_WAV 4u
#ifndef PSP_MUSIC_BACKEND_MODE
#define PSP_MUSIC_BACKEND_MODE 0
#endif

typedef struct PspMeMusic {
    uint32_t magic;
    int ctxType;
    uint32_t format;
    me_music_handle handle;
    FILE *file;
    const unsigned char *mem;
    size_t mem_size;
    size_t mem_off;
    me_music_input validator;
    unsigned char pending[PSP_ME_MUSIC_STAGE];
    uint32_t pending_len;
    uint32_t pending_off;
    uint32_t source_done;
    uint32_t flushed;
    uint32_t error;
    uint32_t ended;
    uint32_t playing;
    uint32_t paused;
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t wav_format;
    uint32_t wav_block_align;
    uint64_t wav_data_offset;
    uint64_t wav_data_bytes;
    uint64_t wav_data_read;
    uint64_t length_frames;
    float length_seconds;
    float gain;
    float pan;
    float pitch;
    unsigned int warns;
} PspMeMusic;

static PspMeMusic *g_pspMeMusic = NULL;
static const char *g_pspMeFallbackReason = NULL;

static PspMeMusic *PspMeMusicState(Music music)
{
    PspMeMusic *m;

    if (music.ctxData == NULL || music.stream.buffer != NULL) return NULL;
    if (music.ctxType != MUSIC_AUDIO_MP3 && music.ctxType != MUSIC_AUDIO_QOA &&
        music.ctxType != MUSIC_AUDIO_OGG && music.ctxType != MUSIC_AUDIO_WAV) return NULL;
    m = (PspMeMusic *)music.ctxData;
    if (m->magic != PSP_ME_MUSIC_MAGIC) return NULL;
    return m;
}

static bool PspMeMusicActive(Music music)
{
    return PspMeMusicState(music) != NULL;
}

static const char *psp_fmt_name_for_ctx(int ctxType)
{
    switch (ctxType)
    {
        case MUSIC_AUDIO_MP3: return "mp3";
        case MUSIC_AUDIO_QOA: return "qoa";
        case MUSIC_AUDIO_OGG: return "ogg";
        case MUSIC_AUDIO_WAV: return "wav";
        case MUSIC_AUDIO_FLAC: return "flac";
        default: return NULL;
    }
}

static const char *psp_me_codec_name(uint32_t format)
{
    if (format == PSP_ME_MUSIC_FORMAT_MP3) return "libmad";
    if (format == PSP_ME_MUSIC_FORMAT_QOA) return "qoa";
    if (format == PSP_ME_MUSIC_FORMAT_OGG) return "tremor";
    if (format == PSP_ME_MUSIC_FORMAT_WAV) return "wav";
    return "codec";
}

static int psp_me_ext_is(const char *name, const char *ext)
{
    size_t n, e;

    if (name == NULL || ext == NULL) return 0;
    n = strlen(name);
    e = strlen(ext);
    if (n < e) return 0;
    name += n - e;
    for (size_t i = 0; i < e; i++)
    {
        unsigned char a = (unsigned char)name[i];
        unsigned char b = (unsigned char)ext[i];

        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static int psp_me_detect_format(const char *name, int *ctxType, uint32_t *format)
{
    if (psp_me_ext_is(name, ".mp3"))
    {
        *ctxType = MUSIC_AUDIO_MP3;
        *format = PSP_ME_MUSIC_FORMAT_MP3;
        return 1;
    }
    if (psp_me_ext_is(name, ".qoa"))
    {
        *ctxType = MUSIC_AUDIO_QOA;
        *format = PSP_ME_MUSIC_FORMAT_QOA;
        return 1;
    }
    if (psp_me_ext_is(name, ".ogg"))
    {
        *ctxType = MUSIC_AUDIO_OGG;
        *format = PSP_ME_MUSIC_FORMAT_OGG;
        return 1;
    }
    if (psp_me_ext_is(name, ".wav"))
    {
        *ctxType = MUSIC_AUDIO_WAV;
        *format = PSP_ME_MUSIC_FORMAT_WAV;
        return 1;
    }
    return 0;
}

static int psp_me_select(uint32_t format, const char **reason)
{
    uint32_t mask = 0u;
    uint32_t need;
    const int mode = (int)PSP_MUSIC_BACKEND_MODE;

    *reason = NULL;
    if (mode == 2)
    {
        *reason = "forced";
        return 0;
    }
    if (g_meAudio == NULL)
    {
        *reason = "backend";
        return (mode == 1) ? -1 : 0;
    }
    if (me_audio_backend(g_meAudio) != ME_AUDIO_BACKEND_ME)
    {
        *reason = "backend";
        return (mode == 1) ? -1 : 0;
    }
    (void)me_music_capabilities(g_meAudio, &mask);
    need = (format == PSP_ME_MUSIC_FORMAT_MP3) ? ME_MUSIC_CAP_MP3 :
           (format == PSP_ME_MUSIC_FORMAT_QOA) ? ME_MUSIC_CAP_QOA :
           (format == PSP_ME_MUSIC_FORMAT_OGG) ? ME_MUSIC_CAP_OGG :
                                                 ME_MUSIC_CAP_WAV;
    if ((mask & need) == 0u)
    {
        *reason = "cap";
        return (mode == 1) ? -1 : 0;
    }
    if (g_pspMeMusic != NULL)
    {
        *reason = "busy";
        return (mode == 1) ? -1 : 0;
    }
    return 1;
}

static uint32_t psp_me_source_read(PspMeMusic *m, unsigned char *dst, uint32_t max)
{
    uint32_t n = 0u;

    if (m == NULL || dst == NULL || max == 0u) return 0u;
    if (m->format == PSP_ME_MUSIC_FORMAT_WAV)
    {
        const uint64_t left = (m->wav_data_bytes > m->wav_data_read)
                                  ? (m->wav_data_bytes - m->wav_data_read) : 0ull;
        if (left == 0ull) return 0u;
        if ((uint64_t)max > left) max = (uint32_t)left;
    }
    if (m->file != NULL)
    {
        size_t got = fread(dst, 1u, (size_t)max, m->file);
        n = (uint32_t)got;
    }
    else
    {
        if (m->mem == NULL || m->mem_off >= m->mem_size) return 0u;
        {
            size_t left = m->mem_size - m->mem_off;
            n = (left < (size_t)max) ? (uint32_t)left : max;
            memcpy(dst, m->mem + m->mem_off, (size_t)n);
            m->mem_off += (size_t)n;
        }
    }
    if (m->format == PSP_ME_MUSIC_FORMAT_WAV) m->wav_data_read += (uint64_t)n;
    return n;
}

static int psp_me_source_rewind(PspMeMusic *m)
{
    if (m == NULL) return 0;
    if (m->format == PSP_ME_MUSIC_FORMAT_WAV)
    {
        if (m->file != NULL)
        {
            clearerr(m->file);
            if (fseek(m->file, (long)m->wav_data_offset, SEEK_SET) != 0) return 0;
        }
        else
        {
            if (m->wav_data_offset > (uint64_t)m->mem_size) return 0;
            m->mem_off = (size_t)m->wav_data_offset;
        }
        m->wav_data_read = 0ull;
        return 1;
    }
    if (m->file != NULL)
    {
        clearerr(m->file);
        return fseek(m->file, 0, SEEK_SET) == 0;
    }
    m->mem_off = 0u;
    return 1;
}

static int psp_me_metadata(PspMeMusic *m, const char *fileName,
                           const unsigned char *data, int dataSize,
                           uint32_t *rate_out, uint32_t *ch_out,
                           uint64_t *frames_out)
{
    uint32_t rate = 0u, ch = 0u;
    uint64_t frames = 0u;

    if (m->format == PSP_ME_MUSIC_FORMAT_MP3)
    {
#if SUPPORT_FILEFORMAT_MP3
        drmp3 mp3;
        memset(&mp3, 0, sizeof(mp3));
        if (fileName != NULL)
        {
            if (!drmp3_init_file(&mp3, fileName, NULL)) return 0;
        }
        else
        {
            if (!drmp3_init_memory(&mp3, (const void *)data, (size_t)dataSize, NULL)) return 0;
        }
        rate = (uint32_t)mp3.sampleRate;
        ch = (uint32_t)mp3.channels;
        frames = (uint64_t)drmp3_get_pcm_frame_count(&mp3);
        drmp3_uninit(&mp3);
#else
        (void)fileName;
        (void)data;
        (void)dataSize;
        return 0;
#endif
    }
    else if (m->format == PSP_ME_MUSIC_FORMAT_QOA)
    {
        uint32_t n = psp_me_source_read(m, m->pending, PSP_ME_MUSIC_STAGE);
        uint32_t accepted = 0u;
        int vrc;

        if (n == 0u) return 0;
        vrc = me_music_input_feed(&m->validator, m->pending, n, &accepted);
        if (vrc == ME_MUSIC_INPUT_ERR_FORMAT || vrc == ME_MUSIC_INPUT_ERR_ARG ||
            accepted != n) return 0;
        if (m->validator.channels == 0u || m->validator.sample_rate == 0u ||
            m->validator.samples_total == 0u) return 0;
        rate = m->validator.sample_rate;
        ch = m->validator.channels;
        frames = (uint64_t)m->validator.samples_total;
        if (!psp_me_source_rewind(m)) return 0;
        if (me_music_input_init(&m->validator, m->format) != ME_MUSIC_INPUT_OK) return 0;
        m->pending_len = 0u;
        m->pending_off = 0u;
    }
    else if (m->format == PSP_ME_MUSIC_FORMAT_OGG)
    {
#if SUPPORT_FILEFORMAT_OGG
        stb_vorbis *v = NULL;
        stb_vorbis_info info;

        if (fileName != NULL)
        {
            FILE *f = fopen(fileName, "rb");
            if (f == NULL) return 0;
            v = stb_vorbis_open_file(f, TRUE, NULL, NULL);
            if (v == NULL) { fclose(f); return 0; }
        }
        else
        {
            v = stb_vorbis_open_memory((unsigned char *)data, dataSize, NULL, NULL);
            if (v == NULL) return 0;
        }
        info = stb_vorbis_get_info(v);
        rate = (uint32_t)info.sample_rate;
        ch = (uint32_t)info.channels;
        frames = (uint64_t)stb_vorbis_stream_length_in_samples(v);
        stb_vorbis_close(v);
#else
        (void)fileName;
        (void)data;
        (void)dataSize;
        return 0;
#endif
    }
    else if (m->format == PSP_ME_MUSIC_FORMAT_WAV)
    {
        me_music_wav_info info;
        me_wav_stream_result wrc;

        if (fileName != NULL)
        {
            long end;

            if (m->file == NULL) return 0;
            wrc = me_music_wav_probe_file(m->file, &info);
            if (wrc != ME_WAV_STREAM_OK) return 0;
            if (fseek(m->file, 0, SEEK_END) != 0) return 0;
            end = ftell(m->file);
            if (end < 0 || (uint64_t)end < info.data_offset + info.data_bytes) return 0;
            if (fseek(m->file, (long)info.data_offset, SEEK_SET) != 0) return 0;
        }
        else
        {
            if (data == NULL || dataSize <= 0 || (uint64_t)dataSize > 0xFFFFFFFFull)
                return 0;
            wrc = me_music_wav_probe_memory(data, (uint32_t)dataSize, &info);
            if (wrc != ME_WAV_STREAM_OK) return 0;
            if (info.data_offset > (uint64_t)dataSize ||
                info.data_bytes > (uint64_t)dataSize - info.data_offset) {
                return 0;
            }
            m->mem_off = (size_t)info.data_offset;
        }
        m->wav_format = info.wav_format;
        m->wav_block_align = info.block_align;
        m->wav_data_offset = info.data_offset;
        m->wav_data_bytes = info.data_bytes;
        m->wav_data_read = 0ull;
        rate = info.sample_rate;
        ch = info.channels;
        frames = info.total_frames;
    }
    else return 0;

    if (rate < 8000u || rate > 192000u) return 0;
    if (ch != 1u && ch != 2u) return 0;
    if (frames == 0u) return 0;
    if (rate_out != NULL) *rate_out = rate;
    if (ch_out != NULL) *ch_out = ch;
    if (frames_out != NULL) *frames_out = frames;
    return 1;
}

static void psp_me_free_context(PspMeMusic *m)
{
    if (m == NULL) return;
    if (m->file != NULL)
    {
        fclose(m->file);
        m->file = NULL;
    }
    m->magic = 0u;
    RL_FREE(m);
}

/* Returns 1 on a successfully created me_music context; 0 on failure with
 * *reason naming the fallback/rejection reason. */
static int psp_me_create_context(PspMeMusic *m, int ctxType, uint32_t format,
                                 const char *fileName, const unsigned char *data,
                                 int dataSize, const char **reason)
{
    me_music_desc desc;
    me_result rc;
    uint32_t rate = 0u, ch = 0u;
    uint64_t frames = 0u;

    *reason = "metadata";
    m->magic = PSP_ME_MUSIC_MAGIC;
    m->ctxType = ctxType;
    m->format = format;
    m->gain = 1.0f;
    m->pan = 0.0f;
    m->pitch = 1.0f;
    if (format != PSP_ME_MUSIC_FORMAT_WAV &&
        me_music_input_init(&m->validator, format) != ME_MUSIC_INPUT_OK) return 0;
    if (fileName != NULL)
    {
        m->file = fopen(fileName, "rb");
        if (m->file == NULL) { *reason = "format"; return 0; }
    }
    else
    {
        if (data == NULL || dataSize <= 0) { *reason = "format"; return 0; }
        m->mem = data;
        m->mem_size = (size_t)dataSize;
        m->mem_off = 0u;
    }
    if (!psp_me_metadata(m, fileName, data, dataSize, &rate, &ch, &frames))
    {
        *reason = "metadata";
        return 0;
    }
    memset(&desc, 0, sizeof(desc));
    desc.struct_size = (uint32_t)sizeof(desc);
    desc.format = format;
    desc.channels = ch;
    desc.sample_rate = rate;
    desc.pcm_frames = 0u;
    if (format == PSP_ME_MUSIC_FORMAT_WAV)
    {
        desc.reserved[0] = m->wav_format;
        desc.reserved[1] = m->wav_block_align;
    }
    rc = me_music_create(g_meAudio, &desc, &m->handle);
    if (rc != ME_AUDIO_OK)
    {
        *reason = (rc == ME_AUDIO_ERR_LIMIT) ? "busy" :
                  (rc == ME_AUDIO_ERR_BACKEND) ? "cap" : "create";
        return 0;
    }
    m->sample_rate = rate;
    m->channels = ch;
    m->length_frames = frames;
    m->length_seconds = (float)((double)frames / (double)rate);
    m->pending_len = 0u;
    m->pending_off = 0u;
    return 1;
}

static void psp_me_publish(PspMeMusic *m, Music *out, int ctxType)
{
    uint32_t fc = (m->length_frames > 0xFFFFFFFFull) ? 0xFFFFFFFFu
                                                      : (uint32_t)m->length_frames;

    if (fc == 0u) fc = 1u;
    memset(out, 0, sizeof(*out));
    out->ctxType = ctxType;
    out->ctxData = m;
    out->frameCount = fc;
    out->looping = true;
    out->stream.buffer = NULL;
    out->stream.processor = NULL;
    out->stream.sampleRate = m->sample_rate;
    out->stream.sampleSize = 16u;
    out->stream.channels = 2u;
    g_pspMeMusic = m;
}

static int psp_me_music_try_load_file(const char *fileName, Music *out)
{
    int ctxType = 0;

    uint32_t format = 0u;
    const char *reason = NULL;
    PspMeMusic *m;
    int sel;

    g_pspMeFallbackReason = NULL;
    if (!psp_me_detect_format(fileName, &ctxType, &format)) return 0;
    sel = psp_me_select(format, &reason);
    if (sel == 0)
    {
        if (reason != NULL) g_pspMeFallbackReason = reason;
        return 0;
    }
    if (sel < 0)
    {
        TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=%s",
                 psp_fmt_name_for_ctx(ctxType), reason ? reason : "backend");
        return -1;
    }
    m = (PspMeMusic *)RL_CALLOC(1, sizeof(PspMeMusic));
    if (m == NULL)
    {
        if (PSP_MUSIC_BACKEND_MODE == 1)
        {
            TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=memory",
                     psp_fmt_name_for_ctx(ctxType));
            return -1;
        }
        g_pspMeFallbackReason = "memory";
        return 0;
    }
    if (!psp_me_create_context(m, ctxType, format, fileName, NULL, 0, &reason))
    {
        psp_me_free_context(m);
        if (PSP_MUSIC_BACKEND_MODE == 1)
        {
            TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=%s",
                     psp_fmt_name_for_ctx(ctxType), reason ? reason : "metadata");
            return -1;
        }
        g_pspMeFallbackReason = reason;
        return 0;
    }
    psp_me_publish(m, out, ctxType);
    g_routeMeMusic++;
    TRACELOG(LOG_INFO, "AUDIO: music fmt=%s path=me_music codec=%s",
             psp_fmt_name_for_ctx(ctxType), psp_me_codec_name(format));
    return 1;
}

static int psp_me_music_try_load_memory(const char *fileType, const unsigned char *data,
                                       int dataSize, Music *out)
{
    int ctxType = 0;
    uint32_t format = 0u;
    const char *reason = NULL;
    PspMeMusic *m;
    int sel;

    g_pspMeFallbackReason = NULL;
    if (!psp_me_detect_format(fileType, &ctxType, &format)) return 0;
    sel = psp_me_select(format, &reason);
    if (sel == 0)
    {
        if (reason != NULL) g_pspMeFallbackReason = reason;
        return 0;
    }
    if (sel < 0)
    {
        TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=%s",
                 psp_fmt_name_for_ctx(ctxType), reason ? reason : "backend");
        return -1;
    }
    m = (PspMeMusic *)RL_CALLOC(1, sizeof(PspMeMusic));
    if (m == NULL)
    {
        if (PSP_MUSIC_BACKEND_MODE == 1)
        {
            TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=memory",
                     psp_fmt_name_for_ctx(ctxType));
            return -1;
        }
        g_pspMeFallbackReason = "memory";
        return 0;
    }
    if (!psp_me_create_context(m, ctxType, format, NULL, data, dataSize, &reason))
    {
        psp_me_free_context(m);
        if (PSP_MUSIC_BACKEND_MODE == 1)
        {
            TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=unsupported reason=%s",
                     psp_fmt_name_for_ctx(ctxType), reason ? reason : "metadata");
            return -1;
        }
        g_pspMeFallbackReason = reason;
        return 0;
    }
    psp_me_publish(m, out, ctxType);
    g_routeMeMusic++;
    TRACELOG(LOG_INFO, "AUDIO: music fmt=%s path=me_music codec=%s",
             psp_fmt_name_for_ctx(ctxType), psp_me_codec_name(format));
    return 1;
}

static void PspMusicLogCpuPath(int ctxType)
{
    const char *fmt = psp_fmt_name_for_ctx(ctxType);
    const char *reason = g_pspMeFallbackReason;

    g_pspMeFallbackReason = NULL;
    if (fmt == NULL) return;
    g_routeCpu++;
    if (reason != NULL)
    {
        if (strcmp(reason, "forced") == 0) g_routeCpuForced++;
        else if (strcmp(reason, "busy") == 0) g_routeCpuBusy++;
        else g_routeCpuOther++;
    }
    else g_routeCpuOther++;
    if (reason != NULL)
    {
        TRACELOG(LOG_INFO, "AUDIO: music fmt=%s path=cpu_stream codec=cpu reason=%s",
                 fmt, reason);
    }
    else
    {
        TRACELOG(LOG_INFO, "AUDIO: music fmt=%s path=cpu_stream codec=cpu", fmt);
    }
}

static void psp_me_warn(PspMeMusic *m, unsigned int bit, const char *what)
{
    if (m == NULL || (m->warns & bit) != 0u) return;
    m->warns |= bit;
    TRACELOG(LOG_WARNING, "AUDIO: %s is unsupported for Music on the me_music path", what);
}

static void psp_me_fail(PspMeMusic *m, const char *why)
{
    const char *fmt;

    if (m == NULL) return;
    if (!m->error)
    {
        fmt = psp_fmt_name_for_ctx(m->ctxType);
        m->error = 1u;
        m->ended = 1u;
        m->playing = 0u;
        TRACELOG(LOG_WARNING, "AUDIO: music fmt=%s path=me_music error=%s",
                 fmt ? fmt : "?", why);
    }
    if (g_meAudio != NULL && m->handle != 0u) (void)me_music_stop(g_meAudio, m->handle);
}

static int psp_me_write_pending(PspMeMusic *m)
{
    uint32_t accepted = 0u;
    me_result rc;

    if (m->pending_len == 0u) return 1;
    rc = me_music_write(g_meAudio, m->handle, m->pending + m->pending_off,
                        m->pending_len, &accepted);
    if (rc != ME_AUDIO_OK)
    {
        psp_me_fail(m, "write");
        return 0;
    }
    if (accepted == 0u) return 1;
    m->pending_off += accepted;
    m->pending_len -= accepted;
    if (m->pending_len == 0u) m->pending_off = 0u;
    return 1;
}

static void psp_me_pump_one(PspMeMusic *m)
{
    uint32_t n, accepted = 0u;
    int vrc;

    if (m == NULL || m->error != 0u || g_meAudio == NULL || m->handle == 0u) return;
    if (m->pending_len > 0u)
    {
        (void)psp_me_write_pending(m);
        return;
    }
    if (m->source_done != 0u) return;
    n = psp_me_source_read(m, m->pending, PSP_ME_MUSIC_STAGE);
    if (n == 0u)
    {
        if (m->file != NULL && ferror(m->file))
        {
            psp_me_fail(m, "read");
            return;
        }
        if (m->format == PSP_ME_MUSIC_FORMAT_WAV)
        {
            if (m->wav_data_read < m->wav_data_bytes)
            {
                psp_me_fail(m, "malformed");
                return;
            }
        }
        else if (me_music_input_finish(&m->validator) != ME_MUSIC_INPUT_OK)
        {
            psp_me_fail(m, "malformed");
            return;
        }
        if (m->flushed == 0u)
        {
            me_result rc = me_music_flush(g_meAudio, m->handle);

            if (rc != ME_AUDIO_OK && rc != ME_AUDIO_ERR_STATE)
            {
                psp_me_fail(m, "flush");
                return;
            }
            m->flushed = 1u;
        }
        m->source_done = 1u;
        return;
    }
    if (m->format == PSP_ME_MUSIC_FORMAT_WAV)
    {
        m->pending_len = n;
        m->pending_off = 0u;
        (void)psp_me_write_pending(m);
        return;
    }
    vrc = me_music_input_feed(&m->validator, m->pending, n, &accepted);
    if (vrc == ME_MUSIC_INPUT_ERR_FORMAT || vrc == ME_MUSIC_INPUT_ERR_ARG ||
        accepted != n)
    {
        psp_me_fail(m, "malformed");
        return;
    }
    m->pending_len = accepted;
    m->pending_off = 0u;
    (void)psp_me_write_pending(m);
}

static void psp_me_prefill(PspMeMusic *m)
{
    for (int i = 0; i < 4; i++)
    {
        if (m->error != 0u || m->source_done != 0u) break;
        psp_me_pump_one(m);
        if (m->pending_len > 0u) break; /* ring full/backpressure */
    }
}

static void psp_me_apply_controls(PspMeMusic *m)
{
    int32_t gain = (int32_t)lrintf(m->gain * 32767.0f);
    int32_t pan = (m->pan >= 0.0f) ? (int32_t)lrintf(m->pan * 32767.0f)
                                   : (int32_t)lrintf(m->pan * 32768.0f);
    int32_t pitch = (int32_t)lrintf(m->pitch * 65536.0f);

    if (gain < 0) gain = 0;
    if (gain > 32767) gain = 32767;
    if (pan < -32768) pan = -32768;
    if (pan > 32767) pan = 32767;
    if (pitch < 16384) pitch = 16384;
    if (pitch > 262144) pitch = 262144;
    if (g_meAudio == NULL || m->handle == 0u) return;
    (void)me_music_set_gain(g_meAudio, m->handle, gain);
    (void)me_music_set_pan(g_meAudio, m->handle, pan);
    (void)me_music_set_pitch(g_meAudio, m->handle, pitch);
}

static int psp_me_restart(PspMeMusic *m)
{
    me_result rc;

    if (m == NULL || g_meAudio == NULL || m->handle == 0u) return 0;
    rc = me_music_reset(g_meAudio, m->handle);
    if (rc != ME_AUDIO_OK)
    {
        psp_me_fail(m, "reset");
        return 0;
    }
    if (!psp_me_source_rewind(m))
    {
        psp_me_fail(m, "seek");
        return 0;
    }
    if (m->format != PSP_ME_MUSIC_FORMAT_WAV &&
        me_music_input_init(&m->validator, m->format) != ME_MUSIC_INPUT_OK)
    {
        psp_me_fail(m, "validator");
        return 0;
    }
    m->pending_len = 0u;
    m->pending_off = 0u;
    m->source_done = 0u;
    m->flushed = 0u;
    m->error = 0u;
    m->ended = 0u;
    m->paused = 0u;
    psp_me_apply_controls(m);
    psp_me_prefill(m);
    if (m->error != 0u) return 0;
    rc = me_music_play(g_meAudio, m->handle);
    if (rc != ME_AUDIO_OK)
    {
        psp_me_fail(m, "play");
        return 0;
    }
    m->playing = 1u;
    return 1;
}

static void PspMeMusicPlay(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    if (m == NULL || g_meAudio == NULL) return;
    (void)psp_me_restart(m);
}

static void PspMeMusicStop(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    if (m == NULL) return;
    if (g_meAudio != NULL && m->handle != 0u) (void)me_music_stop(g_meAudio, m->handle);
    m->playing = 0u;
    m->paused = 0u;
}

static void PspMeMusicPause(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    if (m == NULL || !m->playing || m->paused || g_meAudio == NULL) return;
    if (me_music_pause(g_meAudio, m->handle, 1) == ME_AUDIO_OK) m->paused = 1u;
}

static void PspMeMusicResume(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    if (m == NULL || !m->playing || !m->paused || g_meAudio == NULL) return;
    if (me_music_pause(g_meAudio, m->handle, 0) == ME_AUDIO_OK) m->paused = 0u;
}

static bool PspMeMusicIsPlaying(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    return (m != NULL) && m->playing && !m->paused && !m->ended && !m->error;
}

static void PspMeMusicUpdate(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);
    me_music_info info;

    if (m == NULL || !m->playing || m->paused || m->error != 0u ||
        g_meAudio == NULL) return;
    psp_me_pump_one(m);
    if (m->error != 0u) return;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    if (me_music_status(g_meAudio, m->handle, &info) != ME_AUDIO_OK) return;
    if (info.last_error != 0u)
    {
        psp_me_fail(m, "decoder");
        return;
    }
    if (m->source_done != 0u && m->flushed != 0u &&
        info.state == ME_MUSIC_STOPPED)
    {
        if (music.looping)
        {
            (void)psp_me_restart(m);
        }
        else
        {
            m->ended = 1u;
            m->playing = 0u;
            m->paused = 0u;
            (void)me_music_stop(g_meAudio, m->handle);
        }
    }
}

static void PspMeMusicSeek(Music music, float position)
{
    PspMeMusic *m = PspMeMusicState(music);

    (void)position;
    if (m != NULL) psp_me_warn(m, 1u << 0, "SeekMusicStream");
}

static void PspMeMusicSetVolume(Music music, float volume)
{
    PspMeMusic *m = PspMeMusicState(music);
    int32_t q15;

    if (m == NULL) return;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    m->gain = volume;
    q15 = (int32_t)lrintf(volume * 32767.0f);
    if (q15 < 0) q15 = 0;
    if (q15 > 32767) q15 = 32767;
    if (g_meAudio != NULL && m->handle != 0u)
        (void)me_music_set_gain(g_meAudio, m->handle, q15);
}

static void PspMeMusicSetPan(Music music, float pan)
{
    PspMeMusic *m = PspMeMusicState(music);
    int32_t q15;

    if (m == NULL) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    m->pan = pan;
    q15 = (pan >= 0.0f) ? (int32_t)lrintf(pan * 32767.0f)
                        : (int32_t)lrintf(pan * 32768.0f);
    if (q15 < -32768) q15 = -32768;
    if (q15 > 32767) q15 = 32767;
    if (g_meAudio != NULL && m->handle != 0u)
        (void)me_music_set_pan(g_meAudio, m->handle, q15);
}

static void PspMeMusicSetPitch(Music music, float pitch)
{
    PspMeMusic *m = PspMeMusicState(music);
    int32_t q16;

    if (m == NULL) return;
    if (pitch < 0.25f) pitch = 0.25f;
    if (pitch > 4.0f) pitch = 4.0f;
    m->pitch = pitch;
    q16 = (int32_t)lrintf(pitch * 65536.0f);
    if (q16 < 16384) q16 = 16384;
    if (q16 > 262144) q16 = 262144;
    if (g_meAudio != NULL && m->handle != 0u)
        (void)me_music_set_pitch(g_meAudio, m->handle, q16);
}

static float PspMeMusicTimeLength(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    return (m != NULL) ? m->length_seconds : 0.0f;
}

static float PspMeMusicTimePlayed(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);
    me_music_info info;
    double seconds;

    if (m == NULL || g_meAudio == NULL || m->handle == 0u) return 0.0f;
    memset(&info, 0, sizeof(info));
    info.struct_size = (uint32_t)sizeof(info);
    if (me_music_status(g_meAudio, m->handle, &info) != ME_AUDIO_OK) return 0.0f;
    {
        const uint32_t rate = (info.sample_rate != 0u) ? info.sample_rate : m->sample_rate;

        if (rate == 0u) return 0.0f;
        seconds = (double)info.position / (double)rate;
    }
    if (seconds < 0.0) seconds = 0.0;
    if (m->length_seconds > 0.0f && seconds > (double)m->length_seconds)
        seconds = (double)m->length_seconds;
    return (float)seconds;
}

static void PspMeMusicUnload(Music music)
{
    PspMeMusic *m = PspMeMusicState(music);

    if (m == NULL) return;
    if (g_meAudio != NULL && m->handle != 0u)
    {
        (void)me_music_stop(g_meAudio, m->handle);
        if (me_music_close(g_meAudio, m->handle) != ME_AUDIO_OK)
            TRACELOG(LOG_WARNING, "AUDIO: me_music_close failed while unloading Music");
    }
    if (g_pspMeMusic == m) g_pspMeMusic = NULL;
    psp_me_free_context(m);
}

static void raudio_psp_log_stats(void) { }

static inline int16_t me_f32_to_s16(float v)
{
    return raudioMeF32ToS16(v);
}

/* Convert a chunk of the caller's format to interleaved stereo S16/f32. */
static void me_chunk_to_s16(const unsigned char *src, unsigned int channels,
                            unsigned int sampleSize, int frames, int16_t *out)
{
    if ((sampleSize == 16u) && (channels == 2u))
    {
        memcpy(out, src, (size_t)frames*2u*sizeof(int16_t));
        return;
    }
    if (sampleSize == 16u)
    {
        const int16_t *s = (const int16_t *)src;
        for (int f = 0; f < frames; f++)
        {
            const int16_t *p = s + (size_t)f*channels;
            int16_t l = p[0];
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? p[1] : l;
        }
        return;
    }
    if (sampleSize == 8u)
    {
        for (int f = 0; f < frames; f++)
        {
            const unsigned char *p = src + (size_t)f*channels;
            int16_t l = (int16_t)(((int)p[0] - 128) << 8);
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? (int16_t)(((int)p[1] - 128) << 8) : l;
        }
        return;
    }
    {
        const float *srcF = (const float *)src;
        for (int f = 0; f < frames; f++)
        {
            const float *p = srcF + (size_t)f*channels;
            int16_t l = me_f32_to_s16(p[0]);
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? me_f32_to_s16(p[1]) : l;
        }
    }
}

static void me_chunk_to_f32(const unsigned char *src, unsigned int channels,
                            unsigned int sampleSize, int frames, float *out)
{
    if ((sampleSize == 32u) && (channels == 2u))
    {
        memcpy(out, src, (size_t)frames*2u*sizeof(float));
        return;
    }
    if (sampleSize == 32u)
    {
        const float *srcF = (const float *)src;
        for (int f = 0; f < frames; f++)
        {
            const float *p = srcF + (size_t)f*channels;
            float l = p[0];
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? p[1] : l;
        }
        return;
    }
    if (sampleSize == 16u)
    {
        const int16_t *s = (const int16_t *)src;
        for (int f = 0; f < frames; f++)
        {
            const int16_t *p = s + (size_t)f*channels;
            float l = (float)p[0]/32768.0f;
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? (float)p[1]/32768.0f : l;
        }
        return;
    }
    {
        for (int f = 0; f < frames; f++)
        {
            const unsigned char *p = src + (size_t)f*channels;
            float l = ((float)p[0] - 128.0f)/128.0f;
            out[f*2 + 0] = l;
            out[f*2 + 1] = (channels > 1u)? (((float)p[1] - 128.0f)/128.0f) : l;
        }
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
#if PSP_AUDIO_EVENT_WAKE
    me_wake_stream_feeders();
#endif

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
#if PSP_AUDIO_EVENT_WAKE
            if (g_feederWakeSema >= 0) sceKernelSignalSema(g_feederWakeSema, 1);
#endif
            sceKernelWaitThreadEnd(feeder->thread, NULL);
            sceKernelDeleteThread(feeder->thread);
#if PSP_AUDIO_EVENT_WAKE
            if (streamFeeders == NULL && g_feederWakeSema >= 0)
            {
                TRACELOG(LOG_INFO, "AUDIO: feeder wakeups=%u timeouts=%u",
                         (unsigned)g_feederWakeups, (unsigned)g_feederTimeouts);
                sceKernelDeleteSema(g_feederWakeSema);
                g_feederWakeSema = -1;
            }
#endif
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
#if PSP_AUDIO_EVENT_WAKE
        if (g_feederWakeSema >= 0) sceKernelSignalSema(g_feederWakeSema, 1);
#endif
        sceKernelWaitThreadEnd(feeder->thread, NULL);
        sceKernelDeleteThread(feeder->thread);
        RL_FREE(feeder->raw);
        RL_FREE(feeder);
    }
#if PSP_AUDIO_EVENT_WAKE
    if (g_feederWakeSema >= 0)
    {
        TRACELOG(LOG_INFO, "AUDIO: feeder wakeups=%u timeouts=%u",
                 (unsigned)g_feederWakeups, (unsigned)g_feederTimeouts);
        sceKernelDeleteSema(g_feederWakeSema);
        g_feederWakeSema = -1;
    }
#endif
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
#if PSP_AUDIO_EVENT_WAKE
            if (g_feederWakeSema >= 0)
            {
                SceUInt t = 3000;
                if (sceKernelWaitSema(g_feederWakeSema, 1, &t) < 0) g_feederTimeouts++;
                else g_feederWakeups++;
            }
            else sceKernelDelayThread(3000);
#else
            sceKernelDelayThread(3000);
#endif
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
#if PSP_AUDIO_EVENT_WAKE
            me_stream_write_locked(st, feeder->raw, (int)feeder->frames, 0);
#else
            UpdateAudioStreamInLockedState(st, feeder->raw, (int)feeder->frames);
#endif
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
#if PSP_AUDIO_EVENT_WAKE
    if (g_feederWakeSema < 0) g_feederWakeSema = sceKernelCreateSema("stream_feeder_wake", 0, 0, 8, NULL);
#endif
    if (feeder->raw == NULL || feeder->thread < 0
#if PSP_AUDIO_EVENT_WAKE
        || (g_feederWakeSema < 0)
#endif
       )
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

bool raudioMeUpdateStatic(AudioBuffer *b, const void *data, int frameCount);
AudioBuffer *raudioMeLoadStaticFromWave(Wave wave);

static unsigned int me_next_asset_group(void)
{
    g_assetGroupSeq++;
    if (g_assetGroupSeq == 0u) g_assetGroupSeq = 1u;
    return g_assetGroupSeq;
}

/* S16b: convert one Wave straight to S16 and upload it into the dynamic pool.
 * No stereo float copy is retained; mono sources stay mono. */
AudioBuffer *raudioMeLoadStaticFromWave(Wave wave)
{
    AudioBuffer *b;
    int16_t *pcm;
    me_pcm_desc desc;
    me_asset asset = 0;
    unsigned int channels, frames, rate;

    if (g_meAudio == NULL || wave.data == NULL || wave.frameCount == 0u) return NULL;
    if (wave.channels != 1u && wave.channels != 2u) {
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio static sound channels=%u unsupported",
                 (unsigned)wave.channels);
        return NULL;
    }
    if (wave.sampleSize != 8 && wave.sampleSize != 16 && wave.sampleSize != 32) {
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio static sound sampleSize=%d unsupported",
                 (int)wave.sampleSize);
        return NULL;
    }

    channels = (unsigned int)wave.channels;
    frames = (unsigned int)wave.frameCount;
    rate = (wave.sampleRate != 0u)? (unsigned int)wave.sampleRate : 44100u;
    pcm = NULL;

    memset(&desc, 0, sizeof(desc));
    desc.struct_size = (uint32_t)sizeof(desc);
    desc.frames = frames;
    desc.sample_rate = rate;
    desc.channels = channels;
    desc.format = ME_AUDIO_FORMAT_S16;

    /* me_asset_upload_desc copies the payload synchronously into the pool, so a 16-bit
     * interleaved Wave can be uploaded straight from the caller's buffer. */
    if (wave.sampleSize == 16) {
        desc.data = wave.data;
    } else {
        pcm = (int16_t *)RL_MALLOC((size_t)frames * channels * sizeof(int16_t));
        if (pcm == NULL) return NULL;
        if (wave.sampleSize == 8) {
            const unsigned char *s = (const unsigned char *)wave.data;
            for (unsigned int i = 0; i < frames * channels; i++)
                pcm[i] = (int16_t)(((int)s[i] - 128) << 8);
        } else {
            const float *fl = (const float *)wave.data;
            for (unsigned int i = 0; i < frames * channels; i++)
                pcm[i] = me_f32_to_s16(fl[i]);
        }
        desc.data = pcm;
    }

    if (me_asset_upload_desc(g_meAudio, &desc, &asset) != ME_AUDIO_OK) {
        if (pcm != NULL) RL_FREE(pcm);
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio asset upload failed");
        return NULL;
    }
    if (pcm != NULL) RL_FREE(pcm);

    b = me_slot_alloc();
    if (b == NULL) {
        (void)me_asset_release(g_meAudio, asset);
        return NULL;
    }
    b->volume = 1.0f;
    b->pitch = 1.0f;
    b->pan = 0.0f;
    b->usage = AUDIO_BUFFER_USAGE_STATIC;
    b->sizeInFrames = frames;
    b->meFrames = frames;
    b->meChannels = channels;
    b->meRate = rate;
    b->asset = asset;
    b->assetReady = true;
    b->meOwnsAsset = true;
    b->assetGroup = me_next_asset_group();
    b->ownsData = true;          /* owns the asset; data is NULL */
    b->data = NULL;
    b->isSubBufferProcessed[0] = true;
    b->isSubBufferProcessed[1] = true;
    TrackAudioBuffer(b);
    return b;
}

/* S16b: UpdateSound on the ME arm re-uploads the shared asset group. Input is
 * raylib's documented 32-bit float stereo; mono assets stay mono. */
bool raudioMeUpdateStatic(AudioBuffer *b, const void *data, int frameCount)
{
    AudioBuffer *it;
    int16_t *pcm;
    me_pcm_desc desc;
    me_asset asset = 0;
    unsigned int frames, channels;

    if (g_meAudio == NULL || b == NULL || data == NULL || frameCount <= 0) return false;
    if (!b->assetReady) return false;
    if ((unsigned int)frameCount != b->sizeInFrames) {
        TRACELOG(LOG_WARNING, "AUDIO: UpdateSound requires the full frame count on the ME path");
        return false;
    }
    frames = (unsigned int)frameCount;
    channels = (b->meChannels == 1u)? 1u : 2u;
    {
        size_t pcmBytes = (size_t)frames * channels * sizeof(int16_t);
        pcm = NULL;
        if (pcmBytes <= ME_UPDATE_SCRATCH_MAX_BYTES)
        {
            if (pcmBytes > g_updateScratchBytes)
            {
                int16_t *grown = (int16_t *)RL_REALLOC(g_updateScratch, pcmBytes);
                if (grown != NULL)
                {
                    g_updateScratch = grown;
                    g_updateScratchBytes = pcmBytes;
                }
            }
            if (g_updateScratchBytes >= pcmBytes) pcm = g_updateScratch;
        }
        if (pcm == NULL)
        {
            pcm = (int16_t *)RL_MALLOC(pcmBytes);
            if (pcm == NULL) return false;
        }
    }
    int ownsPcm = (pcm != g_updateScratch);

    {
        const float *f = (const float *)data;
        if (channels == 2u) {
            for (unsigned int i = 0; i < frames * 2u; i++) pcm[i] = me_f32_to_s16(f[i]);
        } else {
            for (unsigned int i = 0; i < frames; i++) {
                const float v = 0.5f * (f[i*2u] + f[i*2u + 1u]);
                pcm[i] = me_f32_to_s16(v);
            }
        }
    }

    ma_mutex_lock(&AUDIO.System.lock);
    for (it = AUDIO.Buffer.first; it != NULL; it = it->next) {
        if (!it->assetReady) continue;
        if (b->assetGroup != 0u && it->assetGroup != b->assetGroup) continue;
        if (b->assetGroup == 0u && it != b) continue;
        for (int i = 0; i < it->voiceCount; i++)
            (void)me_voice_stop(g_meAudio, it->voices[i]);
        it->voiceCount = 0;
        it->playing = false;
        it->paused = false;
        it->frameCursorPos = 0;
        it->framesProcessed = 0;
    }
    ma_mutex_unlock(&AUDIO.System.lock);
    (void)me_fence_wait(g_meAudio, 250000u);
    (void)me_asset_release(g_meAudio, b->asset);
    for (it = AUDIO.Buffer.first; it != NULL; it = it->next) {
        if (b->assetGroup != 0u && it->assetGroup != b->assetGroup) continue;
        if (b->assetGroup == 0u && it != b) continue;
        it->assetReady = false;
        it->meOwnsAsset = false;
    }

    memset(&desc, 0, sizeof(desc));
    desc.struct_size = (uint32_t)sizeof(desc);
    desc.data = pcm;
    desc.frames = frames;
    desc.sample_rate = b->meRate ? b->meRate : 44100u;
    desc.channels = channels;
    desc.format = ME_AUDIO_FORMAT_S16;
    if (me_asset_upload_desc(g_meAudio, &desc, &asset) != ME_AUDIO_OK) {
        if (ownsPcm) RL_FREE(pcm);
        for (it = AUDIO.Buffer.first; it != NULL; it = it->next) {
            if (b->assetGroup != 0u && it->assetGroup != b->assetGroup) continue;
            if (b->assetGroup == 0u && it != b) continue;
            it->assetReady = false;
            it->meOwnsAsset = false;
        }
        TRACELOG(LOG_WARNING, "AUDIO: libmeaudio asset upload failed");
        return false;
    }
    if (ownsPcm) RL_FREE(pcm);

    for (it = AUDIO.Buffer.first; it != NULL; it = it->next) {
        if (b->assetGroup != 0u && it->assetGroup != b->assetGroup) continue;
        if (b->assetGroup == 0u && it != b) continue;
        it->asset = asset;
        it->assetReady = true;
        it->meOwnsAsset = (it == b);
        it->meChannels = channels;
    }
    return true;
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
    pcm = (int16_t *)RL_MALLOC((size_t)frames*channels*sizeof(int16_t));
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
    b->meOwnsAsset = true;
    if (b->assetGroup == 0u) b->assetGroup = me_next_asset_group();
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

/* The host API keeps a voice slot marked playing until it is stopped explicitly,
 * so a finished one-shot still looks live here. When the per-buffer history is
 * full, stop the oldest slot and shift instead of discarding the new play. */
static void me_evict_oldest_voice(AudioBuffer *b)
{
    if (b->voiceCount <= 0) return;

    (void)me_voice_stop(g_meAudio, b->voices[0]);
    g_voiceEvictions++;
    for (int i = 1; i < b->voiceCount; i++) b->voices[i - 1] = b->voices[i];
    b->voiceCount--;
}

/*----------------------------------------------------------------------------------
 * Device lifecycle
 *---------------------------------------------------------------------------------*/
void InitAudioDevice(void)
{
    me_audio_config cfg;

    if (AUDIO.System.isReady) return;

    me_slots_reset();
    AUDIO.Buffer.first = NULL;
    AUDIO.Buffer.last = NULL;

    memset(&cfg, 0, sizeof(cfg));
    cfg.struct_size = (uint32_t)sizeof(cfg);
    cfg.backend = ME_AUDIO_BACKEND_AUTO;
    cfg.block_frames = 0;
    cfg.pool_bytes = g_audioPoolBytes;
    if (cfg.pool_bytes != 0u &&
        (cfg.pool_bytes < ME_ABI_POOL_MIN_BYTES ||
         cfg.pool_bytes > ME_ABI_POOL_MAX_BYTES ||
         (cfg.pool_bytes % ME_ABI_POOL_ALIGN) != 0u)) {
        TRACELOG(LOG_WARNING, "AUDIO: invalid libmeaudio pool size %u bytes; using default",
                 (unsigned)cfg.pool_bytes);
        cfg.pool_bytes = 0u;
    }
    {
        const unsigned int pool_used = (cfg.pool_bytes != 0u) ? cfg.pool_bytes
                                                              : ME_ABI_POOL_DEFAULT_BYTES;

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
        TRACELOG(LOG_INFO, "AUDIO: libmeaudio pool=%u KiB", (unsigned)(pool_used / 1024u));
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
    while (AUDIO.Buffer.first != NULL) UnloadAudioBuffer(AUDIO.Buffer.first);
    AUDIO.Buffer.last = NULL;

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
            TRACELOG(LOG_INFO, "AUDIO: slots pool=%u used=%u peak=%u allocs=%u frees=%u exhausted=%u voices=%u evicted=%u",
                     (unsigned)ME_ADAPTER_BUFFER_SLOTS, g_slotUsed, g_slotPeak, g_slotAllocs,
                     g_slotFrees, g_slotExhausted, g_voicePlays, g_voiceEvictions);
            TRACELOG(LOG_INFO, "AUDIO: routes me_music=%u me_seq=%u cpu_stream=%u forced=%u busy=%u other=%u",
                     g_routeMeMusic, g_routeMeSeq, g_routeCpu, g_routeCpuForced,
                     g_routeCpuBusy, g_routeCpuOther);
        }
    }

    if (g_pspModuleMusic != NULL)
    {
        if (g_meAudio != NULL) (void)me_seq_stop(g_meAudio);
        g_pspModuleMusic->playing = false;
        g_pspModuleMusic->paused = false;
        g_pspModuleMusic = NULL;
    }
    if (g_pspMeMusic != NULL)
    {
        g_pspMeMusic->playing = 0u;
        g_pspMeMusic->paused = 0u;
        g_pspMeMusic->handle = 0u;
        g_pspMeMusic = NULL;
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
    RL_FREE(g_updateScratch);
    g_updateScratch = NULL;
    g_updateScratchBytes = 0;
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
    AudioBuffer *b = me_slot_alloc();
    (void)format;

    if (b == NULL) return NULL;
    if (g_meAudio == NULL) { me_slot_free(b); return NULL; }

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
            me_slot_free(b);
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
        if (buffer->meOwnsAsset)
        {
            AudioBuffer *heir = NULL;
            for (AudioBuffer *it = AUDIO.Buffer.first; it != NULL; it = it->next)
            {
                if (it == buffer) continue;
                if (!it->assetReady || (it->asset != buffer->asset)) continue;
                if ((buffer->assetGroup != 0u) && (it->assetGroup != buffer->assetGroup)) continue;
                heir = it;
                break;
            }
            if (heir != NULL)
            {
                heir->meOwnsAsset = true;
            }
            else
            {
                (void)me_asset_release(g_meAudio, buffer->asset);
            }
        }
        buffer->assetReady = false;
        buffer->meOwnsAsset = false;
    }

    if (buffer->ownsData) RL_FREE(buffer->data);
    buffer->data = NULL;
    me_slot_free(buffer);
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

    g_voicePlays++;
    me_drop_stale_voices(b);
    while (b->voiceCount >= ME_ADAPTER_MAX_VOICES) me_evict_oldest_voice(b);
    b->voices[b->voiceCount++] = voice;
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

static void me_stream_write_locked(AudioStream stream, const void *data, int frameCount, int wakeFeeders)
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

        const unsigned char *src = (const unsigned char *)data + (size_t)i*bpf;
        const void *writePcm = tmp;
        if (stream.buffer->processor == NULL)
        {
            if ((stream.channels == 2u) && (stream.sampleSize == 16u))
            {
                writePcm = (const void *)src;     /* already interleaved stereo S16 */
            }
            else
            {
                me_chunk_to_s16(src, stream.channels, stream.sampleSize, chunk, tmp);
            }
        }
        else
        {
            me_chunk_to_f32(src, stream.channels, stream.sampleSize, chunk, proc);
            for (rAudioProcessor *p = stream.buffer->processor; p != NULL; p = p->next)
            {
                if (p->process != NULL) p->process(proc, (unsigned int)chunk);
            }
            for (int k = 0; k < chunk*2; k++) tmp[k] = me_f32_to_s16(proc[k]);
        }
        if ((stream.channels == 1u) && (writePcm == (const void *)tmp))
        {
            for (int f = 0; f < chunk; f++) tmp[f] = tmp[f*2];
        }
        if (me_stream_write(g_meAudio, stream.buffer->stream, writePcm, (uint32_t)chunk,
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
#if PSP_AUDIO_EVENT_WAKE
    if (wakeFeeders) me_wake_stream_feeders();
#else
    (void)wakeFeeders;
#endif
}

void UpdateAudioStreamInLockedState(AudioStream stream, const void *data, int frameCount)
{
    me_stream_write_locked(stream, data, frameCount, 1);
}

