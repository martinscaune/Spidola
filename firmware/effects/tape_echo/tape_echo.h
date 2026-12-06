// SPDX-License-Identifier: GPL-3.0-or-later
// Tape Echo: a tape delay in the Echoplex / Space Echo tradition: wow, flutter, tape saturation and worn repeats.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::tape_echo {
using namespace spidola;

/// The record head saturates the tape (slightly asymmetric), the playback head's distance wobbles with slow
/// wow and fast flutter, and every repeat loses lows and highs through the heads and the feedback path.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"time", "Time", "ms", 50.0f, 800.0f, 380.0f, true},
        {"repeats", "Repeats", "%", 0.0f, 100.0f, 40.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 35.0f, false},
        {"wobble", "Wow & Flutter", "%", 0.0f, 100.0f, 30.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
    };
    static constexpr EffectInfo INFO = {"tape_echo", "Tape Echo", PARAMS, std::size(PARAMS), "Delay"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 0.85 s of tape.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 40800) && wide_.init(mem); }
    /// Wobbling playback, filtered feedback, saturating record, mix.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float wob = wobble_.next();
            const float wow = 0.6f * std::sin(TWO_PI * wow1_.tick(0.47f)) + 0.4f * std::sin(TWO_PI * wow2_.tick(0.29f));
            const float flutter = std::sin(TWO_PI * flut_.tick(6.3f));
            const float ms = param(0).next() * (1.0f + wob * (0.006f * wow + 0.0012f * flutter));
            const float wet = line_.read(ms * 0.001f * SAMPLE_RATE);
            const float loop = hp_.hp(lp_.lp(wet, tone_.next()), A_HP);
            const float rec = buf[i] + repeats_.next() * loop;
            line_.push(std::tanh(1.4f * rec + 0.08f) - BIAS_DC); // tape saturation, a little asymmetric
            const float w = mix_.next() * 1.3f * wet;
            buf[i] += w;
            if (side_ != nullptr) side_[i] += wide_.side(w);
        }
    }
    /// Empties the tape and jumps the knobs.
    void reset() noexcept override {
        line_.clear(), wide_.line.clear();
        lp_ = hp_ = OnePole{};
        update(true);
    }

private:
    const float BIAS_DC = std::tanh(0.08f), A_HP = lp_coef(120.0f);
    /// Repeats up to ×1.05 (self-oscillation, tamed by the tape), tone sets the loop's treble 1.5–6 kHz.
    void update(bool jump) noexcept {
        ramp(repeats_, 1.05f * knob(1, jump) * 0.01f, jump);
        ramp(mix_, knob(2, jump) * 0.01f, jump);
        ramp(wobble_, knob(3, jump) * 0.01f, jump);
        ramp(tone_, lp_coef(1500.0f * std::exp2(2.0f * knob(4, jump) * 0.01f)), jump);
    }
    DelayLine line_;
    Widener wide_; // stereo repeats where the platform has stereo
    OnePole lp_, hp_;
    Phase wow1_, wow2_, flut_;
    Ramp repeats_, mix_, wobble_, tone_;
};

} // namespace fx::tape_echo
