TARGET = psp_3d_storm_street_ortho
FRAMES ?= 600
VSYNC ?= 1

OBJS = main.o psp_counters.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
CFLAGS += -DFRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -I../../../profile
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
ifdef NO_2D_BG
CFLAGS += -DNO_2D_BG
endif
ifdef NO_2D_OVERLAY
CFLAGS += -DNO_2D_OVERLAY
endif
ifdef NO_3D
CFLAGS += -DNO_3D
endif
ifdef DEBUG_ROAD
CFLAGS += -DDEBUG_ROAD
endif
ifdef NO_ADDITIVE
CFLAGS += -DNO_ADDITIVE
endif
ifdef NO_DYN
CFLAGS += -DNO_DYN
endif
ifdef NO_UNLIT
CFLAGS += -DNO_UNLIT
endif
ifdef UNLIT_ONLY
CFLAGS += -DUNLIT_ONLY=$(UNLIT_ONLY)
endif
ifdef NO_BLDG
CFLAGS += -DNO_BLDG
endif
ifdef NO_TREE
CFLAGS += -DNO_TREE
endif
ifdef NO_MISC
CFLAGS += -DNO_MISC
endif
ifdef LIT_ONLY
CFLAGS += -DLIT_ONLY=$(LIT_ONLY)
endif
