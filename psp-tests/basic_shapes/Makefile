# Basic shapes smoke test for raylib 6.2 on PSP.
#
# Derived from raylib4Psp/samples/shapes/basic_shapes (5.5-era). The only source
# change is that DrawCircleGradient() takes a Vector2 centre in 6.x. Kept in our
# tree rather than editing the reference corpus.

BUILD_PRX = 1
TARGET = basic_shapes
OBJS = main.o
NATIVE ?= 1

CFLAGS = -Wall

# Only libraries build.mak does not already link.
# -lpspgu: the pspgu driver reaches the GE through GU (pspGL used libpspge directly), so
# every app that links it needs the GU library. Missed here in sprint 013, which is why its
# basic_shapes build failed and ran a stale binary.
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu

# P10-S47 (N1): the native arm links the driver's native archive, not libGL.
ifeq ($(NATIVE),1)
    LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = basic shapes (raylib 6.2)

# PSP-1000: 32 MB. Never request the 40 MB partition the PSPSDK default asks for.
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

APP_LDFLAGS ?=
LDFLAGS += $(APP_LDFLAGS)
