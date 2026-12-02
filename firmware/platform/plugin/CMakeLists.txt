# SPDX-License-Identifier: GPL-3.0-or-later
# One VST3, CLAP and LV2 plugin per registered effect, built with DPF (ISC license, fetched at configure time).
include(FetchContent)
FetchContent_Declare(dpf
    GIT_REPOSITORY https://github.com/DISTRHO/DPF.git
    GIT_TAG 4238e1c7f0351bbe488d79f0899c540543ac7583 # main as of 2026-12-02
    GIT_SUBMODULES "")
FetchContent_MakeAvailable(dpf)

set(ids "")
foreach(fx IN LISTS SPIDOLA_EFFECTS)
    string(MD5 hash "${fx}")
    string(SUBSTRING "${hash}" 0 4 SPIDOLA_UNIQUE_ID) # DPF wants a 4-character id per plugin
    list(APPEND ids ${SPIDOLA_UNIQUE_ID})
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/${fx})
    configure_file(DistrhoPluginInfo.h.in ${dir}/DistrhoPluginInfo.h @ONLY)
    dpf_add_plugin(spidola-${fx} TARGETS vst3 clap lv2 FILES_DSP plugin.cpp)
    target_include_directories(spidola-${fx} PUBLIC ${dir})
    target_link_libraries(spidola-${fx} PUBLIC spidola_effects)
endforeach()
set_source_files_properties(plugin.cpp PROPERTIES COMPILE_OPTIONS "${SPIDOLA_WARNINGS}")
list(LENGTH ids n)
list(REMOVE_DUPLICATES ids)
list(LENGTH ids m)
if(NOT n EQUAL m)
    message(FATAL_ERROR "two effects got the same plugin id; rename one of them")
endif()
