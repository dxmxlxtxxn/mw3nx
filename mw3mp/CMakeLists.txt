# mw3mp: Modern Warfare 3 multiplayer (Xbox 360 TU24 default_mp.xex), recompiled for the Nintendo Switch.
#
# The same program as mw2mp (its native renderer, native CRT, app and settings), built from mw2mp/src with MW3's
# addresses forced in (src/mw3mp_game_remap.h; MW3_GAME branches in the shared sources). mw3mp_recomp is the generated
# code (tools/codegen_mw3mp.sh); mw3mp/build_switch.sh configures and builds. No GSC script mods (mw2mp_gsc.cpp has
# MW2's addresses).

cmake_minimum_required(VERSION 3.25)
project(mw3mp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(generated/rexglue.cmake)

set(MW2MP_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src")
include(../mw2mp/mw2mp_sources.cmake)
add_executable(mw3mp src/main.cpp src/mw3mp_gsc.cpp src/mw3mp_turnstile.cpp ${MW2MP_SOURCES})
rexglue_setup_target(mw3mp GPU_PLUGINS xenos)
target_compile_options(mw3mp PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/src/mw3mp_game_remap.h")

# As mw2mp/CMakeLists.txt: mw2mp/src's headers, the SDK presenter's SPIR-V, xxHash and the Vulkan headers.
target_include_directories(mw3mp PRIVATE "${MW2MP_SRC}" "${REXSDK_DIR}/src/ui/shaders" "${REXSDK_DIR}/src")
find_path(MW3MP_XXHASH_INCLUDE xxhash.h HINTS "${REXSDK_DIR}/thirdparty/xxHash" NO_CMAKE_FIND_ROOT_PATH REQUIRED)
target_include_directories(mw3mp PRIVATE "${MW3MP_XXHASH_INCLUDE}")
if(TARGET Vulkan::Headers)
    target_link_libraries(mw3mp PRIVATE Vulkan::Headers)
endif()

# REX_GUEST_BARRIER() for the lines tools/guest_barriers.py adds; empty unless MW3MP_GUEST_MEMORY_PLAIN
# (mw2mp/src/mw2mp_guest_memory.h, shared with Multiplayer).
option(MW3MP_GUEST_MEMORY_PLAIN "Generated code: plain guest loads and stores, with compiler barriers" OFF)
target_precompile_headers(mw3mp_recomp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src/mw2mp_guest_memory.h")
if(MW3MP_GUEST_MEMORY_PLAIN)
    target_compile_definitions(mw3mp_recomp PRIVATE MW2MP_GUEST_MEMORY_PLAIN=1)
endif()
# Diagnostic only (never a release): the generated code checks every guest store against the range the renderer
# publishes (the model lighting volume) and reports who wrote there. See mw2mp/src/mw2mp_guest_memory.h.
option(MW2_WATCH_STORES "Diagnostic: report the writers of the model lighting volume" OFF)
if(MW2_WATCH_STORES)
    target_compile_definitions(mw3mp_recomp PRIVATE MW2_WATCH_STORES=1)
endif()

# Profile-guided optimization, as mw2mp/CMakeLists.txt (mw3mp/build_switch.sh, MW2_PGO): the generated code and the
# app's hot native code, not the SDK. The training build writes sdmc:/switch/mw3mp/pgo at the end of the
# mw2mp_benchmark window; object paths are relative to the build folder, so out/switch-pgo and out/switch match.
set(MW3MP_PGO "" CACHE STRING "Switch: profile-guided optimization: generate, use or empty")
set(MW3MP_PGO_DIR "" CACHE PATH "Switch, MW3MP_PGO=use: the folder with the training run's profile")
if(MW3MP_PGO)
    set(_mw3mp_pgo_native)
    foreach(_f mw2mp_crt.cpp mw2mp_page_writes.cpp native/mw2mp_native_system.cpp
               native/render/mw2mp_native_render.cpp native/render/mw2mp_native_targets.cpp
               native/render/mw2mp_native_draws.cpp native/render/mw2mp_native_deferred.cpp
               native/render/mw2mp_native_shaders.cpp native/render/mw2mp_shader_library.cpp
               native/render/mw2mp_native_hooks.cpp native/render/mw2mp_native_texture_pool.cpp)
        list(APPEND _mw3mp_pgo_native "${MW2MP_SRC}/${_f}")
    endforeach()
    if(MW3MP_PGO STREQUAL "generate")
        # -fno-profile-values: devkitA64's libgcov reaches the indirect-call profiler's thread-locals through
        # tpidr_el0, which is 0 on Horizon threads (bo2 faulted at 0xd68 in __gcov_indirect_call_profiler_v4).
        set(_mw3mp_pgo_flags -fprofile-generate=/switch/mw3mp/pgo -fno-profile-values -fprofile-update=single
            "-fprofile-prefix-path=${CMAKE_BINARY_DIR}")
        target_compile_definitions(mw3mp PRIVATE MW2MP_PGO_GENERATE=1)
        target_link_libraries(mw3mp PRIVATE gcov)
    elseif(MW3MP_PGO STREQUAL "use")
        set(_mw3mp_pgo_flags "-fprofile-use=${MW3MP_PGO_DIR}" "-fprofile-prefix-path=${CMAKE_BINARY_DIR}"
            -fprofile-partial-training -fprofile-correction -Wno-missing-profile -Wno-coverage-mismatch)
    else()
        message(FATAL_ERROR "MW3MP_PGO must be generate, use or empty")
    endif()
    target_compile_options(mw3mp_recomp PRIVATE ${_mw3mp_pgo_flags})
    set_property(SOURCE ${_mw3mp_pgo_native} APPEND PROPERTY COMPILE_OPTIONS ${_mw3mp_pgo_flags})
endif()

# Line tables (-g1) for the native renderer, always on: -g does not change the code GCC
# generates and the NRO carries no debug sections, so every unstripped ELF can split ring-thread samples by line
# (tools/profile_inline.py). Run mw3mp_009's ring spent ~5.5 of ~8.3 us a draw outside the timed substages.
if(REXGLUE_PLATFORM_SWITCH)
    set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src/native/render/mw2mp_native_render.cpp
                 ${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src/native/render/mw2mp_native_draws.cpp
                 ${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src/native/render/mw2mp_native_targets.cpp
                 APPEND PROPERTY COMPILE_OPTIONS -g1)
    target_link_options(mw3mp PRIVATE -g1)
endif()

# Switch test build: the ring thread's memcpy, memmove, memset and memcmp calls by call site in the log every 10 s
# (../mw2mp/src/mw2mp_memcpy_callers.cpp). On with MW2_MEMCPY_CALLERS=1 bash mw3mp/build_switch.sh; never in a player
# build.
option(MW3MP_MEMCPY_CALLERS "Switch test build: log the ring thread's memcpy calls by call site" OFF)
if(REXGLUE_PLATFORM_SWITCH AND MW3MP_MEMCPY_CALLERS)
    target_sources(mw3mp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../mw2mp/src/mw2mp_memcpy_callers.cpp)
    target_link_options(mw3mp PRIVATE "-Wl,--wrap=memcpy,--wrap=memmove,--wrap=memset,--wrap=memcmp")
endif()

# sdmc:/switch/mw3mp/mw3mp.nro (hbmenu shows one NRO per folder): falls back to sdmc:/switch/mw2mp's game/, update/
# and user/ folders (mw2mp/src/mw2mp_app.h); mw3mp_shaders.spvpack/.spvidx beside the NRO.
# The Homebrew Menu shows NAME and AUTHOR. Built on mw2nx by kyokoxdev (README.md, Credits).
rexglue_switch_add_nro(mw3mp NAME "MW3NX Multiplayer" AUTHOR "mw3nx (base: mw2nx by kyokoxdev)" VERSION "0.0.1")
