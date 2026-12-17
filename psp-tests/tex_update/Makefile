# tex_update - P10-S33. Full-texture UpdateTexture cost.
BUILD_PRX = 1
TARGET = tex_update
OBJS = main.o
W ?= 320
H ?= 200
FMT ?= 3
ITER ?= 200
PACKED ?= 0
CFLAGS = -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DW=$(W) -DH=$(H) -DFMT=$(FMT) -DITER=$(ITER) -DPACKED=$(PACKED)
ifdef PSP_PROFILE_SELF
CFLAGS += -DPSP_PROFILE_SELF=1 -I../profile
endif
NATIVE ?= 1
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic
else
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu -lpspaudio -lpthread -latomic
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = tex update (P10-S33)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
