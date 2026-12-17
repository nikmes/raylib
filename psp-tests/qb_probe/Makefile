# Minimal repro for the bulk sprite entry (rlpspDrawTextureQuadsEx).
# One call, count configurable, nothing else drawn. Builds against the installed PSP headers.
BUILD_PRX = 1
TARGET = qb_probe
OBJS = main.o
N ?= 1
NATIVE ?= 1
CFLAGS = -Wall -O2 -DN=$(N) -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1

ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = qb probe
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
