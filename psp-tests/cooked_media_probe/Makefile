# cooked_media_probe - P15-S3 (sprint 139) T3/T4/T5.
BUILD_PRX = 1
TARGET = cooked_media_probe
OBJS = main.o
NATIVE ?= 1
PSP_COOKED_ASSETS ?= 1
CFLAGS = -Wall -O2 -I../../src -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -DPSP_COOKED_ASSETS=$(PSP_COOKED_ASSETS)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = cooked media probe
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

STAGE ?= $(if $(HOSTFS),$(HOSTFS),/home/psp/psp-lanes/street)
PSP_COOK ?= ../../tools/psp-asset/psp-cook

.PHONY: fixtures
fixtures:
	python3 gen_fixtures.py --stage "$(STAGE)" --cook "$(PSP_COOK)"
