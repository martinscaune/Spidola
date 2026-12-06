// SPDX-License-Identifier: GPL-3.0-or-later
// Clone Chorus: a model of the Electro-Harmonix Small Clone: deeper, wetter and more seasick than the CE-2.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::clone_chorus {
using namespace spidola;

/// A sine-swept 2–14 ms bucket brigade with a wide swing (the "Depth" switch, made continuous), a single darker
/// filter pole and a slightly hotter wet signal: the classic Nirvana-era warble.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"rate", "Rate", "Hz", 0.1f, 8.0f, 1.2f, true},
        {"depth", "Depth", "%", 0.0f, 100.0f, 80.0f, false},
    };
    static constexpr EffectInfo INFO = {"clone_chorus", "Clone Chorus", PARAMS, std::size(PARAMS), "Chorus"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 20 ms of delay line.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 960) && wide_.init(mem); }
    /// Sweeps the delay with a sine and mixes it in.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(depth_, knob(1, false) * 0.01f, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float d = (2.0f + depth_.next() * 12.0f * sine01(lfo_.tick(hz))) * 0.001f * SAMPLE_RATE;
            const float wet = bbd_.lp(line_.read(d), A_BBD);
            line_.push(buf[i]);
            buf[i] = 0.65f * buf[i] + 0.8f * wet;
            if (side_ != nullptr) side_[i] += wide_.side(0.8f * wet);
        }
    }
    /// Empties the line and filter.
    void reset() noexcept override {
        line_.clear(), wide_.line.clear();
        bbd_ = OnePole{};
        depth_.jump(knob(1, true) * 0.01f);
    }

private:
    const float A_BBD = lp_coef(4500.0f);
    DelayLine line_;
    Widener wide_; // stereo where the platform has stereo
    Phase lfo_;
    OnePole bbd_;
    Ramp depth_;
};

} // namespace fx::clone_chorus
