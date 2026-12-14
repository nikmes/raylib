# P9-S8 listening demo: one clean, loud MP3, beginning to end, looped twice.
#
#   make                -> audio_demo.prx (stage host0:/country.mp3)
#   make PSP_AUDIO_BACKEND=meaudio -> libmeaudio arm (clean libraylib_meaudio.a)
#
# Runtime libs are appended after build.mak so its SDK stubs are linked first.

BUILD_PRX = 1
TARGET = audio_demo
OBJS = main.o

DEMO_MUSIC ?= /country.mp3
DEMO_LOOPS ?= 2

CFLAGS = -Wall -DDEMO_MUSIC_PATH=\"$(DEMO_MUSIC)\" -DDEMO_LOOPS=$(DEMO_LOOPS)

# S14 / P9-S9 audio arm selection (same convention as audio_smoke).
PSP_AUDIO_BACKEND ?= cpu
ME_AUDIO_ROOT ?= /home/psp/libmeaudio
ifeq ($(findstring street,$(PSPDEV)),street)
    ME_AUDIO_BUILD ?= $(ME_AUDIO_ROOT)/build/psp-release/libs/libmeaudio
else
    ME_AUDIO_BUILD ?= $(ME_AUDIO_ROOT)/build/psp-release-p1000/libs/libmeaudio
endif
ifeq ($(PSP_AUDIO_BACKEND),meaudio)
    RAYLIB_LIB = -lraylib_meaudio
    CFLAGS += -DPSP_AUDIO_MEAUDIO=1
    CFLAGS += -I$(ME_AUDIO_ROOT)/libs/libmeaudio/include -I$(ME_AUDIO_ROOT)/libs/libmeruntime/include
    ME_AUDIO_LIBS = -L$(ME_AUDIO_BUILD) -lmeaudio_api -lmeaudio_mod -lmeaudio \
                    -lme-core -lme-core-lib -lpspaudio -lpsppower -lm \
                    -Wl,-u,meLibOnProcess -Wl,-u,meLibHandler
else
    RAYLIB_LIB = -lraylib
    ME_AUDIO_LIBS =
endif

NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = $(RAYLIB_LIB) -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower $(ME_AUDIO_LIBS)
else
LIBS = $(RAYLIB_LIB) -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu $(ME_AUDIO_LIBS)
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = audio demo (P9-S8)

# PSP-1000: 32 MB. Never request the 40 MB partition the PSPSDK default asks for.
PSP_LARGE_MEMORY = 0
PSP_HEAP_SIZE_KB = 2048

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
