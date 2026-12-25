# bunnymark with counters - sprint 003.
#
# Counters are interposed at link time with --wrap, so src/ is untouched:
#   make PSP_LARGE_MEMORY=0 BUNNY_COUNT=1000     # wrapped, counts
#   make PSP_LARGE_MEMORY=0 BUNNY_COUNT=1000 WRAP=0   # unwrapped, cost reference

BUILD_PRX = 1
TARGET = bunnymark
OBJS = main.o psp_counters.o psp_profile.o
NATIVE ?= 1

BUNNY_COUNT ?= 1000
PROFILE ?= 1
VSYNC ?= 1
FRAMES ?= 600
TARGET_FPS ?= 60
SPRITE_SCALE ?= 1

CFLAGS = -Wall -DBUNNY_COUNT=$(BUNNY_COUNT) -DTOTAL_FRAMES=$(FRAMES) \
         -DTARGET_FPS=$(TARGET_FPS) -DSPRITE_SCALE=$(SPRITE_SCALE) \
         -DPSP_PROFILE=$(PROFILE) -DVSYNC_SET=$(VSYNC) -DPLATFORM_PSP -I../profile

# Profiling arm: needs the fork's pspGL built with PSPGL_PROFILE=1.
PSPGL_PROFILE_APP ?= 0
ifeq ($(PSPGL_PROFILE_APP),1)
    CFLAGS += -DPSPGL_PROFILE_APP -I/home/psp/ref/pspgl-themiriron2
endif

# T5 mutation: draw the frame without the bunnies.
ifdef SKIP_DRAW
    CFLAGS += -DSKIP_DRAW
endif

# Sprint 010 probe: sprite texture upload format and blending, app-side only.
TEX_FMT ?= 8888
ifeq ($(TEX_FMT),5650)
    CFLAGS += -DTEX_FMT_SEL=5650
else ifeq ($(TEX_FMT),5551)
    CFLAGS += -DTEX_FMT_SEL=5551
else
    CFLAGS += -DTEX_FMT_SEL=8888
endif

ifdef BLEND_OFF
    CFLAGS += -DBLEND_OFF
endif

# Deterministic parity capture: fixed seed, no DrawFPS (sprint 014 T5/T1 evidence).
ifdef FIXED_SEED
    CFLAGS += -DFIXED_SEED
endif

# Sprint 008: rotate every second sprite, i.e. force a sprite/triangle mode switch
# per sprite pair. Measures what a mixed scene costs instead of guessing.
ifdef ROTATE_ODD
    CFLAGS += -DROTATE_ODD
endif

HEAP_PROBE ?= 0
ifeq ($(HEAP_PROBE),1)
    CFLAGS += -DHEAP_PROBE
endif

WRAP ?= 1
ifeq ($(WRAP),1)
    CFLAGS += -DWRAP_COUNTERS
ifeq ($(NATIVE),1)
    CFLAGS += -DWRAP_GU_ONLY
    LDFLAGS += -Wl,--wrap=sceGuDrawArray -Wl,--wrap=eglSwapBuffers \
               -Wl,--wrap=pspguNativeTexImage2D -Wl,--wrap=pspguNativeTexSubImage2D
else
    LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
               -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
               -Wl,--wrap=glBindTexture \
               -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
               -Wl,--wrap=glTexImage2D -Wl,--wrap=glTexSubImage2D \
               -Wl,--wrap=sceGuDrawArray \
               -Wl,--wrap=eglSwapBuffers
endif
endif

ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = bunnymark counters (raylib 6.5-dev)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# Sprint 053: a flag arm may need the app's own compile or link flags (LTO, --gc-sections)
# without rewriting build.mak. Appended, never substituted, and empty by default.
APP_CFLAGS ?=
APP_LDFLAGS ?=
CFLAGS += $(APP_CFLAGS)
LDFLAGS += $(APP_LDFLAGS)

# Sprint 052 T2: the profile object is borrowed, not copied (scene_2d does the same
# with psp_counters.o).
psp_profile.o: ../profile/psp_profile.c ../profile/psp_profile.h
	$(CC) $(CFLAGS) -I../profile -c $< -o $@

