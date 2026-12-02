// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from command-line words, e.g. "volume=-3 drive drive=20 delay time=300".
#pragma once
#include "core/engine.h"
#include <string>

namespace spidola::sim {

/// Loads blocks and sets parameters from argv[first..argc), then snaps everything. Returns an error, empty on success.
std::string build_chain(Engine& e, int argc, char** argv, int first);
/// Prints every registered block and its parameters.
void list_blocks();

} // namespace spidola::sim
