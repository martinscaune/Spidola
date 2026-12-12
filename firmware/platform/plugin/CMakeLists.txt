# SPDX-License-Identifier: GPL-3.0-or-later
# The Spidola plugin (VST3, CLAP, and AU on macOS): the whole chain with the lab's screen and presets. Optionally also one plugin per
# effect. Built with DPF (ISC license, fetched at configure time).
include(FetchContent)
FetchContent_Declare(dpf
    GIT_REPOSITORY https://github.com/DISTRHO/DPF.git
    GIT_TAG 4238e1c7f0351bbe488d79f0899c540543ac7583 # main as of 2026-12-02
    GIT_SUBMODULES dgl/src/pugl-upstream) # pugl: the window system layer (ISC)
FetchContent_MakeAvailable(dpf)

option(SPIDOLA_EFFECT_PLUGINS "Also build one VST3/CLAP/LV2 plugin per effect, to test an effect alone" OFF)

# The window needs the OpenGL (and on Linux the X11) development files.
find_package(OpenGL QUIET)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 QUIET)
endif()
if(OPENGL_FOUND AND (X11_FOUND OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    FetchContent_GetProperties(imgui)
    set(fonts ${CMAKE_CURRENT_BINARY_DIR}/fonts.cpp)
    set(font_dir ${CMAKE_SOURCE_DIR}/sim/lab/fonts)
    add_custom_command(OUTPUT ${fonts} # a plugin has no folder of its own to read fonts from, so they are built in
        COMMAND ${CMAKE_COMMAND} -DBASE=${font_dir} -DFILES=Roboto-Regular.ttf,ClimateCrisis-2015.ttf -DNAME=FONTS -DOUT=${fonts}
                -P ${CMAKE_SOURCE_DIR}/sim/embed.cmake
        DEPENDS ${CMAKE_SOURCE_DIR}/sim/embed.cmake ${font_dir}/Roboto-Regular.ttf ${font_dir}/ClimateCrisis-2015.ttf VERBATIM)
    set(formats vst3 clap)
    if(APPLE)
        list(APPEND formats au) # Logic and Ableton on macOS load AU or VST3, not CLAP
    endif()
    dpf_add_plugin(spidola TARGETS ${formats} UI_TYPE opengl USE_FILE_BROWSER
        FILES_DSP spidola/spidola_plugin.cpp
        FILES_UI spidola/spidola_ui.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl2.cpp ${fonts})
    set_target_properties(dgl-opengl PROPERTIES CXX_EXTENSIONS ON) # DPF's window code uses GNU's typeof
    target_include_directories(spidola PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/spidola)
    target_link_libraries(spidola PUBLIC spidola_labui OpenGL::GL)
    set_source_files_properties(spidola/spidola_plugin.cpp spidola/spidola_ui.cpp PROPERTIES COMPILE_OPTIONS "${SPIDOLA_WARNINGS}")
    if(WIN32) # one file per format, without MinGW's runtime DLLs, as the lab
        target_link_options(spidola-vst3 PRIVATE -static)
        target_link_options(spidola-clap PRIVATE -static)
        target_link_libraries(spidola PUBLIC shell32) # Open the presets folder
    endif()
else()
    message(WARNING "The Spidola plugin is skipped: its window needs the OpenGL and X11 development files "
                    "(Fedora: sudo dnf install mesa-libGL-devel libX11-devel). Then configure again.")
endif()

if(NOT SPIDOLA_EFFECT_PLUGINS)
    return()
endif()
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
