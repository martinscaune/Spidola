// SPDX-License-Identifier: GPL-3.0-or-later
// Wah: a model of the Dunlop Cry Baby: a resonant inductor band-pass swept by the treadle.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::wah {
using namespace spidola;

/// The treadle sweeps a resonant peak from ~350 Hz (heel) to ~2.2 kHz (toe) on an exponential taper; the
/// output is mostly the peak with a little of the low end, as the Cry Baby's circuit leaks it. On the pedal the
/// Pedal parameter will follow the expression input.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"pedal", "Pedal", "%", 0.0f, 100.0f, 50.0f, false},
        {"resonance", "Resonance", "Q", 2.0f, 12.0f, 6.0f, true},
        {"volume", "Volume", "dB", -24.0f, 12.0f, 4.0f, false},
    };
    static constexpr EffectInfo INFO = {"wah", "Cry Wah", PARAMS, std::size(PARAMS), "Filter"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Sweeps the filter per sample and mixes peak and lows.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float k = k_.next();
            svf_.run(buf[i], g_.next(), k);
            buf[i] = (2.5f * k * svf_.bp + 0.25f * svf_.lp) * volume_.next();
        }
    }
    /// Empties the filter and jumps the knobs.
    void reset() noexcept override {
        svf_ = Svf{};
        update(true);
    }

private:
    /// Pedal → 350 Hz…2.2 kHz, resonance → k = 1/Q.
    void update(bool jump) noexcept {
        ramp(g_, svf_g(350.0f * std::pow(2200.0f / 350.0f, knob(0, jump) * 0.01f)), jump);
        ramp(k_, 1.0f / knob(1, jump), jump);
        ramp(volume_, db_to_gain(knob(2, jump)), jump);
    }
    Svf svf_;
    Ramp g_, k_, volume_;
};

} // namespace fx::wah
