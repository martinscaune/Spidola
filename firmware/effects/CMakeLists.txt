# SPDX-License-Identifier: GPL-3.0-or-later
# The one place effects are registered. Each name is a folder here with <name>.h declaring fx::<name>::Effect.
set(SPIDOLA_EFFECTS
    gain
    gate hiss leveler
    dyno_comp smooth_comp
    golden_drive centaur screamer
    rodent dist_one bit_crusher
    face_fuzz muff
    octavia octave_down
    wah env_filter
    eq
    ce_chorus clone_chorus
    jet_flanger mistress
    phase90 vibe
    opto_trem harmonic_trem
    rotary
    analog_delay tape_echo
    reverb spring plate
)
set(SPIDOLA_EFFECTS ${SPIDOLA_EFFECTS} PARENT_SCOPE)

# Generate the C++ registry from the list above, so there is no second list to keep in step.
set(SPIDOLA_INCLUDES "")
set(SPIDOLA_CHECKS "")
set(SPIDOLA_ENTRIES "")
set(sources "")
foreach(fx IN LISTS SPIDOLA_EFFECTS)
    string(APPEND SPIDOLA_INCLUDES "#include \"effects/${fx}/${fx}.h\"\n")
    string(APPEND SPIDOLA_CHECKS "static_assert(std::string_view(::fx::${fx}::Effect::INFO.id) == \"${fx}\", \"INFO.id must equal the folder name\");\n")
    string(APPEND SPIDOLA_ENTRIES "    entry<::fx::${fx}::Effect>(),\n")
    file(GLOB fx_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${fx}/*.cpp)
    list(APPEND sources ${fx_sources})
endforeach()
configure_file(registry.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/registry.cpp @ONLY)

add_library(spidola_effects STATIC ${CMAKE_CURRENT_BINARY_DIR}/registry.cpp ${sources})
target_link_libraries(spidola_effects PUBLIC spidola_core)
target_compile_options(spidola_effects PRIVATE ${SPIDOLA_WARNINGS} ${SPIDOLA_EMBEDDED})
