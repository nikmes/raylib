cmake_minimum_required(VERSION 3.18)
project(psp_2d_jungle_cave C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(PLAYOS_PROFILE "device" CACHE STRING "PlayOS SDK profile: device or desktop")
set(PLAYOS_RAYLIB_VARIANT "es3" CACHE STRING "Raylib variant: es3 or gl43")
set(WAYLAND_PROTOCOLS_DIR "" CACHE PATH "Optional wayland-protocols XML dir (unused by this project)")
set_property(CACHE PLAYOS_RAYLIB_VARIANT PROPERTY STRINGS es3 gl43)
if(NOT PLAYOS_RAYLIB_VARIANT MATCHES "^(es3|gl43)$")
    message(FATAL_ERROR "PLAYOS_RAYLIB_VARIANT must be 'es3' or 'gl43' (got '${PLAYOS_RAYLIB_VARIANT}')")
endif()

set(CAVE_FRAMES 0 CACHE STRING "Frame limit (0 = interactive)")
set(CAVE_VSYNC 1 CACHE STRING "VSYNC / 60 fps pacing (1 on, 0 uncapped)")
set(CAVE_LIGHTS 1 CACHE STRING "Lightmap pass (1 on, 0 off)")
if(PLAYOS_PROFILE STREQUAL "desktop")
    set(_cave_light_downscale_default 2)
else()
    set(_cave_light_downscale_default 1)
endif()
set(CAVE_LIGHT_DOWNSCALE "${_cave_light_downscale_default}" CACHE STRING "Lightmap downscale (1 = 480x272 on device, 2 = 240x136, 3 = 160x91)")
if(NOT CAVE_LIGHT_DOWNSCALE MATCHES "^[1-3]$")
    message(FATAL_ERROR "CAVE_LIGHT_DOWNSCALE must be 1, 2 or 3 (got '${CAVE_LIGHT_DOWNSCALE}')")
endif()
option(CAVE_HD_BACKDROP "PlayOS 512x272 backdrop textures (OFF = 256x128 baseline)" ON)
set(CAVE_PLAYOS_REFRESH "60" CACHE STRING "PlayOS target refresh rate (60 or 120)")
if(NOT CAVE_PLAYOS_REFRESH MATCHES "^(60|120)$")
    message(FATAL_ERROR "CAVE_PLAYOS_REFRESH must be 60 or 120 (got '${CAVE_PLAYOS_REFRESH}')")
endif()
option(CAVE_INTERP "Fixed-step logic + interpolated render (needed for 120 Hz; OFF = legacy loop)" ON)
if(PLAYOS_PROFILE STREQUAL "desktop")
    set(_cave_post_default OFF)
else()
    set(_cave_post_default ON)      # validated on the Ally (shader ES3 translate, 60 fps, ~8% CPU)
endif()
option(CAVE_POST "PlayOS post-process shader pass (scene RT + shader)" ${_cave_post_default})
option(CAVE_TEST "Scripted 600-frame gameplay test" OFF)
option(TITLE_TEST "Scripted title/menu test" OFF)
set(CAVE_FIXED_SEED "" CACHE STRING "Fixed boot seed (e.g. 0x5EED1234u)")

if(CAVE_LIGHTS)
    set(CAVE_LIGHTS_DEF 1)
else()
    set(CAVE_LIGHTS_DEF 0)
endif()
if(CAVE_VSYNC)
    set(CAVE_VSYNC_DEF 1)
else()
    set(CAVE_VSYNC_DEF 0)
endif()
if(CAVE_HD_BACKDROP)
    set(CAVE_HD_BACKDROP_DEF 1)
else()
    set(CAVE_HD_BACKDROP_DEF 0)
endif()
if(CAVE_POST)
    set(CAVE_POST_DEF 1)
else()
    set(CAVE_POST_DEF 0)
endif()
if(CAVE_INTERP)
    set(CAVE_INTERP_DEF 1)
else()
    set(CAVE_INTERP_DEF 0)
endif()

if(NOT DEFINED ENV{PLAYOS_SDK})
    message(FATAL_ERROR "PLAYOS_SDK must point at the PlayOS SDK root (sdk/)")
endif()
set(PLAYOS_SDK "$ENV{PLAYOS_SDK}")

find_package(PkgConfig REQUIRED)

set(PLAYOS_PLATFORM_API_DIR "" CACHE PATH "Path to the SDK/platform-api root providing playos/playos.h and libplayos")
if(NOT PLAYOS_PLATFORM_API_DIR)
    set(PLAYOS_PLATFORM_API_DIR "${PLAYOS_SDK}")
endif()

find_path(PLAYOS_INCLUDE_DIR playos/playos.h
    HINTS "${PLAYOS_PLATFORM_API_DIR}/include"
          "${PLAYOS_PLATFORM_API_DIR}/install/include"
    REQUIRED)
find_library(PLAYOS_LIB playos
    HINTS "${PLAYOS_PLATFORM_API_DIR}/lib"
          "${PLAYOS_PLATFORM_API_DIR}/build"
          "${PLAYOS_PLATFORM_API_DIR}/install/lib"
    REQUIRED)

set(RAYLIB_DIR "" CACHE PATH "Host raylib build/install tree (desktop profile)")
set(RAYLIB_LINK "")

if(PLAYOS_PROFILE STREQUAL "desktop")
    if(NOT RAYLIB_DIR)
        set(RAYLIB_DIR "${PLAYOS_SDK}/frameworks/raylib/desktop")
    endif()
    find_path(RAYLIB_INCLUDE_DIR raylib.h HINTS "${RAYLIB_DIR}/include" REQUIRED)
    find_library(RAYLIB_LIB raylib HINTS "${RAYLIB_DIR}/lib" REQUIRED)
    set(RAYLIB_LINK "${RAYLIB_LIB}")
else()
    if(PLAYOS_RAYLIB_VARIANT STREQUAL "gl43")
        pkg_check_modules(RAYLIB_PC REQUIRED IMPORTED_TARGET raylib-playos-gl43)
    else()
        pkg_check_modules(RAYLIB_PC REQUIRED IMPORTED_TARGET raylib-playos)
    endif()
    set(RAYLIB_LINK PkgConfig::RAYLIB_PC)
endif()

add_executable(game
    main.c
    playos_compat.c
    rlpsp_light2d_playos.c
    psp_counters_playos.c)

target_include_directories(game PRIVATE
    ${PLAYOS_INCLUDE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/vita/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../profile)
if(RAYLIB_INCLUDE_DIR)
    target_include_directories(game PRIVATE ${RAYLIB_INCLUDE_DIR})
endif()

target_compile_options(game PRIVATE -Wall -Wextra)
target_compile_definitions(game PRIVATE
    CAVE_PLAYOS=1
    FRAMES=${CAVE_FRAMES}
    VSYNC=${CAVE_VSYNC_DEF}
    CAVE_LIGHTS=${CAVE_LIGHTS_DEF}
    CAVE_LIGHT_DOWNSCALE=${CAVE_LIGHT_DOWNSCALE}
    CAVE_HD_BACKDROP=${CAVE_HD_BACKDROP_DEF}
    CAVE_POST=${CAVE_POST_DEF}
    CAVE_PLAYOS_REFRESH=${CAVE_PLAYOS_REFRESH}
    CAVE_INTERP=${CAVE_INTERP_DEF})
if(CAVE_TEST)
    target_compile_definitions(game PRIVATE CAVE_TEST=1)
endif()
if(NOT PLAYOS_PROFILE STREQUAL "desktop")
    target_compile_definitions(game PRIVATE CAVE_PLAYOS_DEVICE=1)
endif()
if(TITLE_TEST)
    target_compile_definitions(game PRIVATE TITLE_TEST=1)
endif()
if(CAVE_FIXED_SEED)
    target_compile_definitions(game PRIVATE CAVE_FIXED_SEED=${CAVE_FIXED_SEED})
endif()

target_link_libraries(game PRIVATE ${PLAYOS_LIB} ${RAYLIB_LINK} m)
set_target_properties(game PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
