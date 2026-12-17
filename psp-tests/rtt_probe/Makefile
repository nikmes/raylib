# rtt_probe - render-to-texture gate (sprint 065).
#
#   make MODE=direct
#   make MODE=rtt
#   make MODE=readback
#   make MODE=depth
#   make MODE=churn
#   make MODE=size        # 300x200 target, padded
#   make MODE=filter      # P7-S7 T7a: bilinear sampling of a render target
#   make MODE=small       # P7-S7 T7b: 25x15 target, stride promoted to 64
#   make MODE=alpha ALPHA_FMT=4444   # P7-S7 T7c: alpha render target (4444/5551/8888)
#   make MODE=detach                 # P7-S7 T7d: colour-only FBO depth detach
#   make MODE=detachref              # control without the colour-only FBO

BUILD_PRX = 1
TARGET = rtt_probe
OBJS = main.o
NATIVE ?= 1

MODE ?= rtt
BAND ?= 0
ALPHA_FMT ?= 4444
# P10-S9: two frames show display lag with the corrected restore; 8 settles the
# three-buffer rotation before the capture.
FRAMES ?= 8

CFLAGS = -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -DRTT_FRAMES=$(FRAMES)

ifeq ($(BAND),1)
    CFLAGS += -DBAND_DIAG
endif

ifeq ($(MODE),direct)
    CFLAGS += -DMODE_DIRECT
else ifeq ($(MODE),rtt)
    CFLAGS += -DMODE_RTT
else ifeq ($(MODE),readback)
    CFLAGS += -DMODE_READBACK
else ifeq ($(MODE),depth)
    CFLAGS += -DMODE_DEPTH
else ifeq ($(MODE),churn)
    CFLAGS += -DMODE_CHURN
else ifeq ($(MODE),size)
    CFLAGS += -DMODE_RTT -DTARGET_W=300 -DTARGET_H=200
else ifeq ($(MODE),filter)
    CFLAGS += -DMODE_FILTER -DTARGET_W=64 -DTARGET_H=64
else ifeq ($(MODE),small)
    CFLAGS += -DMODE_READBACK -DMODE_SMALL -DTARGET_W=25 -DTARGET_H=15
else ifeq ($(MODE),alpha)
    CFLAGS += -DMODE_ALPHA -DALPHA_FMT=$(ALPHA_FMT) -DTARGET_W=64 -DTARGET_H=64
else ifeq ($(MODE),detach)
    CFLAGS += -DMODE_DETACH -DTARGET_W=64 -DTARGET_H=64
else ifeq ($(MODE),detachref)
    CFLAGS += -DMODE_DETACH -DDETACH_REF -DTARGET_W=64 -DTARGET_H=64
else
    $(error MODE must be direct, rtt, readback, depth, churn, size, filter, small, alpha, detach or detachref)
endif

LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu

# P10-S49 (N3): the native arm links libpspgu_native and needs the src include for the
# readback mapping header.
ifeq ($(NATIVE),1)
    CFLAGS += -DRLPSP_NATIVE=1 -I../../src
    LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = rtt probe
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
