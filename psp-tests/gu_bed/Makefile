# gu_bed - P10-S40 T0: the raw-GU measurement bed (no raylib).
BUILD_PRX = 1
TARGET = gu_bed
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lpspgu -lpspgum -lpspvfpu -lpspdisplay -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = raw-GU measurement bed (P10-S40)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
