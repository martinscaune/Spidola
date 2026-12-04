# SPDX-License-Identifier: GPL-3.0-or-later
# Host tests: the core engine, every registered effect, and the factory presets (run them with ctest).
foreach(t core_test effects_test)
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} PRIVATE spidola_effects)
    target_compile_options(${t} PRIVATE ${SPIDOLA_WARNINGS})
endforeach()
add_test(NAME core COMMAND core_test)
add_test(NAME effects COMMAND effects_test)
if(TARGET spidola_labui) # the factory presets are built into the lab's screen library
    add_executable(factory_test factory_test.cpp)
    target_link_libraries(factory_test PRIVATE spidola_labui)
    target_compile_options(factory_test PRIVATE ${SPIDOLA_WARNINGS})
    add_test(NAME factory COMMAND factory_test)
endif()
