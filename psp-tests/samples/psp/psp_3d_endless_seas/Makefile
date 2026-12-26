TARGET = psp_3d_endless_seas
FRAMES ?= 600
VSYNC ?= 1
TRIG_VFPU ?= 1
USE_PSP_RAYMATH ?= 1
AUDIO ?= 1
PROF ?= 0
CLOCK ?= 0

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
CFLAGS += -DFRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -I../../../profile
CFLAGS += -DPSP_TRIG_VFPU=$(TRIG_VFPU) -DAUDIO_ENABLE=$(AUDIO)
ifneq ($(CLOCK),0)
CFLAGS += -DPSP_CLOCK_MHZ=$(CLOCK)
endif
ifeq ($(USE_PSP_RAYMATH),1)
CFLAGS += -DUSE_PSP_RAYMATH=1
endif
CFLAGS += -DWRAP_COUNTERS $(DEBUG_FLAGS)
ifeq ($(PROF),1)
CFLAGS += -DPSP_PROFILE_PASSES=1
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

ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
