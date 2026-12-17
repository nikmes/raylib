# sky_viewmodel - P10-S39: gradient sky and depth-cleared viewmodel recipes.
#
#   make SKY=0 VIEWMODEL=0          baseline: flat clear, weapon clipped
#   make SKY=1 VIEWMODEL=0          sky, weapon still clipped
#   make SKY=1 VIEWMODEL=1          sky + scissored depth-only clear
#   make PITCH=25                   same arms, camera pitched up (T2)

BUILD_PRX = 1
TARGET = sky_viewmodel
OBJS = main.o psp_counters.o
NATIVE ?= 1

SKY ?= 1
VIEWMODEL ?= 0
PITCH ?= -6.0f
FRAMES ?= 6

CFLAGS = -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 \
         -DSKY=$(SKY) -DVIEWMODEL=$(VIEWMODEL) -DPITCH=$(PITCH) -DFRAMES=$(FRAMES) \
         -I../bunnymark -DWRAP_COUNTERS

ifeq ($(NATIVE),1)
CFLAGS += -DWRAP_GU_ONLY
LDFLAGS += -Wl,--wrap=sceGuDrawArray -Wl,--wrap=eglSwapBuffers
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
else
LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
           -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
           -Wl,--wrap=glBindTexture \
           -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
           -Wl,--wrap=eglSwapBuffers
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
endif

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = sky viewmodel (P10-S39)

# PSP-1000: 32 MB. Never request the PSPSDK default 40 MB partition.
PSP_LARGE_MEMORY = 0

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

psp_counters.o: ../bunnymark/psp_counters.c ../bunnymark/psp_counters.h
	$(CC) $(CFLAGS) -I../bunnymark -c $< -o $@
