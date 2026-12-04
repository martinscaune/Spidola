// SPDX-License-Identifier: GPL-3.0-or-later
// Neural Amp: plays a Neural Amp Modeler capture (WaveNet) of an amp or a pedal; without a model it passes the sound on.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include "effects/neural_amp/wavenet.h"
#include <algorithm>
#include <atomic>
#include <iterator>

namespace fx::neural_amp {

constexpr std::size_t MODEL_FLOATS = 384 * 1024; // floats: 1.5 MB of the slot's 2 MB; NAM's standard model needs 0.8 MB
constexpr float TARGET_DB = -18.0f;              // dB: models with a loudness in their file are levelled to this, as NAM's plugin does
constexpr float FADE_MS = 10.0f;                 // ms: fade-in after a model change, once its history is full

/// The model every Neural Amp plays. The platform loads it and keeps it alive; the audio thread picks it up at the
/// next block.
inline std::atomic<const Model*> g_model{nullptr};

/// Hands a model (or nullptr for none) to every Neural Amp.
inline void use_model(const Model* m) noexcept { g_model.store(m, std::memory_order_release); }

/// Input gain into the model, the model, then the output level.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"input", "Input", "dB", -24.0f, 24.0f, 0.0f, false},
        {"level", "Level", "dB", -24.0f, 24.0f, 0.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"neural_amp", "Neural Amp", PARAMS, std::size(PARAMS), "Amp"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes the memory for the largest model we run.
    bool prepare(spidola::Arena& mem) noexcept override {
        mem_ = mem.floats(MODEL_FLOATS);
        return mem_ != nullptr;
    }

    /// Picks up a new model, then runs input gain, model and level; silent until the model's history is full.
    void process(float* buf) noexcept override {
        const Model* m = g_model.load(std::memory_order_acquire);
        if (m != model_) {
            model_ = m;
            ready_ = m != nullptr && net_.build(*m, mem_, MODEL_FLOATS);
            norm_ = ready_ && m->has_loudness ? spidola::db_to_gain(TARGET_DB - m->loudness_db) : 1.0f;
            restart();
        }
        if (!ready_) return;
        const float in = spidola::db_to_gain(param(0).next_block());
        spidola::gain_ramp(buf, spidola::BLOCK, in_, in);
        in_ = in;
        net_.process(buf, buf);
        const float out = norm_ * spidola::db_to_gain(param(1).next_block());
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            if (warm_ > 0) --warm_;
            else fade_ = std::min(1.0f, fade_ + FADE_STEP);
            out_ += (out - out_) / float(spidola::BLOCK - i);
            buf[i] *= out_ * fade_;
        }
    }

    /// Clears the model's history and the gains.
    void reset() noexcept override {
        in_ = spidola::db_to_gain(param(0).value());
        out_ = norm_ * spidola::db_to_gain(param(1).value());
        if (ready_) restart();
    }

private:
    static constexpr float FADE_STEP = 1000.0f / (FADE_MS * spidola::SAMPLE_RATE);

    /// Empty history: mute until it has filled, then fade in.
    void restart() noexcept {
        net_.clear();
        warm_ = ready_ ? net_.receptive_field() : 0;
        fade_ = 0.0f;
    }

    WaveNet net_;
    const Model* model_ = nullptr;
    float* mem_ = nullptr;
    bool ready_ = false;
    std::size_t warm_ = 0; // samples left before the model's output is valid
    float in_ = 1.0f, out_ = 1.0f, norm_ = 1.0f, fade_ = 0.0f;
};

} // namespace fx::neural_amp
