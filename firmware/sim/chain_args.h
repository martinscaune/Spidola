// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from words, e.g. "volume=-3 screamer drive=70 analog_delay delay=300 bypass=1"; presets use the same words.
#pragma once
#include "core/engine.h"
#include <string>

namespace spidola::sim {

/// Loads blocks and sets parameters from argv[first..argc), then snaps everything. Returns an error, empty on success.
std::string build_chain(Engine& e, int argc, char** argv, int first);
/// The chain as words that build_chain reads back: volume, then each block with every parameter and its bypass.
std::string chain_words(Engine& e);
/// Empties the chain, then builds it from whitespace-separated words (a saved preset). Returns an error, empty on success.
std::string load_words(Engine& e, const std::string& text);
/// Prints every registered block and its parameters.
void list_blocks();

} // namespace spidola::sim
