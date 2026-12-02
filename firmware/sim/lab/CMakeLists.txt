# SPDX-License-Identifier: GPL-3.0-or-later
# spidola-lab: Dear ImGui (MIT) on SDL3 (zlib); audio through JACK, loaded at run time (PipeWire provides it).
include(FetchContent)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.9b
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui) # no CMakeLists in ImGui: this only downloads it

# Use an installed SDL3 development package if there is one; otherwise its headers plus the installed library.
find_package(SDL3 CONFIG QUIET)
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

add_executable(spidola-lab main.cpp jack.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(spidola-lab PRIVATE ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(spidola-lab PRIVATE spidola_simlib SDL3::SDL3 ${CMAKE_DL_LIBS})
# The fonts (made by tools/lab_fonts.py) go beside the program, where it looks for them.
add_custom_command(TARGET spidola-lab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:spidola-lab>/fonts)
set_source_files_properties(main.cpp jack.cpp PROPERTIES COMPILE_OPTIONS "${SPIDOLA_WARNINGS}")
