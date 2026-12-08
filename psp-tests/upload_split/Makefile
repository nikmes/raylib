BUILD_PRX = 1
TARGET = upload_split
OBJS = main.o
CFLAGS = -Wall -O2
LIBS = -lpspgu -lpspgum -lpspvfpu -lpspdisplay -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = upload split
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
