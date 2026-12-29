TARGET = psp_2d_jungle_cave
FRAMES ?= 600
VSYNC ?= 1
CLOCK ?= 333

CORE_SRCS = src/main.c src/state.c src/game.c src/save.c src/input.c src/tests.c src/scene.c \
            src/art/atlas.c src/world/world.c src/world/chunk.c src/world/camera.c src/audio/audio.c \
            src/render/backdrop.c src/render/foreground.c src/render/entities.c \
            src/render/world.c src/render/lighting.c src/render/hud.c src/render/fx.c \
            src/ui/title.c src/ui/pause.c src/attract.c src/render3d/render3d.c \
            src/render3d/model3d.c src/render3d/tex3d.c src/render3d/title3d.c
PLAT_SRCS = platform/psp/hal_psp.c platform/psp/hal3d_psp.c platform/psp/psp_counters.c
OBJS = $(CORE_SRCS:.c=.o) $(PLAT_SRCS:.c=.o)
include ../../Makefile.inc

# The shared file assigns CFLAGS and LDFLAGS, so the demo's own switches come after it.
LIGHTS ?= 1
LIGHT_DOWNSCALE ?= 2
POLISH ?= 1

INTERP ?= 0
CAVE_ZOOM ?= 1
CAVE_ZOOM_EASE ?= 0
CAVE_ZOOM_PROBE ?= 0
ZTEST ?=
# Depth pass 1 (sprint-008): PSP keeps FG/mist off by default until measured on
# PSP-1000 hardware (GE is at the vblank boundary); build the full arms with
# CAVE_DEPTH_FG=1 CAVE_DEPTH_MIST=1 for that measurement.
CAVE_DEPTH ?= 1
CAVE_DEPTH_FG ?= 0
CAVE_DEPTH_SHADOWS ?= 1
CAVE_DEPTH_HERO_LIGHT ?= 1
CAVE_DEPTH_MIST ?= 0
CAVE_DEPTH_TINT ?= 1
CAVE_ATTRACT_DEMO ?= 1
CAVE_DEMO_IDLE_SEC ?= 60.0f
CAVE_DEMO_PLAY_SEC ?= 30.0f
CAVE_RENDER3D ?= 1
CAVE_START_LEVEL ?= 1
CAVE_CHUNK_STORE ?= 0
CAVE_DEFER_LOGS ?=
CFLAGS += -DFRAMES=$(FRAMES) -DVSYNC=$(VSYNC) -I../../../profile
CFLAGS += -DCAVE_PLATFORM_PSP=1 -I$(CURDIR)/src -I$(CURDIR)/platform/include -I$(CURDIR)/assets
CFLAGS += -DCAVE_LIGHTS=$(LIGHTS) -DCAVE_LIGHT_DOWNSCALE=$(LIGHT_DOWNSCALE)
CFLAGS += -DCAVE_INTERP=$(INTERP)
CFLAGS += -DCAVE_ATTRACT_DEMO=$(CAVE_ATTRACT_DEMO) -DCAVE_DEMO_IDLE_SEC=$(CAVE_DEMO_IDLE_SEC) -DCAVE_DEMO_PLAY_SEC=$(CAVE_DEMO_PLAY_SEC)
CFLAGS += -DCAVE_RENDER3D=$(CAVE_RENDER3D)
CFLAGS += -DCAVE_START_LEVEL=$(CAVE_START_LEVEL)
CFLAGS += -DCAVE_CHUNK_STORE=$(CAVE_CHUNK_STORE)
ifneq ($(CAVE_DEFER_LOGS),)
CFLAGS += -DCAVE_DEFER_LOGS=$(CAVE_DEFER_LOGS)
endif
CFLAGS += -DCAVE_ZOOM=$(CAVE_ZOOM) -DCAVE_ZOOM_EASE=$(CAVE_ZOOM_EASE) -DCAVE_ZOOM_PROBE=$(CAVE_ZOOM_PROBE)
CFLAGS += -DCAVE_DEPTH=$(CAVE_DEPTH) -DCAVE_DEPTH_FG=$(CAVE_DEPTH_FG) \
          -DCAVE_DEPTH_SHADOWS=$(CAVE_DEPTH_SHADOWS) -DCAVE_DEPTH_HERO_LIGHT=$(CAVE_DEPTH_HERO_LIGHT) \
          -DCAVE_DEPTH_MIST=$(CAVE_DEPTH_MIST) -DCAVE_DEPTH_TINT=$(CAVE_DEPTH_TINT)
ifneq ($(ZTEST),)
CFLAGS += -DCAVE_ZOOM_TEST_INDEX=$(ZTEST)
endif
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
