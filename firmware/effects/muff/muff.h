// SPDX-License-Identifier: GPL-3.0-or-later
// Muff: a model of the Electro-Harmonix Big Muff Pi: two cascaded diode clipping stages and the scooped tone stack.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::muff {
using namespace spidola;

/// Input booster, two transistor stages each clipped by diodes in their feedback (filtered between stages),
/// the tone stack (408 Hz low-pass crossfaded with a 1.8 kHz high-pass: the mid scoop), and the recovery stage.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"sustain", "Sustain", "%", 0.0f, 100.0f, 60.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"volume", "Volume", "dB", -40.0f, 12.0f, -23.0f, false},
    };
    static constexpr EffectInfo INFO = {"muff", "Muff Fuzz", PARAMS, std::size(PARAMS), "Fuzz"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Booster, clipper 1, clipper 2, tone stack, recovery.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            float x = rail(4.0f * hp1_.hp(buf[i] * VOLTS_FS, A_HP), RAIL);
            x = clip(lp1_.lp(sustain_.next() * hp2_.hp(x, A_HP), A_LP1), V_DIODE);
            x = clip(lp2_.lp(STAGE2 * hp3_.hp(x, A_HP), A_LP2), V_DIODE);
            const float t = tone_.next();
            x = (1.0f - t) * tlp_.lp(x, A_TLP) + t * thp_.hp(x, A_THP);
            buf[i] = rail(RECOVERY * x, RAIL) * volume_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        hp1_ = hp2_ = hp3_ = lp1_ = lp2_ = tlp_ = thp_ = OnePole{};
        update(true);
    }

private:
    static constexpr float STAGE2 = 6.0f, RECOVERY = 12.0f, V_DIODE = 0.6f, RAIL = 4.0f;
    const float A_HP = lp_coef(90.0f), A_LP1 = lp_coef(3400.0f), A_LP2 = lp_coef(3400.0f); // 470 pF over 100 kΩ
    const float A_TLP = lp_coef(408.0f), A_THP = lp_coef(1800.0f);

    /// Sustain is the pot feeding clipper 1 (×0.1 to ×60): low settings are nearly clean, as on the pedal; tone the stack blend.
    void update(bool jump) noexcept {
        ramp(sustain_, 0.1f + 60.0f * audio_taper(knob(0, jump) * 0.01f), jump);
        ramp(tone_, knob(1, jump) * 0.01f, jump);
        ramp(volume_, db_to_gain(knob(2, jump)) / VOLTS_FS, jump);
    }
    OnePole hp1_, hp2_, hp3_, lp1_, lp2_, tlp_, thp_;
    Ramp sustain_, tone_, volume_;
};

} // namespace fx::muff
