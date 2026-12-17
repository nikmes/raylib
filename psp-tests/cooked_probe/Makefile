# cooked_probe - P10-S35 (109) T2: draw a PSPTCK1 cooked texture.
BUILD_PRX = 1
TARGET = cooked_probe
OBJS = main.o
NATIVE ?= 1
CFLAGS = -Wall -O2 -DPLATFORM_PSP -I../../../src
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
ifeq ($(NATIVE),1)
    LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = cooked texture probe (P10-S35)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
