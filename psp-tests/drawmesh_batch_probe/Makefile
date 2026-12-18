# drawmesh_batch_probe - P10-S58 (sprint 140) gate for the standard DrawMesh/DrawModel
# GE-transform batch wrapper.
#
#   make PSP_MERGE_GE=0          control arm (library must also be built with =0)
#   make PSP_MERGE_GE=1          GE-batch arm (library must also be built with =1)
#   make NATIVE=0                GL control build (links libGL; wrapper falls back)
#   make RAYLIB_LIB=../../src/libraylib.a   link the worktree library directly

BUILD_PRX = 1
TARGET = drawmesh_batch_probe
OBJS = main.o

PSP_MERGE_GE ?= 0
NATIVE ?= 1

CFLAGS = -Wall -O2 -G0 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 \
         -DEXPECT_MERGE_GE=$(PSP_MERGE_GE)

RAYLIB_LIB ?= -lraylib
ifeq ($(NATIVE),1)
LIBS = $(RAYLIB_LIB) -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = $(RAYLIB_LIB) -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = drawmesh batch probe (P10-S58)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
