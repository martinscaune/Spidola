// SPDX-License-Identifier: GPL-3.0-or-later
// Octavia: a model of the Octavia octave-up fuzz: a full-wave rectifier doubles the frequency, then it fuzzes.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::octavia {
using namespace spidola;

/// Preamp into a clipper, the transformer-and-diode rectifier (|x|: the octave up, strongest on the neck pickup
/// above the 12th fret), its DC removed, then a second clipping stage and the output's treble roll-off.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"fuzz", "Fuzz", "%", 0.0f, 100.0f, 60.0f, false},
        {"volume", "Volume", "dB", -40.0f, 12.0f, -8.0f, false},
    };
    static constexpr EffectInfo INFO = {"octavia", "Octavia Octave Fuzz", PARAMS, std::size(PARAMS), "Octave"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Preamp, rectifier, DC block, fuzz, roll-off.
    void process(float* buf) noexcept override {
        ramp(gain_, 4.0f + 150.0f * audio_taper(knob(0, false) * 0.01f), false);
        ramp(volume_, db_to_gain(knob(1, false)) / VOLTS_FS, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float x = clip(gain_.next() * in_hp_.hp(buf[i] * VOLTS_FS, A_IN), 1.0f);
            const float r = dc_.hp(std::fabs(x) + IMBALANCE * x, A_DC);
            buf[i] = out_.lp(clip(3.0f * r, 0.7f), A_OUT) * volume_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        in_hp_ = dc_ = out_ = OnePole{};
        gain_.jump(4.0f + 150.0f * audio_taper(knob(0, true) * 0.01f));
        volume_.jump(db_to_gain(knob(1, true)) / VOLTS_FS);
    }

private:
    static constexpr float IMBALANCE = 0.05f; // mismatched diodes and transformer halves: a little fundamental survives
    const float A_IN = lp_coef(150.0f), A_DC = lp_coef(40.0f), A_OUT = lp_coef(5500.0f);
    OnePole in_hp_, dc_, out_;
    Ramp gain_, volume_;
};

} // namespace fx::octavia
