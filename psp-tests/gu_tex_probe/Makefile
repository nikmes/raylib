# gu_tex_probe - P10-S40 T2: texture fetch by format, raw GU (no raylib).
BUILD_PRX = 1
TARGET = gu_tex_probe
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lpspgu -lpspvfpu -lpspdisplay -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = texture fetch probe (P10-S40)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
