// SPDX-License-Identifier: GPL-3.0-or-later
// Spring: a model of a guitar-amp spring reverb tank: dispersive "boing" and drip, dwell drive, two springs.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::spring {
using namespace spidola;

/// Each spring is a recirculating delay whose loop runs through a chain of all-passes: high frequencies travel
/// faster than low ones along a spring (dispersion), which turns every echo into the familiar chirp. The dwell
/// knob overdrives the tank's driver like the 6G15 unit's tube; two springs of different length thicken it.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"dwell", "Dwell", "%", 0.0f, 100.0f, 50.0f, false},
        {"decay", "Decay", "%", 0.0f, 100.0f, 55.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 30.0f, false},
    };
    static constexpr EffectInfo INFO = {"spring", "Spring Reverb", PARAMS, std::size(PARAMS), "Reverb"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes room for both springs.
    bool prepare(Arena& mem) noexcept override {
        return tank_[0].line.init(mem, LEN[0]) && tank_[1].line.init(mem, LEN[1]) && wide_.init(mem);
    }
    /// Driver, two dispersive loops, tone, mix.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float drive = dwell_.next();
            const float in = std::tanh(drive * in_lp_.lp(in_hp_.hp(buf[i], A_IN_HP), A_IN_LP)) / drive;
            const float fb = decay_.next();
            float wet = 0.0f;
            for (int t = 0; t < 2; ++t) {
                Tank& k = tank_[t];
                float x = in + fb * k.damp.lp(k.line.tap(LEN[t]), A_DAMP);
                for (AllPass1& s : k.chirp) x = s.run(x, CHIRP);
                k.line.push(x);
                wet += x;
            }
            const float w = mix_.next() * 0.9f * out_lp_.lp(out_hp_.hp(wet, A_OUT_HP), tone_.next());
            buf[i] += w;
            if (side_ != nullptr) side_[i] += wide_.side(w);
        }
    }
    /// Empties the springs and jumps the knobs.
    void reset() noexcept override {
        wide_.line.clear();
        for (Tank& k : tank_) {
            k.line.clear();
            k.damp = OnePole{};
            for (AllPass1& s : k.chirp) s = AllPass1{};
        }
        in_hp_ = in_lp_ = out_hp_ = out_lp_ = OnePole{};
        update(true);
    }

private:
    static constexpr std::size_t LEN[2] = {1776, 1983}; // samples: 37 ms and 41 ms springs
    static constexpr float CHIRP = 0.62f;               // all-pass coefficient: amount of dispersion
    struct Tank {
        DelayLine line;
        OnePole damp;
        AllPass1 chirp[14];
    };
    const float A_IN_HP = lp_coef(250.0f), A_IN_LP = lp_coef(5000.0f), A_DAMP = lp_coef(4000.0f), A_OUT_HP = lp_coef(180.0f);
    /// Dwell 1–8× into the driver, decay sets the loop gain 0.55–0.9, tone the output's treble 2–6 kHz.
    void update(bool jump) noexcept {
        ramp(dwell_, 1.0f + 7.0f * knob(0, jump) * 0.01f, jump);
        ramp(decay_, 0.55f + 0.35f * knob(1, jump) * 0.01f, jump);
        ramp(tone_, lp_coef(2000.0f * std::exp2(1.6f * knob(2, jump) * 0.01f)), jump);
        ramp(mix_, knob(3, jump) * 0.01f, jump);
    }
    Tank tank_[2];
    Widener wide_; // stereo where the platform has stereo
    OnePole in_hp_, in_lp_, out_hp_, out_lp_;
    Ramp dwell_, decay_, tone_, mix_;
};

} // namespace fx::spring
