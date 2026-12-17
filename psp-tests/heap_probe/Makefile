# heap_probe - sprint 057 (P11-S6).
#
#   make                          # weak default (no declaration)
#   make PSP_HEAP_KB=1024         # declare 1 MB
#   make PSP_HEAP_KB=-256         # all remaining minus 256 KB
#   make SOAK_SECONDS=1800        # 30-minute free/largest log
#   make THREAD_TEST=1            # VFPU worker + deliberately late create
#   make SELFTEST=1               # mutate: one malloc+free per frame
#   make WRAP=0                   # no link-time counters (REGRESS line absent)

BUILD_PRX = 1
TARGET = heap_probe
OBJS = main.o psp_regress.o

CFLAGS = -Wall -O2 -I../regress

# The heap declaration is a compile-time switch: build.mak has no heap variable, so an
# unset PSP_HEAP_KB must leave the weak symbol alone.
PSP_HEAP_KB ?=
ifneq ($(strip $(PSP_HEAP_KB)),)
    CFLAGS += -DPSP_HEAP_KB=$(strip $(PSP_HEAP_KB))
endif

SOAK_SECONDS ?= 0
CFLAGS += -DSOAK_SECONDS=$(SOAK_SECONDS)

THREAD_TEST ?= 0
CFLAGS += -DTHREAD_TEST=$(THREAD_TEST)

SELFTEST ?= 0
CFLAGS += -DSELFTEST=$(SELFTEST)

VOLATILE_TEST ?= 0
CFLAGS += -DVOLATILE_TEST=$(VOLATILE_TEST)

ALIGN_TEST ?= 0
CFLAGS += -DALIGN_TEST=$(ALIGN_TEST)

DCACHE_TEST ?= 0
CFLAGS += -DDCACHE_TEST=$(DCACHE_TEST)

WRAP ?= 1
ifeq ($(WRAP),1)
    CFLAGS += -DAP_COUNTERS
    LDFLAGS += -Wl,--wrap=__adddf3 -Wl,--wrap=__subdf3 -Wl,--wrap=__muldf3 -Wl,--wrap=__divdf3 \
               -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
               -Wl,--wrap=fopen -Wl,--wrap=fclose -Wl,--wrap=fread -Wl,--wrap=fwrite \
               -Wl,--wrap=vsnprintf
endif

NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpsppower
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = heap probe (P11-S6)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# Keep after the include: build.mak defines the default goal.
psp_regress.o: ../regress/psp_regress.c ../regress/psp_regress.h
	$(CC) $(CFLAGS) -c $< -o $@
