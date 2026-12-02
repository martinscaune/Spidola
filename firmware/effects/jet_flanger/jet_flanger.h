// SPDX-License-Identifier: GPL-3.0-or-later
// Jet Flanger: a model of the MXR M117 flanger: manual, width, speed and strong regeneration for the jet sweep.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::jet_flanger {
using namespace spidola;

/// A 0.25–10 ms bucket brigade whose clock is swept exponentially by a triangle, so the comb notches move
/// evenly in pitch. Regen feeds the output back (positive or negative) through the BBD's filter and saturation.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"manual", "Manual", "%", 0.0f, 100.0f, 40.0f, false},
        {"width", "Width", "%", 0.0f, 100.0f, 70.0f, false},
        {"speed", "Speed", "Hz", 0.05f, 5.0f, 0.3f, true},
        {"regen", "Regen", "%", -95.0f, 95.0f, 60.0f, false},
    };
    static constexpr EffectInfo INFO = {"jet_flanger", "Jet Flanger", PARAMS, std::size(PARAMS), "Flanger"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 12 ms of delay line.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 600); }
    /// Sweeps, feeds back, mixes 50/50.
    void process(float* buf) noexcept override {
        update(false);
        const float hz = knob(2, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float sweep = width_.next() * 3.0f * (tri01(lfo_.tick(hz)) - 0.5f);
            const float ms = std::fmin(10.0f, base_.next() * std::exp2(sweep));
            const float wet = bbd_.lp(line_.read(ms * 0.001f * SAMPLE_RATE), A_BBD);
            line_.push(buf[i] + std::tanh(regen_.next() * wet));
            buf[i] = 0.6f * (buf[i] + wet);
        }
    }
    /// Empties the line and jumps the knobs.
    void reset() noexcept override {
        line_.clear();
        bbd_ = OnePole{};
        update(true);
    }

private:
    const float A_BBD = lp_coef(9000.0f);
    /// Manual sets the centre delay 0.25–5 ms, width the sweep (±1.5 octaves at full), regen the feedback.
    void update(bool jump) noexcept {
        ramp(base_, 0.25f * std::exp2(4.3f * knob(0, jump) * 0.01f), jump);
        ramp(width_, knob(1, jump) * 0.01f, jump);
        ramp(regen_, knob(3, jump) * 0.01f, jump);
    }
    DelayLine line_;
    Phase lfo_;
    OnePole bbd_;
    Ramp base_, width_, regen_;
};

} // namespace fx::jet_flanger
