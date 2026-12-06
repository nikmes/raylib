# normal8_probe - P10-S34 T1/T2: GL_BYTE normals through the driver.
#
#   make            -> normal8_probe.prx      float normals (control)
#   make NORMAL8=1  -> normal8_probe_s8.prx    signed-byte normals
#
# Delete main.o between arms: the two builds differ only by a -D.

BUILD_PRX = 1
TARGET = normal8_probe
OBJS = main.o

ifdef NORMAL8
    TARGET := normal8_probe_s8
    CFLAGS += -DNORMAL8
endif

CFLAGS += -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1

RAYLIB_LIB ?= -lraylib
LIBS = $(RAYLIB_LIB) -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = normal8 probe (P10-S34)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
