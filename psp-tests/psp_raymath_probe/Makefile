# psp_raymath_probe - Sprint 135 (P11-S13): two-arm parity + timing + VFPU contract probe.
#   make PSP_RAYMATH_VFPU=0   # pre-change scalar baseline
#   make PSP_RAYMATH_VFPU=1   # psp_raymath.h VFPU arm
BUILD_PRX = 1
TARGET = psp_raymath_probe
OBJS = main.o scalar_arm.o psp_arm.o
PSP_RAYMATH_VFPU ?= 1
OPT ?= -O2
CFLAGS = -Wall $(OPT) -DPLATFORM_PSP -I. -I../../src -DPSP_RAYMATH_VFPU=$(PSP_RAYMATH_VFPU)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = psp raymath probe
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
