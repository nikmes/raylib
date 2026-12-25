TARGET = to_image
include ../../Makefile.inc

# Readback path: sample-local glReadPixels on the bound 256x256 target
# (rtt_probe MODE=readback pattern); needs the native GL shim header from src/.
CFLAGS += -DRLPSP_NATIVE=1 -I$(CURDIR)/../../../../src
