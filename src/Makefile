#******************************************************************************
#
#   raylib makefile
#
#   This file supports building raylib library for the following platforms:
#
#     > PLATFORM_DESKTOP
#         - Defaults to PLATFORM_DESKTOP_GLFW
#     > PLATFORM_DESKTOP_GLFW (GLFW backend):
#         - Windows (Win32, Win64)
#         - Linux (X11/Wayland desktop mode)
#         - macOS/OSX (x64, arm64)
#         - FreeBSD, OpenBSD, NetBSD, DragonFly (X11 desktop)
#     > PLATFORM_DESKTOP_SDL (SDL backend):
#         - Windows (Win32, Win64)
#         - Linux (X11/Wayland desktop mode)
#         - Others (not tested)
#     > PLATFORM_DESKTOP_RGFW (RGFW backend):
#         - Windows (Win32, Win64)
#         - Linux (X11 desktop mode)
#         - macOS/OSX (x64, arm64 (not tested))
#         - Others (not tested)
#     > PLATFORM_DESKTOP_WIN32 (native Win32):
#         - Windows (Win32, Win64)
#     > PLATFORM_WEB (GLFW + Emscripten):
#         - HTML5 (WebAssembly)
#     > PLATFORM_WEB_EMSCRIPTEN (Emscripten):
#         - HTML5 (WebAssembly)
#     > PLATFORM_WEB_RGFW (Emscripten):
#         - HTML5 (WebAssembly)
#     > PLATFORM_DRM (native DRM):
#         - Raspberry Pi 0-5 (DRM/KMS)
#         - Linux DRM subsystem (KMS mode)
#         - Embedded devices (with GPU)
#     > PLATFORM_ANDROID (native NDK):
#         - Android (ARM, ARM64)
#     > PLATFORM_MEMORY
#         - Memory framebuffer output, using software renderer, no OS required
#
#   Many thanks to Milan Nikolic (@gen2brain) for implementing Android platform pipeline
#   Many thanks to Emanuele Petriglia for his contribution on GNU/Linux pipeline
#
#   Copyright (c) 2013-2026 Ramon Santamaria (@raysan5)
#
#   This software is provided "as-is", without any express or implied warranty. In no event
#   will the authors be held liable for any damages arising from the use of this software.
#
#   Permission is granted to anyone to use this software for any purpose, including commercial
#   applications, and to alter it and redistribute it freely, subject to the following restrictions:
#
#     1. The origin of this software must not be misrepresented; you must not claim that you
#     wrote the original software. If you use this software in a product, an acknowledgment
#     in the product documentation would be appreciated but is not required.
#
#     2. Altered source versions must be plainly marked as such, and must not be misrepresented
#     as being the original software.
#
#     3. This notice may not be removed or altered from any source distribution.
#
#**************************************************************************************************

# NOTE: Highly recommended to read the raylib Wiki to know how to compile raylib for different platforms
# https://github.com/raysan5/raylib/wiki

.PHONY: all clean install uninstall

# Define required environment variables
#------------------------------------------------------------------------------------------------
# Define target platform
PLATFORM             ?= PLATFORM_DESKTOP
ifeq ($(PLATFORM), PLATFORM_DESKTOP)
    TARGET_PLATFORM   = PLATFORM_DESKTOP_GLFW
else
    TARGET_PLATFORM   = $(PLATFORM)
endif

# Define required raylib variables
RAYLIB_VERSION        = 6.2.0
RAYLIB_API_VERSION    = 620

# Define raylib source code path
RAYLIB_SRC_PATH      ?= ../src

# Define output directory for compiled library, defaults to src directory
# NOTE: If externally provided, make sure directory exists
RAYLIB_RELEASE_PATH  ?= $(RAYLIB_SRC_PATH)

# Library type used for raylib: STATIC (.a) or SHARED (.so/.dll)
RAYLIB_LIBTYPE       ?= STATIC

# Build mode for library: DEBUG or RELEASE
RAYLIB_BUILD_MODE    ?= RELEASE

# Build output name for the library
RAYLIB_LIB_NAME      ?= raylib

# Define resource file for DLL properties
RAYLIB_RES_FILE      ?= ./raylib.dll.rc.data

# Define external config flags
# NOTE: It will override config.h flags with the provided ones,
# if NONE, default config.h flags are used
RAYLIB_CONFIG_FLAGS  ?= NONE

# To define additional cflags: Use make CUSTOM_CFLAGS=""

# Include raylib modules on compilation
# NOTE: Some programs like tools could not require those modules
RAYLIB_MODULE_AUDIO  ?= TRUE
RAYLIB_MODULE_MODELS ?= TRUE
RAYLIB_MODULE_RAYGUI ?= FALSE

# NOTE: Additional libraries have been moved to their own repos:
# raygui: https://github.com/raysan5/raygui
RAYLIB_MODULE_RAYGUI_PATH ?= $(RAYLIB_SRC_PATH)/../../raygui/src

# Use external GLFW library instead of rglfw module
USE_EXTERNAL_GLFW     ?= FALSE

# Enable support for X11 by default on Linux when using GLFW
# NOTE: Wayland is disabled by default, enable if required
GLFW_LINUX_ENABLE_WAYLAND  ?= FALSE
GLFW_LINUX_ENABLE_X11      ?= TRUE

# Enable support for X11 by default on Linux when using RGFW
# NOTE: Wayland is disabled by default, enable if required
RGFW_LINUX_ENABLE_WAYLAND  ?= FALSE
RGFW_LINUX_ENABLE_X11      ?= TRUE

# PLATFORM_DESKTOP_SDL: It requires SDL library to be provided externally
# WARNING: Library is not included in raylib, it MUST be configured by users
SDL_INCLUDE_PATH      ?= $(RAYLIB_SRC_PATH)/external/SDL2/include
SDL_LIBRARY_PATH      ?= $(RAYLIB_SRC_PATH)/external/SDL2/lib
SDL_LIBRARIES         ?= -lSDL2 -lSDL2main

# Determine if the file has root access (only required to install raylib)
# "whoami" prints the name of the user that calls him (so, if it is the root user, "whoami" prints "root")
ROOT = $(shell whoami)

# WARNING: Default to Windows host and target
HOST_PLATFORM_OS ?= WINDOWS
PLATFORM_OS ?= WINDOWS

# Detect the shell used by make: cmd preserves quotes, while sh removes them
ifndef PLATFORM_SHELL
    PLATFORM_SHELL = sh
    ifeq ($(shell echo "test"),"test")
        PLATFORM_SHELL = cmd
    endif
endif

# Determine PLATFORM_OS when required
ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW PLATFORM_DESKTOP_SDL PLATFORM_DESKTOP_RGFW PLATFORM_DESKTOP_WIN32 PLATFORM_WEB PLATFORM_WEB_RGFW PLATFORM_ANDROID))
    # No uname.exe on MinGW!, but OS=Windows_NT on Windows!
    # ifeq ($(UNAME),Msys) -> Windows
    ifeq ($(OS),Windows_NT)
        PLATFORM_OS = WINDOWS
    else
        UNAMEOS = $(shell uname)
        ifeq ($(UNAMEOS),Linux)
            PLATFORM_OS = LINUX
        endif
        ifeq ($(UNAMEOS),FreeBSD)
            PLATFORM_OS = BSD
        endif
        ifeq ($(UNAMEOS),OpenBSD)
            PLATFORM_OS = BSD
        endif
        ifeq ($(UNAMEOS),NetBSD)
            PLATFORM_OS = BSD
        endif
        ifeq ($(UNAMEOS),DragonFly)
            PLATFORM_OS = BSD
        endif
        ifeq ($(UNAMEOS),Darwin)
            PLATFORM_OS = OSX
        endif
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    UNAMEOS = $(shell uname)
    ifeq ($(UNAMEOS),Linux)
        PLATFORM_OS = LINUX
    endif
endif

ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_WEB PLATFORM_WEB_RGFW))
    ifeq ($(PLATFORM_OS), WINDOWS)
        # Emscripten required variables
        EMSDK_PATH         ?= C:/raylib/emsdk
        EMSCRIPTEN_PATH    ?= $(EMSDK_PATH)/upstream/emscripten
        CLANG_PATH         := $(EMSDK_PATH)/upstream/bin
        PYTHON_PATH        := $(EMSDK_PATH)/python/3.13.3_64bit
        NODE_PATH          := $(EMSDK_PATH)/node/24.19.0_64bit/bin
        export PATH        := $(EMSDK_PATH);$(EMSCRIPTEN_PATH);$(CLANG_PATH);$(NODE_PATH);$(PYTHON_PATH);C:/raylib/MinGW/bin;$(PATH)
    endif
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    # Android architecture
    # NOTE: Starting at 2019 using arm64 is mandatory for published apps,
    # NOTE: Starting on August 2020, minimum required target API is Android 10 (API level 29)
    # NOTE: Android 13 (API level 33), released on August 2022 should be a safe bet
    ANDROID_ARCH ?= arm64
    ANDROID_API_VERSION ?= 33

    # Android required path variables
    # NOTE: Starting with Android NDK r21, no more toolchain generation is required, NDK is the toolchain on itself
    ifeq ($(OS),Windows_NT)
        ANDROID_NDK ?= C:/android-ndk-r30
        ANDROID_TOOLCHAIN = $(ANDROID_NDK)/toolchains/llvm/prebuilt/windows-x86_64
        # NOTE: To run from a CMD shell, CC requires the .cmd extension on the call or it fails trying to find [bash]
        ANDROID_SHELL_CMD = .cmd
    else
		ANDROID_NDK ?= /usr/lib/android/ndk
		ifeq ($(PLATFORM_OS), OSX)
			ANDROID_TOOLCHAIN = $(ANDROID_NDK)/toolchains/llvm/prebuilt/darwin-x86_64
		else
			ANDROID_TOOLCHAIN = $(ANDROID_NDK)/toolchains/llvm/prebuilt/linux-x86_64
		endif
    endif

    # NOTE: Sysroot can also be reference from $(ANDROID_NDK)/sysroot
    ANDROID_SYSROOT ?= $(ANDROID_TOOLCHAIN)/sysroot

    ifeq ($(ANDROID_ARCH),arm)
        ANDROID_COMPILER_ARCH = armv7a
    endif
    ifeq ($(ANDROID_ARCH),arm64)
        ANDROID_COMPILER_ARCH = aarch64
    endif
    ifeq ($(ANDROID_ARCH),x86)
        ANDROID_COMPILER_ARCH = i686
    endif
    ifeq ($(ANDROID_ARCH),x86_64)
        ANDROID_COMPILER_ARCH = x86_64
    endif
    ifndef ANDROID_COMPILER_ARCH
        $(error ANDROID_COMPILER_ARCH: Unknown ANDROID_ARCH=$(ANDROID_ARCH))
    endif
endif

# Define raylib graphics api depending on selected platform
# NOTE: By default use OpenGL 3.3 on desktop platforms
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    GRAPHICS ?= GRAPHICS_API_OPENGL_33
    #GRAPHICS = GRAPHICS_API_OPENGL_SOFTWARE    # Uncomment to use software rendering
    #GRAPHICS = GRAPHICS_API_OPENGL_11          # Uncomment to use OpenGL 1.1
    #GRAPHICS = GRAPHICS_API_OPENGL_21          # Uncomment to use OpenGL 2.1
    #GRAPHICS = GRAPHICS_API_OPENGL_43          # Uncomment to use OpenGL 4.3
    #GRAPHICS = GRAPHICS_API_OPENGL_ES2         # Uncomment to use OpenGL ES 2.0 (ANGLE)
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_SDL)
    GRAPHICS ?= GRAPHICS_API_OPENGL_33
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
    GRAPHICS ?= GRAPHICS_API_OPENGL_33
    #GRAPHICS = GRAPHICS_API_OPENGL_SOFTWARE    # Uncomment to use software rendering
    #GRAPHICS = GRAPHICS_API_OPENGL_11          # Uncomment to use OpenGL 1.1
    #GRAPHICS = GRAPHICS_API_OPENGL_21          # Uncomment to use OpenGL 2.1
    #GRAPHICS = GRAPHICS_API_OPENGL_43          # Uncomment to use OpenGL 4.3
    #GRAPHICS = GRAPHICS_API_OPENGL_ES2         # Uncomment to use OpenGL ES 2.0 (ANGLE)
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_WIN32)
    GRAPHICS ?= GRAPHICS_API_OPENGL_33
    #GRAPHICS = GRAPHICS_API_OPENGL_SOFTWARE    # Uncomment to use software rendering
    #GRAPHICS = GRAPHICS_API_OPENGL_11          # Uncomment to use OpenGL 1.1
    #GRAPHICS = GRAPHICS_API_OPENGL_21          # Uncomment to use OpenGL 2.1
    #GRAPHICS = GRAPHICS_API_OPENGL_43          # Uncomment to use OpenGL 4.3
    #GRAPHICS = GRAPHICS_API_OPENGL_ES2         # Uncomment to use OpenGL ES 2.0 (ANGLE)
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    GRAPHICS ?= GRAPHICS_API_OPENGL_ES2
    #GRAPHICS = GRAPHICS_API_OPENGL_SOFTWARE # Uncomment to use software rendering
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB)
    # On HTML5 OpenGL ES 2.0 is used, emscripten translates it to WebGL 1.0
    GRAPHICS ?= GRAPHICS_API_OPENGL_ES2
    #GRAPHICS = GRAPHICS_API_OPENGL_ES3
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB_RGFW)
    # On HTML5 OpenGL ES 2.0 is used, emscripten translates it to WebGL 1.0
    GRAPHICS ?= GRAPHICS_API_OPENGL_ES2
    #GRAPHICS = GRAPHICS_API_OPENGL_ES3

    ifeq ($(GRAPHICS),GRAPHICS_API_OPENGL_SOFTWARE)
        $(error WEB_RGFW: Software rendering not supported!)
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    # By default use OpenGL ES 2.0 on Android
    GRAPHICS ?= GRAPHICS_API_OPENGL_ES2
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_MEMORY)
    # By default use OpenGL Software
    GRAPHICS = GRAPHICS_API_OPENGL_SOFTWARE
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_PSP)
    # PSP has no desktop GL; pspGL supplies an OpenGL 1.1 subset
    GRAPHICS ?= GRAPHICS_API_OPENGL_11
endif

# Define default C compiler and archiver to pack library: CC, AR
#------------------------------------------------------------------------------------------------
CC = gcc
AR = ar

ifeq ($(TARGET_PLATFORM),PLATFORM_PSP)
    # PSP cross toolchain from pspdev: $PSPDEV/bin must be on PATH
    CC = psp-gcc
    AR = psp-ar
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    ifeq ($(PLATFORM_OS),OSX)
        # OSX default compiler
        CC = clang
        GLFW_OSX = -x objective-c
    endif
    ifeq ($(PLATFORM_OS),BSD)
        # FreeBSD, OpenBSD, NetBSD, DragonFly default compiler
        CC = clang
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
    ifeq ($(PLATFORM_OS),OSX)
        # OSX default compiler
        CC = clang
        GLFW_OSX = -x objective-c
    endif
    ifeq ($(PLATFORM_OS),BSD)
        # FreeBSD, OpenBSD, NetBSD, DragonFly default compiler
        CC = clang
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    ifeq ($(USE_RPI_CROSSCOMPILER),TRUE)
        # Define RPI cross-compiler
        #CC = armv6j-hardfloat-linux-gnueabi-gcc
        CC = $(RPI_TOOLCHAIN)/bin/$(RPI_TOOLCHAIN_NAME)-gcc
        AR = $(RPI_TOOLCHAIN)/bin/$(RPI_TOOLCHAIN_NAME)-ar
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB)
    # HTML5 emscripten compiler
    CC = emcc
    AR = emar
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB_RGFW)
    # HTML5 emscripten compiler
    CC = emcc
    AR = emar
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    # Android toolchain (must be provided for desired architecture and compiler)
    ifeq ($(ANDROID_ARCH),arm)
        CC = $(ANDROID_TOOLCHAIN)/bin/$(ANDROID_COMPILER_ARCH)-linux-androideabi$(ANDROID_API_VERSION)-clang$(ANDROID_SHELL_CMD)
    endif
    ifeq ($(ANDROID_ARCH),arm64)
        CC = $(ANDROID_TOOLCHAIN)/bin/$(ANDROID_COMPILER_ARCH)-linux-android$(ANDROID_API_VERSION)-clang$(ANDROID_SHELL_CMD)
    endif
    ifeq ($(ANDROID_ARCH),x86)
        CC = $(ANDROID_TOOLCHAIN)/bin/$(ANDROID_COMPILER_ARCH)-linux-android$(ANDROID_API_VERSION)-clang$(ANDROID_SHELL_CMD)
    endif
    ifeq ($(ANDROID_ARCH),x86_64)
        CC = $(ANDROID_TOOLCHAIN)/bin/$(ANDROID_COMPILER_ARCH)-linux-android$(ANDROID_API_VERSION)-clang$(ANDROID_SHELL_CMD)
    endif
    # NOTE: Since Android NDK r22 onwards, llvm-ar should be used
    AR = $(ANDROID_TOOLCHAIN)/bin/llvm-ar
endif

# NOTE: Native Linux links against glibc, on glibc >= 2.38, _GNU_SOURCE redirects
# sscanf(), strtol()... to __isoc23_*(), so the library fails to link with older glibc
# Web and Android set PLATFORM_OS from the host, but they are not glibc and keep _GNU_SOURCE
DEFINED_SOURCE_MACRO = _GNU_SOURCE
ifeq ($(PLATFORM_OS), LINUX)
    ifeq ($(filter $(TARGET_PLATFORM),PLATFORM_WEB PLATFORM_WEB_RGFW PLATFORM_ANDROID),)
        DEFINED_SOURCE_MACRO = _DEFAULT_SOURCE
    endif
endif

# Define compiler flags: CFLAGS
#------------------------------------------------------------------------------------------------
#  -O1                      defines optimization level
#  -g                       include debug information on compilation
#  -s                       strip unnecessary data from build --> linker
#  -Wall                    turns on most, but not all, compiler warnings
#  -std=c99                 defines C language mode (standard C from 1999 revision)
#  -std=gnu99               defines C language mode (GNU C from 1999 revision)
#  -Wno-missing-braces      ignore invalid warning (GCC bug 53119)
#  -Wno-unused-value        ignore unused return values of some functions (i.e. fread())
#  -D_DEFAULT_SOURCE        use with -std=c99 on Linux and PLATFORM_WEB, required for timespec
#  -D_GNU_SOURCE            access to lots of nonstandard GNU/Linux extension functions
#  -Werror=pointer-arith    catch unportable code that does direct arithmetic on void pointers
#  -fno-strict-aliasing     jar_xm.h does shady stuff (breaks strict aliasing)
CFLAGS = -Wall -D$(DEFINED_SOURCE_MACRO) -D$(TARGET_PLATFORM) -D$(GRAPHICS) -Wno-missing-braces -Werror=pointer-arith -fno-strict-aliasing

ifneq ($(RAYLIB_CONFIG_FLAGS), NONE)
    CFLAGS += -DEXTERNAL_CONFIG_FLAGS $(RAYLIB_CONFIG_FLAGS)
endif

ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_WEB PLATFORM_WEB_RGFW))
    CFLAGS += -std=gnu99
else
    CFLAGS += -std=c99
endif

ifeq ($(PLATFORM_OS), LINUX)
    CFLAGS += -fPIC
endif

ifeq ($(PLATFORM_OS),WINDOWS)
    CFLAGS += -DUNICODE
endif

ifeq ($(RAYLIB_BUILD_MODE),DEBUG)
    CFLAGS += -g -D_DEBUG
endif

ifeq ($(RAYLIB_BUILD_MODE),RELEASE)
    ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
        CFLAGS += -O1
    endif
    ifeq ($(TARGET_PLATFORM),PLATFORM_WEB)
        CFLAGS += -Os
    endif
    ifeq ($(TARGET_PLATFORM),PLATFORM_WEB_RGFW)
        CFLAGS += -Os
    endif
    ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
        CFLAGS += -O2
    endif
endif

# Additional flags for compiler (if desired)
#  -Wextra                  enables some extra warning flags that are not enabled by -Wall
#  -Wmissing-prototypes     warn if a global function is defined without a previous prototype declaration
#  -Wstrict-prototypes      warn if a function is declared or defined without specifying the argument types
#  -Werror=implicit-function-declaration   catch function calls without prior declaration
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    CFLAGS += -Werror=implicit-function-declaration
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB)
    ifeq ($(RAYLIB_BUILD_MODE),DEBUG)
        CFLAGS += --profiling
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB_RGFW)
    ifeq ($(RAYLIB_BUILD_MODE),DEBUG)
        CFLAGS += --profiling
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    # Compiler flags for arquitecture
    ifeq ($(ANDROID_ARCH),arm)
        CFLAGS += -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16
    endif
    ifeq ($(ANDROID_ARCH),arm64)
        CFLAGS += -mfix-cortex-a53-835769
    endif
    ifeq ($(ANDROID_ARCH),x86)
        CFLAGS += -march=i686
    endif
    ifeq ($(ANDROID_ARCH),x86_64)
        CFLAGS += -march=x86-64
    endif
    # Compilation functions attributes options
    CFLAGS += -ffunction-sections -funwind-tables -fstack-protector-strong -fPIE -fPIC
    # Compiler options for the linker
    # -Werror=format-security
    CFLAGS += -Wa,--noexecstack -Wformat -no-canonical-prefixes
    # Preprocessor macro definitions
    CFLAGS += -D__ANDROID__ -DPLATFORM_ANDROID
    # NOTE: API level is already implicit on compiler call, no need for redefinition
    #-D__ANDROID_API__=$(ANDROID_API_VERSION)
endif

# Define required compilation flags for raylib SHARED lib
ifeq ($(RAYLIB_LIBTYPE),SHARED)
    # make sure code is compiled as position independent
    # BE CAREFUL: It seems that for gcc -fpic is not the same as -fPIC
    # MinGW32 just doesn't need -fPIC, it shows warnings
    CFLAGS += -fPIC -DBUILD_LIBTYPE_SHARED

    # hide all symbols by default, so RLAPI can expose them
    ifeq ($(PLATFORM_OS),$(filter $(PLATFORM_OS), LINUX BSD OSX))
        CFLAGS += -fvisibility=hidden
    endif
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    # without EGL_NO_X11 eglplatform.h tears Xlib.h in which tears X.h in
    # which contains a conflicting type Font
    CFLAGS += -DEGL_NO_X11
    CFLAGS += -Werror=implicit-function-declaration
endif
# Use Wayland display on Linux desktop
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    ifeq ($(PLATFORM_OS), LINUX)
        ifeq ($(GLFW_LINUX_ENABLE_X11),TRUE)
            CFLAGS += -D_GLFW_X11
        endif
        ifeq ($(GLFW_LINUX_ENABLE_WAYLAND),TRUE)
            CFLAGS += -D_GLFW_WAYLAND

            WL_PROTOCOLS_DIR := external/glfw/deps/wayland

            wl_generate = \
                $(eval protocol=$(1)) \
                $(eval basename=$(2)) \
                $(shell wayland-scanner client-header $(protocol) $(RAYLIB_SRC_PATH)/$(basename).h) \
                $(shell wayland-scanner private-code $(protocol) $(RAYLIB_SRC_PATH)/$(basename)-code.h)

            $(call wl_generate, $(WL_PROTOCOLS_DIR)/wayland.xml, wayland-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-shell.xml, xdg-shell-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-decoration-unstable-v1.xml, xdg-decoration-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/viewporter.xml, viewporter-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/relative-pointer-unstable-v1.xml, relative-pointer-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/pointer-constraints-unstable-v1.xml, pointer-constraints-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/fractional-scale-v1.xml, fractional-scale-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-activation-v1.xml, xdg-activation-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/idle-inhibit-unstable-v1.xml, idle-inhibit-unstable-v1-client-protocol)
        endif
    endif
endif
# Use Wayland display on Linux desktop
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
    ifeq ($(PLATFORM_OS), LINUX)
        ifeq ($(RGFW_LINUX_ENABLE_X11),TRUE)
            CFLAGS += -DRGFW_X11 -DRGFW_UNIX
        endif
        ifeq ($(RGFW_LINUX_ENABLE_WAYLAND),TRUE)
            CFLAGS += -DRGFW_WAYLAND -DEGLAPIENTRY=

            WL_PROTOCOLS_DIR := external/RGFW/deps/wayland

            wl_generate = \
                $(eval protocol=$(1)) \
                $(eval basename=$(2)) \
                $(shell wayland-scanner client-header $(protocol) $(RAYLIB_SRC_PATH)/$(basename).h) \
                $(shell wayland-scanner private-code $(protocol) $(RAYLIB_SRC_PATH)/$(basename)-code.c)

            $(call wl_generate, $(WL_PROTOCOLS_DIR)/pointer-constraints-unstable-v1.xml, pointer-constraints-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/pointer-warp-v1.xml, pointer-warp-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/relative-pointer-unstable-v1.xml, relative-pointer-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-decoration-unstable-v1.xml, xdg-decoration-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-output-unstable-v1.xml, xdg-output-unstable-v1-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-shell.xml, xdg-shell-client-protocol)
            $(call wl_generate, $(WL_PROTOCOLS_DIR)/xdg-toplevel-icon-v1.xml, xdg-toplevel-icon-v1-client-protocol)
        endif
    endif
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_PSP)
    # -G0: no gp-relative small-data addressing; the PSP crt0 sets gp for its own
    # layout, and gp-relative accesses from library code are not safe there.
    CUSTOM_CFLAGS += -G0

    # GCC 14+ promotes incompatible-pointer-types to an error by default, and
    # external/m3d.h trips it. The 5.5 port carried the same suppression.
    CUSTOM_CFLAGS += -Wno-incompatible-pointer-types
    # Audio (phase 9): miniaudio has no PSP backend and includes <dlfcn.h> for
    # runtime linking, which this toolchain does not have. Build only the custom
    # backend with runtime linking disabled; raudio then uses miniaudio's normal
    # device path. P9-S1 installs a silent backend, P9-S2 the real output.
    CUSTOM_CFLAGS += -DMA_NO_RUNTIME_LINKING
    CUSTOM_CFLAGS += -DMA_ENABLE_ONLY_SPECIFIC_BACKENDS
    CUSTOM_CFLAGS += -DMA_ENABLE_CUSTOM
    CUSTOM_CFLAGS += -DAUDIO_DEVICE_PERIOD_SIZE_IN_FRAMES=1024
    # P14-S5: per-underrun log, and a deliberate stall to prove it fires.
    # P11-S8: one-shot boot-zone log (default font share of InitWindow); measurement only.
    PSP_BOOT_ZONES ?= 0
    CUSTOM_CFLAGS += -DPSP_BOOT_ZONES=$(PSP_BOOT_ZONES)
    # P11-S7: LoadFileData arm - 1 = sceIo/one malloc (default since the ms0 gain),
    # 0 = stdio/calloc (control; also the escape hatch if a filesystem misbehaves).
    PSP_LOAD_IO ?= 1
    CUSTOM_CFLAGS += -DPSP_LOAD_IO=$(PSP_LOAD_IO)
    # P11-S16 (sprint 153): allocator layer. 0 = libc control through the exported
    # RL_* wrappers (default; statistics/aligned alloc only), 1 = counting 16-byte
    # aligned slab allocator. PSP_ALLOC_GUARD=1 adds an 8-byte canary to each block
    # (debug aid, changes class capacity).
    PSP_ALLOC ?= 0
    CUSTOM_CFLAGS += -DPSP_ALLOC=$(PSP_ALLOC)
    PSP_ALLOC_GUARD ?= 0
    CUSTOM_CFLAGS += -DPSP_ALLOC_GUARD=$(PSP_ALLOC_GUARD)
    PSP_AUDIO_PROFILE ?= 0
    CUSTOM_CFLAGS += -DPSP_AUDIO_PROFILE=$(PSP_AUDIO_PROFILE)
    PSP_AUDIO_WORKER_PRIO ?= 0
    CUSTOM_CFLAGS += -DPSP_AUDIO_WORKER_PRIO=$(PSP_AUDIO_WORKER_PRIO)
    PSP_AUDIO_BLOCK_FRAMES ?= 1024
    CUSTOM_CFLAGS += -DPSP_AUDIO_BLOCK_FRAMES=$(PSP_AUDIO_BLOCK_FRAMES)
    PSP_AUDIO_UNDERRUN_LOG ?= 0
    PSP_AUDIO_STALL_MS ?= 0
    CUSTOM_CFLAGS += -DPSP_AUDIO_UNDERRUN_LOG=$(PSP_AUDIO_UNDERRUN_LOG)
    CUSTOM_CFLAGS += -DPSP_AUDIO_STALL_MS=$(PSP_AUDIO_STALL_MS)
    # S14 / P9-S9: libmeaudio is the default PSP audio arm (ME mixer/streams);
    # cpu keeps the old miniaudio path as an explicit fallback.
    PSP_AUDIO_BACKEND ?= meaudio
    ME_AUDIO_ROOT ?= $(abspath $(dir $(firstword $(MAKEFILE_LIST)))../../libmeaudio)
    ifeq ($(findstring street,$(PSPDEV)),street)
        ME_AUDIO_BUILD ?= $(ME_AUDIO_ROOT)/build/psp-release-street/libs/libmeaudio
    else
        ME_AUDIO_BUILD ?= $(ME_AUDIO_ROOT)/build/psp-release-p1000/libs/libmeaudio
    endif
    ME_AUDIO_ARCHIVES = $(ME_AUDIO_BUILD)/libmeaudio_api.a \
                        $(ME_AUDIO_BUILD)/libmeaudio_mod.a \
                        $(ME_AUDIO_BUILD)/libmeaudio.a \
                        $(PSPDEV)/psp/lib/libme-core.a \
                        $(PSPDEV)/psp/lib/libme-core-lib.a
    # P18-S4: --gc-sections drops kcall.S.obj's unreferenced .lib.stub table,
    # leaving kinit/kcall_2/kcall_3 as jr ra;nop stubs and the ME never starts.
    # Mark that section SHF_GNU_RETAIN (and the object OSABI GNU so ld honors it).
    PSP_RETAIN_TOOL ?= $(abspath $(dir $(firstword $(MAKEFILE_LIST)))../tools/psp-elf-retain.py)
    ifeq ($(PSP_AUDIO_BACKEND),meaudio)
        CUSTOM_CFLAGS += -DPSP_AUDIO_MEAUDIO=1
        CUSTOM_CFLAGS += -I$(ME_AUDIO_ROOT)/libs/libmeaudio/include
        CUSTOM_CFLAGS += -I$(ME_AUDIO_ROOT)/libs/libmeruntime/include
        CUSTOM_CFLAGS += -I$(ME_AUDIO_ROOT)/libs/libmeaudio/src
        PSP_MUSIC_BACKEND ?= auto
        ifeq ($(PSP_MUSIC_BACKEND),auto)
            PSP_MUSIC_BACKEND_MODE ?= 0
        else ifeq ($(PSP_MUSIC_BACKEND),me_offload)
            PSP_MUSIC_BACKEND_MODE ?= 1
        else ifeq ($(PSP_MUSIC_BACKEND),cpu_stream)
            PSP_MUSIC_BACKEND_MODE ?= 2
        else
            $(error PSP_MUSIC_BACKEND must be auto, me_offload or cpu_stream)
        endif
        CUSTOM_CFLAGS += -DPSP_MUSIC_BACKEND_MODE=$(PSP_MUSIC_BACKEND_MODE)
        # S16b: default libmeaudio dynamic sample-pool size (KiB); apps can
        # override at runtime with SetAudioPoolSize() before InitAudioDevice().
        PSP_AUDIO_ME_POOL_KB ?= 1024
        CUSTOM_CFLAGS += -DPSP_AUDIO_ME_POOL_KB=$(PSP_AUDIO_ME_POOL_KB)
        # P9-S10 T5: event-driven decoder/feeder wakeups (opt-in A/B arm; 0 = polling control).
        PSP_AUDIO_EVENT_WAKE ?= 0
        CUSTOM_CFLAGS += -DPSP_AUDIO_EVENT_WAKE=$(PSP_AUDIO_EVENT_WAKE)
    endif
    ifdef PSP_DISABLE_VSYNC
        CUSTOM_CFLAGS += -DPSP_DISABLE_VSYNC
    endif
    # The GL11 immediate-mode path is batched by default since sprint 009: one static
    # vertex buffer, one draw per texture run, 2-vertex sprites for axis-aligned quads.
    # PSP_BATCH=0 builds the reference immediate-mode library.
    PSP_BATCH ?= 1
    CUSTOM_CFLAGS += -DPSP_BATCH=$(PSP_BATCH)
    # Sprint 021: API-level off-screen culling and the 3-vertex triangle path.
    PSP_CULL ?= 1
    CUSTOM_CFLAGS += -DPSP_CULL=$(PSP_CULL)
    PSP_BATCH_CAP ?= 4096
    CUSTOM_CFLAGS += -DRLPSP_BATCH_CAP=$(PSP_BATCH_CAP)
    # P10-S54 T1 / P18-S3 T3: pinned 2D slot capacity; source default is 8192 sprites
    # (768 KiB BSS). Set RLPSP2D_MAX_SPRITES=12288 for the former 1.18 MB ceiling.
    ifneq ($(RLPSP2D_MAX_SPRITES),)
        CUSTOM_CFLAGS += -DRLPSP2D_MAX_SPRITES=$(RLPSP2D_MAX_SPRITES)
    endif
    PSP_TRI_FAST ?= 1
    CUSTOM_CFLAGS += -DPSP_TRI_FAST=$(PSP_TRI_FAST)

    # PSP_MATRIX_PROBE=1 adds the sprint 070 measurement-only counters around the
    # per-object matrix build, rlMultMatrixf and the cull in DrawMesh. Off by default;
    # matrix_probe MODE=scene reads the symbols, every shipped build omits them.
    ifdef PSP_MATRIX_PROBE
        CUSTOM_CFLAGS += -DPSP_MATRIX_PROBE
    endif
    # Sprint 078 (P10-S11): call-level attribution (whole DrawMesh and the driver entry)
    # and the merged-clean-runs engine. Both off by default; matrix_probe reads the
    # counters, and the merge is adopted only if its pixel gate is exact.
    ifdef PSP_MERGE_IDX_REUSE
        CUSTOM_CFLAGS += -DPSP_MERGE_IDX_REUSE=$(PSP_MERGE_IDX_REUSE)
    endif

    ifdef PSP_MERGE_FAST_NORMAL
        CUSTOM_CFLAGS += -DPSP_MERGE_FAST_NORMAL=$(PSP_MERGE_FAST_NORMAL)
    endif

    # P10-S30: one call per axis-aligned 2D quad instead of twelve through the seam.
    # =0 rebuilds the twelve-call control.
    ifdef PSP_BATCH_FAST_QUAD
        CUSTOM_CFLAGS += -DRLPSP_FAST_QUAD=$(PSP_BATCH_FAST_QUAD)
    endif
    # P7-S9: cached-UV solid-rect emitter (adopted default 1; =0 restores RLPSP_FAST_QUAD control).
    PSP_BATCH_SOLID_RECT ?= 1
    CUSTOM_CFLAGS += -DRLPSP_SOLID_FAST=$(PSP_BATCH_SOLID_RECT)
    # P7-S9: light2d target/composite arms (5650 opt-in; pinned composite adopted default 1).
    PSP_LIGHT2D_TARGET_5650 ?= 0
    CUSTOM_CFLAGS += -DRLPSP_LIGHT2D_TARGET_5650=$(PSP_LIGHT2D_TARGET_5650)
    PSP_LIGHT2D_PINNED_COMPOSITE ?= 1
    CUSTOM_CFLAGS += -DRLPSP_LIGHT2D_PINNED_COMPOSITE=$(PSP_LIGHT2D_PINNED_COMPOSITE)
    # P7-S13: batched additive light run/cull and lazy skip adopted (exact captures);
    # partial-composite scissor stays opt-in (quantisation vs white ambient, negligible gain).
    PSP_LIGHT2D_BATCH ?= 1
    CUSTOM_CFLAGS += -DRLPSP_LIGHT2D_BATCH=$(PSP_LIGHT2D_BATCH)
    PSP_LIGHT2D_SKIP ?= 1
    CUSTOM_CFLAGS += -DRLPSP_LIGHT2D_SKIP=$(PSP_LIGHT2D_SKIP)
    PSP_LIGHT2D_SCISSOR ?= 0
    CUSTOM_CFLAGS += -DRLPSP_LIGHT2D_SCISSOR=$(PSP_LIGHT2D_SCISSOR)
    # P7-S10: direct UV quad emitter arm (default 0 = existing RLPSP_FAST_QUAD path).
    PSP_2D_DIRECT ?= 0
    CUSTOM_CFLAGS += -DRLPSP_2D_DIRECT=$(PSP_2D_DIRECT)
    # P7-S11: native 2D state block/change cache arm (default 0 = direct driver calls).
    PSP_STATE_CACHE ?= 0
    CUSTOM_CFLAGS += -DRLPSP_STATE_CACHE=$(PSP_STATE_CACHE)
    # P15-S5: cooked-only profile (default off). Disables runtime decoders/generators and
    # routes loads through the PSPA1 loaders; the standard build is unchanged.
    PSP_COOKED_ONLY ?= 0
    CUSTOM_CFLAGS += -DPSP_COOKED_ONLY=$(PSP_COOKED_ONLY)
    ifeq ($(PSP_COOKED_ONLY),1)
        # Profile defaults: transparent sibling resolution on, runtime decoders off.
        PSP_COOKED_ASSETS ?= 1
        CUSTOM_CFLAGS += -DSUPPORT_FILEFORMAT_PNG=0 -DSUPPORT_FILEFORMAT_BMP=0 \
                         -DSUPPORT_FILEFORMAT_TGA=0 -DSUPPORT_FILEFORMAT_JPG=0 \
                         -DSUPPORT_FILEFORMAT_GIF=0 -DSUPPORT_FILEFORMAT_QOI=0 \
                         -DSUPPORT_FILEFORMAT_PEP=0 -DSUPPORT_FILEFORMAT_PSD=0 \
                         -DSUPPORT_FILEFORMAT_DDS=0 -DSUPPORT_FILEFORMAT_HDR=0 \
                         -DSUPPORT_FILEFORMAT_PIC=0 -DSUPPORT_FILEFORMAT_PNM=0 \
                         -DSUPPORT_FILEFORMAT_KTX=0 -DSUPPORT_FILEFORMAT_ASTC=0 \
                         -DSUPPORT_FILEFORMAT_PKM=0 -DSUPPORT_FILEFORMAT_PVR=0 \
                         -DSUPPORT_FILEFORMAT_TTF=0 -DSUPPORT_FILEFORMAT_FNT=0 \
                         -DSUPPORT_FILEFORMAT_BDF=0 \
                         -DSUPPORT_FILEFORMAT_OBJ=0 -DSUPPORT_FILEFORMAT_MTL=0 \
                         -DSUPPORT_FILEFORMAT_IQM=0 -DSUPPORT_FILEFORMAT_GLTF=0 \
                         -DSUPPORT_FILEFORMAT_VOX=0 -DSUPPORT_FILEFORMAT_M3D=0 \
                         -DSUPPORT_FILEFORMAT_WAV=0 -DSUPPORT_FILEFORMAT_OGG=0 \
                         -DSUPPORT_FILEFORMAT_MP3=0 -DSUPPORT_FILEFORMAT_QOA=0 \
                         -DSUPPORT_FILEFORMAT_FLAC=0 -DSUPPORT_FILEFORMAT_XM=0 \
                         -DSUPPORT_FILEFORMAT_MOD=0 \
                         -DSUPPORT_IMAGE_EXPORT=0 -DSUPPORT_IMAGE_GENERATION=0 \
                         -DSUPPORT_MESH_GENERATION=0 -DSUPPORT_GPU_SKINNING=0 \
                         -DSUPPORT_SCREEN_CAPTURE=0 -DSUPPORT_COMPRESSION_API=0 \
                         -DSUPPORT_AUTOMATION_EVENTS=0
        # Optional module trims: keep Makefile objects and config.h in step.
        ifeq ($(RAYLIB_MODULE_MODELS),FALSE)
            CUSTOM_CFLAGS += -DSUPPORT_MODULE_RMODELS=0
        endif
        ifeq ($(RAYLIB_MODULE_AUDIO),FALSE)
            CUSTOM_CFLAGS += -DSUPPORT_MODULE_RAUDIO=0
        endif
    endif
    # P15-S2 -> P17-S1: transparent cooked sibling resolution in LoadTexture/LoadModel is the
    # standard default (=1); absent siblings fall back to the raw loader. PSP_COOKED_ASSETS=0
    # remains the explicit opt-out arm.
    PSP_COOKED_ASSETS ?= 1
    CUSTOM_CFLAGS += -DPSP_COOKED_ASSETS=$(PSP_COOKED_ASSETS)

    # P10-S28: draw the merged run from raylib's own buffer (two slots, one per list)
    # instead of copying it into the driver arena. Adopted 2026-11-28: 60 fps 270 -> 290,
    # 30 fps 610 -> 660..690, work at 270 15.86 -> 14.55 ms, gates exact. PSP_MERGE_DIRECT=0
    # rebuilds the copying reference.
    PSP_MERGE_DIRECT ?= 1
    CUSTOM_CFLAGS += -DPSP_MERGE_DIRECT=$(PSP_MERGE_DIRECT)

    ifdef PSP_CALL_PROBE
        CUSTOM_CFLAGS += -DPSP_CALL_PROBE
    endif
    # Adopted by sprint 078 T4: every gate is 0 differing pixels and the cube scene drops
    # from 43.2 to 27.7 ms. PSP_MERGE_DRAWS=0 rebuilds the per-object reference.
    ifeq ($(RAYLIB_MODULE_MODELS),TRUE)
        PSP_MERGE_DRAWS ?= 1
    else
        PSP_MERGE_DRAWS ?= 0
    endif
    CUSTOM_CFLAGS += -DPSP_MERGE_DRAWS=$(PSP_MERGE_DRAWS)
    # P10-S58: standard DrawMesh/DrawModel flush via the baked GE-transform batch instead of
    # CPU world-space vertex expansion. Adopted 2026-12-18: 400-cube work 22.34 -> 15.15 ms
    # (VSYNC=1 30.0 -> 59.7 fps), scene_3d 9/9 and 400/800 hashes unchanged; =0 is the control.
    PSP_MERGE_GE ?= 1
    CUSTOM_CFLAGS += -DPSP_MERGE_GE=$(PSP_MERGE_GE)
    # P10-S52: the thin baked-mesh entry (1, default) and its sphere clean test (0, an A/B
    # arm; the AABB classifier is the default until the sphere proves equal on the scene).
    PSP_THIN_DRAW ?= 1
    CUSTOM_CFLAGS += -DPSP_THIN_DRAW=$(PSP_THIN_DRAW)
    PSP_THIN_CULL ?= 0
    CUSTOM_CFLAGS += -DPSP_THIN_CULL=$(PSP_THIN_CULL)
    PSP_THIN_NOCULL ?= 0
    CUSTOM_CFLAGS += -DPSP_THIN_NOCULL=$(PSP_THIN_NOCULL)
    # P10-S52: DrawMeshInstanced exact classifier arm (default 0 = trust the GE clip like
    # M3D; 1 = per-instance AABB classify/fallback, identical pixels to the per-object arm).
    PSP_INSTANCED_EXACT ?= 0
    CUSTOM_CFLAGS += -DPSP_INSTANCED_EXACT=$(PSP_INSTANCED_EXACT)
    PSP_CULL_LINEAR ?= 0
    CUSTOM_CFLAGS += -DPSP_CULL_LINEAR=$(PSP_CULL_LINEAR)
    PSP_CULL_WORDCMP ?= 1
    CUSTOM_CFLAGS += -DPSP_CULL_WORDCMP=$(PSP_CULL_WORDCMP)
    # P10-S59: fast exact per-instance classifier path (native only; 0 = legacy control).
    # Adopted 2026-12-18: 400-cube work 11.99 -> 10.01 ms (-16.4%), 700 21.39 -> 16.05 ms,
    # 800 23.39 -> 17.45 ms; gates byte-identical, probe 2.86 vs 9.94 us/call.
    # P10-S60: 2 = measurement-only trust-GE-clip ceiling; 3 = guard-band hybrid arm
    # (visible-frustum interior pre-accept before the exact cull/clean test).
    # P18-S4: re-measured on the current layout — =3 faster at all rows (400 10.696->8.005,
    # 700 15.174->13.677, 800 16.715->14.961 ms with the merge copy removal), class/hash/
    # capture parity exact; adopted as default, =1 stays the exact control.
    PSP_CULL_FAST ?= 3
    CUSTOM_CFLAGS += -DPSP_CULL_FAST=$(PSP_CULL_FAST)
    # PSP_MERGE_HINT=0 makes the driver clip-scan the merged run instead of trusting the
    # per-instance AABB proof: the A/B arm for the known-clean flag (sprint 078 T3).
    PSP_MERGE_HINT ?= 1
    ifeq ($(PSP_MERGE_HINT),0)
        CUSTOM_CFLAGS += -DPSP_MERGE_NO_HINT
    endif
    # PSP_MERGE_DIAG=1 prints the classification diagnostics once per boot.
    ifdef PSP_MERGE_DIAG
        CUSTOM_CFLAGS += -DPSP_MERGE_DIAG
    endif
    # P11-S12: internal VFPU/matrix helpers (default 1 since P7-S8 follow-up); 0 keeps the
    # scalar fallback and adds no SDK link. =1 requires -lpspmath at app link time.
    PSP_VFPU_HELPERS ?= 1
    CUSTOM_CFLAGS += -DPSP_VFPU_HELPERS=$(PSP_VFPU_HELPERS)
    # P10-S12 T3: measured 4.703 -> 4.651 ms on bunnymark ROTATE_ODD, 0 pixel diff.
    PSP_VFPU_SINCOS ?= 1
    CUSTOM_CFLAGS += -DPSP_VFPU_SINCOS=$(PSP_VFPU_SINCOS)
    # P11-S14/P11-S15: compile core math TUs against psp_raymath.h. Adopted default 1
    # in P11-S15: 3D showcase work 14.52 -> 9.33 ms with identical hashes/captures;
    # =0 keeps the scalar core control/fallback.
    PSP_RAYMATH_CORE ?= 1
    CUSTOM_CFLAGS += -DPSP_RAYMATH_CORE=$(PSP_RAYMATH_CORE)
    # Sprint 041 (P8-S1): the gamepad contract, plus a test-only failure hook.
    PSP_PAD_STRICT ?= 1
    CUSTOM_CFLAGS += -DPSP_PAD_STRICT=$(PSP_PAD_STRICT)
    PSP_PAD_FAIL ?= 0
    CUSTOM_CFLAGS += -DPSP_PAD_FAIL=$(PSP_PAD_FAIL)
    # Sprint 042 (P8-S2): sampling arm, latch, HOLD freeze, service cycle, raw trace.
    # T1 adopted peek: the only arm with no block when vsync is off; the latch
    # in T2 recovers taps between polls.
    PSP_PAD_POLL ?= peek
    ifeq ($(PSP_PAD_POLL),peek)
        CUSTOM_CFLAGS += -DPSP_PAD_POLL=1
    else ifeq ($(PSP_PAD_POLL),readn)
        CUSTOM_CFLAGS += -DPSP_PAD_POLL=2
    else
        CUSTOM_CFLAGS += -DPSP_PAD_POLL=0
    endif
    # T2 adopted: the latch recovers taps between peek polls.
    PSP_PAD_LATCH ?= 1
    CUSTOM_CFLAGS += -DPSP_PAD_LATCH=$(PSP_PAD_LATCH)
    # T3 adopted: HOME/HOLD freeze with resync.
    PSP_PAD_FREEZE ?= 1
    CUSTOM_CFLAGS += -DPSP_PAD_FREEZE=$(PSP_PAD_FREEZE)
    # T6 adopted: 100 Hz sampling halves the timestamp lag at no block-time cost.
    PSP_PAD_CYCLE ?= 10000
    CUSTOM_CFLAGS += -DPSP_PAD_CYCLE=$(PSP_PAD_CYCLE)
    PSP_PAD_TRACE ?= 0
    CUSTOM_CFLAGS += -DPSP_PAD_TRACE=$(PSP_PAD_TRACE)
    # Test-only: force a 3-poll HOLD window after 60 polls with CROSS held,
    # so the control/fixed freeze paths can be compared without the HOME dialog.
    PSP_PAD_FORCE_FREEZE ?= 0
    CUSTOM_CFLAGS += -DPSP_PAD_FORCE_FREEZE=$(PSP_PAD_FORCE_FREEZE)
    # T4: PAD stats interval; 30 for the A/B, 300 in the shipped build, 0 for the
    # idle-timer run (a periodic log is host traffic during the idle window).
    PSP_PAD_STATS_INTERVAL ?= 300
    CUSTOM_CFLAGS += -DPSP_PAD_STATS_INTERVAL=$(PSP_PAD_STATS_INTERVAL)
    # Sprint 043 (P8-S3): nub calibration and idle-cancel arms. Both adopted:
    # T2 calibrated the nub, T3 kept a 6-minute nub-only session awake.
    PSP_PAD_CALIB ?= 1
    CUSTOM_CFLAGS += -DPSP_PAD_CALIB=$(PSP_PAD_CALIB)
    PSP_PAD_IDLE ?= 1
    CUSTOM_CFLAGS += -DPSP_PAD_IDLE=$(PSP_PAD_IDLE)
    # Sprint 044 (P8-S4): optional pad->keyboard/mouse compatibility. Off by
    # default: the shipped build keeps IsKeyDown and the mouse meaning "none".
    PSP_PAD_AS_KEYBOARD ?= 0
    CUSTOM_CFLAGS += -DPSP_PAD_AS_KEYBOARD=$(PSP_PAD_AS_KEYBOARD)
    PSP_PAD_AS_MOUSE ?= 0
    CUSTOM_CFLAGS += -DPSP_PAD_AS_MOUSE=$(PSP_PAD_AS_MOUSE)
    # PSP_BATCH_TRACE=1 logs every batch flush and every deferred texture switch:
    # the only way to see what the batch actually submitted when a frame looks wrong.
    ifdef PSP_BATCH_TRACE
        CUSTOM_CFLAGS += -DRLPSP_BATCH_TRACE
    endif
    # PSP_BATCH_LOCK=1 wraps each batched draw in glLockArraysEXT/glUnlockArraysEXT
    # (sprint 007 T5): measures whether pspGL's locked-array cache removes the
    # per-draw conversion copy.
    ifdef PSP_BATCH_LOCK
        CUSTOM_CFLAGS += -DRLPSP_LOCK_ARRAYS
    endif
    # PSP_BATCH_NO_SPRITES=1 forces the two-triangle path, so the sprite primitive can
    # be A/B'd at the same optimisation level (sprint 008).
    ifdef PSP_BATCH_NO_SPRITES
        CUSTOM_CFLAGS += -DRLPSP_NO_SPRITES
    endif
    # pspdev headers/specs define __PSP__ themselves, so it is not added here.
    EXTRA_INCLUDE_PATHS += -I$(PSPDEV)/psp/include -I$(PSPDEV)/psp/sdk/include
    # The RELEASE optimisation block above only covers desktop, web and android, so every
    # PSP build up to sprint 008 was compiled at GCC's -O0 default. P11-S2 swept the levels
    # and chose -O3; PSP_OPT still overrides it for an A/B:
    #   make PLATFORM=PLATFORM_PSP PSP_OPT=-O2     # the previous default
    #   make PLATFORM=PLATFORM_PSP PSP_OPT=""      # the toolchain's own flag
    #
    # -O3: 3D free-running 32.77 -> 29.04 ms (-11.4 %, two runs); ceilings 290 -> >=310 at
    # 60 fps and 700 -> >=750 at 30 fps (780 fails); gates 613 / 284 / checksum unchanged.
    # Rejected: -Os (3D 53.0 ms, +62 %), -G8 (2D work 10.36 -> 15.36 ms, +48 %), -ffast-math
    # (breaks the clip classifier: every triangle dirty, clean_runs=0, under 1 fps).
    PSP_OPT ?= -O3
    CUSTOM_CFLAGS += $(PSP_OPT)
    # P18-S4 T3: one section per function/data lets an app link -Wl,--gc-sections and drop
    # unused library code: showcase PRX 1.79 -> 0.50 MB (−72 %), 3D hashes exact, work
    # neutral/slightly lower. =0 restores one .text/.data section per object.
    PSP_GC_SECTIONS ?= 1
    ifeq ($(PSP_GC_SECTIONS),1)
        CUSTOM_CFLAGS += -ffunction-sections -fdata-sections
    endif

    # P11-S1 T1: build identity. The sprint asked for a generated psp_build.h; two defines are
    # equivalent for what it is for - a binary that can state which source and which flags it
    # came from - and they cannot go stale on disk.
    # P11-S3 T2: one switch for PSP config overrides (SUPPORT_* / MAX_* strips). Appended, never
    # substituted, so -O3, PSP_BATCH, the audio backend and -G0 survive whatever it carries.
    PSP_CONFIG_FLAGS ?=
    CUSTOM_CFLAGS += $(PSP_CONFIG_FLAGS)

    # P11-S3 T7: the effective limits, audited against what this platform has. The PSP
    # advertises one pad and has no touchscreen; paths live under host0:/ and ms0:/.
    # MAX_GAMEPADS stays 2 because rcore_psp.c indexes ready[1] deliberately (the second
    # entry is marked not-ready), so 1 would be out of bounds without a code change.
    # Measured: rcore.o .bss 20,065 -> 6,929 B of load-time RAM at MAX_GAMEPADS=1; with the
    # safe value of 2 the saving is slightly less. MAX_GAMEPAD_BUTTONS and
    # MAX_TRACELOG_MSG_LENGTH are left alone (the enum reaches 18 and TextFormat uses the
    # message buffer), and the rlgl batch defaults only matter to a PSP_BATCH=0 build.
    CUSTOM_CFLAGS += -DMAX_GAMEPADS=2 -DMAX_GAMEPAD_AXES=6 -DMAX_TOUCH_POINTS=1
    CUSTOM_CFLAGS += -DMAX_FILEPATH_LENGTH=1024 -DMAX_FILEPATH_CAPACITY=4096

    PSP_BUILD_ID := $(shell git -C $(CURDIR)/.. describe --always --dirty 2>/dev/null || echo unknown)
    CUSTOM_CFLAGS += -DPSP_BUILD_ID="\"$(PSP_BUILD_ID)\""
    CUSTOM_CFLAGS += -DPSP_OPT_STR="\"$(strip $(PSP_OPT))\""
    CUSTOM_CFLAGS += -DPSP_CONFIG_STR="\"$(strip $(PSP_CONFIG_FLAGS))\""
endif

CFLAGS += $(CUSTOM_CFLAGS)

# Define include paths for required headers: INCLUDE_PATHS
# NOTE: Several external required libraries (stb and others)
#------------------------------------------------------------------------------------------------
INCLUDE_PATHS = -I. $(EXTRA_INCLUDE_PATHS)

# Define additional directories containing required header files
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    INCLUDE_PATHS += -Iexternal/glfw/include
    ifeq ($(PLATFORM_OS),BSD)
        INCLUDE_PATHS += -I/usr/local/include -I/usr/pkg/include -I/usr/X11R7/include
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_SDL)
    INCLUDE_PATHS += -I$(SDL_INCLUDE_PATH)
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_WEB)
    INCLUDE_PATHS += -Iexternal/glfw/include
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    INCLUDE_PATHS += -I/usr/include/libdrm
    ifeq ($(USE_RPI_CROSSCOMPILER), TRUE)
        INCLUDE_PATHS += -I$(RPI_TOOLCHAIN_SYSROOT)/usr/include
        INCLUDE_PATHS += -I$(RPI_TOOLCHAIN_SYSROOT)/opt/vc/include
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    NATIVE_APP_GLUE = $(ANDROID_NDK)/sources/android/native_app_glue
    # Include android_native_app_glue.h
    INCLUDE_PATHS += -I$(NATIVE_APP_GLUE)

    # Android required libraries
    INCLUDE_PATHS += -I$(ANDROID_SYSROOT)/usr/include
    ifeq ($(ANDROID_ARCH),arm)
        INCLUDE_PATHS += -I$(ANDROID_SYSROOT)/usr/include/arm-linux-androideabi
    endif
    ifeq ($(ANDROID_ARCH),arm64)
        INCLUDE_PATHS += -I$(ANDROID_SYSROOT)/usr/include/aarch64-linux-android
    endif
    ifeq ($(ANDROID_ARCH),x86)
        INCLUDE_PATHS += -I$(ANDROID_SYSROOT)/usr/include/i686-linux-android
    endif
    ifeq ($(ANDROID_ARCH),x86_64)
        INCLUDE_PATHS += -I$(ANDROID_SYSROOT)/usr/include/x86_64-linux-android
    endif
endif

# Define library paths containing required libs: LDFLAGS
# NOTE: This is only required for dynamic library generation
#------------------------------------------------------------------------------------------------
LDFLAGS = $(CUSTOM_LDFLAGS) -L. -L$(RAYLIB_RELEASE_PATH)

ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW PLATFORM_DESKTOP_SDL PLATFORM_DESKTOP_RGFW PLATFORM_DESKTOP_WIN32))
    ifeq ($(PLATFORM_OS),WINDOWS)
        ifneq ($(CC), tcc)
            LDFLAGS += -Wl,--out-implib,$(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME)dll.a
        endif
    endif
    ifeq ($(PLATFORM_OS),OSX)
        LDFLAGS += -compatibility_version $(RAYLIB_API_VERSION) -current_version $(RAYLIB_VERSION)
    endif
    ifeq ($(PLATFORM_OS),LINUX)
        LDFLAGS += -Wl,-soname,lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION)
    endif
    ifeq ($(PLATFORM_OS),BSD)
        LDFLAGS += -Wl,-soname,lib$(RAYLIB_LIB_NAME).$(RAYLIB_API_VERSION).so -Lsrc -L/usr/local/lib -L/usr/pkg/lib -Wl,-R/usr/pkg/lib
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_SDL)
    LDFLAGS += -L$(SDL_LIBRARY_PATH)
endif
ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_WEB PLATFORM_WEB_RGFW))
    ifeq ($(RAYLIB_BUILD_MODE),DEBUG)
        LDFLAGS += -sASSERTIONS=1
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    LDFLAGS += -Wl,-soname,lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION)
    ifeq ($(USE_RPI_CROSSCOMPILER), TRUE)
        LDFLAGS += -L$(RPI_TOOLCHAIN_SYSROOT)/opt/vc/lib -L$(RPI_TOOLCHAIN_SYSROOT)/usr/lib
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    LDFLAGS += -Wl,-soname,libraylib.$(RAYLIB_API_VERSION).so -Wl,--exclude-libs,libatomic.a
    LDFLAGS += -Wl,--build-id -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now -Wl,--warn-shared-textrel -Wl,--fatal-warnings
    # Force linking of library module to define symbol
    LDFLAGS += -u ANativeActivity_onCreate
    # Library paths containing required libs
    LDFLAGS += -Lsrc
    # Avoid unresolved symbol pointing to external main()
    LDFLAGS += -Wl,-undefined,dynamic_lookup
    # Wrap fopen at link time so all code (including third-party libs) goes
    # through __wrap_fopen, which handles Android APK asset loading
    LDFLAGS += -Wl,--wrap=fopen
endif

# Define libraries required on linking: LDLIBS
# NOTE: This is only required for dynamic library generation
#------------------------------------------------------------------------------------------------
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    ifeq ($(PLATFORM_OS),WINDOWS)
        ifeq ($(CC), tcc)
            LDLIBS = -lopengl32 -lgdi32 -lwinmm -lshell32
        else
            LDLIBS = -static-libgcc -lopengl32 -lgdi32 -lwinmm
        endif
    endif
    ifeq ($(PLATFORM_OS),LINUX)
        LDLIBS = -lGL -lc -lm -lpthread -ldl -lrt
        ifeq ($(GLFW_LINUX_ENABLE_X11),TRUE)
            LDLIBS += -lX11
        endif

        ifeq ($(GLFW_LINUX_ENABLE_WAYLAND),TRUE)
            LDFLAGS += $(shell pkg-config wayland-client wayland-cursor wayland-egl xkbcommon --libs)
        endif
        # TODO: On ARM 32bit arch, miniaudio requires atomics library
        #LDLIBS += -latomic
    endif
    ifeq ($(PLATFORM_OS),OSX)
        LDLIBS = -framework OpenGL -framework Cocoa -framework IOKit -framework CoreAudio -framework CoreVideo -framework QuartzCore
    endif
    ifeq ($(PLATFORM_OS),BSD)
        LDLIBS = -lGL -lpthread
    endif
    ifeq ($(USE_EXTERNAL_GLFW),TRUE)
        # Check the version name. If GLFW3 was built manually, it may have produced
        # a static library known as libglfw3.a. In that case, the name should be -lglfw3
        LDLIBS = -lglfw
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_SDL)
    ifeq ($(PLATFORM_OS),WINDOWS)
        LDLIBS = -static-libgcc -lopengl32 -lgdi32
    endif
    ifeq ($(PLATFORM_OS),LINUX)
        LDLIBS = -lGL -lc -lm -lpthread -ldl -lrt
        ifeq ($(USE_WAYLAND_DISPLAY),FALSE)
            LDLIBS += -lX11
        endif
    endif
    LDLIBS += $(SDL_LIBRARIES)
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
    ifeq ($(PLATFORM_OS),WINDOWS)
        # Libraries for Windows desktop compilation
        LDLIBS = -lgdi32 -lwinmm -lopengl32
    endif
    ifeq ($(PLATFORM_OS),LINUX)
        # Libraries for Debian GNU/Linux desktop compipling
        # NOTE: Required packages: libegl1-mesa-dev
        LDLIBS = -lm

        ifeq ($(RGFW_LINUX_ENABLE_X11),TRUE)
            LDLIBS += -lGL -lX11 -lXrandr -lXinerama -lXi -lXcursor -lpthread -ldl -lrt
        endif

        ifeq ($(RGFW_LINUX_ENABLE_WAYLAND),TRUE)
            LDFLAGS += $(shell pkg-config wayland-client wayland-cursor wayland-egl xkbcommon --libs)
        endif

        # Explicit link to libc
        ifeq ($(RAYLIB_LIBTYPE),SHARED)
            LDLIBS += -lc
        endif

        # NOTE: On ARM 32bit arch, miniaudio requires atomics library
        LDLIBS += -latomic
    endif
    ifeq ($(PLATFORM_OS),OSX)
        # Libraries for Debian MacOS desktop compiling
        # NOTE: Required packages: libegl1-mesa-dev
        LDLIBS += -lm -framework Foundation -framework AppKit -framework IOKit  -framework OpenGL -framework CoreVideo -framework QuartzCore
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
    LDLIBS = -ldrm -lgbm -lpthread -lrt -lm -ldl
    ifeq ($(GRAPHICS),GRAPHICS_API_OPENGL_ES2)
        LDLIBS += -lGLESv2 -lEGL
    endif
    ifeq ($(RAYLIB_MODULE_AUDIO),TRUE)
        LDLIBS += -latomic
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_WIN32)
    LDLIBS = -lgdi32 -lwinmm -lshcore
    ifneq ($(GRAPHICS),GRAPHICS_API_OPENGL_SOFTWARE)
        LDLIBS += -lopengl32
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    LDLIBS = -llog -landroid -lEGL -lGLESv2 -lOpenSLES -lc -lm
endif

# Define source code object files required
#------------------------------------------------------------------------------------------------
OBJS = rcore.o \
       rshapes.o \
       rtextures.o \
       rtext.o

ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW)
    ifeq ($(USE_EXTERNAL_GLFW),FALSE)
        OBJS += rglfw.o
    endif
endif
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
	ifeq ($(RGFW_LINUX_ENABLE_WAYLAND),TRUE)
	    PROTOCOL_CODE_FILES = \
	    	pointer-constraints-unstable-v1-client-protocol-code \
	        pointer-warp-v1-client-protocol-code \
	        relative-pointer-unstable-v1-client-protocol-code \
	        xdg-decoration-unstable-v1-client-protocol-code \
	        xdg-output-unstable-v1-client-protocol-code \
	        xdg-shell-client-protocol-code \
	        xdg-toplevel-icon-v1-client-protocol-code

	    PROTO_OBJS = $(addsuffix .o, $(PROTOCOL_CODE_FILES))
	    OBJS += $(PROTO_OBJS)
	endif
endif
ifeq ($(RAYLIB_MODULE_MODELS),TRUE)
    OBJS += rmodels.o
endif
ifeq ($(RAYLIB_MODULE_AUDIO),TRUE)
    OBJS += raudio.o
endif
ifeq ($(RAYLIB_MODULE_RAYGUI),TRUE)
    OBJS += raygui.o
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_PSP)
    OBJS += platforms/rlpsp_math.o
    ifeq ($(RAYLIB_MODULE_MODELS),TRUE)
        OBJS += platforms/rlpsp_mesh.o
    endif
    OBJS += platforms/rlpsp_2d.o
    OBJS += platforms/rlpsp_light2d.o
    OBJS += platforms/rlpsp_asset.o
    OBJS += platforms/rlpsp_mem.o
    OBJS += platforms/rlpsp_sincos.o
    ifeq ($(PSP_RAYMATH_CORE),1)
        OBJS += platforms/psp_raymath_abi.o
    endif
    # P10-S47/P10-S52: the native backend is the default PSP build; RLPSP_NATIVE=0
    # selects the GL control archive.
    RLPSP_NATIVE ?= 1
    # The native rl* surface takes rlBegin/rlVertex2f/rlTexCoord2f from the batcher's
    # inline header; with PSP_BATCH=0 only the GL reference archive supplies them.
    ifeq ($(PSP_BATCH),0)
        RLPSP_NATIVE := 0
    endif
ifeq ($(RLPSP_NATIVE),1)
    # The native backend supplies the rl* surface; no GL entry points are linked.
    CUSTOM_CFLAGS += -DRLPSP_NATIVE=1
    OBJS += platforms/rl_native.o platforms/rl_native_math.o platforms/rlpsp_native_gl.o
endif
endif

ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
    OBJS += android_native_app_glue.o
endif

# Define processes to execute
#------------------------------------------------------------------------------------------------
# Default target entry
all: raylib

# Compile raylib library
# NOTE: Release directory is created if not exist
raylib: $(OBJS)
ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_WEB PLATFORM_WEB_RGFW))
    # Compile raylib libray for web
    ifeq ($(RAYLIB_LIBTYPE),SHARED)
		@echo "WARNING: $(TARGET_PLATFORM) does not support SHARED libraries. Generating STATIC library."
    endif
	$(AR) rcs $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).web.a $(OBJS)
	@echo "raylib library generated (lib$(RAYLIB_LIB_NAME).web.a)!"
else
    ifeq ($(RAYLIB_LIBTYPE),SHARED)
        ifeq ($(TARGET_PLATFORM),$(filter $(TARGET_PLATFORM),PLATFORM_DESKTOP_GLFW PLATFORM_DESKTOP_SDL PLATFORM_DESKTOP_RGFW))
            ifeq ($(PLATFORM_OS),WINDOWS)
                # NOTE: Linking with provided resource file
				$(CC) -shared -o $(RAYLIB_RELEASE_PATH)/$(RAYLIB_LIB_NAME).dll $(OBJS) $(RAYLIB_RES_FILE) $(LDFLAGS) $(LDLIBS)
				@echo "raylib dynamic library ($(RAYLIB_LIB_NAME).dll) and import library (lib$(RAYLIB_LIB_NAME)dll.a) generated!"
            endif
            ifeq ($(PLATFORM_OS),LINUX)
                # Compile raylib shared library version $(RAYLIB_VERSION)
                # WARNING: "make clean" should be called before running this target
				$(CC) -shared -o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION) $(OBJS) $(LDFLAGS) $(LDLIBS)
				@echo "raylib shared library generated (lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION)) in $(RAYLIB_RELEASE_PATH)!"
				cd $(RAYLIB_RELEASE_PATH) && ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION) lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION)
				cd $(RAYLIB_RELEASE_PATH) && ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION) lib$(RAYLIB_LIB_NAME).so
            endif
            ifeq ($(PLATFORM_OS),OSX)
				$(CC) -dynamiclib -o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).dylib $(OBJS) $(LDFLAGS) $(LDLIBS)
				install_name_tool -id "@rpath/lib$(RAYLIB_LIB_NAME).$(RAYLIB_API_VERSION).dylib" $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).dylib
				@echo "raylib shared library generated (lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).dylib)!"
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).dylib lib$(RAYLIB_LIB_NAME).$(RAYLIB_API_VERSION).dylib
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).dylib lib$(RAYLIB_LIB_NAME).dylib
            endif
            ifeq ($(PLATFORM_OS),BSD)
                # WARNING: "gmake clean" should be called before running this target
				$(CC) -shared -o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so $(OBJS) $(LDFLAGS) $(LDLIBS)
				@echo "raylib shared library generated (lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so)!"
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so lib$(RAYLIB_LIB_NAME).$(RAYLIB_API_VERSION).so
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so lib$(RAYLIB_LIB_NAME).so
            endif
        endif
        ifeq ($(TARGET_PLATFORM),PLATFORM_DRM)
                # Compile raylib shared library version $(RAYLIB_VERSION)
                # WARNING: "make clean" should be called before running this target
				$(CC) -shared -o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION) $(OBJS) $(LDFLAGS) $(LDLIBS)
				@echo "raylib shared library generated (lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION)) in $(RAYLIB_RELEASE_PATH)!"
				cd $(RAYLIB_RELEASE_PATH) && ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION) lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION)
				cd $(RAYLIB_RELEASE_PATH) && ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION) lib$(RAYLIB_LIB_NAME).so
        endif
        ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
			$(CC) -shared -o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so $(OBJS) $(LDFLAGS) $(LDLIBS)
			@echo "raylib shared library generated (lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so)!"
            # WARNING: symbolic links creation on Windows should be done using mklink command, no ln available
            ifeq ($(HOST_PLATFORM_OS),LINUX)
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so lib$(RAYLIB_LIB_NAME).$(RAYLIB_API_VERSION).so
				cd $(RAYLIB_RELEASE_PATH) && ln -fs lib$(RAYLIB_LIB_NAME).$(RAYLIB_VERSION).so lib$(RAYLIB_LIB_NAME).so
            endif
        endif
    else
        # Compile raylib static library version $(RAYLIB_VERSION)
        # WARNING: "make clean" should be called before running this target
		$(AR) rcs $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).a $(OBJS)
		@echo "raylib static library generated (lib$(RAYLIB_LIB_NAME).a) in $(RAYLIB_RELEASE_PATH)!"
ifeq ($(TARGET_PLATFORM),PLATFORM_PSP)
ifeq ($(RAYLIB_MODULE_AUDIO),TRUE)
ifeq ($(PSP_AUDIO_BACKEND),meaudio)
		@out="$(abspath $(RAYLIB_RELEASE_PATH))/lib$(RAYLIB_LIB_NAME).a"; \
		for a in $(ME_AUDIO_ARCHIVES); do \
			if [ ! -f "$$a" ]; then echo "missing libmeaudio archive: $$a" >&2; exit 1; fi; \
		done; \
		tmp=$$(mktemp -d) || exit 1; \
		( cd "$$tmp" && $(AR) x "$$out" && \
		  for a in $(ME_AUDIO_ARCHIVES); do $(AR) x "$$a" || exit 1; done && \
		  if [ -f kcall.S.obj ]; then python3 "$(PSP_RETAIN_TOOL)" kcall.S.obj .lib.stub || exit 1; fi && \
		  $(AR) rcs libraylib.a *.o *.obj ) || { rm -rf "$$tmp"; exit 1; }; \
		cp "$$tmp/libraylib.a" "$$out" && rm -rf "$$tmp" && \
		echo "merged libmeaudio runtime into $$out"
endif
endif
endif
    endif
endif

# Compile all modules with their prerequisites

# Prerequisites of core module
rcore.o : platforms/*.c

# Compile core module
rcore.o : rcore.c raylib.h rlgl.h raymath.h psp_raymath.h rcamera.h rgestures.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile rglfw module
rglfw.o : rglfw.c
	$(CC) $(GLFW_OSX) -c $< $(CFLAGS) $(INCLUDE_PATHS) -U_GNU_SOURCE

# Compile shapes module
rshapes.o : rshapes.c raylib.h rlgl.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile textures module
rtextures.o : rtextures.c raylib.h rlgl.h rlpsp_math.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# P10-S12 T3: platform VFPU lifecycle needs the PSP include paths; the built-in
# %.o rule used only CFLAGS, so <pspmath.h>/<pspvfpu.h> were not found.
platforms/rlpsp_math.o : platforms/rlpsp_math.c rlpsp_math.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P10-S47: the native backend's two units.
platforms/rl_native.o : platforms/rl_native.c platforms/rl_native_math.h raylib.h rlgl.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

platforms/rl_native_math.o : platforms/rl_native_math.c platforms/rl_native_math.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

platforms/rlpsp_native_gl.o : platforms/rlpsp_native_gl.c platforms/rlpsp_native_gl.h platforms/rlpsp_native_gl_names.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P10-S25 T1: the mesh path has its own translation unit, and its declarations sit in
# a header rmodels.c includes - a stale object would hide a signature change.
platforms/rlpsp_mesh.o : platforms/rlpsp_mesh.c platforms/rlpsp_mesh.h raymath.h psp_raymath.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P11-S14: keep the scalar raymath external symbols in the archive when core uses psp_raymath.h.
platforms/psp_raymath_abi.o : platforms/psp_raymath_abi.c raymath.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P7-S7: opt-in 2D lightmap module (sprint 133).
platforms/rlpsp_light2d.o : platforms/rlpsp_light2d.c platforms/rlpsp_light2d.h raylib.h rlgl.h
platforms/rlpsp_asset.o : platforms/rlpsp_asset.c platforms/rlpsp_asset.h raylib.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P11-S16: allocator layer and scoped arenas (sprint 153).
platforms/rlpsp_mem.o : platforms/rlpsp_mem.c platforms/rlpsp_mem.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P11-S15: public trig entry is a separate object so default apps keep their layout.
platforms/rlpsp_sincos.o : platforms/rlpsp_sincos.c rlpsp_math.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# P10-S30: the batched entry is NOT linked. Its first build crashed on device (EPC inside
# rlpspDrawTextureQuads at an add.s, CE=1, reproducible at COUNT=100) and it needs a debug
# session of its own. Keep the rule so a future build can enable it deliberately:
# platforms/rlpsp_2d.o : platforms/rlpsp_2d.c platforms/rlpsp_2d.h
# 	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS) -o $@

# Compile text module
rtext.o : rtext.c raylib.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile models module
rmodels.o : rmodels.c raylib.h rlgl.h raymath.h psp_raymath.h
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile audio module
raudio.o : raudio.c raylib.h external/miniaudio.h platforms/raudio_psp.c platforms/raudio_meaudio.c
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile raygui module
# NOTE: raygui header should be distributed with raylib.h
raygui.o : raygui.c
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)
raygui.c:
ifeq ($(PLATFORM_SHELL), cmd)
	@echo #define RAYGUI_IMPLEMENTATION > raygui.c
	@echo #include "$(RAYLIB_MODULE_RAYGUI_PATH)/raygui.h" >> raygui.c
else
	@echo "#define RAYGUI_IMPLEMENTATION" > raygui.c
	@echo "#include \"$(RAYLIB_MODULE_RAYGUI_PATH)/raygui.h\"" >> raygui.c
endif

# Compile android_native_app_glue module
android_native_app_glue.o : $(NATIVE_APP_GLUE)/android_native_app_glue.c
	$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

# Compile Wayland files
ifeq ($(TARGET_PLATFORM),PLATFORM_DESKTOP_RGFW)
	ifeq ($(RGFW_LINUX_ENABLE_WAYLAND),TRUE)
		%-client-protocol-code.o: %-client-protocol-code.c
			$(CC) -c $< $(CFLAGS) $(INCLUDE_PATHS)

		%-client-protocol-code.h: external/RGFW/deps/wayland/%.xml
			wayland-scanner private-code $< $@
	endif
endif

# Install generated and needed files to desired directories
# On GNU/Linux and BSDs, there are some standard directories that contain extra
# libraries and header files. These directories (often /usr/local/lib and
# /usr/local/include) are for libraries that are installed manually
# (without a package manager). We'll use /usr/local/lib/raysan5 and /usr/local/include/raysan5
# for our -L and -I specification to simplify management of the raylib source package
# Customize these locations if desired but don't forget to pass them to make
# for compilation and enable runtime linking with -rpath, LD_LIBRARY_PATH, or ldconfig
# HINT: Add -L$(RAYLIB_INSTALL_PATH) -I$(RAYLIB_H_INSTALL_PATH) to your own makefiles
# See below and ../examples/Makefile for more information

# RAYLIB_INSTALL_PATH should be the desired full path to libraylib, no relative paths
DESTDIR ?= /usr/local
RAYLIB_INSTALL_PATH ?= $(DESTDIR)/lib
# RAYLIB_H_INSTALL_PATH locates the installed raylib header and associated source files
RAYLIB_H_INSTALL_PATH ?= $(DESTDIR)/include

install :
ifeq ($(ROOT),root)
    ifeq ($(PLATFORM_OS),LINUX)
        # WARNING: root user, writing files to $(RAYLIB_INSTALL_PATH) and $(RAYLIB_H_INSTALL_PATH)
		mkdir --parents --verbose $(RAYLIB_INSTALL_PATH)
		mkdir --parents --verbose $(RAYLIB_H_INSTALL_PATH)
        ifeq ($(RAYLIB_LIBTYPE),SHARED)
            # Installing raylib to $(RAYLIB_INSTALL_PATH)
			cp --update --verbose $(RAYLIB_RELEASE_PATH)/libraylib.so.$(RAYLIB_VERSION) $(RAYLIB_INSTALL_PATH)/lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION)
			cd $(RAYLIB_INSTALL_PATH); ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_VERSION) lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION)
			cd $(RAYLIB_INSTALL_PATH); ln -fsv lib$(RAYLIB_LIB_NAME).so.$(RAYLIB_API_VERSION) lib$(RAYLIB_LIB_NAME).so
            # Uncomment to update the runtime linker cache with $(RAYLIB_INSTALL_PATH)
            # Not necessary if later embedding RPATH in your executable. See examples/Makefile
			ldconfig $(RAYLIB_INSTALL_PATH)
        else
            # Installing raylib to $(RAYLIB_INSTALL_PATH)
			cp --update --verbose $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).a $(RAYLIB_INSTALL_PATH)/lib$(RAYLIB_LIB_NAME).a
        endif
        # Copying raylib development files to $(RAYLIB_H_INSTALL_PATH)
		cp --update raylib.h $(RAYLIB_H_INSTALL_PATH)/raylib.h
		cp --update raymath.h $(RAYLIB_H_INSTALL_PATH)/raymath.h
		cp --update rcamera.h $(RAYLIB_H_INSTALL_PATH)/rcamera.h
		cp --update rlgl.h $(RAYLIB_H_INSTALL_PATH)/rlgl.h
		@echo "raylib development files installed/updated!"
    else
		@echo "This function currently works on GNU/Linux systems. Add yours today (^;"
    endif
else
	@echo "ERROR: Root permissions needed for installation. Try sudo make install" && exit 1
endif

# Remove raylib dev files installed on the system
# NOTE: Check 'install' target for details
uninstall :
ifeq ($(ROOT),root)
    # WARNING: root user, about to delete items from $(RAYLIB_INSTALL_PATH) and $(RAYLIB_H_INSTALL_PATH)
    ifeq ($(PLATFORM_OS),LINUX)
        ifeq ($(RAYLIB_LIBTYPE),SHARED)
			rm --force --interactive --verbose $(RAYLIB_INSTALL_PATH)/libraylib.so
			rm --force --interactive --verbose $(RAYLIB_INSTALL_PATH)/libraylib.so.$(RAYLIB_API_VERSION)
			rm --force --interactive --verbose $(RAYLIB_INSTALL_PATH)/libraylib.so.$(RAYLIB_VERSION)
            # Uncomment to clean up the runtime linker cache, check install target
			ldconfig
        else
			rm --force --interactive --verbose $(RAYLIB_INSTALL_PATH)/libraylib.a
        endif
		rm --force --interactive --verbose $(RAYLIB_H_INSTALL_PATH)/raylib.h
		rm --force --interactive --verbose $(RAYLIB_H_INSTALL_PATH)/raymath.h
		rm --force --interactive --verbose $(RAYLIB_H_INSTALL_PATH)/rcamera.h
		rm --force --interactive --verbose $(RAYLIB_H_INSTALL_PATH)/rlgl.h
		@echo "raylib development files removed!"
    else
		@echo "This function currently works on GNU/Linux systems. Add yours today (^;"
    endif
else
	@echo "ERROR: Root permissions needed for uninstallation. Try sudo make uninstall" && exit 1
endif

.PHONY: clean_shell_cmd clean_shell_sh

# Clean everything
clean:	clean_shell_$(PLATFORM_SHELL)
	@echo "removed all generated files!"

clean_shell_sh:
	rm -fv *.o platforms/*.o $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).a $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).web.a $(RAYLIB_RELEASE_PATH)/lib$(RAYLIB_LIB_NAME).so* raygui.c $(RAYLIB_RELEASE_PATH)/*-protocol.h $(RAYLIB_RELEASE_PATH)/*-protocol-code.h $(RAYLIB_RELEASE_PATH)/*-protocol-code.c
ifeq ($(TARGET_PLATFORM),PLATFORM_ANDROID)
	rm -fv $(NATIVE_APP_GLUE)/android_native_app_glue.o
endif

clean_shell_cmd:
	del *.o /s
	cd $(RAYLIB_RELEASE_PATH) & \
	del lib$(RAYLIB_LIB_NAME).a /s & \
        del lib$(RAYLIB_LIB_NAME).web.a /s & \
	del lib$(RAYLIB_LIB_NAME)dll.a /s & \
	del $(RAYLIB_LIB_NAME).dll /s & \
	del raygui.c /s & \
