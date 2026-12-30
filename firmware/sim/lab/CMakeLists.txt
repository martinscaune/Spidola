# SPDX-License-Identifier: GPL-3.0-or-later
# The lab's screen (Dear ImGui, MIT), shared with the Spidola plugin; spidola-lab: the screen on SDL3 (zlib) with audio
# through JACK on Linux, an ASIO driver or WASAPI on Windows (WASAPI through miniaudio), miniaudio on macOS.
include(FetchContent)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.9b
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui) # no CMakeLists in ImGui: this only downloads it

# The lab's version (owner): SL-<platform><major>.<features>.<fixes>. A release with only fixes adds 1 to the last
# number, one with new features to the middle one; the first follows the pedal's version. Platform: L, W or M.
set(LAB_VERSION 1.4.1)
if(WIN32)
    set(LAB_PLATFORM W)
elseif(APPLE)
    set(LAB_PLATFORM M)
else()
    set(LAB_PLATFORM L)
endif()
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE LAB_GIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(EXISTS ${CMAKE_SOURCE_DIR}/../.git/logs/HEAD) # configure again after each commit, so the commit in reports is right
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/../.git/logs/HEAD)
endif()

# The presets, preset loop and chain a first start gets (the owner's), built into the lab and the plugin.
file(GLOB_RECURSE factory RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/factory CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/factory/*)
list(TRANSFORM factory PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/factory/ OUTPUT_VARIABLE factory_paths)
string(REPLACE ";" "," factory_list "${factory}")
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/factory.cpp
    COMMAND ${CMAKE_COMMAND} -DBASE=${CMAKE_CURRENT_SOURCE_DIR}/factory -DFILES=${factory_list} -DNAME=FACTORY
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/factory.cpp -P ${CMAKE_SOURCE_DIR}/sim/embed.cmake
    DEPENDS ${factory_paths} ${CMAKE_SOURCE_DIR}/sim/embed.cmake VERBATIM)

# The themes that come with the lab and the plugin, built in the same way.
file(GLOB_RECURSE themes RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/themes CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/themes/*)
list(TRANSFORM themes PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/themes/ OUTPUT_VARIABLE themes_paths)
string(REPLACE ";" "," themes_list "${themes}")
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/themes.cpp
    COMMAND ${CMAKE_COMMAND} -DBASE=${CMAKE_CURRENT_SOURCE_DIR}/themes -DFILES=${themes_list} -DNAME=THEMES
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/themes.cpp -P ${CMAKE_SOURCE_DIR}/sim/embed.cmake
    DEPENDS ${themes_paths} ${CMAKE_SOURCE_DIR}/sim/embed.cmake VERBATIM)
# stb_image (MIT or public domain) reads a theme's pictures; download only.
FetchContent_Declare(stb URL https://github.com/nothings/stb/archive/1da9ade1e66195252114f5da497f244704a6c58d.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(stb)

add_library(spidola_labui STATIC lab_ui.cpp theme.cpp pedal_link.cpp report.cpp update_check.cpp ${CMAKE_CURRENT_BINARY_DIR}/factory.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/themes.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(spidola_labui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_include_directories(spidola_labui SYSTEM PRIVATE ${stb_SOURCE_DIR}) # SYSTEM: not under our -Werror
target_link_libraries(spidola_labui PUBLIC spidola_simlib)
string(REPLACE "." ";" lab_parts ${LAB_VERSION}) # the same numbers for the plugin's version in the DAW
list(GET lab_parts 0 LAB_MAJOR)
list(GET lab_parts 1 LAB_MINOR)
list(GET lab_parts 2 LAB_PATCH)
target_compile_definitions(spidola_labui PUBLIC LAB_VERSION="SL-${LAB_PLATFORM}${LAB_VERSION}" LAB_COMMIT="${LAB_GIT}"
    LAB_MAJOR=${LAB_MAJOR} LAB_MINOR=${LAB_MINOR} LAB_PATCH=${LAB_PATCH})
if(WIN32)
    target_link_libraries(spidola_labui PUBLIC winhttp advapi32) # the update notice; the registry, for bug reports
endif()
set_source_files_properties(lab_ui.cpp theme.cpp pedal_link.cpp report.cpp update_check.cpp PROPERTIES COMPILE_OPTIONS "${SPIDOLA_WARNINGS}")
if(NOT SPIDOLA_LAB)
    return()
endif()

option(SPIDOLA_FETCH_SDL "Build SDL3 from source and link it into the lab (for downloads that run anywhere)" OFF)
option(SPIDOLA_LAB_MINIAUDIO "Use miniaudio for the lab's audio on Linux too (Windows and macOS always do)" OFF)

# SDL3: built from source when asked; else an installed development package; else its headers plus the installed library.
if(SPIDOLA_FETCH_SDL)
    FetchContent_Declare(sdl3 URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-3.4.20.tar.gz)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(sdl3)
    set(SDL3_FOUND TRUE)
else()
    find_package(SDL3 CONFIG QUIET)
endif()
if(NOT SDL3_FOUND)
    FetchContent_Declare(sdl3_headers
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-3.4.20.tar.gz
        SOURCE_SUBDIR no-build) # headers only
    FetchContent_MakeAvailable(sdl3_headers)
    find_library(SDL3_RUNTIME NAMES SDL3 libSDL3.so.0 REQUIRED)
    add_library(SDL3::SDL3 INTERFACE IMPORTED)
    target_include_directories(SDL3::SDL3 INTERFACE ${sdl3_headers_SOURCE_DIR}/include)
    target_link_libraries(SDL3::SDL3 INTERFACE ${SDL3_RUNTIME})
endif()

# Audio: JACK on Linux (PipeWire provides it); miniaudio (public domain or MIT-0) on Windows and macOS.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT SPIDOLA_LAB_MINIAUDIO)
    set(LAB_AUDIO jack.cpp)
else()
    FetchContent_Declare(miniaudio
        GIT_REPOSITORY https://github.com/mackron/miniaudio.git
        GIT_TAG 0.11.26
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR no-build) # download only: we compile its one C file ourselves
    FetchContent_MakeAvailable(miniaudio)
    set(LAB_AUDIO audio_miniaudio.cpp ${miniaudio_SOURCE_DIR}/miniaudio.c)
    set_source_files_properties(${miniaudio_SOURCE_DIR}/miniaudio.c PROPERTIES COMPILE_DEFINITIONS
        "MA_NO_DECODING;MA_NO_ENCODING;MA_NO_GENERATION;MA_NO_RESOURCE_MANAGER;MA_NO_NODE_GRAPH;MA_NO_ENGINE")
endif()
# Windows: an interface's ASIO driver first. Steinberg's ASIO SDK (GPL-3.0 option, see its LICENSE.txt) is fetched, not stored.
if(WIN32)
    FetchContent_Declare(asiosdk
        URL https://download.steinberg.net/sdk_downloads/ASIO-SDK_2.3.4_2025-10-15.zip
        URL_HASH SHA256=d5ebf0c20dd2c5f43771fd0c1418f4b361bf52434ee670097cfa6b3a335e2eca
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        SOURCE_SUBDIR no-build) # download only: we compile its host files ourselves
    FetchContent_MakeAvailable(asiosdk)
    set(asio ${asiosdk_SOURCE_DIR})
    list(APPEND LAB_AUDIO ${asio}/common/asio.cpp ${asio}/host/asiodrivers.cpp ${asio}/host/pc/asiolist.cpp)
endif()

# MIDI in: RtMidi (MIT-style license) through ALSA on Linux, CoreMIDI on macOS, WinMM on Windows; compiled here.
FetchContent_Declare(rtmidi URL https://github.com/thestk/rtmidi/archive/refs/tags/6.0.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(rtmidi)
set(LAB_MIDI midi_port.cpp)
if(APPLE)
    set(midi_api __MACOSX_CORE__)
elseif(WIN32)
    set(midi_api __WINDOWS_MM__)
else()
    find_package(ALSA QUIET)
    if(ALSA_FOUND)
        set(midi_api __LINUX_ALSA__)
    else()
        message(WARNING "The lab is built without MIDI: install the ALSA development files (Fedora: alsa-lib-devel) and configure again.")
    endif()
endif()
if(midi_api)
    list(APPEND LAB_MIDI ${rtmidi_SOURCE_DIR}/RtMidi.cpp)
    set_source_files_properties(${rtmidi_SOURCE_DIR}/RtMidi.cpp PROPERTIES COMPILE_DEFINITIONS ${midi_api})
endif()

add_executable(spidola-lab main.cpp ${LAB_AUDIO} ${LAB_MIDI}
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(spidola-lab PRIVATE $<$<BOOL:${miniaudio_SOURCE_DIR}>:${miniaudio_SOURCE_DIR}>)
find_package(Threads REQUIRED)
if(TARGET SDL3::SDL3-static AND NOT TARGET SDL3::SDL3)
    add_library(SDL3::SDL3 ALIAS SDL3-static)
endif()
target_link_libraries(spidola-lab PRIVATE spidola_labui SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
if(midi_api)
    target_compile_definitions(spidola-lab PRIVATE SPIDOLA_MIDI)
    target_include_directories(spidola-lab PRIVATE ${rtmidi_SOURCE_DIR})
endif()
if(ALSA_FOUND AND midi_api STREQUAL "__LINUX_ALSA__")
    target_link_libraries(spidola-lab PRIVATE ALSA::ALSA)
endif()
if(APPLE)
    target_link_libraries(spidola-lab PRIVATE "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreMIDI" "-framework CoreServices")
endif()
if(WIN32) # a window, no console; one .exe without MinGW's runtime DLLs
    target_compile_definitions(spidola-lab PRIVATE SPIDOLA_ASIO)
    target_include_directories(spidola-lab PRIVATE ${asio}/common ${asio}/host ${asio}/host/pc)
    target_link_libraries(spidola-lab PRIVATE ole32 advapi32 user32 winmm) # COM, the registry (driver list), the desktop window, MIDI
    set_target_properties(spidola-lab PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(spidola-lab PRIVATE -static)
endif()
# The fonts (made by tools/lab_fonts.py) go beside the program, where it looks for them.
add_custom_command(TARGET spidola-lab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:spidola-lab>/fonts)
set_source_files_properties(main.cpp jack.cpp audio_miniaudio.cpp midi_port.cpp PROPERTIES COMPILE_OPTIONS "${SPIDOLA_WARNINGS}")

