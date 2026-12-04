TARGET = psp_showcase
FRAMES ?= 0
VSYNC ?= 1

OBJS = main.o psp_counters.o psp_regress.o
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
CFLAGS += -DSHOWCASE_FRAMES=$(FRAMES) -I../../../bunnymark -DWRAP_COUNTERS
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
ifdef COLS
CFLAGS += -DCOLS=$(COLS) -DROWS=$(ROWS)
endif
# P11-S4 T6/T7 instrument (052 T3): calls a steady frame must not make.
LDFLAGS += -Wl,--wrap=__adddf3 -Wl,--wrap=__subdf3 -Wl,--wrap=__muldf3 -Wl,--wrap=__divdf3 \
           -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
           -Wl,--wrap=fopen -Wl,--wrap=fclose -Wl,--wrap=fread -Wl,--wrap=fwrite \
           -Wl,--wrap=vsnprintf
LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
           -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
           -Wl,--wrap=glBindTexture \
           -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
           -Wl,--wrap=eglSwapBuffers
