# SPDX-License-Identifier: GPL-3.0-or-later
# Platform-independent engine: effect API, parameters, automation, chain and preset switch, FX loop block, looper, tuner, presets, USB control, the amp.
include(FetchContent)
FetchContent_Declare(littlefs
    GIT_REPOSITORY https://github.com/littlefs-project/littlefs.git
    GIT_TAG v2.11.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-build) # only lfs.c and lfs_util.c are needed: compiled below
FetchContent_MakeAvailable(littlefs)
add_library(littlefs STATIC ${littlefs_SOURCE_DIR}/lfs.c ${littlefs_SOURCE_DIR}/lfs_util.c)
target_include_directories(littlefs PUBLIC ${littlefs_SOURCE_DIR})
target_compile_definitions(littlefs PUBLIC LFS_NO_MALLOC LFS_NO_DEBUG LFS_NO_WARN LFS_NO_ERROR) # all buffers are ours; no printing (a blank flash "errors" on its first mount)

add_library(spidola_core STATIC automation.cpp chain_switch.cpp effect.cpp engine.cpp fx_loop.cpp looper.cpp metronome.cpp preset_store.cpp control.cpp tuner.cpp wavenet.cpp)
target_include_directories(spidola_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(spidola_core PUBLIC littlefs)
target_compile_options(spidola_core PRIVATE ${SPIDOLA_WARNINGS} ${SPIDOLA_EMBEDDED})
