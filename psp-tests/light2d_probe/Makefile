# light2d_probe - P7-S7 (sprint 133) gate for rlpsp_light2d.
#
#   make                 normal lightmap gate
#   make FALLBACK=1      additive fallback arm (forces target.ready = 0)
#   make NATIVE=0        GL control build (links libGL)

BUILD_PRX = 1
TARGET = light2d_probe
OBJS = main.o

FALLBACK ?= 0
NATIVE ?= 1
DOWNSCALE ?= 2
BAKE ?= 0

CFLAGS = -Wall -O2 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -DLIGHT2D_DOWNSCALE=$(DOWNSCALE)

ifeq ($(FALLBACK),1)
    CFLAGS += -DLIGHT2D_FORCE_FALLBACK=1
endif
ifeq ($(BAKE),1)
    CFLAGS += -DLIGHT2D_BAKE_PROBE=1
endif

ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = light2d probe
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
