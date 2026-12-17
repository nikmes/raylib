# boot_probe - sprint 059 (P11-S8).
BUILD_PRX = 1
TARGET = boot_probe
OBJS = main.o
CFLAGS = -Wall -O2
CLOCK_MHZ ?= 0
CFLAGS += -DCLOCK_MHZ=$(CLOCK_MHZ)
NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic -lpsppower
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = boot probe (P11-S8)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
