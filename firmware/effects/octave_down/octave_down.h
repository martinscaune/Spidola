// SPDX-License-Identifier: GPL-3.0-or-later
// Octave Down: a model of the Boss OC-2 analog octaver: one and two octaves below, from flip-flops.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::octave_down {
using namespace spidola;

/// A low-pass isolates the fundamental; a comparator with hysteresis drives two flip-flops (÷2, ÷4); each
/// square wave takes the note's envelope and is smoothed, as the OC-2 does. Play single notes, as on the OC-2.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"direct", "Direct", "%", 0.0f, 100.0f, 100.0f, false},
        {"oct1", "Oct 1", "%", 0.0f, 100.0f, 70.0f, false},
        {"oct2", "Oct 2", "%", 0.0f, 100.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"octave_down", "Octave Down", PARAMS, std::size(PARAMS), "Octave"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Tracks the fundamental's zero crossings and builds the sub-octave square waves.
    void process(float* buf) noexcept override {
        update(false);
        const float att = time_coef(2.0f), rel = time_coef(80.0f);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float x = buf[i];
            track_.run(x, G_TRACK, K_TRACK);
            const float f = track_.lp, env = env_.run(f, att, rel);
            if (!high_ && f > 0.1f * env + 1e-5f) { // rising crossing with hysteresis
                high_ = true;
                ff1_ = !ff1_;
                if (ff1_) ff2_ = !ff2_;
            } else if (high_ && f < -0.1f * env) {
                high_ = false;
            }
            const float o1 = sub1_.lp((ff1_ ? env : -env), A_SUB), o2 = sub2_.lp((ff2_ ? env : -env), A_SUB);
            buf[i] = direct_.next() * x + oct1_.next() * 1.5f * o1 + oct2_.next() * 1.5f * o2;
        }
    }
    /// Clears the tracker and jumps the levels.
    void reset() noexcept override {
        track_ = Svf{};
        env_ = Follower{};
        sub1_ = sub2_ = OnePole{};
        high_ = ff1_ = ff2_ = false;
        update(true);
    }

private:
    const float G_TRACK = svf_g(250.0f), K_TRACK = 1.4f; // fundamental tracker: 250 Hz, Q 0.7
    const float A_SUB = lp_coef(600.0f);

    /// Three mix levels.
    void update(bool jump) noexcept {
        ramp(direct_, knob(0, jump) * 0.01f, jump);
        ramp(oct1_, knob(1, jump) * 0.01f, jump);
        ramp(oct2_, knob(2, jump) * 0.01f, jump);
    }
    Svf track_;
    Follower env_;
    OnePole sub1_, sub2_;
    bool high_ = false, ff1_ = false, ff2_ = false;
    Ramp direct_, oct1_, oct2_;
};

} // namespace fx::octave_down
