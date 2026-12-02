// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal WAV reader and writer: PCM 16/24/32-bit or 32-bit float in, mono 32-bit float out.
#pragma once
#include <string>
#include <vector>

namespace spidola::sim {

/// Mono audio in memory.
struct Audio {
    int rate = 0;
    std::vector<float> samples;
};

/// Reads a WAV file and mixes all channels to mono. Returns an error message, empty on success.
std::string read_wav(const std::string& path, Audio& out);
/// Writes mono 32-bit float WAV. Returns an error message, empty on success.
std::string write_wav(const std::string& path, const Audio& in);

} // namespace spidola::sim
