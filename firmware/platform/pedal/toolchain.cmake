# SPDX-License-Identifier: GPL-3.0-or-later
# Cross compiler for the STM32H743: arm-none-eabi-gcc on PATH, or unpacked in ~/.local/share/arm-gnu-toolchain.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
find_program(ARM_GCC arm-none-eabi-gcc HINTS $ENV{HOME}/.local/share/arm-gnu-toolchain/bin REQUIRED)
string(REGEX REPLACE "gcc$" "" ARM_PREFIX ${ARM_GCC})
set(CMAKE_C_COMPILER ${ARM_PREFIX}gcc)
set(CMAKE_CXX_COMPILER ${ARM_PREFIX}g++)
set(CMAKE_ASM_COMPILER ${ARM_PREFIX}gcc)
set(CMAKE_OBJCOPY ${ARM_PREFIX}objcopy)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY) # CMake's test program cannot link without our linker script

set(CPU "-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard")
set(CMAKE_ASM_FLAGS_INIT "${CPU}")
set(CMAKE_C_FLAGS_INIT "${CPU} -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_C_FLAGS_INIT} -fno-exceptions -fno-rtti -fno-threadsafe-statics")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
