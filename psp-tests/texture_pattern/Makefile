# Sprint 012 T1: known-pattern textures, so a wrong texel is a wrong colour in a known
# place instead of an impression. No counters, no wrap: this measures the picture only.
BUILD_PRX = 1
TARGET = texture_pattern
OBJS = main.o
NATIVE ?= 1

CFLAGS = -Wall

# The 33x17 checkerboard is off by default (pspGL hangs on it); enable it for the NPOT
# test. Without this line "make PATTERN_NPOT=1" silently built the default scene.
ifdef PATTERN_NPOT
    CFLAGS += -DPATTERN_NPOT
endif

# 32x32 GL_RGB texture for the per-texture PSM measurement (sprint 015 T2)
ifdef TEXFMT_PROBE
    CFLAGS += -DTEXFMT_PROBE
endif

# 256x256 upload timing for the direct-swizzle measurement (sprint 015 T4)
ifdef UPLOAD_PROBE
    CFLAGS += -DUPLOAD_PROBE -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11
endif

# -lpspgu: the pspgu driver reaches the GE through GU (pspGL used libpspge directly)
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
ifeq ($(NATIVE),1)
    LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = texture pattern (raylib 6.5-dev)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
