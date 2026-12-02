// SPDX-License-Identifier: GPL-3.0-or-later
// Vibe: a model of the Shin-ei Uni-Vibe: a lamp and four light-dependent resistors sweeping unequal phase stages.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::vibe {
using namespace spidola;

/// The four stages use different capacitors (15 nF, 220 nF, 470 pF, 4.7 nF), so their sweeps sit in different
/// ranges: that uneven, throbbing phase is the Vibe. The bulb warms quickly and cools slowly, and the LDRs answer
/// logarithmically, which makes the pulse lopsided. Chorus mode mixes in the dry signal; vibrato is wet only.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"speed", "Speed", "Hz", 0.5f, 10.0f, 2.5f, true},
        {"intensity", "Intensity", "%", 0.0f, 100.0f, 70.0f, false},
        {"mode", "Chorus/Vibrato", "%", 0.0f, 100.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"vibe", "Vibe Phaser", PARAMS, std::size(PARAMS), "Phaser"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Lamp, LDRs, four stages, then the chorus/vibrato mix.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(intensity_, knob(1, false) * 0.01f, false);
        ramp(dry_, knob(2, false) > 50.0f ? 0.0f : 1.0f, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float lamp = std::pow(sine01(lfo_.tick(hz)), 1.6f);
            const float light = bulb_.run(lamp, A_WARM, A_COOL);
            const float r = R_DARK * std::pow(R_LIT / R_DARK, intensity_.next() * light); // Ω
            float y = buf[i];
            for (int k = 0; k < 4; ++k) y = stage_[k].run(y, allpass_coef(1.0f / (TWO_PI * r * CAP[k])));
            const float d = dry_.next();
            buf[i] = d * 0.5f * (buf[i] + y) * 1.4f + (1.0f - d) * y;
        }
    }
    /// Cools the bulb and empties the stages.
    void reset() noexcept override {
        for (AllPass1& s : stage_) s = AllPass1{};
        bulb_ = Follower{};
        intensity_.jump(knob(1, true) * 0.01f);
        dry_.jump(knob(2, true) > 50.0f ? 0.0f : 1.0f);
    }

private:
    static constexpr float CAP[4] = {15e-9f, 220e-9f, 470e-12f, 4.7e-9f}; // F: the Uni-Vibe's staggered stages
    static constexpr float R_DARK = 150e3f, R_LIT = 4e3f;                  // Ω: LDR range
    const float A_WARM = time_coef(8.0f), A_COOL = time_coef(45.0f);
    AllPass1 stage_[4];
    Follower bulb_;
    Phase lfo_;
    Ramp intensity_, dry_;
};

} // namespace fx::vibe
