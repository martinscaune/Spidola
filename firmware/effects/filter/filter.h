// SPDX-License-Identifier: GPL-3.0-or-later
// Filter: a resonant low-pass, from soft and dark to a sharp peak.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::filter {

/// A state-variable low-pass (trapezoidal form after A. Simper): stays stable while the cut-off moves.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"cutoff", "Cut-off", "Hz", 100.0f, 10000.0f, 1200.0f, true},
        {"resonance", "Resonance", "Q", 0.5f, 8.0f, 1.0f, true},
    };
    static constexpr spidola::EffectInfo INFO = {"filter", "Filter", PARAMS, std::size(PARAMS)};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Ramps the filter coefficients across the block and runs the two integrators.
    void process(float* buf) noexcept override {
        g_.to(warp(param(0).next_block()));
        k_.to(1.0f / param(1).next_block());
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            const float g = g_.next(), k = k_.next();
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = buf[i] - s2_;
            const float v1 = a1 * s1_ + a2 * v3;
            const float v2 = s2_ + a2 * s1_ + a3 * v3;
            s1_ = 2.0f * v1 - s1_;
            s2_ = 2.0f * v2 - s2_;
            buf[i] = v2;
        }
    }
    /// Clears the integrators and takes the coefficients straight from the parameters.
    void reset() noexcept override {
        s1_ = s2_ = 0.0f;
        g_.jump(warp(param(0).value()));
        k_.jump(1.0f / param(1).value());
    }

private:
    /// Pre-warped integrator gain for a cut-off frequency in Hz.
    static float warp(float hz) noexcept { return std::tan(spidola::TWO_PI * 0.5f * hz / spidola::SAMPLE_RATE); }

    spidola::Ramp g_, k_;
    float s1_ = 0.0f, s2_ = 0.0f; // integrator states
};

} // namespace fx::filter
