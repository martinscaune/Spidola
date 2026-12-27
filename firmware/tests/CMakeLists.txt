# SPDX-License-Identifier: GPL-3.0-or-later
# Host tests: the core engine, every registered effect, and the lab's factory presets and update check (run them with ctest).
foreach(t core_test effects_test)
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} PRIVATE spidola_effects)
    target_compile_options(${t} PRIVATE ${SPIDOLA_WARNINGS})
endforeach()
add_test(NAME core COMMAND core_test)
add_test(NAME effects COMMAND effects_test)
if(TARGET spidola_labui) # the factory presets and the update check are in the lab's screen library
    add_executable(lab_test lab_test.cpp)
    target_link_libraries(lab_test PRIVATE spidola_labui)
    target_compile_definitions(lab_test PRIVATE LAB_FONT="${CMAKE_SOURCE_DIR}/sim/lab/fonts/Roboto-Regular.ttf")
    target_compile_options(lab_test PRIVATE ${SPIDOLA_WARNINGS})
    add_test(NAME lab COMMAND lab_test)
endif()
