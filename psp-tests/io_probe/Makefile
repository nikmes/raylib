# io_probe - sprint 058 (P11-S7). No raylib: open/read/close only.
BUILD_PRX = 1
TARGET = io_probe
OBJS = main.o

IO_BASE ?= host0:/iodev
CFLAGS = -Wall -O2 -DIO_BASE="\"$(IO_BASE)\""
LIBS =

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = io probe (P11-S7)
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
