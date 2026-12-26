# text_cpu_probe - P18-S2 (sprint 166) text/format/timing microbenchmark and parity probe.
BUILD_PRX = 1
TARGET = text_cpu_probe
OBJS = main.o
NATIVE ?= 1
CFLAGS = -Wall -O2 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = text cpu probe (P18-S2)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
