// SPDX-License-Identifier: GPL-3.0-or-later
// Smooth Comp: an optical-style studio compressor (LA-2A family) with a blend knob, the transparent counterpart.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::smooth_comp {
using namespace spidola;

/// Soft-knee 4:1 compression in dB. Release is program-dependent like an opto cell: quick after short peaks,
/// slow after long compression. Blend mixes in the dry signal (parallel compression keeps the pick attack).
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"compression", "Compression", "%", 0.0f, 100.0f, 50.0f, false},
        {"gain", "Gain", "dB", -12.0f, 24.0f, 6.0f, false},
        {"blend", "Blend", "%", 0.0f, 100.0f, 100.0f, false},
    };
    static constexpr EffectInfo INFO = {"smooth_comp", "Smooth Comp", PARAMS, std::size(PARAMS), "Dynamics"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Level in dB, gain computer, opto-like smoothing, blend.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float db = 20.0f * std::log10(std::fabs(buf[i]) + 1e-6f);
            const float over = db - thr_.next();
            const float want = over <= -KNEE / 2.0f ? 0.0f
                             : over >= KNEE / 2.0f  ? over * SLOPE
                                                    : SLOPE * (over + KNEE / 2.0f) * (over + KNEE / 2.0f) / (2.0f * KNEE);
            if (want > gr_) {
                gr_ += A_ATT * (want - gr_);
                held_ = std::fmin(1.0f, held_ + 1.0f / SAMPLE_RATE); // seconds spent compressing, up to 1
            } else {
                gr_ += (A_FAST * (1.0f - held_) + A_SLOW * held_) * (want - gr_);
                held_ = std::fmax(0.0f, held_ - 0.5f / SAMPLE_RATE);
            }
            const float b = blend_.next();
            buf[i] = (b * db_to_gain(-gr_) + (1.0f - b)) * buf[i] * gain_.next();
        }
    }
    /// Releases all gain reduction and jumps the knobs.
    void reset() noexcept override {
        gr_ = held_ = 0.0f;
        update(true);
    }

private:
    static constexpr float KNEE = 10.0f, SLOPE = 1.0f - 1.0f / 4.0f; // dB knee, 4:1 ratio
    const float A_ATT = time_coef(10.0f), A_FAST = time_coef(60.0f), A_SLOW = time_coef(1500.0f);
    /// Compression sets the threshold −10…−50 dBFS.
    void update(bool jump) noexcept {
        ramp(thr_, -10.0f - 40.0f * knob(0, jump) * 0.01f, jump);
        ramp(gain_, db_to_gain(knob(1, jump)), jump);
        ramp(blend_, knob(2, jump) * 0.01f, jump);
    }
    float gr_ = 0.0f, held_ = 0.0f;
    Ramp thr_, gain_, blend_;
};

} // namespace fx::smooth_comp
