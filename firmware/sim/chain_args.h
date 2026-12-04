// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from words, e.g. "volume=-3 tempo=96 screamer drive=70 analog_delay delay=1/8d wah pedal=lfo:sine:1/4:20:80";
// presets use the same words. A knob takes a number, a note value (synced to the tempo) or lfo:shape:rate:low:high,
// where rate is a note value or Hz (e.g. 2Hz).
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
