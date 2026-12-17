BUILD_PRX = 1
TARGET = tex_residency
OBJS = main.o
CFLAGS = -Wall -O2 -DPLATFORM_PSP -I../../../src
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = texture residency probe (P10-S35)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
