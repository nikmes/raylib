TARGET = launcher
BUILD_PRX = 1
NATIVE ?= 1
SAMPLE_SRCS = $(wildcard samples/*.c)
ifeq ($(NATIVE),1)
# Native PSPGU has no gl* entry points; the three direct-GL samples stay in the GL control.
SAMPLE_SRCS := $(filter-out samples/shapes_rectangle_advanced.c samples/textures_polygon_drawing.c samples/textures_textured_curve.c,$(SAMPLE_SRCS))
CFLAGS_EXTRA = -DLAUNCHER_NATIVE=1
# TRIG_VFPU=1 opts the 3D benchmark into library PSP_SinCos() trig; library PSP_VFPU_SINCOS chooses VFPU/scalar.
TRIG_VFPU ?= 0
CFLAGS_EXTRA += -DPSP_TRIG_VFPU=$(TRIG_VFPU)
endif
OBJS = main.o raygui_impl.o $(patsubst samples/%.c,samples/%.o,$(SAMPLE_SRCS))

CFLAGS = -Wall -O2 -I. -I../samples -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 $(CFLAGS_EXTRA)
ifdef AUTOLAUNCH
    CFLAGS += -DLAUNCHER_AUTOLAUNCH
endif
ifdef AUTO_INDEX
    CFLAGS += -DLAUNCHER_AUTO_INDEX=$(AUTO_INDEX)
endif

ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = raylib PSP samples

PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
