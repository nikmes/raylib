# P9-S4 audio smoke test: Music, AudioStream and the S3 Sound modes.
#
#   make MODE=tone  COUNT=1  FRAMES=600            # S2 control: one tone
#   make MODE=api                                  # Sound/Wave API matrix
#   make MODE=mix   COUNT=16                       # 500 ms waves (16), 250 ms (32)
#   make MODE=pitch PITCH=0.5
#   make MODE=levels
#   make MODE=heap  COUNT=32
#   make MODE=music                                # OGG baseline + Music API matrix
#   make MODE=music FRAMES=18000 COUNT=8           # optional long music run
#   make MODE=musicmix COUNT=8 FRAMES=18000        # 5-minute soak
#   make MODE=stream STREAM_ARM=update|callback|processor
#   make MODE=lifecycle                            # 10 init/close cycles (P9-S5 T1)
#   make MODE=trackchange                          # OGG -> WAV live swap (P9-S5 T0)
#   make MODE=pan                                 # equal-power pan A/B via scope (default ME arm)
#   make MODE=update                              # UpdateSound stop/fence/replay (default ME arm)
#   make MODE=loadcycle                           # P9-S10 50x load/update/unload lifecycle + timings
#   make PSP_AUDIO_BACKEND=cpu MODE=...           # miniaudio fallback (needs CPU libraylib.a)
#
# Runtime libs must be appended after build.mak so its SDK stubs are linked first.

BUILD_PRX = 1
TARGET = audio_smoke
OBJS = main.o

CFLAGS = -Wall -I../profile
ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif

MODE ?= tone
COUNT ?= 16
FRAMES ?= 600
PITCH ?= 1.0
EOF_TEST ?= 0
MUSIC ?= /p9s4_target.ogg
MUSIC_WAV ?= /p9s4_sound.wav
STREAM_ARM ?= update
STREAM_BUFFER ?= 1024
AMPLITUDE ?= 0.20

ifeq ($(MODE),tone)
    CFLAGS += -DMODE_TONE
else ifeq ($(MODE),sound)
    CFLAGS += -DMODE_SOUND
else ifeq ($(MODE),api)
    CFLAGS += -DMODE_API
else ifeq ($(MODE),mix)
    CFLAGS += -DMODE_MIX
else ifeq ($(MODE),pitch)
    CFLAGS += -DMODE_PITCH
else ifeq ($(MODE),levels)
    CFLAGS += -DMODE_LEVELS
else ifeq ($(MODE),heap)
    CFLAGS += -DMODE_HEAP
else ifeq ($(MODE),music)
    CFLAGS += -DMODE_MUSIC
else ifeq ($(MODE),musicmix)
    CFLAGS += -DMODE_MUSICMIX
else ifeq ($(MODE),stream)
    CFLAGS += -DMODE_STREAM
else ifeq ($(MODE),lifecycle)
    CFLAGS += -DMODE_LIFECYCLE
else ifeq ($(MODE),trackchange)
    CFLAGS += -DMODE_TRACKCHANGE
else ifeq ($(MODE),pan)
    CFLAGS += -DMODE_PAN
else ifeq ($(MODE),update)
    CFLAGS += -DMODE_UPDATE
else ifeq ($(MODE),loadcycle)
    CFLAGS += -DMODE_LOADCYCLE
else
    $(error MODE must be tone, sound, api, mix, pitch, levels, heap, music, musicmix, stream, lifecycle, trackchange, pan, update or loadcycle)
endif

ifeq ($(STREAM_ARM),update)
    CFLAGS += -DSTREAM_UPDATE
else ifeq ($(STREAM_ARM),callback)
    CFLAGS += -DSTREAM_CALLBACK
else ifeq ($(STREAM_ARM),processor)
    CFLAGS += -DSTREAM_PROCESSOR
else
    $(error STREAM_ARM must be update, callback or processor)
endif

ifeq ($(MODE),mix)
    ifeq ($(shell test $(COUNT) -le 16 && echo yes),yes)
        WAVE_MS ?= 500
    else
        WAVE_MS ?= 250
    endif
    PSP_HEAP_SIZE_KB ?= 4096
else ifeq ($(MODE),heap)
    WAVE_MS ?= 100
    PSP_HEAP_SIZE_KB ?= 4096
else ifeq ($(MODE),musicmix)
    WAVE_MS ?= 500
    PSP_HEAP_SIZE_KB ?= 4096
else ifeq ($(MODE),music)
    WAVE_MS ?= 1000
    PSP_HEAP_SIZE_KB ?= 2048
else ifeq ($(MODE),api)
    WAVE_MS ?= 1000
    PSP_HEAP_SIZE_KB ?= 2048
else ifeq ($(MODE),trackchange)
    WAVE_MS ?= 1000
    PSP_HEAP_SIZE_KB ?= 2048
else
    WAVE_MS ?= 1000
    PSP_HEAP_SIZE_KB ?= 1024
endif

ifdef LOGFILE
    CFLAGS += -DLOG_FILE=\"$(LOGFILE)\"
endif

ifeq ($(EOF_TEST),1)
    CFLAGS += -DMUSIC_NATURAL_END=1
endif

CFLAGS += -DAUDIO_COUNT=$(COUNT) -DAUDIO_FRAMES=$(FRAMES) \
          -DAUDIO_PITCH=$(PITCH) -DAUDIO_WAVE_MS=$(WAVE_MS) \
          -DAUDIO_STREAM_BUFFER=$(STREAM_BUFFER) -DAUDIO_AMPLITUDE=$(AMPLITUDE) \
          -DMUSIC_PATH=\"$(MUSIC)\" -DMUSIC_WAV_PATH=\"$(MUSIC_WAV)\"

# S14 / P9-S9: libmeaudio (ME) is the default PSP audio arm. The default
# libraylib.a is self-contained (src/Makefile merges the libmeaudio runtime and
# entry points), so apps link -lraylib with no extra meaudio libraries.
# PSP_AUDIO_BACKEND=cpu selects the old miniaudio build as an explicit fallback.
PSP_AUDIO_BACKEND ?= meaudio
ME_AUDIO_ROOT ?= $(abspath $(dir $(firstword $(MAKEFILE_LIST)))../../../libmeaudio)
RAYLIB_LIB = -lraylib -lpspmath
ME_AUDIO_LIBS =
ifeq ($(PSP_AUDIO_BACKEND),meaudio)
    CFLAGS += -DPSP_AUDIO_MEAUDIO=1
    CFLAGS += -I$(ME_AUDIO_ROOT)/libs/libmeaudio/include -I$(ME_AUDIO_ROOT)/libs/libmeruntime/include
endif

NATIVE ?= 1
ifeq ($(NATIVE),1)
PSP_GU_LIB ?= -lpspgu_native
LIBS = $(RAYLIB_LIB) -lpng -lz $(PSP_GU_LIB) -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower $(ME_AUDIO_LIBS)
else
PSP_GU_LIB ?= -lGL
LIBS = $(RAYLIB_LIB) -lpng -lz $(PSP_GU_LIB) -lpspgum -lpspgu -lpspvfpu $(ME_AUDIO_LIBS)
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = audio smoke (P9-S5)

# PSP-1000: 32 MB. Never request the 40 MB partition the PSPSDK default asks for.
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
