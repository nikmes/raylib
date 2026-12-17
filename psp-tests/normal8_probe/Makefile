# normal8_probe - P10-S34 T1/T2: GL_BYTE normals through the driver.
#
#   make                     -> normal8_probe.prx       float normals (control)
#   make NORMAL8=1           -> normal8_probe_s8.prx     signed-byte normals
#   make SCALE=2             -> normal8_probe_s2.prx     float normals, model x2
#   make NORMAL8=1 SCALE=2   -> normal8_probe_s8_s2.prx  signed-byte normals, model x2
#
# Delete main.o between arms: the builds differ only by -D flags.

BUILD_PRX = 1
TARGET = normal8_probe
OBJS = main.o

SCALE ?= 1
CFLAGS += -DPROBE_SCALE=$(SCALE)

ifdef NORMAL8
    TARGET := normal8_probe_s8
    CFLAGS += -DNORMAL8
endif

ifneq ($(SCALE),1)
    TARGET := $(TARGET)_s$(SCALE)
endif

ifdef NOLIGHT
    TARGET := $(TARGET)_nolight
    CFLAGS += -DPROBE_NO_LIGHT
endif

ifdef CUBE
    TARGET := $(TARGET)_cube
    CFLAGS += -DPROBE_DEBUG_CUBE
endif

ifdef VERTEX_ONLY
    TARGET := $(TARGET)_vonly
    CFLAGS += -DPROBE_VERTEX_ONLY
endif

ifdef IMMEDIATE
    TARGET := $(TARGET)_imm
    CFLAGS += -DPROBE_IMMEDIATE
endif

CFLAGS += -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1
CFLAGS += -I../../../src     # header must match the library just built

RAYLIB_LIB ?= -lraylib -lpspmath
LIBS = $(RAYLIB_LIB) -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = normal8 probe (P10-S34)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
