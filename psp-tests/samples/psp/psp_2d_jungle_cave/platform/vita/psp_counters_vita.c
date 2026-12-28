/*
 * Vita replacement for the PSP link-time counter harness (psp_counters.c). main.c only
 * calls PspCountersReset/Dump/SwapCalls/SwapSeconds; the numbers come from v2d stats.
 */
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "../psp/psp_counters.h"

PspCounters pspCounters = { 0 };

void PspCountersReset(void)
{
    memset(&pspCounters, 0, sizeof(pspCounters));
}

double PspCountersSwapSeconds(void)
{
#if defined(CAVE_PROFILE)
    V2dProfStats ps;
    memset(&ps, 0, sizeof(ps));
    v2d_prof_get_stats(&ps);
    return (double)ps.span[V2D_PROF_SPAN_SUBMIT].avg_us * 1e-6;
#else
    return 0.0;
#endif
}

unsigned int PspCountersSwapCalls(void)
{
#if defined(CAVE_PROFILE)
    V2dProfStats ps;
    memset(&ps, 0, sizeof(ps));
    v2d_prof_get_stats(&ps);
    return ps.span[V2D_PROF_SPAN_SUBMIT].samples;
#else
    return 0u;
#endif
}

void PspCountersDump(const char *tag, int frames)
{
    V2dStats st;
    V2dTextureStats ts;
    V2dAudioStats as;
    V2dMemoryStats ms;
    memset(&st, 0, sizeof(st));
    memset(&ts, 0, sizeof(ts));
    memset(&as, 0, sizeof(as));
    memset(&ms, 0, sizeof(ms));
    v2d_stats(&st);
    v2d_texture_get_stats(&ts);
    v2d_audio_stats(&as);
    v2d_memory_stats(&ms);
    TraceLog(LOG_INFO,
             "COUNT %s frames=%d draws=%u verts=%u commands=%u tex_switches=%u tex_live=%u "
             "tex_bytes=%u tex_peak=%u font_pages=%u audio_xruns=%u audio_underruns=%u "
             "audio_clipped=%u audio_decode_errors=%u audio_mix_avg_us=%u audio_mix_max_us=%u "
             "cdram=%u/%u main=%u/%u audio=%u/%u",
             tag, frames, st.draws, st.vertices, st.commands, st.texture_switches, ts.live,
             ts.bytes, ts.peak_bytes, st.text_pages, as.xruns, as.music_underruns, as.clipped,
             as.decode_errors, as.mix_us_avg, as.mix_us_max, ms.cdram_used, ms.cdram_total,
             ms.main_used, ms.main_total, ms.audio_used, ms.audio_total);
    TraceLog(LOG_INFO, "v2d %s build=%s", v2d_version(), v2d_build_id());
#if defined(CAVE_PROFILE)
    V2dProfStats ps;
    memset(&ps, 0, sizeof(ps));
    v2d_prof_get_stats(&ps);
    TraceLog(LOG_INFO,
             "PROF %s samples=%u frame_ms=%.3f wait_ms=%.3f record_ms=%.3f submit_ms=%.3f",
             tag, ps.span[V2D_PROF_SPAN_FRAME].samples,
             (double)ps.span[V2D_PROF_SPAN_FRAME].avg_us * 1e-3,
             (double)ps.span[V2D_PROF_SPAN_WAIT].avg_us * 1e-3,
             (double)ps.span[V2D_PROF_SPAN_RECORD].avg_us * 1e-3,
             (double)ps.span[V2D_PROF_SPAN_SUBMIT].avg_us * 1e-3);
#endif
}
