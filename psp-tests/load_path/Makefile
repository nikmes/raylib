# load_path - sprint 052 T5. The one-shot asset costs, then a steady frame.
#
#   make LOAD_FRAMES=120 PROFILE=1   # instrumented (the default)
#   make PROFILE=0                   # same source with every profile call compiled out
#
# The PROFILE=1/-0 pair is how the harness cost is measured, the same way the
# psp_regress guard is proved: identical code path, one switch.

TARGET = load_path
FRAMES ?= 120
PROFILE ?= 1

OBJS = main.o psp_profile.o
include ../samples/Makefile.inc

# Sprint 053: a flag arm may need the app's own compile or link flags (LTO, --gc-sections)
# without rewriting build.mak. Appended, never substituted, and empty by default.
APP_CFLAGS ?=
APP_LDFLAGS ?=
CFLAGS += $(APP_CFLAGS)
LDFLAGS += $(APP_LDFLAGS)

# The profile object is borrowed, not copied (same rule scene_2d uses for psp_counters.o).
psp_profile.o: ../profile/psp_profile.c ../profile/psp_profile.h
	$(CC) $(CFLAGS) -I../profile -c $< -o $@

VSYNC ?= 1
THREAD ?= 0
RAW ?= 0
THREAD_PRIO ?= 0x20
CFLAGS += -DLOAD_FRAMES=$(FRAMES) -DPSP_PROFILE=$(PROFILE) -DLOAD_VSYNC=$(VSYNC) -DLOAD_THREAD=$(THREAD) -DRAW_ASSET=$(RAW) -DTHREAD_PRIO=$(THREAD_PRIO) -I../profile
ifdef DIR
CFLAGS += -DLOAD_DIR="\"$(DIR)\""
endif
ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1
endif
