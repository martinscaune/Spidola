// SPDX-License-Identifier: GPL-3.0-or-later
// Opto Trem: a model of the Fender optical ("roach") tremolo: a lamp and LDR give its choppy, lopsided pulse.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::opto_trem {
using namespace spidola;

/// The oscillator lights a lamp facing an LDR that shunts the signal: the cell darkens fast and recovers slowly,
/// so the volume drops sharply and swells back, unlike a plain sine tremolo.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"speed", "Speed", "Hz", 1.0f, 12.0f, 5.0f, true},
        {"intensity", "Intensity", "%", 0.0f, 100.0f, 70.0f, false},
    };
    static constexpr EffectInfo INFO = {"opto_trem", "Opto Tremolo", PARAMS, std::size(PARAMS), "Tremolo"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Lamp, LDR, volume.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(depth_, knob(1, false) * 0.01f, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float s = sine01(lfo_.tick(hz));
            const float light = cell_.run(s * s, A_ON, A_OFF);
            buf[i] *= 1.0f - depth_.next() * std::sqrt(light);
        }
    }
    /// Darkens the cell and jumps the depth.
    void reset() noexcept override {
        cell_ = Follower{};
        depth_.jump(knob(1, true) * 0.01f);
    }

private:
    const float A_ON = time_coef(3.0f), A_OFF = time_coef(30.0f);
    Follower cell_;
    Phase lfo_;
    Ramp depth_;
};

} // namespace fx::opto_trem
