# P9-S8 listening demo: one clean, loud MP3, beginning to end, looped twice.
#
#   make                -> audio_demo.prx on the default ME/libmeaudio arm
#   make PSP_AUDIO_BACKEND=cpu -> miniaudio fallback (needs CPU libraylib.a)
#
# Runtime libs are appended after build.mak so its SDK stubs are linked first.

BUILD_PRX = 1
TARGET = audio_demo
OBJS = main.o

DEMO_MUSIC ?= /country.mp3
DEMO_LOOPS ?= 2

CFLAGS = -Wall -DDEMO_MUSIC_PATH=\"$(DEMO_MUSIC)\" -DDEMO_LOOPS=$(DEMO_LOOPS)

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
