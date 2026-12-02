// SPDX-License-Identifier: GPL-3.0-or-later
// Screamer: a model of the Ibanez TS808 Tube Screamer, the mid-hump overdrive.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::screamer {
using namespace spidola;

/// Clipping stage with diodes in the op-amp feedback: only the band above ~720 Hz is amplified and clipped,
/// the dry signal passes alongside (hence the mid hump and the clean low end). Then the TS tone stage.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"drive", "Drive", "%", 0.0f, 100.0f, 50.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"level", "Level", "dB", -40.0f, 12.0f, -10.0f, false},
    };
    static constexpr EffectInfo INFO = {"screamer", "Screamer Drive", PARAMS, std::size(PARAMS), "Overdrive"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Gain branch (720 Hz high-pass, ×gain, 51 pF roll-off) clipped by the feedback diodes, plus the dry signal.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float v = buf[i] * VOLTS_FS;
            const float branch = fb_.lp(gain_.next() * hp_.hp(v, A_HP), a_fb_.next());
            const float x = rail(v + clip(branch, V_DIODE), RAIL);
            const float lp = tone_lp_.lp(x, A_TONE);
            buf[i] = (lp + tone_.next() * (x - lp)) * level_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        hp_ = fb_ = tone_lp_ = OnePole{};
        update(true);
    }

private:
    static constexpr float R_FB = 51e3f, R_DRIVE = 500e3f, R_GND = 4.7e3f, C_FB = 51e-12f; // from the TS808
    static constexpr float V_DIODE = 0.55f, RAIL = 4.0f; // 1N914 pair in the feedback; op-amp on 9 V
    const float A_HP = lp_coef(720.0f);   // 4.7 kΩ + 47 nF: the famous mid hump
    const float A_TONE = lp_coef(723.0f); // 1 kΩ + 0.22 µF before the tone control

    /// Drive sets the feedback resistance (gain and roll-off), tone the treble restored above 723 Hz.
    void update(bool jump) noexcept {
        const float rf = R_FB + R_DRIVE * audio_taper(knob(0, jump) * 0.01f);
        ramp(gain_, rf / R_GND, jump);
        ramp(a_fb_, lp_coef(1.0f / (TWO_PI * rf * C_FB)), jump);
        ramp(tone_, 0.15f + 1.25f * knob(1, jump) * 0.01f, jump);
        ramp(level_, db_to_gain(knob(2, jump)) / VOLTS_FS, jump);
    }
    OnePole hp_, fb_, tone_lp_;
    Ramp gain_, a_fb_, tone_, level_;
};

} // namespace fx::screamer
