#include "cave.h"
#include "audio.h"
#include "hal/hal.h"
#if CAVE_AUDIO_OGG
#include "audio_data.h"        /* shared spring/coin WAV blobs (assets/) */
#include "audio_data_ogg.h"    /* generated OGG music blob */
#else
#include "audio_data.h"
#endif

static Sound sJump = { 0 };
static Sound sCoin = { 0 };
static Sound sThunder = { 0 };
static Music bgm = { 0 };
static int jumpOk = 0, coinOk = 0, musicOk = 0, thunderOk = 0;

void audio_apply_settings_impl(void)
{
    if (musicOk)
    {
        SetMusicVolume(bgm, musicEnabled? 0.5f : 0.0f);
        if (musicEnabled) PlayMusicStream(bgm);
        else StopMusicStream(bgm);
    }
    if (jumpOk) SetSoundVolume(sJump, sfxEnabled? 0.55f : 0.0f);
    if (coinOk) SetSoundVolume(sCoin, sfxEnabled? 0.65f : 0.0f);
    if (thunderOk) SetSoundVolume(sThunder, sfxEnabled? 0.80f : 0.0f);
}

/* ------------------------------------------------------------------------------------------
 * Audio: jump/collect SFX + background XM module (ME sequencer, royalty-free assets)
 * ---------------------------------------------------------------------------------------- */

#if CAVE_AUDIO_THUNDER_SYNTH
/* procedural thunder: two sharp high-passed noise cracks followed by a rolling low-passed
 * rumble with sub-bass thump and decaying echoes; 2.0 s mono 22.05 kHz 16-bit (88 KiB heap),
 * loaded as a Sound at boot and played on each title-screen lightning strike */
Sound genThunderSound(void)
{
    const unsigned int sr = 22050;
    const float dur = 2.0f;
    const unsigned int n = (unsigned int)(sr*dur);
    short *pcm = (short *)MemAlloc(n*sizeof(short));
    if (pcm == NULL) return (Sound){ 0 };
    unsigned int seed = 0x9E3779B9u;
    float lpfast = 0.0f, lp1 = 0.0f, lp2 = 0.0f, lp3 = 0.0f;
    float peak = 0.0f;
    for (unsigned int i = 0; i < n; i++)
    {
        float tt = (float)i/(float)sr;
        seed = seed*1664525u + 1013904223u;
        float nz = (float)((int)((seed >> 9) & 0x7FFFu) - 16384)/16384.0f;
        lpfast += (nz - lpfast)*0.35f;
        float crack = nz - lpfast;
        float c1 = expf(-tt/0.030f)*0.95f;
        float tc = tt - 0.21f;
        float c2 = (tc > 0.0f)? expf(-tc/0.045f)*0.55f : 0.0f;
        float crackSig = crack*(c1 + c2);
        lp1 += (nz - lp1)*0.10f;
        lp2 += (lp1 - lp2)*0.035f;
        lp3 += (lp2 - lp3)*0.012f;
        float rumble = lp3*4.2f + lp2*0.9f;
        float u = tt - 0.03f;
        float env = 0.0f;
        if (u > 0.0f)
        {
            env = 0.95f*expf(-u*1.25f)*(0.74f + 0.26f*sinf(6.2831853f*1.35f*u + 0.7f));
            float u2 = u - 0.55f;
            if (u2 > 0.0f) env += 0.45f*expf(-u2*1.9f);
            float u3 = u - 1.15f;
            if (u3 > 0.0f) env += 0.22f*expf(-u3*2.4f);
        }
        float sub = sinf(6.2831853f*(46.0f - 8.0f*tt)*tt)*0.30f;
        float boom = (rumble + sub)*env;
        float smp = crackSig*0.85f + boom*0.80f;
        if (smp > 1.0f) smp = 1.0f; else if (smp < -1.0f) smp = -1.0f;
        float fade = (tt > dur - 0.12f)? (dur - tt)/0.12f : 1.0f;
        smp *= fade;
        if (fabsf(smp) > peak) peak = fabsf(smp);
        pcm[i] = (short)(smp*32767.0f);
    }
    if (peak > 0.001f)
    {
        float g = 0.88f/peak;
        for (unsigned int i = 0; i < n; i++) pcm[i] = (short)((float)pcm[i]*g);
    }
    Wave w = { 0 };
    w.frameCount = n;
    w.sampleRate = sr;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = pcm;
    Sound snd = LoadSoundFromWave(w);
    UnloadWave(w);
    return snd;
}
#endif

void audio_init_impl(void)
{
    InitAudioDevice();
    if (!IsAudioDeviceReady())
    {
        TraceLog(LOG_WARNING, "CAVE audio device unavailable");
        return;
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_spring_wav, (int)sizeof(audio_spring_wav));
        if (IsWaveValid(w))
        {
            sJump = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sJump)) { SetSoundVolume(sJump, 0.55f); jumpOk = 1; }
        }
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_coin_wav, (int)sizeof(audio_coin_wav));
        if (IsWaveValid(w))
        {
            sCoin = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sCoin)) { SetSoundVolume(sCoin, 0.65f); coinOk = 1; }
        }
    }
#if CAVE_AUDIO_THUNDER_SYNTH
    sThunder = genThunderSound();
    if (IsSoundValid(sThunder)) { SetSoundVolume(sThunder, sfxEnabled? 0.80f : 0.0f); thunderOk = 1; }
#endif
#if CAVE_AUDIO_OGG
    bgm = LoadMusicStreamFromMemory(".ogg", audio_creepy_cavern_ogg, (int)audio_creepy_cavern_ogg_size);
#else
    bgm = LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, (int)sizeof(audio_creepy_cavern_xm));
#endif
    if (IsMusicValid(bgm))
    {
        SetMusicVolume(bgm, musicEnabled? 0.5f : 0.0f);
        if (musicEnabled) PlayMusicStream(bgm);
        musicOk = 1;
    }
#if CAVE_AUDIO_OGG
    TraceLog(LOG_INFO, "CAVE audio jump=%d coin=%d music=%d thunder=%d bytes=%d",
             jumpOk, coinOk, musicOk, thunderOk, (int)audio_creepy_cavern_ogg_size);
#else
    TraceLog(LOG_INFO, "CAVE audio jump=%d coin=%d music=%d thunder=%d xmBytes=%d",
             jumpOk, coinOk, musicOk, thunderOk, (int)sizeof(audio_creepy_cavern_xm));
#endif
}

void audio_close_impl(void)
{
    if (musicOk) { StopMusicStream(bgm); UnloadMusicStream(bgm); musicOk = 0; }
    if (jumpOk) { UnloadSound(sJump); jumpOk = 0; }
    if (coinOk) { UnloadSound(sCoin); coinOk = 0; }
    if (thunderOk) { UnloadSound(sThunder); thunderOk = 0; }
    CloseAudioDevice();
}

void audio_init(void) { audio_init_impl(); }
void audio_close(void) { audio_close_impl(); }
void audio_apply_settings(void) { audio_apply_settings_impl(); }

void audio_play_jump(void)
{
    if (jumpOk && sfxEnabled) PlaySound(sJump);
}

void audio_play_coin(void)
{
    if (coinOk && sfxEnabled) PlaySound(sCoin);
}

void audio_play_thunder(void)
{
    if (thunderOk && sfxEnabled) PlaySound(sThunder);
}

void audio_update(void)
{
    if (musicOk && musicEnabled) UpdateMusicStream(bgm);
}

void audio_set_active(int active)
{
    if (active)
    {
        SetMasterVolume(1.0f);
        if (musicOk && musicEnabled) ResumeMusicStream(bgm);
    }
    else
    {
        if (musicOk && musicEnabled) PauseMusicStream(bgm);
        SetMasterVolume(0.0f);
    }
}
