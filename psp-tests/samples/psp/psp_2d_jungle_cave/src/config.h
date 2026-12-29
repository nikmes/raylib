#ifndef CAVE_CONFIG_H
#define CAVE_CONFIG_H

/* Platform selection: the build defines exactly one CAVE_PLATFORM_* macro.
 * Legacy CAVE_VITA / CAVE_PLAYOS tokens remain for platform/ backends. */
#if !defined(CAVE_PLATFORM_PSP) && !defined(CAVE_PLATFORM_VITA) && \
    !defined(CAVE_PLATFORM_PLAYOS) && !defined(CAVE_PLATFORM_STUB)
  #if defined(CAVE_VITA)
    #define CAVE_PLATFORM_VITA 1
  #elif defined(CAVE_PLAYOS)
    #define CAVE_PLATFORM_PLAYOS 1
  #else
    #define CAVE_PLATFORM_PSP 1
  #endif
#endif
#if CAVE_PLATFORM_VITA && !defined(CAVE_VITA)
    #define CAVE_VITA 1
#endif
#if CAVE_PLATFORM_PLAYOS && !defined(CAVE_PLAYOS)
    #define CAVE_PLAYOS 1
#endif

/* Capability / quality profiles (Low PSP, Mid Vita, High PlayOS, Dev desktop, stub). */
#if CAVE_PLATFORM_PSP
  #define CAVE_TARGET_NAME "psp"
  #define CAVE_HAVE_HD_LAYERS 0
  #define CAVE_HAVE_CHUNK_STORE 1
  #define CAVE_HAVE_SCREEN_CAMERA 0
  #define CAVE_HAVE_POST_PASS 0
  #define CAVE_HAVE_VIDEO_BOUNDS 0
  #if defined(CAVE_PSP_POLISH)
    #define CAVE_HAVE_POLISH_FX 1
  #else
    #define CAVE_HAVE_POLISH_FX 0
  #endif
  #define CAVE_HAVE_WIDE_GLOW 0
  #define CAVE_GLOW_TEX_N 64
  #define CAVE_GLOW_OUTER_R 0.74f
  #define CAVE_GLOW_OUTER_A 0.34f
  #define CAVE_FOG_W 128
  #define CAVE_FOG_H 48
  #define CAVE_MIST_BANDS 1
  #define CAVE_HUD_FPS_WALLCLOCK 0
  #define CAVE_AUDIO_OGG 0
  #define CAVE_AUDIO_THUNDER_SYNTH 1
  #define CAVE_LOG_BOOT_STAGES 0
  #define CAVE_TITLE_BACK_QUITS 0
  #define CAVE_SAVE_LOG 0
  #define CAVE_CREDITS_PLATFORM_LINE "BUILT ON RAYLIB-PSP - NATIVE PSPGU"
  #define CAVE_NEXT_CAVE_HINT "X / START: NEXT CAVE"
  #define CAVE_PAUSE_HINT_ROOT "X: SELECT   O/SELECT: RESUME"
  #define CAVE_PAUSE_HINT_SUB "X: TOGGLE   O/SELECT: BACK"
  #define CAVE_TITLE_QUIT_HINT ""
#elif CAVE_PLATFORM_VITA
  #define CAVE_TARGET_NAME "vita"
  #define CAVE_HAVE_HD_LAYERS 1
  #define CAVE_HAVE_CHUNK_STORE 1
  #define CAVE_HAVE_SCREEN_CAMERA 1
  #define CAVE_HAVE_POST_PASS 1
  #define CAVE_HAVE_VIDEO_BOUNDS 0
  #define CAVE_HAVE_POLISH_FX 1
  #define CAVE_HAVE_WIDE_GLOW 0
  #define CAVE_GLOW_TEX_N 128
  #define CAVE_GLOW_OUTER_R 0.90f
  #define CAVE_GLOW_OUTER_A 0.28f
  #define CAVE_FOG_W 256
  #define CAVE_FOG_H 96
  #define CAVE_MIST_BANDS 2
  #define CAVE_HUD_FPS_WALLCLOCK 0
  #define CAVE_AUDIO_OGG 1
  #define CAVE_AUDIO_THUNDER_SYNTH 0
  #define CAVE_LOG_BOOT_STAGES 1
  #define CAVE_TITLE_BACK_QUITS 1
  #define CAVE_SAVE_LOG 1
  #define CAVE_CREDITS_PLATFORM_LINE "BUILT ON RAYLIB-PSP - NATIVE PSPGU"
  #define CAVE_NEXT_CAVE_HINT "X / START: NEXT CAVE"
  #define CAVE_PAUSE_HINT_ROOT "X: SELECT   O/SELECT: RESUME"
  #define CAVE_PAUSE_HINT_SUB "X: TOGGLE   O/SELECT: BACK"
  #define CAVE_TITLE_QUIT_HINT "O / SELECT: QUIT"
#elif CAVE_PLATFORM_PLAYOS
  #define CAVE_TARGET_NAME "playos"
  #define CAVE_HAVE_HD_LAYERS 1
  #define CAVE_HAVE_CHUNK_STORE 1
  #define CAVE_HAVE_SCREEN_CAMERA 1
  #define CAVE_HAVE_POST_PASS 1
  #define CAVE_HAVE_VIDEO_BOUNDS 1
  #define CAVE_HAVE_POLISH_FX 1
  #define CAVE_HAVE_WIDE_GLOW 1
  #define CAVE_GLOW_TEX_N 128
  #define CAVE_GLOW_OUTER_R 0.74f
  #define CAVE_GLOW_OUTER_A 0.34f
  #define CAVE_FOG_W 256
  #define CAVE_FOG_H 96
  #define CAVE_MIST_BANDS 2
  #define CAVE_HUD_FPS_WALLCLOCK 1
  #define CAVE_AUDIO_OGG 0
  #define CAVE_AUDIO_THUNDER_SYNTH 0
  #define CAVE_LOG_BOOT_STAGES 0
  #define CAVE_TITLE_BACK_QUITS 1
  #define CAVE_SAVE_LOG 1
  #define CAVE_CREDITS_PLATFORM_LINE "BUILT ON RAYLIB 6.0 - PLAYOS SDK"
  #define CAVE_NEXT_CAVE_HINT "A / START: NEXT CAVE"
  #define CAVE_PAUSE_HINT_ROOT "A: SELECT   B/SELECT: RESUME"
  #define CAVE_PAUSE_HINT_SUB "A: TOGGLE   B/SELECT: BACK"
  #define CAVE_TITLE_QUIT_HINT "B / SELECT: QUIT"
#else /* CAVE_PLATFORM_STUB: headless/portable proof profile */
  #define CAVE_TARGET_NAME "stub"
  #define CAVE_HAVE_HD_LAYERS 0
  #define CAVE_HAVE_CHUNK_STORE 0
  #define CAVE_HAVE_SCREEN_CAMERA 0
  #define CAVE_HAVE_POST_PASS 0
  #define CAVE_HAVE_VIDEO_BOUNDS 0
  #define CAVE_HAVE_POLISH_FX 0
  #define CAVE_HAVE_WIDE_GLOW 0
  #define CAVE_GLOW_TEX_N 64
  #define CAVE_GLOW_OUTER_R 0.74f
  #define CAVE_GLOW_OUTER_A 0.34f
  #define CAVE_FOG_W 128
  #define CAVE_FOG_H 48
  #define CAVE_MIST_BANDS 1
  #define CAVE_HUD_FPS_WALLCLOCK 0
  #define CAVE_AUDIO_OGG 0
  #define CAVE_AUDIO_THUNDER_SYNTH 0
  #define CAVE_LOG_BOOT_STAGES 0
  #define CAVE_TITLE_BACK_QUITS 0
  #define CAVE_SAVE_LOG 0
  #define CAVE_CREDITS_PLATFORM_LINE "BUILT ON RAYLIB - PORTABLE CORE"
  #define CAVE_NEXT_CAVE_HINT "X / START: NEXT CAVE"
  #define CAVE_PAUSE_HINT_ROOT "X: SELECT   B/SELECT: RESUME"
  #define CAVE_PAUSE_HINT_SUB "X: TOGGLE   B/SELECT: BACK"
  #define CAVE_TITLE_QUIT_HINT ""
#endif

#ifndef CAVE_CHUNK_STORE
    /* Card-backed chunk store is opt-in. Synchronous card I/O in worldInitLevel
     * measured 55-95 ms hitches on PS Vita at attract-demo start / level change,
     * while procedural generation is fast enough without it. Enable explicitly
     * with -DCAVE_CHUNK_STORE=1 (or CMake/Makefile CAVE_CHUNK_STORE=1). */
    #define CAVE_CHUNK_STORE 0
#endif

#ifndef CAVE_DELTA_JOURNAL
    /* Sparse per-room delta persistence (write-behind journal) for evicted LRU rooms. */
    #define CAVE_DELTA_JOURNAL 1
#endif

#ifndef CAVE_DEFER_LOGS
    /* Gameplay/event logs are formatted and queued, then flushed one line per frame.
     * On PS Vita each synchronous TraceLog write measured ~4 ms; bursts at demo start
     * and pickups pushed frames past vsync. Test arms keep direct logging so parity
     * baselines are unchanged. */
    #if defined(CAVE_TEST) || defined(TITLE_TEST)
        #define CAVE_DEFER_LOGS 0
    #else
        #define CAVE_DEFER_LOGS 1
    #endif
#endif

/* Legacy option defaults per profile (an explicit -D always wins). */
#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif
#ifndef CAVE_LIGHTS
    #define CAVE_LIGHTS 1
#endif
#if CAVE_PLATFORM_PSP
  #ifndef CAVE_HD_BACKDROP
    #define CAVE_HD_BACKDROP 0
  #endif
  #ifndef CAVE_POST
    #define CAVE_POST 0
  #endif
  #ifndef CAVE_POST_NATIVE
    #define CAVE_POST_NATIVE 0
  #endif
  #ifndef CAVE_INTERP
    #define CAVE_INTERP 0
  #endif
  #ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 2
  #endif
  #ifndef CAVE_DEPTH_FG
    #define CAVE_DEPTH_FG 0
  #endif
  #ifndef CAVE_DEPTH_MIST
    #define CAVE_DEPTH_MIST 0
  #endif
#elif CAVE_PLATFORM_VITA
  #ifndef CAVE_HD_BACKDROP
    #define CAVE_HD_BACKDROP 1
  #endif
  #ifndef CAVE_POST
    #define CAVE_POST 0
  #endif
  #ifndef CAVE_POST_NATIVE
    #define CAVE_POST_NATIVE 0
  #endif
  #ifndef CAVE_INTERP
    #define CAVE_INTERP 0
  #endif
  #ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 1
  #endif
  #ifndef CAVE_DEPTH_FG
    #define CAVE_DEPTH_FG 0
  #endif
  #ifndef CAVE_DEPTH_MIST
    #define CAVE_DEPTH_MIST 1
  #endif
#elif CAVE_PLATFORM_PLAYOS
  #ifndef CAVE_HD_BACKDROP
    #define CAVE_HD_BACKDROP 1
  #endif
  #ifndef CAVE_POST
    #if defined(CAVE_PLAYOS_DEVICE)
      #define CAVE_POST 1
    #else
      #define CAVE_POST 0
    #endif
  #endif
  #ifndef CAVE_POST_NATIVE
    #define CAVE_POST_NATIVE 1
  #endif
  #ifndef CAVE_INTERP
    #define CAVE_INTERP 1
  #endif
  #ifndef CAVE_LIGHT_DOWNSCALE
    #if defined(CAVE_PLAYOS_DEVICE)
      #define CAVE_LIGHT_DOWNSCALE 1
    #else
      #define CAVE_LIGHT_DOWNSCALE 2
    #endif
  #endif
  #ifndef CAVE_DEPTH_FG
    #define CAVE_DEPTH_FG 0
  #endif
  #ifndef CAVE_DEPTH_MIST
    #define CAVE_DEPTH_MIST 1
  #endif
#else /* stub */
  #ifndef CAVE_HD_BACKDROP
    #define CAVE_HD_BACKDROP 0
  #endif
  #ifndef CAVE_POST
    #define CAVE_POST 0
  #endif
  #ifndef CAVE_POST_NATIVE
    #define CAVE_POST_NATIVE 0
  #endif
  #ifndef CAVE_INTERP
    #define CAVE_INTERP 0
  #endif
  #ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 2
  #endif
  #ifndef CAVE_DEPTH_FG
    #define CAVE_DEPTH_FG 0
  #endif
  #ifndef CAVE_DEPTH_MIST
    #define CAVE_DEPTH_MIST 1
  #endif
#endif
#ifndef CAVE_PLAYOS_REFRESH
    #define CAVE_PLAYOS_REFRESH 60
#endif
#ifndef CAVE_ZOOM
    #define CAVE_ZOOM 1
#endif
#ifndef CAVE_ZOOM_EASE
    #define CAVE_ZOOM_EASE 0
#endif
#ifndef CAVE_ZOOM_PROBE
    #define CAVE_ZOOM_PROBE 0
#endif
#ifndef CAVE_ZOOM_TEST_INDEX
    #define CAVE_ZOOM_TEST_INDEX 1
#endif
#ifndef CAVE_ATTRACT_DEMO
    #define CAVE_ATTRACT_DEMO 1
#endif
#if defined(CAVE_TEST) || defined(TITLE_TEST)
    #undef CAVE_ATTRACT_DEMO
    #define CAVE_ATTRACT_DEMO 0
#endif
#ifndef CAVE_RENDER3D
    #if CAVE_PLATFORM_VITA
        #define CAVE_RENDER3D 0
    #else
        #define CAVE_RENDER3D 1
    #endif
#endif
#if defined(CAVE_TEST) || defined(TITLE_TEST)
    #undef CAVE_RENDER3D
    #define CAVE_RENDER3D 0
#endif
#ifndef CAVE_BACKDROP_2X
    #define CAVE_BACKDROP_2X 0
#endif
#if CAVE_PLATFORM_PLAYOS && CAVE_BACKDROP_2X
    #define CAVE_HAVE_BACKDROP_2X 1
#else
    #define CAVE_HAVE_BACKDROP_2X 0
#endif
#ifndef CAVE_DEPTH
    #define CAVE_DEPTH 1
#endif
#ifndef CAVE_DEPTH_SHADOWS
    #define CAVE_DEPTH_SHADOWS 1
#endif
#ifndef CAVE_DEPTH_HERO_LIGHT
    #define CAVE_DEPTH_HERO_LIGHT 1
#endif
#ifndef CAVE_DEPTH_TINT
    #define CAVE_DEPTH_TINT 1
#endif

#endif /* CAVE_CONFIG_H */
