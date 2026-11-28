# Minimal repro for the rlpspDrawTextureQuads trap (sprint 100 §8.2).
# One call, count configurable, nothing else drawn.
BUILD_PRX = 1
TARGET = qb_probe
OBJS = main.o
N ?= 1
CFLAGS = -Wall -O2 -DN=$(N) -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -I../../src -I../../src/platforms
LIBS = -lraylib -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = qb probe

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
