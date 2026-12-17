TARGET = psp_showcase
FRAMES ?= 0
VSYNC ?= 1

OBJS = main.o psp_counters.o psp_regress.o
include ../../Makefile.inc

# The shared counter object now defines __wrap_sceGuDrawArray (P10-S47); both arms wrap it.
LDFLAGS += -Wl,--wrap=sceGuDrawArray

# P10-S49 (N3): native arm. Only sceGuDrawArray is wrapped; the GL wrappers need
# __real_gl* symbols the native archive does not export.
ifeq ($(NATIVE),1)
CFLAGS += -DWRAP_GU_ONLY
LDFLAGS += -Wl,--wrap=eglSwapBuffers
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
endif

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
# P10-S52: the instanced arm keeps a 400-entry Matrix array (25.6 KiB) in .bss; with the
# default small-data section that pushes library globals past gp's 16-bit offset and the
# link fails with R_MIPS_GPREL16, so the demo opts out of gp-relative data.
CFLAGS += -G0
CFLAGS += -DSHOWCASE_FRAMES=$(FRAMES) -I../../../bunnymark -I../../../profile -DWRAP_COUNTERS
CFLAGS += -DSHOWCASE_VSYNC=$(VSYNC)
ifdef CHECKSUM
CFLAGS += -DSHOWCASE_CHECKSUM=1 -DSHOWCASE_FRAME_INDEXED=1
endif
# Mutation test for the regress guard (052 T3 / 055 T7): inject an allocation, a soft double
# and a TextFormat into every frame. The REGRESS line must move; if it does not, it is dead.
ifdef SELFTEST
CFLAGS += -DPSP_REGRESS_SELFTEST=1
endif
# A/B arm for P11-S4 T4: HUD_CACHE=0 restores the per-frame TextFormat calls.
ifdef HUD_CACHE
CFLAGS += -DPSP_HUD_CACHE=$(HUD_CACHE)
endif
ifdef GRID
CFLAGS += -DGRID=$(GRID)
endif
ifdef NO_FOG
CFLAGS += -DNO_FOG
endif
ifdef NO_LIGHT
CFLAGS += -DNO_LIGHT
endif
ifdef NO_GROUND
CFLAGS += -DNO_GROUND
endif
ifdef NO_HUD
CFLAGS += -DNO_HUD
endif
ifdef PHASE_PROBE
CFLAGS += -DPHASE_PROBE
endif
ifdef CULL_BENCH
CFLAGS += -DCULL_BENCH
endif
ifdef PSP_INSTANCED
CFLAGS += -DPSP_INSTANCED=1
endif
ifdef COLS
CFLAGS += -DCOLS=$(COLS) -DROWS=$(ROWS)
endif
# P11-S4 T6/T7 instrument (052 T3): calls a steady frame must not make.
LDFLAGS += -Wl,--wrap=__adddf3 -Wl,--wrap=__subdf3 -Wl,--wrap=__muldf3 -Wl,--wrap=__divdf3 \
           -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
           -Wl,--wrap=fopen -Wl,--wrap=fclose -Wl,--wrap=fread -Wl,--wrap=fwrite \
           -Wl,--wrap=vsnprintf
ifneq ($(NATIVE),1)
LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
           -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
           -Wl,--wrap=glBindTexture \
           -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
           -Wl,--wrap=eglSwapBuffers
endif

ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif

CLUT_TEX ?= 0
CFLAGS += -DSHOWCASE_CLUT_TEX=$(CLUT_TEX)

# TRIG_VFPU=1 opts into library PSP_SinCos() trig; VFPU vs scalar is the library build switch PSP_VFPU_SINCOS (default 1). Moves frame hashes.
TRIG_VFPU ?= 0
CFLAGS += -DPSP_TRIG_VFPU=$(TRIG_VFPU)

# P11-S13: opt-in psp_raymath.h header.
USE_PSP_RAYMATH ?= 0
ifeq ($(USE_PSP_RAYMATH),1)
CFLAGS += -DUSE_PSP_RAYMATH=1
endif
