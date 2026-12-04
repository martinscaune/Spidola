// SPDX-License-Identifier: GPL-3.0-or-later
// Audio format and engine sizes shared by every target (pedal, PC simulator, plugins).
#pragma once
#include <cstddef>

namespace spidola {

constexpr float SAMPLE_RATE = 48000.0f;      // Hz: the codec's rate; every target runs at it
constexpr std::size_t BLOCK = 32;            // samples: 0.67 ms, latency vs. CPU (requirements §5.2)
constexpr std::size_t MAX_SLOTS = 12;        // blocks per chain (owner): 12 × SLOT_MEM = 24 MB, twice (playing + spare chain) in the 64 MB SDRAM
constexpr std::size_t MAX_PARAMS = 10;       // parameters per effect: the owner's 1–10 range
constexpr std::size_t SLOT_BYTES = 4096;     // bytes: an effect object's size limit; big buffers go in the arena
constexpr std::size_t SLOT_MEM = 2u << 20;   // bytes: SDRAM per slot, 2 MB ≈ 10.9 s of mono float audio
constexpr std::size_t LOOP_SAMPLES = 60 * 48000; // samples: 60 s of looper, 16-bit = 5.5 MB of SDRAM beside the slots' 24 MB
constexpr float LOOP_FADE_MS = 5.0f;         // ms: looper fades at start, stop and the loop point, long enough to avoid clicks
constexpr float PARAM_SMOOTH_MS = 20.0f;     // ms: parameter smoothing, removes zipper noise from knob moves
constexpr float BYPASS_FADE_MS = 5.0f;       // ms: bypass crossfade, long enough to avoid clicks
constexpr float OUT_CEILING_DB = -1.0f;      // dBFS: the output limiter keeps peaks here; nothing clips by accident (owner)
constexpr float OUT_RELEASE_MS = 50.0f;      // ms: how fast the output limiter lets go, quick enough not to pump

} // namespace spidola
