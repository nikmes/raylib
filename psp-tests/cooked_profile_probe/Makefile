# cooked_profile_probe - P15-S5 (sprint 152) verification.
# Runs the same cooked-only scene against the standard library (PSP_COOKED_ASSETS=1)
# and the PSP_COOKED_ONLY profile; capture hashes must match.
BUILD_PRX = 1
TARGET = cooked_profile_probe
OBJS = main.o
NATIVE ?= 1
PSP_COOKED_ASSETS ?= 1
PSP_COOKED_ONLY ?= 0
CFLAGS = -Wall -O2 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 \
         -DPSP_COOKED_ASSETS=$(PSP_COOKED_ASSETS) -DPSP_COOKED_ONLY=$(PSP_COOKED_ONLY)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = cooked profile probe
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

STAGE ?= $(if $(HOSTFS),$(HOSTFS),/home/psp/psp-lanes/street)
PSP_COOK ?= ../../tools/psp-asset/psp-cook

.PHONY: fixtures
fixtures:
	python3 ../cooked_asset_probe/gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
	python3 ../cooked_loader_probe/gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
	python3 ../cooked_media_probe/gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
	python3 ../cooked_tilemap_probe/gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
	python3 ../cooked_model_probe/gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
