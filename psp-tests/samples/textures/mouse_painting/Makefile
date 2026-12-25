TARGET = mouse_painting
include ../../Makefile.inc

# Save path: sample-local glReadPixels on the bound canvas target (rtt_probe
# MODE=readback pattern); needs the native GL shim header from src/.
CFLAGS += -DRLPSP_NATIVE=1 -I$(CURDIR)/../../../../src
