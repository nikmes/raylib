# texture_stress - P10-S55 T1 guarded sampling fixture: PNG decode / upload / update / draw.
BUILD_PRX = 1
TARGET = texture_stress
OBJS = main.o
FRAMES ?= 600
VSYNC ?= 1
CFLAGS = -Wall -O2 -I.. -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DFRAMES=$(FRAMES) -DSTRESS_VSYNC=$(VSYNC)
ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = texture stress (P10-S55)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
