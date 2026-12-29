cmake_minimum_required(VERSION 3.20)
project(psp_2d_jungle_cave_vita VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

set(V2D_DIR "" CACHE PATH "Path to the v2d source tree (or export V2D_DIR)")
if(NOT V2D_DIR)
    if(DEFINED ENV{V2D_DIR} AND NOT "$ENV{V2D_DIR}" STREQUAL "")
        set(V2D_DIR "$ENV{V2D_DIR}")
    else()
        message(FATAL_ERROR "V2D_DIR is not set: pass -DV2D_DIR=/path/to/v2d or export V2D_DIR")
    endif()
endif()
if(NOT EXISTS "${V2D_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "V2D_DIR does not look like a v2d checkout: ${V2D_DIR}")
endif()

set(V2D_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(V2D_BUILD_TESTS OFF CACHE BOOL "" FORCE)

set(GAME_TITLE_ID "VJCV00001" CACHE STRING "9-character title ID (4 letters + 5 digits)")
set(CAVE_FRAMES "0" CACHE STRING "Frame limit (0 = play until quit / WindowShouldClose)")
set(CAVE_VSYNC "1" CACHE STRING "1 = 60 Hz vblank pacing")
set(CAVE_LIGHTS "1" CACHE STRING "1 = 2D lightmap pass, 0 = control arm")
set(CAVE_LIGHT_DOWNSCALE "1" CACHE STRING "Lightmap target downscale (1 = 480x272, 2 = 240x136, 3 = 160x91)")
if(NOT CAVE_LIGHT_DOWNSCALE MATCHES "^[1-3]$")
    message(FATAL_ERROR "CAVE_LIGHT_DOWNSCALE must be 1, 2 or 3 (got '${CAVE_LIGHT_DOWNSCALE}')")
endif()
option(CAVE_HD_BACKDROP "512x272 HD backdrop textures (OFF = 256x128 baseline)" ON)
option(CAVE_POST "Post-process pass (480x272 scene RT + v2d grade; OFF = direct 2x path)" OFF)
option(CAVE_POST_NATIVE "Post scene RT at native 960x544 (OFF = 480x272 RT)" OFF)
set(CAVE_FIXED_SEED "" CACHE STRING "Fixed boot seed (hex/int) for determinism; empty = time seed")
option(CAVE_TEST "Scripted CAVE_TEST run" OFF)
option(TITLE_TEST "Scripted TITLE_TEST menu navigation" OFF)
option(CAVE_VITA_SHOTS "Take blocking screenshots at pinned frames" OFF)
option(CAVE_PROFILE "Enable v2d profiling spans (V2D_PROFILING=ON) and SPLIT submit timing" OFF)
option(CAVE_INTERP "Fixed-step logic + interpolated render (OFF = validated legacy loop)" OFF)
option(CAVE_ZOOM "Experimental L/R shoulder camera zoom (pixel-preset)" ON)
option(CAVE_ZOOM_EASE "Sprint-007 eased zoom transitions (OFF = instant grid-aligned preset switch)" OFF)
option(CAVE_ZOOM_PROBE "Log ZOOMG camera/zoom grid probe lines" OFF)
set(CAVE_ZOOM_TEST_INDEX "" CACHE STRING "Test-only initial zoom preset index 0..3 (empty = 1)")
option(CAVE_DEPTH "Depth pass 1 master (foreground plane, shadows/y-sort, hero light, mist, tints)" ON)
option(CAVE_DEPTH_FG "Depth pass 1 foreground occluder plane (opt-in)" OFF)
option(CAVE_DEPTH_SHADOWS "Depth pass 1 ground shadows + entity y-sort" ON)
option(CAVE_DEPTH_HERO_LIGHT "Depth pass 1 hero lantern light + lowered ambient" ON)
option(CAVE_DEPTH_MIST "Depth pass 1 layered dust + gameplay mist" ON)
option(CAVE_DEPTH_TINT "Depth pass 1 per-plane gameplay backdrop tints" ON)
option(CAVE_ATTRACT_DEMO "Idle-title attract demo + in-game pause menu (forced OFF in CAVE_TEST/TITLE_TEST)" ON)
set(CAVE_DEMO_IDLE_SEC "60.0f" CACHE STRING "Attract demo idle threshold in seconds")
set(CAVE_DEMO_PLAY_SEC "30.0f" CACHE STRING "Attract demo play duration in seconds")

if(CAVE_PROFILE)
    set(V2D_PROFILING ON CACHE BOOL "Enable built-in v2d profiling spans" FORCE)
endif()

if(VITA)
    include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
    add_compile_definitions(V2D_VITA=1 V2D_TITLE_ID="${GAME_TITLE_ID}")
    add_compile_options(
        -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb
        -O2 -g -ffunction-sections -fdata-sections
        -Wall -Wextra -Wno-unused-parameter
        -fsigned-char
    )
    add_link_options(-Wl,--gc-sections)
    add_link_options(-Wl,--defsym=__sce_headroom=0x1000)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
endif()

add_subdirectory("${V2D_DIR}" "${CMAKE_BINARY_DIR}/v2d")

set(CAVE_GEN_DIR "${CMAKE_BINARY_DIR}/generated")
set(CAVE_AUDIO_C "${CAVE_GEN_DIR}/audio_data_ogg.c")
set(CAVE_AUDIO_H "${CAVE_GEN_DIR}/audio_data_ogg.h")
add_custom_command(
    OUTPUT ${CAVE_AUDIO_C} ${CAVE_AUDIO_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CAVE_GEN_DIR}
    COMMAND ${Python3_EXECUTABLE} "${V2D_DIR}/tools/embed_blob.py"
            --input "${CMAKE_CURRENT_LIST_DIR}/audio/creepy_cavern_crawl.ogg"
            --out "${CAVE_AUDIO_C}" --header "${CAVE_AUDIO_H}"
            --symbol audio_creepy_cavern_ogg
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/audio/creepy_cavern_crawl.ogg"
            "${V2D_DIR}/tools/embed_blob.py"
    VERBATIM
)

set(VITA_SRC "${CMAKE_CURRENT_LIST_DIR}/../src")
set(VITA_PLAT "${CMAKE_CURRENT_LIST_DIR}/../platform/vita")
add_executable(psp_2d_jungle_cave
    "${VITA_SRC}/main.c"
    "${VITA_SRC}/state.c"
    "${VITA_SRC}/game.c"
    "${VITA_SRC}/save.c"
    "${VITA_SRC}/input.c"
    "${VITA_SRC}/tests.c"
    "${VITA_SRC}/scene.c"
    "${VITA_SRC}/art/atlas.c"
    "${VITA_SRC}/world/world.c"
    "${VITA_SRC}/world/camera.c"
    "${VITA_SRC}/audio/audio.c"
    "${VITA_SRC}/render/backdrop.c"
    "${VITA_SRC}/render/foreground.c"
    "${VITA_SRC}/render/entities.c"
    "${VITA_SRC}/render/world.c"
    "${VITA_SRC}/render/lighting.c"
    "${VITA_SRC}/render/hud.c"
    "${VITA_SRC}/render/fx.c"
    "${VITA_SRC}/ui/title.c"
    "${VITA_SRC}/ui/pause.c"
    "${VITA_SRC}/attract.c"
    "${VITA_PLAT}/hal_vita.c"
    "${VITA_PLAT}/vita_compat.c"
    "${VITA_PLAT}/vita_post.c"
    "${VITA_PLAT}/rlpsp_light2d_vita.c"
    "${VITA_PLAT}/psp_counters_vita.c"
    "${CAVE_AUDIO_C}"
)

target_include_directories(psp_2d_jungle_cave PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../src"
    "${CMAKE_CURRENT_LIST_DIR}/../platform/include"
    "${CMAKE_CURRENT_LIST_DIR}/../assets"
    "${CMAKE_CURRENT_LIST_DIR}/../../../../profile"
    "${CAVE_GEN_DIR}"
)

target_compile_definitions(psp_2d_jungle_cave PRIVATE
    CAVE_PLATFORM_VITA=1
    CAVE_VITA=1
    FRAMES=${CAVE_FRAMES}
    VSYNC=${CAVE_VSYNC}
    CAVE_LIGHTS=${CAVE_LIGHTS}
    CAVE_LIGHT_DOWNSCALE=${CAVE_LIGHT_DOWNSCALE}
)
if(CAVE_HD_BACKDROP)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_HD_BACKDROP=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_HD_BACKDROP=0)
endif()
if(CAVE_POST)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_POST=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_POST=0)
endif()
if(CAVE_POST_NATIVE)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_POST_NATIVE=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_POST_NATIVE=0)
endif()
if(CAVE_INTERP)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_INTERP=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_INTERP=0)
endif()
if(CAVE_ZOOM)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM=0)
endif()
if(CAVE_ZOOM_EASE)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM_EASE=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM_EASE=0)
endif()
if(CAVE_ZOOM_PROBE)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM_PROBE=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM_PROBE=0)
endif()
if(CAVE_DEPTH)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH=0)
endif()
if(CAVE_DEPTH_FG)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_FG=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_FG=0)
endif()
if(CAVE_DEPTH_SHADOWS)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_SHADOWS=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_SHADOWS=0)
endif()
if(CAVE_DEPTH_HERO_LIGHT)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_HERO_LIGHT=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_HERO_LIGHT=0)
endif()
if(CAVE_DEPTH_MIST)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_MIST=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_MIST=0)
endif()
if(CAVE_DEPTH_TINT)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_TINT=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_DEPTH_TINT=0)
endif()

if(CAVE_ATTRACT_DEMO)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ATTRACT_DEMO=1)
else()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ATTRACT_DEMO=0)
endif()
target_compile_definitions(psp_2d_jungle_cave PRIVATE
    CAVE_DEMO_IDLE_SEC=${CAVE_DEMO_IDLE_SEC}
    CAVE_DEMO_PLAY_SEC=${CAVE_DEMO_PLAY_SEC})
if(NOT CAVE_ZOOM_TEST_INDEX STREQUAL "")
    if(NOT CAVE_ZOOM_TEST_INDEX MATCHES "^[0-3]$")
        message(FATAL_ERROR "CAVE_ZOOM_TEST_INDEX must be 0..3 (got '${CAVE_ZOOM_TEST_INDEX}')")
    endif()
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_ZOOM_TEST_INDEX=${CAVE_ZOOM_TEST_INDEX})
endif()
if(CAVE_TEST)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_TEST)
endif()
if(TITLE_TEST)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE TITLE_TEST)
endif()
if(CAVE_VITA_SHOTS)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_VITA_SHOTS)
endif()
if(CAVE_PROFILE)
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_PROFILE=1)
endif()
if(NOT CAVE_FIXED_SEED STREQUAL "")
    target_compile_definitions(psp_2d_jungle_cave PRIVATE CAVE_FIXED_SEED=${CAVE_FIXED_SEED})
endif()

target_link_libraries(psp_2d_jungle_cave PRIVATE v2d
    SceDisplay_stub SceGxm_stub SceShaccCg_stub SceLibKernel_stub SceSysmem_stub
    SceIofilemgr_stub ScePower_stub SceAudio_stub SceCtrl_stub SceTouch_stub)

if(VITA)
    include("${V2D_DIR}/cmake/v2d_vita.cmake")
    v2d_add_vpk(psp_2d_jungle_cave
        TITLEID ${GAME_TITLE_ID}
        APP_NAME "Jungle Cave"
        VERSION 01.00
        SCE_SYS ${CMAKE_CURRENT_LIST_DIR}/sce_sys)
endif()
