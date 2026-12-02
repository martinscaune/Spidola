// SPDX-License-Identifier: GPL-3.0-or-later
// Gate: mutes hiss and hum between notes; the low default threshold leaves soft playing untouched.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace fx::gate {

/// Opens fast when the level rises above the threshold, holds briefly, then closes over the release time.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"threshold", "Threshold", "dB", -96.0f, -30.0f, -72.0f, false},
        {"release", "Release", "ms", 20.0f, 1000.0f, 150.0f, true},
        {"range", "Range", "dB", 0.0f, 80.0f, 40.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"gate", "Noise Gate", PARAMS, std::size(PARAMS), "Utility"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Follows the level and moves the gain between full and the range floor.
    void process(float* buf) noexcept override {
        const float open_at = spidola::db_to_gain(param(0).next_block());
        const float close_at = open_at * HYSTERESIS;
        const float rel = std::exp(-1.0f / (param(1).next_block() * 0.001f * spidola::SAMPLE_RATE));
        const float floor = spidola::db_to_gain(-param(2).next_block());
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            env_ = std::max(std::fabs(buf[i]), env_ * ENV_FALL);
            if (env_ > open_at) hold_ = HOLD;
            else if (env_ < close_at && hold_ > 0) --hold_;
            const bool open = hold_ > 0;
            gain_ = open ? gain_ + ATTACK * (1.0f - gain_) : floor + rel * (gain_ - floor);
            buf[i] *= gain_;
        }
    }
    /// Starts open, so the first note is never cut.
    void reset() noexcept override {
        env_ = 0.0f;
        gain_ = 1.0f;
        hold_ = HOLD;
    }

private:
    static constexpr float HYSTERESIS = 0.5f;  // closes 6 dB below the threshold, so it does not chatter
    static constexpr int HOLD = 960;           // samples: stays open 20 ms after the level drops
    static constexpr float ATTACK = 0.05f;     // per sample: opens in about 0.5 ms
    static constexpr float ENV_FALL = 0.9995f; // per sample: the level follower decays with a 42 ms time constant

    float env_ = 0.0f, gain_ = 1.0f;
    int hold_ = HOLD;
};

} // namespace fx::gate
