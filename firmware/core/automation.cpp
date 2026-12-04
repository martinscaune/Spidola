// SPDX-License-Identifier: GPL-3.0-or-later
// Tempo sync and LFO modulation of knobs.
#include "core/automation.h"
#include "core/dsp.h"
#include <cmath>
#include <cstring>

namespace spidola {

/// Field by field.
AutoSettings settings(const Automation& a) noexcept {
    return {a.mode.load(std::memory_order_relaxed), a.division.load(std::memory_order_relaxed), a.shape.load(std::memory_order_relaxed),
            a.lfo_sync.load(std::memory_order_relaxed), a.hz.load(std::memory_order_relaxed), a.lo.load(std::memory_order_relaxed),
            a.hi.load(std::memory_order_relaxed)};
}

/// The mode is stored with release, and the engine loads it with acquire, so it sees the other fields first.
void apply(Automation& a, const AutoSettings& s) noexcept {
    a.division.store(s.division, std::memory_order_relaxed);
    a.shape.store(s.shape, std::memory_order_relaxed);
    a.lfo_sync.store(s.lfo_sync, std::memory_order_relaxed);
    a.hz.store(s.hz, std::memory_order_relaxed);
    a.lo.store(s.lo, std::memory_order_relaxed);
    a.hi.store(s.hi, std::memory_order_relaxed);
    a.mode.store(s.mode, std::memory_order_release);
}

/// Times in ms and rates in Hz.
bool syncable(const ParamSpec& s) noexcept { return std::strcmp(s.unit, "ms") == 0 || std::strcmp(s.unit, "Hz") == 0; }

/// ms = one note value long; Hz = one cycle per note value.
float synced_value(const ParamSpec& s, std::size_t division, float bpm) noexcept {
    const float beat_s = 60.0f / bpm, len_s = DIVISIONS[division].beats * beat_s;
    return std::strcmp(s.unit, "ms") == 0 ? 1000.0f * len_s : 1.0f / len_s;
}

/// Compares on a log scale, so 1/8 and 1/4 are as far apart as 1/4 and 1/2.
std::size_t nearest_division(const ParamSpec& s, float value, float bpm) noexcept {
    std::size_t best = 0;
    float best_d = 1e9f;
    for (std::size_t d = 0; d < NUM_DIVISIONS; ++d) {
        const float dist = std::fabs(std::log(synced_value(s, d, bpm) / value));
        if (dist < best_d) best = d, best_d = dist;
    }
    return best;
}

/// SYNC: the note value's ms or Hz. LFO: the wave at its phase, mapped onto lo..hi (on a log scale for log knobs).
float automate(Automation& a, const ParamSpec& spec, double beats, float bpm) noexcept {
    const std::uint8_t div = a.division.load(std::memory_order_relaxed);
    if (a.mode.load(std::memory_order_relaxed) == Automation::SYNC) return synced_value(spec, div, bpm);
    float p;
    if (a.lfo_sync.load(std::memory_order_relaxed)) { // locked to the beat clock, so synced LFOs stay in time with each other
        const double cycles = beats / double(DIVISIONS[div].beats);
        p = float(cycles - std::floor(cycles));
    } else {
        a.phase += a.hz.load(std::memory_order_relaxed) * float(BLOCK) / SAMPLE_RATE;
        a.phase -= std::floor(a.phase);
        p = a.phase;
    }
    const std::uint8_t shape = a.shape.load(std::memory_order_relaxed);
    const float u = shape == SINE ? sine01(p) : shape == TRIANGLE ? tri01(p) : shape == RAMP ? p : (p < 0.5f ? 1.0f : 0.0f);
    const float lo = a.lo.load(std::memory_order_relaxed), hi = a.hi.load(std::memory_order_relaxed);
    return spec.log && lo > 0.0f && hi > 0.0f ? lo * std::pow(hi / lo, u) : lo + (hi - lo) * u;
}

} // namespace spidola
