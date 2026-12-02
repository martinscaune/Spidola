// SPDX-License-Identifier: GPL-3.0-or-later
// Dist One: a model of the Boss DS-1: transistor booster, op-amp gain, hard diodes, and the scooped tone control.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::dist_one {
using namespace spidola;

/// The booster's bass cut and asymmetric soft limit, the op-amp stage, diodes to ground, then a tone control
/// that crossfades a low-pass and a high-pass, leaving the DS-1's mid scoop between them.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"dist", "Dist", "%", 0.0f, 100.0f, 50.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"level", "Level", "dB", -40.0f, 12.0f, -1.0f, false},
    };
    static constexpr EffectInfo INFO = {"dist_one", "Dist One Distortion", PARAMS, std::size(PARAMS), "Distortion"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Booster, op-amp stage, clip, tone, level.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            float x = BOOST * in_hp_.hp(buf[i] * VOLTS_FS, A_IN);
            x = x > 0.0f ? rail(x, 3.0f) : rail(x, 4.5f); // transistor stage: earlier limit on one side
            x = rail(x + opamp_.lp(gain_.next() * x, A_OPAMP), RAIL);
            x = hard_clip(x, V_DIODE);
            const float t = tone_.next();
            buf[i] = ((1.0f - t) * lp_.lp(x, A_LP) + t * hp_.hp(x, A_HP)) * level_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        in_hp_ = opamp_ = lp_ = hp_ = OnePole{};
        update(true);
    }

private:
    static constexpr float BOOST = 8.0f, V_DIODE = 0.55f, RAIL = 4.0f;
    const float A_IN = lp_coef(120.0f), A_OPAMP = lp_coef(16000.0f);
    const float A_LP = lp_coef(234.0f), A_HP = lp_coef(1600.0f); // tone stack corners

    /// Dist sets the op-amp gain (up to ×22), tone the low-pass/high-pass blend.
    void update(bool jump) noexcept {
        ramp(gain_, 21.0f * audio_taper(knob(0, jump) * 0.01f), jump);
        ramp(tone_, knob(1, jump) * 0.01f, jump);
        ramp(level_, db_to_gain(knob(2, jump)) / VOLTS_FS, jump);
    }
    OnePole in_hp_, opamp_, lp_, hp_;
    Ramp gain_, tone_, level_;
};

} // namespace fx::dist_one
