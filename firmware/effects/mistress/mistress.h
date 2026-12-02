// SPDX-License-Identifier: GPL-3.0-or-later
// Mistress: a model of the Electro-Harmonix Electric Mistress: slow, shimmering flange with the Filter Matrix mode.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::mistress {
using namespace spidola;

/// A long, slow sine sweep with moderate feedback ("Color"); in Filter Matrix mode the LFO stops and Range sets
/// a fixed comb, the Mistress's chimey, static flange.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"rate", "Rate", "Hz", 0.03f, 2.0f, 0.15f, true},
        {"range", "Range", "%", 0.0f, 100.0f, 60.0f, false},
        {"color", "Color", "%", 0.0f, 85.0f, 45.0f, false},
        {"matrix", "Filter Matrix", "%", 0.0f, 100.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"mistress", "Mistress Flanger", PARAMS, std::size(PARAMS), "Flanger"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes 20 ms of delay line.
    bool prepare(Arena& mem) noexcept override { return line_.init(mem, 960); }
    /// Sweeps (or holds, in matrix mode), feeds back, mixes.
    void process(float* buf) noexcept override {
        update(false);
        const float hz = knob(0, false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float lfo = sine01(lfo_.tick(hz)), hold = matrix_.next();
            const float r = range_.next();
            const float pos = hold * r + (1.0f - hold) * lfo * r;
            const float ms = 0.4f * std::exp2(4.5f * pos);
            const float wet = bbd_.lp(line_.read(ms * 0.001f * SAMPLE_RATE), A_BBD);
            line_.push(buf[i] + std::tanh(color_.next() * wet));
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
    const float A_BBD = lp_coef(6500.0f);
    /// Range (sweep depth or fixed position), color (feedback), matrix (0 sweeping, 1 fixed).
    void update(bool jump) noexcept {
        ramp(range_, knob(1, jump) * 0.01f, jump);
        ramp(color_, knob(2, jump) * 0.01f, jump);
        ramp(matrix_, knob(3, jump) > 50.0f ? 1.0f : 0.0f, jump);
    }
    DelayLine line_;
    Phase lfo_;
    OnePole bbd_;
    Ramp range_, color_, matrix_;
};

} // namespace fx::mistress
