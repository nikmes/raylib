# gu_array_probe - P10-S34/S40: the pspgu client-array path, no raylib.
#
# Same build shape as boot_probe/normal8_gu: PSP_LARGE_MEMORY=0, EBOOT alongside.
BUILD_PRX = 1
TARGET = gu_array_probe
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lGL -lpspgu -lpspvfpu -lpspdisplay -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = gu array probe (P10-S34)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
