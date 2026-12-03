// SPDX-License-Identifier: GPL-3.0-or-later
// Hiss reducer: a dynamic low-pass plus a gentle downward expander, after Rocktron's Hush; adds no latency.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace fx::hiss {
using namespace spidola;

/// Two envelopes, one threshold (set it just above the hiss). The treble envelope (above Filter) opens a low-pass
/// filter when the playing has real treble and closes it towards Filter when only hiss is up there, so it takes the
/// hiss above a soft or fading note's harmonics. The full envelope drives an expander: below Threshold the level
/// falls 1:2, at most by Depth, so the hiss between notes fades instead of being cut.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"threshold", "Threshold", "dB", -90.0f, -20.0f, -45.0f, false},
        {"depth", "Depth", "dB", 0.0f, 40.0f, 20.0f, false},
        {"filter", "Filter", "Hz", 1000.0f, 8000.0f, 2500.0f, true},
        {"release", "Release", "ms", 20.0f, 1000.0f, 200.0f, true},
    };
    static constexpr EffectInfo INFO = {"hiss", "Hiss Reducer", PARAMS, std::size(PARAMS), "Utility"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Sets the filter for this block from the treble envelope, then filters and expands sample by sample.
    void process(float* buf) noexcept override {
        const float thr = db_to_gain(param(0).next_block()), floor = db_to_gain(-param(1).next_block());
        const float lowest = param(2).next_block(), rel = time_coef(param(3).next_block()), g_det = svf_g(lowest);
        const float open = std::clamp(std::log(std::max(treble_.env, 1e-9f) / thr) / std::log(SPAN), 0.0f, 1.0f);
        g_.to(svf_g(lowest * std::pow(OPEN_HZ / lowest, open)));
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float e = env_.run(buf[i], ATTACK, rel);
            detect_.run(buf[i], g_det, BUTTERWORTH);
            treble_.run(detect_.hp, ATTACK, rel);
            svf_.run(buf[i], g_.next(), BUTTERWORTH);
            buf[i] = svf_.lp * std::clamp(e / thr, floor, 1.0f);
        }
    }
    /// Empties the filter and the envelope; the filter starts open, so the first note is never dulled.
    void reset() noexcept override {
        svf_ = detect_ = Svf{};
        env_ = treble_ = Follower{};
        g_.jump(svf_g(OPEN_HZ));
    }

private:
    static constexpr float SPAN = 10.0f;                    // linear, 20 dB: fully open when the treble is this far above Threshold
    static constexpr float OPEN_HZ = 20000.0f;              // Hz: the filter wide open (−0.1 dB at 10 kHz)
    static constexpr float BUTTERWORTH = 1.41421356f;       // k = 1/Q for a flat 12 dB/octave low-pass
    static inline const float ATTACK = time_coef(1.0f);     // the envelope rises in 1 ms, so the pick attack opens it at once

    Svf svf_, detect_;        // the low-pass, and the high-pass that feeds the treble envelope
    Follower env_, treble_;
    Ramp g_;
};

} // namespace fx::hiss
