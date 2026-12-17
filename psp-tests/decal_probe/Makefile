# decal_probe - P10-S37 (111): coplanar decal z-fight and the depth bias.
BUILD_PRX = 1
TARGET = decal_probe
OBJS = main.o
CFLAGS = -Wall -O2 -DPLATFORM_PSP -I../../../src   # header must match the library just built
NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = decal probe (P10-S37)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
