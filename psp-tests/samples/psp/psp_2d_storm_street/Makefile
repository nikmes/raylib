TARGET = psp_2d_storm_street
FRAMES ?= 600
VSYNC ?= 1
DOWNSCALE ?= 2

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
CFLAGS += -DFRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -DDOWNSCALE=$(DOWNSCALE) -I../../../profile
# P18-S4: fast app trig is the default (PSP_SinCos; InitWindow() sets the thread VFPU
# attribute). TRIG_VFPU=0 restores the libm sinf/cosf control.
TRIG_VFPU ?= 1
CFLAGS += -DTRIG_VFPU=$(TRIG_VFPU)
CFLAGS += -DWRAP_COUNTERS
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
