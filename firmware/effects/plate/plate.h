// SPDX-License-Identifier: GPL-3.0-or-later
// Plate: a plate reverb after Jon Dattorro's published design (J. Audio Eng. Soc. 45(9), 1997), the classic studio plate.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::plate {
using namespace spidola;

/// Pre-delay and a bandwidth filter, four input diffusers, then a figure-eight tank of two branches (modulated
/// all-pass, delay, damping, all-pass, delay) that feed each other. The output is the paper's left tap set,
/// summed from seven points around the tank. Delay lengths are the paper's (29.76 kHz) scaled to 48 kHz.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"decay", "Decay", "%", 0.0f, 100.0f, 60.0f, false},
        {"damping", "Damping", "%", 0.0f, 100.0f, 30.0f, false},
        {"predelay", "Pre-delay", "ms", 0.0f, 100.0f, 15.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 25.0f, false},
    };
    static constexpr EffectInfo INFO = {"plate", "Plate Reverb", PARAMS, std::size(PARAMS), "Reverb"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes every line of the network (≈ 230 KB).
    bool prepare(Arena& mem) noexcept override {
        bool ok = pre_.init(mem, 4801);
        for (int k = 0; k < 4; ++k) ok = ok && in_ap_[k].init(mem, n(IN_AP[k]));
        for (int b = 0; b < 2; ++b)
            ok = ok && br_[b].ap1.init(mem, n(TANK_AP1[b]) + 40) && br_[b].d1.init(mem, n(TANK_D1[b])) &&
                 br_[b].ap2.init(mem, n(TANK_AP2[b])) && br_[b].d2.init(mem, n(TANK_D2[b]));
        return ok;
    }
    /// One sample at a time through the input chain and the tank, then the output taps.
    void process(float* buf) noexcept override {
        update(false);
        const std::size_t pre = std::size_t(knob(2, false) * 0.001f * SAMPLE_RATE) + 1;
        for (std::size_t i = 0; i < BLOCK; ++i) {
            pre_.push(buf[i]);
            float x = bw_.lp(pre_.tap(pre), 0.9995f);
            for (int k = 0; k < 4; ++k) x = in_ap_[k].run(x, IN_DIFF[k], float(n(IN_AP[k])));
            const float dec = decay_.next(), damp = damp_.next(), mod = std::sin(TWO_PI * lfo_.tick(1.0f)) * EXCURSION;
            const float feed[2] = {br_[1].out, br_[0].out};
            for (int b = 0; b < 2; ++b) {
                Branch& r = br_[b];
                float y = r.ap1.run(x + dec * feed[b], -0.7f, float(n(TANK_AP1[b])) + (b ? -mod : mod));
                const float d = r.d1.tap(n(TANK_D1[b]));
                r.d1.push(y);
                r.lp = d * (1.0f - damp) + r.lp * damp;
                y = r.ap2.run(r.lp * dec, 0.5f, float(n(TANK_AP2[b])));
                r.out = r.d2.tap(n(TANK_D2[b]));
                r.d2.push(y);
            }
            const float wet = 0.6f * (br_[1].d1.tap(n(266)) + br_[1].d1.tap(n(2974)) - br_[1].ap2.line.tap(n(1913)) +
                                      br_[1].d2.tap(n(1996)) - br_[0].d1.tap(n(1990)) - br_[0].ap2.line.tap(n(187)) -
                                      br_[0].d2.tap(n(1066)));
            const float m = mix_.next();
            if (side_ == nullptr) {
                buf[i] += m * wet;
                continue;
            }
            const float right = 0.6f * (br_[0].d1.tap(n(353)) + br_[0].d1.tap(n(3627)) - br_[0].ap2.line.tap(n(1228)) +
                                        br_[0].d2.tap(n(2673)) - br_[1].d1.tap(n(2111)) - br_[1].ap2.line.tap(n(335)) -
                                        br_[1].d2.tap(n(121))); // the paper's right output
            buf[i] += m * 0.5f * (wet + right);
            side_[i] += m * 0.5f * (wet - right);
        }
    }
    /// Empties the network and jumps the knobs.
    void reset() noexcept override {
        pre_.clear();
        for (Ap& a : in_ap_) a.line.clear();
        for (Branch& r : br_) {
            r.ap1.line.clear(), r.d1.clear(), r.ap2.line.clear(), r.d2.clear();
            r.lp = r.out = 0.0f;
        }
        bw_ = OnePole{};
        update(true);
    }

private:
    /// A delay-line all-pass (Schroeder lattice) with a fractional length.
    struct Ap {
        DelayLine line;
        /// Takes room for `len` samples.
        bool init(Arena& mem, std::size_t len) noexcept { return line.init(mem, len); }
        /// One sample with gain g and length d.
        float run(float x, float g, float d) noexcept {
            const float b = line.read(d), v = x - g * b;
            line.push(v);
            return b + g * v;
        }
    };
    struct Branch {
        Ap ap1, ap2;
        DelayLine d1, d2;
        float lp = 0.0f, out = 0.0f;
    };
    /// A length from the paper (at 29761 Hz) in samples at 48 kHz.
    static constexpr std::size_t n(std::size_t paper) noexcept { return paper * 48000 / 29761; }
    static constexpr std::size_t IN_AP[4] = {142, 107, 379, 277};
    static constexpr float IN_DIFF[4] = {0.75f, 0.75f, 0.625f, 0.625f};
    static constexpr std::size_t TANK_AP1[2] = {672, 908}, TANK_D1[2] = {4453, 4217}, TANK_AP2[2] = {1800, 2656},
                                 TANK_D2[2] = {3720, 3163};
    static constexpr float EXCURSION = 16.0f * 48000.0f / 29761.0f; // samples of tank modulation

    /// Decay 0.3–0.95 of tank gain, damping 0–0.7, mix.
    void update(bool jump) noexcept {
        ramp(decay_, 0.3f + 0.65f * knob(0, jump) * 0.01f, jump);
        ramp(damp_, 0.7f * knob(1, jump) * 0.01f, jump);
        ramp(mix_, knob(3, jump) * 0.01f, jump);
    }
    DelayLine pre_;
    OnePole bw_;
    Ap in_ap_[4];
    Branch br_[2];
    Phase lfo_;
    Ramp decay_, damp_, mix_;
};

} // namespace fx::plate
