# SPDX-License-Identifier: GPL-3.0-or-later
# Host tests: the core engine, and every registered effect (run them with ctest).
foreach(t core_test effects_test)
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} PRIVATE spidola_effects)
    target_compile_options(${t} PRIVATE ${SPIDOLA_WARNINGS})
endforeach()
add_test(NAME core COMMAND core_test)
add_test(NAME effects COMMAND effects_test)
