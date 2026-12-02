// SPDX-License-Identifier: GPL-3.0-or-later
// Envelope Filter: a model of the Musitron Mu-Tron III: your picking dynamics sweep a resonant filter.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::env_filter {
using namespace spidola;

/// An envelope follower (fast attack, slower release) drives a state-variable filter up (or down) from 220 Hz
/// to 4 kHz. Mode crossfades its low-pass and band-pass outputs; Peak sets the resonance — the funk "quack".
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"sensitivity", "Sensitivity", "%", 0.0f, 100.0f, 50.0f, false},
        {"peak", "Peak", "Q", 1.0f, 10.0f, 4.0f, true},
        {"mode", "LP / BP", "%", 0.0f, 100.0f, 30.0f, false},
        {"direction", "Up / Down", "%", 0.0f, 100.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"env_filter", "Envelope Filter", PARAMS, std::size(PARAMS), "Filter"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Follows the envelope and sweeps the filter per sample.
    void process(float* buf) noexcept override {
        update(false);
        const bool down = knob(3, false) > 50.0f;
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float c = std::fmin(1.0f, sens_.next() * env_.run(buf[i], A_ATT, A_REL));
            const float hz = down ? HIGH_HZ * std::pow(LOW_HZ / HIGH_HZ, c) : LOW_HZ * std::pow(HIGH_HZ / LOW_HZ, c);
            const float k = k_.next(), m = mode_.next();
            svf_.run(buf[i], svf_g(hz), k);
            buf[i] = ((1.0f - m) * svf_.lp + m * 2.0f * k * svf_.bp) * 0.85f;
        }
    }
    /// Empties the filter and envelope and jumps the knobs.
    void reset() noexcept override {
        svf_ = Svf{};
        env_ = Follower{};
        update(true);
    }

private:
    static constexpr float LOW_HZ = 220.0f, HIGH_HZ = 4000.0f;
    const float A_ATT = time_coef(4.0f), A_REL = time_coef(120.0f);
    /// Sensitivity scales the envelope; peak sets k = 1/Q; mode the LP/BP blend.
    void update(bool jump) noexcept {
        ramp(sens_, 2.0f + 60.0f * audio_taper(knob(0, jump) * 0.01f), jump);
        ramp(k_, 1.0f / knob(1, jump), jump);
        ramp(mode_, knob(2, jump) * 0.01f, jump);
    }
    Svf svf_;
    Follower env_;
    Ramp sens_, k_, mode_;
};

} // namespace fx::env_filter
