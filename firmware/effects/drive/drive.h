// SPDX-License-Identifier: GPL-3.0-or-later
// Drive: a soft-clipping overdrive with a tone control.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::drive {

/// Boosts the signal into a tanh soft clipper, then rounds off the top end with a one-pole low-pass.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"drive", "Drive", "dB", 0.0f, 36.0f, 12.0f, false},
        {"tone", "Tone", "Hz", 500.0f, 12000.0f, 3000.0f, true},
        {"level", "Level", "dB", -24.0f, 6.0f, -6.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"drive", "Drive", PARAMS, std::size(PARAMS)};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Clips, filters and sets the output level, all three ramped across the block.
    void process(float* buf) noexcept override {
        drive_.to(spidola::db_to_gain(param(0).next_block()));
        tone_.to(coef(param(1).next_block()));
        level_.to(spidola::db_to_gain(param(2).next_block()));
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            const float y = std::tanh(buf[i] * drive_.next());
            lp_ += tone_.next() * (y - lp_);
            buf[i] = lp_ * level_.next();
        }
    }
    /// Clears the filter and takes the gains straight from the parameters.
    void reset() noexcept override {
        lp_ = 0.0f;
        drive_.jump(spidola::db_to_gain(param(0).value()));
        tone_.jump(coef(param(1).value()));
        level_.jump(spidola::db_to_gain(param(2).value()));
    }

private:
    /// One-pole low-pass coefficient for a cut-off frequency in Hz.
    static float coef(float hz) noexcept { return 1.0f - std::exp(-spidola::TWO_PI * hz / spidola::SAMPLE_RATE); }

    spidola::Ramp drive_, tone_, level_;
    float lp_ = 0.0f; // low-pass state
};

} // namespace fx::drive
