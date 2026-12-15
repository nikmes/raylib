TARGET = psp_2d_bunnymark
FRAMES ?= 200
VSYNC ?= 1
COUNT ?= 7000
MODE ?= 1
SCALE ?= 32

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
FPU_OFF ?= 0
CFLAGS += -DFPU_OFF=$(FPU_OFF) -DFRAMES=$(FRAMES) -DSHOWCASE_FRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -DCOUNT=$(COUNT) -DMODE=$(MODE) \
          -DSCALE=$(SCALE).0f -I../../../bunnymark -I../../../profile
CFLAGS += -DWRAP_COUNTERS
ifdef QB_ARM
    CFLAGS += -DQB_ARM=$(QB_ARM)
endif
ifeq ($(NATIVE),1)
CFLAGS += -DWRAP_GU_ONLY
LDFLAGS += -Wl,--wrap=sceGuDrawArray -Wl,--wrap=eglSwapBuffers
else
LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
           -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
           -Wl,--wrap=glBindTexture \
           -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
           -Wl,--wrap=eglSwapBuffers
endif

LIBS += -lpspfpu

ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
