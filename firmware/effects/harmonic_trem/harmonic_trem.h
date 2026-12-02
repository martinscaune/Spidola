// SPDX-License-Identifier: GPL-3.0-or-later
// Harmonic Trem: a model of the Fender brownface harmonic vibrato: lows and highs pulse in opposite phase.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::harmonic_trem {
using namespace spidola;

/// A crossover splits the signal at ~500 Hz; one LFO turns the lows down while it turns the highs up and back.
/// The overall level barely moves: what pulses is the tone, a swirly, almost phaser-like tremolo.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"speed", "Speed", "Hz", 1.0f, 10.0f, 4.0f, true},
        {"intensity", "Intensity", "%", 0.0f, 100.0f, 70.0f, false},
        {"crossover", "Crossover", "Hz", 200.0f, 1200.0f, 500.0f, true},
    };
    static constexpr EffectInfo INFO = {"harmonic_trem", "Harmonic Tremolo", PARAMS, std::size(PARAMS), "Tremolo"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Splits, modulates both bands in opposite phase, sums.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(depth_, knob(1, false) * 0.01f, false);
        ramp(g_, svf_g(knob(2, false)), false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            split_.run(buf[i], g_.next(), 1.414f);
            const float l = sine01(lfo_.tick(hz)), d = depth_.next();
            buf[i] = split_.lp * (1.0f - d * l) + (split_.hp + split_.bp * 1.414f) * (1.0f - d * (1.0f - l));
        }
    }
    /// Empties the crossover and jumps the knobs.
    void reset() noexcept override {
        split_ = Svf{};
        depth_.jump(knob(1, true) * 0.01f);
        g_.jump(svf_g(knob(2, true)));
    }

private:
    Svf split_;
    Phase lfo_;
    Ramp depth_, g_;
};

} // namespace fx::harmonic_trem
