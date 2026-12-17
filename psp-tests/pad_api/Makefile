# pad_api - portable raylib gamepad API sample (sprint 041, P8-S1).
#
# The C source contains no PSP headers or symbols. This Makefile is the only
# PSP-aware part, and is modelled on psp-tests/basic_shapes/Makefile.

BUILD_PRX = 1
TARGET = pad_api
OBJS = main.o psp_module.o

CFLAGS = -Wall

NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = pad api (raylib 6.2)

# PSP-1000: 32 MB. Never request the 40 MB partition the PSPSDK default asks for.
PSP_LARGE_MEMORY = 0

FRAMES ?= 1800
FRAME_MS ?= 16
TAP ?= 0
KEYS ?= 0
CFLAGS += -DFRAMES=$(FRAMES) -DFRAME_MS=$(FRAME_MS) -DTAP=$(TAP) -DKEYS=$(KEYS)
ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1 -I../profile
endif

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
