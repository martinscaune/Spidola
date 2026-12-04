# SPDX-License-Identifier: GPL-3.0-or-later
# PC test programs: spidola-sim (WAV through a chain) and spidola-lab (graphical test bench, live audio).
include(FetchContent)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz DOWNLOAD_EXTRACT_TIMESTAMP TRUE) # .nam files are JSON
FetchContent_MakeAvailable(json)

add_library(spidola_simlib STATIC chain_args.cpp nam_file.cpp preset_folder.cpp wav.cpp)
target_link_libraries(spidola_simlib PUBLIC spidola_effects PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(spidola_simlib PRIVATE ${SPIDOLA_WARNINGS})

add_executable(spidola-sim main.cpp)
target_link_libraries(spidola-sim PRIVATE spidola_simlib)
target_compile_options(spidola-sim PRIVATE ${SPIDOLA_WARNINGS})

option(SPIDOLA_LAB "Build the graphical test bench (downloads Dear ImGui and the SDL3 headers)" ON)
if(SPIDOLA_LAB OR SPIDOLA_PLUGIN) # the plugin shows the lab's screen
    add_subdirectory(lab)
endif()
