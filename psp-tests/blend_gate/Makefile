# blend_gate - P10-S53 T4: rlSetBlendMode pixel gate.
BUILD_PRX = 1
TARGET = blend_gate
OBJS = main.o

CFLAGS = -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1

NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = blend gate (P10-S53)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
