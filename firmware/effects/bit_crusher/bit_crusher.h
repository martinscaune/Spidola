// SPDX-License-Identifier: GPL-3.0-or-later
// Bit Crusher: fewer bits and a lower sample rate, the sound of early samplers and game consoles.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::bit_crusher {
using namespace spidola;

/// Holds one sample for as long as the lower rate lasts (no filter, so the aliasing is part of the sound), rounds it
/// to the chosen bit depth, and mixes the result with the dry signal.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"bits", "Bits", "", 1.0f, 16.0f, 6.0f, false},
        {"rate", "Rate", "Hz", 500.0f, 48000.0f, 8000.0f, true},
        {"mix", "Mix", "%", 0.0f, 100.0f, 100.0f, false},
    };
    static constexpr EffectInfo INFO = {"bit_crusher", "Bit Crusher", PARAMS, std::size(PARAMS), "Distortion"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Sample-and-hold at the lower rate, rounding, mix.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float step = rate_.next();
            phase_ += step;
            if (phase_ >= 1.0f) { // a new sample of the lower rate
                phase_ -= std::floor(phase_);
                const float levels = levels_.next();
                held_ = std::round(buf[i] * levels) / levels;
            } else {
                levels_.next();
            }
            buf[i] += mix_.next() * (held_ - buf[i]);
        }
    }
    /// Forgets the held sample and jumps the knobs.
    void reset() noexcept override {
        phase_ = 1.0f, held_ = 0.0f;
        update(true);
    }

private:
    /// Ramps the rounding steps per half range (2^(bits-1)), the rate as a fraction of 48 kHz, and the mix.
    void update(bool jump) noexcept {
        ramp(levels_, std::exp2(knob(0, jump) - 1.0f), jump);
        ramp(rate_, knob(1, jump) / SAMPLE_RATE, jump);
        ramp(mix_, knob(2, jump) * 0.01f, jump);
    }

    Ramp levels_, rate_, mix_;
    float phase_ = 1.0f, held_ = 0.0f;
};

} // namespace fx::bit_crusher
