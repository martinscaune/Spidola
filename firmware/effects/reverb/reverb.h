// SPDX-License-Identifier: GPL-3.0-or-later
// Room: a Schroeder-Moorer room reverb after Jezar's public-domain Freeverb, mono, with pre-delay.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::reverb {

/// Eight damped comb filters in parallel make the tail; four all-passes in series diffuse it.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"decay", "Decay", "%", 0.0f, 100.0f, 60.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 25.0f, false},
        {"predelay", "Pre-delay", "ms", 0.0f, 100.0f, 10.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"reverb", "Room Reverb", PARAMS, std::size(PARAMS), "Reverb"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes the comb, all-pass and pre-delay lines from the slot's memory (≈ 75 KB).
    bool prepare(spidola::Arena& mem) noexcept override {
        for (std::size_t k = 0; k < COMBS; ++k)
            if ((comb_[k].buf = mem.floats(len(COMB_44K[k]))) == nullptr) return false;
        for (std::size_t k = 0; k < ALLPASSES; ++k)
            if ((ap_[k].buf = mem.floats(len(AP_44K[k]))) == nullptr) return false;
        return (pre_ = mem.floats(PRE_MAX)) != nullptr && wide_.init(mem);
    }
    /// Pre-delays the input, runs the room and blends it with the dry signal.
    void process(float* buf) noexcept override {
        set_targets(false);
        const std::size_t pre = std::size_t(param(3).next_block() * 0.001f * spidola::SAMPLE_RATE);
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            pre_[pw_] = buf[i];
            const float in = pre_[(pw_ + PRE_MAX - pre) % PRE_MAX] * INPUT_GAIN;
            pw_ = (pw_ + 1) % PRE_MAX;
            const float fb = feedback_.next(), damp = damp_.next();
            float wet = 0.0f;
            for (std::size_t k = 0; k < COMBS; ++k) wet += comb_[k].run(in, fb, damp, len(COMB_44K[k]));
            for (std::size_t k = 0; k < ALLPASSES; ++k) wet = ap_[k].run(wet, len(AP_44K[k]));
            const float w = mix_.next() * WET_GAIN * wet;
            buf[i] += w;
            if (side_ != nullptr) side_[i] += wide_.side(w);
        }
    }
    /// Empties the room and the pre-delay, and jumps to the parameter values.
    void reset() noexcept override {
        for (std::size_t k = 0; k < COMBS; ++k) comb_[k].clear(len(COMB_44K[k]));
        wide_.line.clear();
        for (std::size_t k = 0; k < ALLPASSES; ++k) ap_[k].clear(len(AP_44K[k]));
        for (std::size_t i = 0; pre_ != nullptr && i < PRE_MAX; ++i) pre_[i] = 0.0f;
        set_targets(true);
    }

private:
    static constexpr std::size_t COMBS = 8, ALLPASSES = 4;
    static constexpr std::size_t COMB_44K[COMBS] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}; // Freeverb tunings
    static constexpr std::size_t AP_44K[ALLPASSES] = {556, 441, 341, 225};                         // at 44.1 kHz
    static constexpr std::size_t PRE_MAX = 4801;     // samples: 100 ms of pre-delay
    static constexpr float INPUT_GAIN = 0.015f;      // Freeverb's fixed input level into the combs
    static constexpr float WET_GAIN = 3.0f;          // and its wet output scale

    /// A delay length tuned at 44.1 kHz, scaled to the pedal's rate.
    static constexpr std::size_t len(std::size_t n44k) noexcept { return n44k * 48000 / 44100; }

    /// Comb filter with a one-pole low-pass in its feedback: higher frequencies die away sooner.
    struct Comb {
        float* buf = nullptr;
        std::size_t pos = 0;
        float store = 0.0f;
        /// One sample through the comb.
        float run(float x, float fb, float damp, std::size_t n) noexcept {
            const float y = buf[pos];
            store = y * (1.0f - damp) + store * damp;
            buf[pos] = x + store * fb;
            pos = pos + 1 == n ? 0 : pos + 1;
            return y;
        }
        /// Empties the line.
        void clear(std::size_t n) noexcept {
            for (std::size_t i = 0; buf != nullptr && i < n; ++i) buf[i] = 0.0f;
            store = 0.0f;
        }
    };
    /// Schroeder all-pass: spreads echoes in time without colouring the sound.
    struct AllPass {
        float* buf = nullptr;
        std::size_t pos = 0;
        /// One sample through the all-pass.
        float run(float x, std::size_t n) noexcept {
            const float b = buf[pos];
            buf[pos] = x + b * 0.5f;
            pos = pos + 1 == n ? 0 : pos + 1;
            return b - x;
        }
        /// Empties the line.
        void clear(std::size_t n) noexcept {
            for (std::size_t i = 0; buf != nullptr && i < n; ++i) buf[i] = 0.0f;
        }
    };

    /// Decay → comb feedback 0.70…0.98, tone → damping 0.4…0, mix → wet level.
    void set_targets(bool jump) noexcept {
        const float d = (jump ? param(0).value() : param(0).next_block()) * 0.01f;
        const float t = (jump ? param(1).value() : param(1).next_block()) * 0.01f;
        const float m = (jump ? param(2).value() : param(2).next_block()) * 0.01f;
        const float targets[] = {0.70f + 0.28f * d, 0.4f * (1.0f - t), m};
        spidola::Ramp* ramps[] = {&feedback_, &damp_, &mix_};
        for (int k = 0; k < 3; ++k) jump ? ramps[k]->jump(targets[k]) : ramps[k]->to(targets[k]);
    }

    Comb comb_[COMBS];
    AllPass ap_[ALLPASSES];
    spidola::Widener wide_; // a stereo room where the platform has stereo
    float* pre_ = nullptr;
    std::size_t pw_ = 0;
    spidola::Ramp feedback_, damp_, mix_;
};

} // namespace fx::reverb
