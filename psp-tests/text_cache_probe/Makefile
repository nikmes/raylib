# text_cache_probe - P7-S12 (sprint 150) T4 retained UI text cache verification.
BUILD_PRX = 1
TARGET = text_cache_probe
OBJS = main.o
NATIVE ?= 1
FRAMES ?= 600
VSYNC ?= 0
DYN_CACHE ?= 0
CFLAGS = -Wall -O2 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 \
         -DFRAMES=$(FRAMES) -DPROBE_VSYNC=$(VSYNC) -DPROBE_DYN_CACHE=$(DYN_CACHE)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = text cache probe
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
