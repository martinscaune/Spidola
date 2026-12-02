// SPDX-License-Identifier: GPL-3.0-or-later
// Audio format and engine sizes shared by every target (pedal, PC simulator, plugins).
#pragma once
#include <cstddef>

namespace spidola {

constexpr float SAMPLE_RATE = 48000.0f;      // Hz: the codec's rate; every target runs at it
constexpr std::size_t BLOCK = 32;            // samples: 0.67 ms, latency vs. CPU (requirements §5.2)
constexpr std::size_t MAX_SLOTS = 8;         // blocks per chain: a first guess, raise if presets need more
constexpr std::size_t MAX_PARAMS = 10;       // parameters per effect: the owner's 1–10 range
constexpr std::size_t SLOT_BYTES = 4096;     // bytes: an effect object's size limit; big buffers go in the arena
constexpr std::size_t SLOT_MEM = 2u << 20;   // bytes: SDRAM per slot, 2 MB ≈ 10.9 s of mono float audio
constexpr float PARAM_SMOOTH_MS = 20.0f;     // ms: parameter smoothing, removes zipper noise from knob moves
constexpr float BYPASS_FADE_MS = 5.0f;       // ms: bypass crossfade, long enough to avoid clicks

} // namespace spidola
