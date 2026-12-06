// SPDX-License-Identifier: GPL-3.0-or-later
// Analog Delay: a bucket-brigade delay in the Memory Man / Carbon Copy tradition: dark, warm, saturating repeats.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::analog_delay {
using namespace spidola;

/// Each pass through the BBD loses treble (two poles that close in as the delay gets longer, like a slower
/// clock) and saturates softly, so repeats melt away; past 100 % regen it runs away into warm oscillation.
/// Mod adds the gentle chorus of the Carbon Copy's modulation.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"delay", "Delay", "ms", 20.0f, 600.0f, 320.0f, true},
        {"regen", "Regen", "%", 0.0f, 110.0f, 40.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 40.0f, false},
        {"mod", "Mod", "%", 0.0f, 100.0f, 25.0f, false},
    };
    static constexpr EffectInfo INFO = {"analog_delay", "Analog Delay", PARAMS, std::size(PARAMS), "Delay"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 0.65 s of delay line.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 31200) && wide_.init(mem); }
    /// Reads the echo, darkens and saturates the loop, mixes.
    void process(float* buf) noexcept override {
        const float ms_end = knob(0, false);
        ramp(regen_, knob(1, false) * 0.01f, false);
        ramp(mix_, knob(2, false) * 0.01f, false);
        ramp(mod_, knob(3, false) * 0.01f, false);
        ramp(a_lp_, lp_coef(2400.0f * std::sqrt(300.0f / ms_end)), false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float ms = param(0).next() + mod_.next() * 1.5f * (sine01(lfo_.tick(0.6f)) - 0.5f);
            const float wet = line_.read(ms * 0.001f * SAMPLE_RATE);
            const float a = a_lp_.next();
            const float loop = lp2_.lp(lp1_.lp(wet, a), a);
            line_.push(rail(buf[i] + regen_.next() * loop, 1.5f));
            const float w = mix_.next() * 1.4f * wet;
            buf[i] += w;
            if (side_ != nullptr) side_[i] += wide_.side(w);
        }
    }
    /// Empties the line and jumps the knobs.
    void reset() noexcept override {
        line_.clear(), wide_.line.clear();
        lp1_ = lp2_ = OnePole{};
        regen_.jump(knob(1, true) * 0.01f);
        mix_.jump(knob(2, true) * 0.01f);
        mod_.jump(knob(3, true) * 0.01f);
        a_lp_.jump(lp_coef(2400.0f * std::sqrt(300.0f / knob(0, true))));
    }

private:
    DelayLine line_;
    Widener wide_; // stereo repeats where the platform has stereo
    OnePole lp1_, lp2_;
    Phase lfo_;
    Ramp regen_, mix_, mod_, a_lp_;
};

} // namespace fx::analog_delay
