BUILD_PRX = 1
TARGET = vfpu_attr_probe
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lpspvfpu
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
