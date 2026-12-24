# audio_convert_probe - P9-S10 (Sprint 143) float->S16 converter parity gate.
#
#   make            PSP PRX (pure pspsdk + libm; no raylib/libGL dependency)
#   make host       host binary (cc) for the same vectors + host lrintf reference

BUILD_PRX = 1
TARGET = audio_convert_probe
OBJS = main.o

CFLAGS = -Wall -O2 -I../../src
LIBS = -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = audio convert probe
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

HOST_CC ?= cc
HOST_OUT ?= /tmp/audio_convert_probe_host
.PHONY: host
host: main.c ../../src/platforms/raudio_meaudio_conv.h
	$(HOST_CC) -O2 -Wall -Wextra -I../../src -DRAUDIO_CONV_HOST_TEST main.c -lm -o $(HOST_OUT)
