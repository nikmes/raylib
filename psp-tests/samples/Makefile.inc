# Shared build for the Phase 13 sample ports.
#
# Each sample directory sets TARGET and includes this file:
#     TARGET = basic_window
#     include ../../Makefile.inc
#
# The link line is the one psp-tests/basic_shapes uses: pspgu reaches the GE
# through GU, so -lpspgu is required even though the app only calls raylib.

BUILD_PRX = 1
OBJS ?= main.o

# -I$(CURDIR)/.. finds shared headers in the category directory (currently
# shapes/raygui.h). build.mak prepends its own include directories.
# -O2 on purpose: without it the samples build at -O0 while libraylib is -O2, so a demo-side
# loop is measured unoptimised against optimised library code. Sprint 100 found this while
# comparing raylib's DrawTexturePro (library, -O2) with the same sequence emitted by a demo
# (-O0): 45.4 vs 79.9 ms at 7,000 sprites, which made the arm useless as an instrument.
PSP_BATCH ?= 1
CFLAGS = -Wall -O2 -I$(CURDIR)/.. -I$(CURDIR)/../.. -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=$(PSP_BATCH)

# P10-S52: native is the default PSP build; NATIVE=0 selects the GL control.
NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpsppower
endif

EXTRA_TARGETS = EBOOT.PBP

# PSP-1000: 32 MB. Never request the 40 MB partition the PSPSDK default asks for.
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# P18-S4 T3: drop unused code from the function-sectioned library (samples shrink from
# ~1.8 MB to ~0.5 MB PRX with exact captures). PSP_GC_LINK=0 keeps every section.
PSP_GC_LINK ?= 1
ifeq ($(PSP_GC_LINK),1)
LDFLAGS += -Wl,--gc-sections
endif

# Optional app link flags, appended after build.mak (same convention as bunnymark).
APP_LDFLAGS ?=
LDFLAGS += $(APP_LDFLAGS)

# Runtime libs must come after build.mak so its SDK stubs are linked first.
LIBS += -lpspaudio -lpthread -latomic

# P15-S2: optional cooked-asset staging. Off by default (cook is a no-op).
# Enable with COOK=1 and point COOK_SRC at the asset tree to cook; COOK_OUT
# defaults to the same directory (mirroring a/b.png -> a/b.png.pspa).
COOK ?= 0
COOK_SRC ?=
COOK_OUT ?= $(COOK_SRC)
COOK_RULES ?=
PSP_COOK ?= $(abspath $(CURDIR)/../../../../tools/psp-asset/psp-cook)

.PHONY: cook
cook:
	@if [ "$(COOK)" = "1" ] && [ -n "$(COOK_SRC)" ]; then \
		$(PSP_COOK) cook "$(COOK_SRC)" --out "$(COOK_OUT)" $(if $(COOK_RULES),--rules "$(COOK_RULES)"); \
	else \
		echo "cook: disabled (set COOK=1 COOK_SRC=<dir>)"; \
	fi
