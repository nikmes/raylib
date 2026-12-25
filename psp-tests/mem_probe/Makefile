# mem_probe - P11-S16 (sprint 153) allocator, arena and load-scope probe.
#
#   make                          PSP PRX (links libraylib built with PSP_ALLOC=0|1)
#   make GUARD=1                  device probe built for a PSP_ALLOC_GUARD=1 library
#   make host ALLOC=1             host binary against the slab allocator
#   make host ALLOC=0             host binary against the libc control wrappers

BUILD_PRX = 1
TARGET = mem_probe
OBJS = main.o
NATIVE ?= 1
GUARD ?= 0
CFLAGS = -Wall -O2 -I../../src -DPSP_ALLOC_GUARD=$(GUARD)
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpsppower
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = mem probe (P11-S16)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic

HOST_CC ?= cc
HOST_OUT ?= /tmp/mem_probe_host
ALLOC ?= 0
.PHONY: host
host: main.c ../../src/platforms/rlpsp_mem.c ../../src/platforms/rlpsp_mem.h
	$(HOST_CC) -O2 -Wall -Wextra -I../../src -DRLPSP_MEM_HOST_TEST \
		-DPSP_ALLOC=$(ALLOC) -DPSP_ALLOC_GUARD=$(GUARD) \
		main.c ../../src/platforms/rlpsp_mem.c -o $(HOST_OUT)
