# SPDX-License-Identifier: GPL-3.0-or-later
# Platform-independent engine: effect API, parameters, chain, FX loop block, looper, tuner.
add_library(spidola_core STATIC effect.cpp engine.cpp fx_loop.cpp looper.cpp tuner.cpp)
target_include_directories(spidola_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_options(spidola_core PRIVATE ${SPIDOLA_WARNINGS} ${SPIDOLA_EMBEDDED})
