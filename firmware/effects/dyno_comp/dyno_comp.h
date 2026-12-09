// SPDX-License-Identifier: GPL-3.0-or-later
// Dyno Comp: a model of the MXR Dyna Comp: OTA compressor, heavy squash and the "pluck" that leaks through first.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::dyno_comp {
using namespace spidola;

/// The OTA's gain falls roughly as 1 / (1 + k·envelope), so loud notes are pulled down hard (almost limiting).
/// The envelope rises in a few ms, so each pick attack pokes through before the squash; release ~300 ms.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"sensitivity", "Sensitivity", "%", 0.0f, 100.0f, 60.0f, false},
        {"output", "Output", "dB", -24.0f, 24.0f, 14.0f, false},
    };
    static constexpr EffectInfo INFO = {"dyno_comp", "Squash Comp", PARAMS, std::size(PARAMS), "Dynamics"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Envelope, OTA gain, its soft saturation and treble loss, output.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float env = env_.run(buf[i], A_ATT, A_REL);
            const float y = buf[i] / (1.0f + k_.next() * env);
            buf[i] = lp_.lp(rail(2.0f * y, 1.0f), A_LP) * out_.next();
        }
    }
    /// Empties the envelope and jumps the knobs.
    void reset() noexcept override {
        env_ = Follower{};
        lp_ = OnePole{};
        update(true);
    }

private:
    const float A_ATT = time_coef(4.0f), A_REL = time_coef(300.0f), A_LP = lp_coef(9000.0f);
    /// Sensitivity sets how hard the envelope turns the OTA down.
    void update(bool jump) noexcept {
        ramp(k_, 2.0f + 200.0f * audio_taper(knob(0, jump) * 0.01f), jump);
        ramp(out_, 0.5f * db_to_gain(knob(1, jump)), jump);
    }
    Follower env_;
    OnePole lp_;
    Ramp k_, out_;
};

} // namespace fx::dyno_comp
