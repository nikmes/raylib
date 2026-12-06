# decal_probe - P10-S37 (111): coplanar decal z-fight and the depth bias.
BUILD_PRX = 1
TARGET = decal_probe
OBJS = main.o
CFLAGS = -Wall -O2 -DPLATFORM_PSP -I../../../src   # header must match the library just built
LIBS = -lraylib -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = decal probe (P10-S37)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
