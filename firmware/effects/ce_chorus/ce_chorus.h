// SPDX-License-Identifier: GPL-3.0-or-later
// CE Chorus: a model of the Boss CE-2: one bucket-brigade delay swept by a triangle LFO, mixed 50/50 with the dry.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::ce_chorus {
using namespace spidola;

/// A 3.5–11.5 ms delay swept by a triangle; the BBD's anti-alias and reconstruction filters (two poles at
/// ~7 kHz) darken the wet signal, which is what makes the CE-2 sound warm rather than glassy.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"rate", "Rate", "Hz", 0.1f, 6.0f, 0.8f, true},
        {"depth", "Depth", "%", 0.0f, 100.0f, 60.0f, false},
    };
    static constexpr EffectInfo INFO = {"ce_chorus", "BBD Chorus", PARAMS, std::size(PARAMS), "Chorus"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 20 ms of delay line.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 960) && wide_.init(mem); }
    /// Sweeps the delay and mixes the dark wet signal with the dry one.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(depth_, knob(1, false) * 0.01f, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float d = (CENTER_MS + depth_.next() * SWING_MS * (tri01(lfo_.tick(hz)) - 0.5f)) * 0.001f * SAMPLE_RATE;
            const float wet = bbd2_.lp(bbd1_.lp(line_.read(d), A_BBD), A_BBD);
            line_.push(buf[i]);
            buf[i] = 0.7f * (buf[i] + wet);
            if (side_ != nullptr) side_[i] += wide_.side(0.7f * wet);
        }
    }
    /// Empties the line and filters.
    void reset() noexcept override {
        line_.clear(), wide_.line.clear();
        bbd1_ = bbd2_ = OnePole{};
        depth_.jump(knob(1, true) * 0.01f);
    }

private:
    static constexpr float CENTER_MS = 7.5f, SWING_MS = 8.0f;
    const float A_BBD = lp_coef(7000.0f);
    DelayLine line_;
    Widener wide_; // stereo where the platform has stereo
    Phase lfo_;
    OnePole bbd1_, bbd2_;
    Ramp depth_;
};

} // namespace fx::ce_chorus
