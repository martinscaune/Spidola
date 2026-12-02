// SPDX-License-Identifier: GPL-3.0-or-later
// Tremolo: the volume swells up and down with a sine wave.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::tremolo {

/// Multiplies the signal by a sine LFO; depth sets how far the volume dips.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"rate", "Rate", "Hz", 0.5f, 15.0f, 5.0f, true},
        {"depth", "Depth", "%", 0.0f, 100.0f, 50.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"tremolo", "Tremolo", PARAMS, std::size(PARAMS)};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Advances the LFO and applies it sample by sample.
    void process(float* buf) noexcept override {
        const float inc = param(0).next_block() / spidola::SAMPLE_RATE;
        depth_.to(param(1).next_block() * 0.01f);
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            phase_ += inc;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            const float lfo = 0.5f + 0.5f * std::sin(spidola::TWO_PI * phase_);
            buf[i] *= 1.0f - depth_.next() * lfo;
        }
    }
    /// Restarts the LFO and takes the depth straight from its parameter.
    void reset() noexcept override {
        phase_ = 0.0f;
        depth_.jump(param(1).value() * 0.01f);
    }

private:
    spidola::Ramp depth_;
    float phase_ = 0.0f; // LFO position, 0..1
};

} // namespace fx::tremolo
