// SPDX-License-Identifier: GPL-3.0-or-later
// Face Fuzz: a model of the germanium Dallas Arbiter Fuzz Face: two transistors, asymmetric, sputtery when starved.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::face_fuzz {
using namespace spidola;

/// Very high gain into an asymmetric soft clip: the second transistor saturates early on one side and cuts off
/// late on the other, which makes the even harmonics. Bias moves that balance; low bias gates and sputters.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"fuzz", "Fuzz", "%", 0.0f, 100.0f, 70.0f, false},
        {"bias", "Bias", "%", 0.0f, 100.0f, 50.0f, false},
        {"volume", "Volume", "dB", -40.0f, 12.0f, -21.0f, false},
    };
    static constexpr EffectInfo INFO = {"face_fuzz", "Round Fuzz", PARAMS, std::size(PARAMS), "Fuzz"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Gain, bias shift with the envelope (sputter), asymmetric clip, DC block, germanium bandwidth.
    void process(float* buf) noexcept override {
        update(false);
        const float att = time_coef(1.0f), rel = time_coef(60.0f);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float v = gain_.next() * pre_.lp(in_hp_.hp(buf[i] * VOLTS_FS, A_IN), A_PRE);
            const float env = env_.run(v, att, rel);
            const float x = v - starve_.next() * env; // the bias point sags with the signal
            const float pos = pos_.next();
            const float y = x > 0.0f ? pos * std::tanh(x / pos) : NEG * std::tanh(x / NEG);
            buf[i] = post_.lp(dc_.hp(y, A_DC), A_POST) * volume_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        in_hp_ = pre_ = dc_ = post_ = OnePole{};
        env_ = Follower{};
        update(true);
    }

private:
    static constexpr float NEG = 3.0f; // V: the cut-off side swings far
    const float A_IN = lp_coef(80.0f), A_PRE = lp_coef(9000.0f), A_DC = lp_coef(20.0f), A_POST = lp_coef(5000.0f);

    /// Fuzz sets the gain (×20 to ×420); bias sets the saturation side's limit and how much it starves.
    void update(bool jump) noexcept {
        const float b = knob(1, jump) * 0.01f;
        ramp(gain_, 20.0f + 400.0f * audio_taper(knob(0, jump) * 0.01f), jump);
        ramp(pos_, 0.3f + 1.4f * b, jump);
        ramp(starve_, 0.6f * (1.0f - b) * (1.0f - b), jump);
        ramp(volume_, db_to_gain(knob(2, jump)) / VOLTS_FS, jump);
    }
    OnePole in_hp_, pre_, dc_, post_;
    Follower env_;
    Ramp gain_, pos_, starve_, volume_;
};

} // namespace fx::face_fuzz
