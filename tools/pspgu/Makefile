# pspgu - the GE driver that supplies the GL 1.1 subset raylib's GL11 path needs.
#
# Installed over $PSPDEV/psp/lib/libGL.a by tools/pspgu-build.sh, so the A/B against pspGL
# is one archive swap and the same binaries. Nothing in src/ knows which one it got.
#
#   make                      # libGL.a in this directory
#   make PSP_GU_DEPTH=0       # 2D-only build, 272 KiB of VRAM back
#   make PSP_GU_TRACE=1       # log the unimplemented symbols a scene still calls
#   make PSPGU_TEXSYNC_FIRST=0 # old TexFlush->TexSync order for the P10-S9 A/B

TARGET_LIB = libGL.a
NATIVE_LIB = libpspgu_native.a
OBJS = egl.o gl_state.o gl_matrix.o gl_draw.o gl_texture.o gl_immediate.o gl_query.o

# P10-S47: the native archive. Same sources, same behaviour; every gl* name is renamed by
# pspgu_native_rename.h (force-included below), so the archive exposes pspguNative* instead
# and an rl-native ELF links no GL entry point. egl* stays: the native build owns the
# window through the driver's platform glue.
NATIVE_DIR = native
NATIVE_OBJS = $(addprefix $(NATIVE_DIR)/,$(OBJS))
NATIVE_CFLAGS = -ffunction-sections -fdata-sections -include pspgu_native_rename.h

PSPSDK ?= $(shell psp-config --pspsdk-path)

# -O2: the whole point of sprint 008's lesson. pspGL is built -Os.
CFLAGS = -O2 -G0 -Wall -Wno-unused-parameter -fno-strict-aliasing \
         -I$(PSPSDK)/include -I. $(EXTRA_CFLAGS)

ifdef PSP_GU_TRACE
    CFLAGS += -DPSP_GU_TRACE
endif
PSPGU_VERBOSE ?= 1
CFLAGS += -DPSPGU_VERBOSE=$(PSPGU_VERBOSE)
ifdef PSP_GU_DEPTH
    CFLAGS += -DPSP_GU_DEPTH=$(PSP_GU_DEPTH)
endif

# P10-S15 T1: serial replay - queue the frame as a GU_SEND list and wait for it with the
# CPU idle, logging CPU build and GE time per 50-frame window. Measurement build only.
ifdef PSPGU_REPLAY
    CFLAGS += -DPSPGU_REPLAY=1
endif

# P10-S52 follow-up: asynchronous queued submission (GU_SEND, enqueue once per frame,
# two lists in flight). P10-S53: default 1 now that merged runs build zero-copy in the
# per-list arena; PSPGU_QUEUE=0 restores the GU_DIRECT control.
PSPGU_QUEUE ?= 1
CFLAGS += -DPSPGU_QUEUE=$(PSPGU_QUEUE)

# P11-S4: compile in the per-frame clip statistics line (diagnostic builds only).
ifdef PSPGU_CLIP_STATS
    CFLAGS += -DPSPGU_CLIP_STATS=$(PSPGU_CLIP_STATS)
endif

# P10-S15 T6a: list-local vertex memory through sceGuGetMemory (measurement arm).
ifdef PSPGU_LIST_VERTICES
    CFLAGS += -DPSPGU_LIST_VERTICES=$(PSPGU_LIST_VERTICES)
endif

# P10-S20: skip the clip scan for draws the classifier proved clean (measurement arm).
ifdef PSPGU_CLEAN_HINT
    CFLAGS += -DPSPGU_CLEAN_HINT=$(PSPGU_CLEAN_HINT)
endif

# P10-S52: the VFPU clip/cull helpers in gl_draw.c. Default on for the native-driver
# flip; PSPGU_VFPU=0 restores the scalar clip/matrix path.
PSPGU_VFPU ?= 1
ifeq ($(PSPGU_VFPU),1)
    CFLAGS += -DPSPGU_VFPU=1
endif

# P10-S18 S1: submission model arm. single = one list, vertices inside it, a full wait at
# the end of every frame; dual (default) = two rotating lists with per-list arenas.
# P10-S19: an explicit PSPGU_LIST_VERTICES wins, so the S-A cell (single + arena) is
# reachable with PSPGU_LIST_VERTICES=0.
ifeq ($(PSPGU_SUBMIT),single)
    CFLAGS += -DPSPGU_SUBMIT_SINGLE=1
    ifeq ($(origin PSPGU_LIST_VERTICES),undefined)
        CFLAGS += -DPSPGU_LIST_VERTICES=1
    endif
endif
ifeq ($(PSPGU_UPLOAD_STATS),1)
    CFLAGS += -DPSPGU_UPLOAD_STATS=1
endif
ifeq ($(PSPGU_NO_ROWCOPY),1)
    CFLAGS += -DPSPGU_NO_ROWCOPY=1
endif
ifeq ($(PSPGU_NO_RGBFAST),1)
    CFLAGS += -DPSPGU_NO_RGBFAST=1
endif
ifeq ($(PSPGU_FUSED_UPLOAD),1)
    CFLAGS += -DPSPGU_FUSED_UPLOAD=1
endif

ifeq ($(PSPGU_TEXTURE_LOG),1)
    CFLAGS += -DPSPGU_TEXTURE_LOG=1
endif
ifdef PSP_GU_TEXFMT_DEFAULT
    CFLAGS += -DPSPGU_TEXFMT_DEFAULT=$(PSP_GU_TEXFMT_DEFAULT)
endif
ifdef PSPGU_VRAM_FLOOR_KB
    CFLAGS += -DPSPGU_VRAM_FLOOR_KB=$(PSPGU_VRAM_FLOOR_KB)
endif
ifeq ($(PSP_GU_TEXFMT),auto)
    CFLAGS += -DPSPGU_TEXFMT_AUTO=1
endif

# Guide: keep GU_CLIP_PLANES on in transform mode; =0 is the A/B arm.
PSPGU_CLIP_PLANES ?= 1
CFLAGS += -DPSPGU_CLIP_PLANES=$(PSPGU_CLIP_PLANES)

# Guide: drop dither while an additive blend is bound; =0 is the A/B arm.
PSPGU_DITHER_ADDITIVE ?= 1
CFLAGS += -DPSPGU_DITHER_ADDITIVE=$(PSPGU_DITHER_ADDITIVE)

# P10-S9 T1: the reference samples (local notes §5) put the read-out barrier before the cache
# flush. T1 measured it: it did not clear the band (656 vs 528 px), so the default
# stays 0 (the pre-P10-S9 order); =1 remains the measured arm.
PSPGU_TEXSYNC_FIRST ?= 0
CFLAGS += -DPSPGU_TEXSYNC_FIRST=$(PSPGU_TEXSYNC_FIRST)

# P10-S9 T1: corrected screen-target save for the FBO unbind. 2 is candidate (b),
# the adopted fix (0 diff at 8 frames); 0 and 1 remain the control arms.
PSPGU_FB_RESTORE ?= 2
CFLAGS += -DPSPGU_FB_RESTORE=$(PSPGU_FB_RESTORE)

all: $(TARGET_LIB) $(NATIVE_LIB)

# Vendored from the SDK's libpspvfpu.a. CP2 is unusable without the thread attribute, and
# setting it is pspvfpu_initcontext's job; keeping the object in this archive means an app
# that links -lGL needs no extra -lpspvfpu and the reference is a strong one, so the
# archive member is actually extracted.
PSPVFPU_LIB = $(PSPSDK)/lib/libpspvfpu.a
VFPU_STAGE  = .pspvfpu

$(TARGET_LIB): $(OBJS)
	rm -rf $(VFPU_STAGE) && mkdir -p $(VFPU_STAGE)
	cd $(VFPU_STAGE) && psp-ar x $(PSPVFPU_LIB)
	rm -f $@
	psp-ar rcs $@ $^ $(VFPU_STAGE)/pspvfpu.o

$(NATIVE_LIB): $(NATIVE_OBJS) $(TARGET_LIB)
	rm -f $@
	psp-ar rcs $@ $(NATIVE_OBJS) $(VFPU_STAGE)/pspvfpu.o

$(NATIVE_DIR)/%.o: %.c pspgu_internal.h pspgu_native_rename.h
	@mkdir -p $(NATIVE_DIR)
	psp-gcc -c $< -o $@ $(CFLAGS) $(NATIVE_CFLAGS)

%.o: %.c pspgu_internal.h
	psp-gcc -c $< -o $@ $(CFLAGS)

clean:
	rm -f $(OBJS) $(TARGET_LIB) $(NATIVE_LIB)
	rm -rf $(VFPU_STAGE) $(NATIVE_DIR)

.PHONY: all clean
