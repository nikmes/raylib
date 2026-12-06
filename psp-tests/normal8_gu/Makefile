# normal8_gu - P10-S34: raw-GU 20-byte vs 28-byte vertex A/B, no raylib.
#
# Same build shape as psp-tests/boot_probe: PSP_LARGE_MEMORY=0 (PSP-1000), EBOOT
# alongside the PRX so the app can also be installed on a card.
BUILD_PRX = 1
TARGET = normal8_gu
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lpspgu -lpspgum -lpspvfpu -lpspdisplay -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = normal8 raw-GU probe (P10-S34)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
