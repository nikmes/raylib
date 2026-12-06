BUILD_PRX = 1
TARGET = teardown_probe
OBJS = main.o
CFLAGS = -Wall -O2
EXIT_TEST ?= 0
CFLAGS += -DEXIT_TEST=$(EXIT_TEST)
LIBS = -lraylib -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = teardown probe (P11-S8)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
