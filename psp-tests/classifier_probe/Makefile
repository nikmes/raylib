# classifier_probe - P10-S59 (sprint 141) deterministic parity and timing probe for the
# per-instance clean/cull classifier.
#
#   make                       build against the installed default library
#   make PSP_CULL_FAST=1       label only; the library arm must be built with the same switch
#   make PSP_CULL_FAST=3       P10-S60 guard-band hybrid arm (library built with =3)
#   make RAYLIB_LIB=../../src/libraylib.a   link the worktree library directly

BUILD_PRX = 1
TARGET = classifier_probe
OBJS = main.o

PSP_CULL_FAST ?= 0
NATIVE ?= 1

CFLAGS = -Wall -O2 -G0 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 \
         -DEXPECT_CULL_FAST=$(PSP_CULL_FAST)

RAYLIB_LIB ?= -lraylib
ifeq ($(NATIVE),1)
LIBS = $(RAYLIB_LIB) -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = $(RAYLIB_LIB) -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = classifier probe (P10-S59)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic
