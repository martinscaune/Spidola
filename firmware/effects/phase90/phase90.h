// SPDX-License-Identifier: GPL-3.0-or-later
// Phase 90: a model of the MXR Phase 90: four JFET all-pass stages, script (smooth) or block-logo (feedback) voicing.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::phase90 {
using namespace spidola;

/// Four first-order all-passes whose JFET resistors move together, sweeping 180 Hz–2.2 kHz exponentially; mixed
/// with the dry signal they cut two moving notches. The feedback knob goes from the script version (none) to
/// the block-logo version (resonant).
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"speed", "Speed", "Hz", 0.1f, 10.0f, 0.8f, true},
        {"feedback", "Feedback", "%", 0.0f, 100.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"phase90", "Phase 90 Phaser", PARAMS, std::size(PARAMS), "Phaser"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Sweeps the stages and mixes them with the dry signal.
    void process(float* buf) noexcept override {
        const float hz = knob(0, false);
        ramp(fb_, 0.55f * knob(1, false) * 0.01f, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float a = allpass_coef(LOW_HZ * std::pow(HIGH_HZ / LOW_HZ, sine01(lfo_.tick(hz))));
            float y = buf[i] + fb_.next() * last_;
            for (AllPass1& s : stage_) y = s.run(y, a);
            last_ = y;
            buf[i] = 0.5f * (buf[i] + y) * 1.3f;
        }
    }
    /// Empties the stages.
    void reset() noexcept override {
        for (AllPass1& s : stage_) s = AllPass1{};
        last_ = 0.0f;
        fb_.jump(0.55f * knob(1, true) * 0.01f);
    }

private:
    static constexpr float LOW_HZ = 180.0f, HIGH_HZ = 2200.0f;
    AllPass1 stage_[4];
    Phase lfo_;
    Ramp fb_;
    float last_ = 0.0f;
};

} // namespace fx::phase90
