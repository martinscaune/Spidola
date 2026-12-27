# SPDX-License-Identifier: GPL-3.0-or-later
# Host build: core, effects, tests, the WAV simulator and the plugins. With platform/pedal/toolchain.cmake: the pedal's firmware.
cmake_minimum_required(VERSION 3.22)
project(spidola LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CROSSCOMPILING)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON) # the plugins are shared libraries that link our static ones
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(SPIDOLA_PLUGIN "Build the VST3, CLAP and LV2 plugins (downloads DPF)" ON)

# Our own code builds warning-free; the platform-independent part also follows the pedal's rules.
set(SPIDOLA_WARNINGS -Wall -Wextra -Werror)
set(SPIDOLA_EMBEDDED -fno-exceptions -fno-rtti)

add_subdirectory(core)
add_subdirectory(effects)
if(CMAKE_CROSSCOMPILING)
    add_subdirectory(platform/pedal)
    return()
endif()
add_subdirectory(sim)
enable_testing()
add_subdirectory(tests)
if(SPIDOLA_PLUGIN)
    add_subdirectory(platform/plugin)
endif()
