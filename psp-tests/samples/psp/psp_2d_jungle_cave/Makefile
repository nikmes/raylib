TARGET = psp_2d_jungle_cave
FRAMES ?= 600
VSYNC ?= 1
CLOCK ?= 0

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
LIGHTS ?= 1
LIGHT_DOWNSCALE ?= 2
POLISH ?= 1

INTERP ?= 0
CFLAGS += -DFRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -I../../../profile
CFLAGS += -DCAVE_LIGHTS=$(LIGHTS) -DCAVE_LIGHT_DOWNSCALE=$(LIGHT_DOWNSCALE)
CFLAGS += -DCAVE_INTERP=$(INTERP)
ifeq ($(POLISH),1)
CFLAGS += -DCAVE_PSP_POLISH
endif
TRIG_VFPU ?= 1
CFLAGS += -DPSP_TRIG_VFPU=$(TRIG_VFPU)
ifneq ($(CLOCK),0)
CFLAGS += -DPSP_CLOCK_MHZ=$(CLOCK)
endif
CFLAGS += -DWRAP_COUNTERS $(DEBUG_FLAGS)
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

ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
