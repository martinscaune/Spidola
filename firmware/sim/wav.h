// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal WAV reader and writer: PCM 16/24/32-bit or 32-bit float in, mono 32-bit float out.
#pragma once
#include <cstddef>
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
/// Reads a cabinet impulse response (48 kHz WAV), cut to `max_taps` and scaled so its loudest frequency passes at
/// 0 dB. Returns an error message, empty on success.
std::string read_ir(const std::string& path, std::size_t max_taps, std::vector<float>& taps);

} // namespace spidola::sim
