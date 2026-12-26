TARGET = psp_2d_showcase
FRAMES ?= 0
VSYNC ?= 1
SPRITES ?= 1300
STARS ?= 250
TEXFMT ?= 8888
CLUT ?= 0

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
PSP_2D_BATCH ?= 1
CFLAGS += -DPSP_2D_BATCH=$(PSP_2D_BATCH) -DSHOWCASE_FRAMES=$(FRAMES) -DSHOWCASE_VSYNC=$(VSYNC) -DSPRITES=$(SPRITES) -DSTARS=$(STARS) -DSHOWCASE_TEXFMT=$(TEXFMT) -DSHOWCASE_CLUT=$(CLUT) -I../../../bunnymark -I../../../profile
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

# P18-S4: fast app trig is the default (PSP_SinCos, VFPU-backed; InitWindow() sets the
# calling thread's VFPU attribute). TRIG_VFPU=0 restores the libm sinf/cosf control.
TRIG_VFPU ?= 1
CFLAGS += -DPSP_TRIG_VFPU=$(TRIG_VFPU)

ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
