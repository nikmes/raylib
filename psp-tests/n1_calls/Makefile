# n1_calls - P10-S47 T0: CPU us per rl* call, same source on both backends.
BUILD_PRX = 1
TARGET = n1_calls
OBJS = main.o psp_counters.o
NATIVE ?= 1
CFLAGS = -Wall -O2 -DPLATFORM_PSP -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -I../bunnymark -DWRAP_COUNTERS
ifneq ($(NATIVE),1)
LDFLAGS += -Wl,--wrap=glBegin -Wl,--wrap=glEnd \
           -Wl,--wrap=glVertex2f -Wl,--wrap=glVertex2i \
           -Wl,--wrap=glBindTexture \
           -Wl,--wrap=glDrawArrays -Wl,--wrap=glDrawElements \
           -Wl,--wrap=sceGuDrawArray \
           -Wl,--wrap=eglSwapBuffers
endif
# P10-S47 (T6): the native arm. Only sceGuDrawArray is wrapped; the GL wrappers would
# need __real_gl* symbols the native archive does not export.
ifeq ($(NATIVE),1)
CFLAGS += -DWRAP_GU_ONLY
LDFLAGS += -Wl,--wrap=sceGuDrawArray -Wl,--wrap=eglSwapBuffers
endif
LIBS = -lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu
ifeq ($(NATIVE),1)
LIBS = -lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower
endif
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = n1 calls (P10-S47)
PSP_LARGE_MEMORY = 0
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
LIBS += -lpspaudio -lpthread -latomic

psp_counters.o: ../bunnymark/psp_counters.c ../bunnymark/psp_counters.h
	$(CC) $(CFLAGS) -I../bunnymark -c $< -o $@
