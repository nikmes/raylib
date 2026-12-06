# boot_probe - sprint 059 (P11-S8).
BUILD_PRX = 1
TARGET = boot_probe
OBJS = main.o
CFLAGS = -Wall -O2
CLOCK_MHZ ?= 0
CFLAGS += -DCLOCK_MHZ=$(CLOCK_MHZ)
LIBS = -lraylib -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic -lpsppower
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = boot probe (P11-S8)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
