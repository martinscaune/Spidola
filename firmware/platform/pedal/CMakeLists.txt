# SPDX-License-Identifier: GPL-3.0-or-later
# The pedal's firmware (STM32H743ZIT6): spidola.elf, .bin and .hex, with ST's HAL underneath.
include(FetchContent)
enable_language(ASM)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Pinned by commit: HAL v1.11.7, device files v1.10.8, CMSIS core v5.9.0_20250520. Headers and sources only, compiled below.
FetchContent_Declare(st_hal
    GIT_REPOSITORY https://github.com/STMicroelectronics/stm32h7xx-hal-driver.git
    GIT_TAG 65e5c7e40456f4d76d79f972738a16cb3a17762c)
FetchContent_Declare(st_device
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-h7.git
    GIT_TAG 277b283ad9ab79ea85ee42920e371b019d7defb0)
FetchContent_Declare(st_core
    GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-core.git
    GIT_TAG b7487de1303e2eb77c402432e368691e9dcfb5f0)
FetchContent_MakeAvailable(st_hal st_device st_core)

set(TEMPLATES ${st_device_SOURCE_DIR}/Source/Templates)
set(hal_sources ${TEMPLATES}/system_stm32h7xx.c ${TEMPLATES}/gcc/startup_stm32h743xx.s)
foreach(part hal hal_cortex hal_dma hal_dma_ex hal_gpio hal_mdma hal_pwr hal_pwr_ex hal_qspi hal_rcc hal_rcc_ex hal_sai hal_sai_ex hal_sdram ll_fmc)
    list(APPEND hal_sources ${st_hal_SOURCE_DIR}/Src/stm32h7xx_${part}.c)
endforeach()
add_library(st_hal_lib OBJECT ${hal_sources}) # objects, so that the vector table and interrupt handlers always link
target_compile_definitions(st_hal_lib PUBLIC STM32H743xx USE_HAL_DRIVER)
target_include_directories(st_hal_lib SYSTEM PUBLIC ${st_hal_SOURCE_DIR}/Inc ${st_device_SOURCE_DIR}/Include ${st_core_SOURCE_DIR}/Include)
target_include_directories(st_hal_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}) # stm32h7xx_hal_conf.h

# The pin table comes from the board's pin map, so there is no second list to keep in step.
set(REPO ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
set(PINS ${CMAKE_CURRENT_BINARY_DIR}/pins.h)
add_custom_command(OUTPUT ${PINS}
    COMMAND Python3::Interpreter ${REPO}/tools/pinmap.py header ${PINS}
    DEPENDS ${REPO}/tools/pinmap.py ${REPO}/hardware/Spidola_V1/pinmap.csv VERBATIM)

set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/stm32h743zi.ld)
add_executable(spidola main.cpp audio.cpp clocks.cpp flash.cpp gpio.cpp memory.cpp ${PINS})
set_target_properties(spidola PROPERTIES SUFFIX .elf LINK_DEPENDS ${LINKER_SCRIPT})
target_include_directories(spidola PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(spidola PRIVATE ${SPIDOLA_WARNINGS})
target_link_libraries(spidola PRIVATE spidola_effects st_hal_lib)
# The linker's six "_close ... is not implemented" warnings are expected: the C library's file calls have no system here.
target_link_options(spidola PRIVATE -T${LINKER_SCRIPT} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,--print-memory-usage -Wl,-Map=spidola.map)
add_custom_command(TARGET spidola POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:spidola> spidola.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:spidola> spidola.hex)
