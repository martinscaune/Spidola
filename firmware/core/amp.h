// SPDX-License-Identifier: GPL-3.0-or-later
// The amp: one Neural Amp Modeler capture after the chain, outside the presets, so preset switches never reload it.
#pragma once
#include "core/config.h"
#include "core/dsp.h"
#include "core/param.h"
#include "core/wavenet.h"
#include <algorithm>
#include <atomic>

namespace spidola {

constexpr std::size_t AMP_MEM_FLOATS = 384 * 1024; // floats: 1.5 MB of SDRAM; NAM's A1 standard needs 0.8 MB, A2 full 0.4 MB
constexpr float AMP_TARGET_DB = -18.0f;            // dB: a model whose file states its loudness is levelled to this, as NAM's plugin does
constexpr float AMP_FADE_MS = 10.0f;               // ms: crossfade between the dry sound and the amp (on, off, new model)

/// Plays one model on the chain's output. Knobs and on/off may be set from any thread; the model is handed over with
/// an atomic pointer and must stay alive while it may be in use.
class Amp {
public:
    static constexpr ParamSpec INPUT = {"input", "Input", "dB", -24.0f, 24.0f, 0.0f, false};
    static constexpr ParamSpec LEVEL = {"level", "Level", "dB", -24.0f, 24.0f, 0.0f, false};

    /// Uses `n` floats at `mem` (SDRAM on the pedal) for the model's history.
    Amp(float* mem, std::size_t n) noexcept : mem_(mem), n_(n) {
        input_.init(INPUT);
        level_.init(LEVEL);
    }
    /// The input gain into the model, in dB.
    Param& input() noexcept { return input_; }
    /// The output level, in dB.
    Param& level() noexcept { return level_; }
    /// Switches the amp in or out (crossfaded).
    void set_on(bool on) noexcept { on_.store(on, std::memory_order_relaxed); }
    bool on() const noexcept { return on_.load(std::memory_order_relaxed); }
    /// Hands over a model (nullptr for none); the audio thread takes it at its next block.
    void use_model(const nam::Model* m) noexcept { next_.store(m, std::memory_order_release); }
    /// True while a model is laid out and playing or warming up.
    bool ready() const noexcept { return ready_.load(std::memory_order_relaxed); }

    /// One block in place (audio thread). A new model or switching on starts with an empty history: the dry sound
    /// stays until the history is full, then the amp fades in.
    void process(float* buf) noexcept {
        const nam::Model* m = next_.load(std::memory_order_acquire);
        if (m != model_) { // fade the old model out before changing
            if (wet_ > 0.0f) target_ = 0.0f;
            else {
                model_ = m;
                const bool ok = m != nullptr && net_.build(*m, mem_, n_);
                ready_.store(ok, std::memory_order_relaxed);
                norm_ = ok && m->has_loudness ? db_to_gain(AMP_TARGET_DB - m->loudness_db) : 1.0f;
                warm_ = ok ? net_.receptive_field() : 0;
            }
        }
        input_.latch();
        level_.latch();
        const float in = db_to_gain(input_.next_block()), out = norm_ * db_to_gain(level_.next_block());
        const bool want = on() && ready_.load(std::memory_order_relaxed) && m == model_;
        if (!want && wet_ == 0.0f) { // out: no CPU; when back in, the history refills from the input before the fade-in
            warm_ = model_ != nullptr ? net_.receptive_field() : 0;
            in_ = in, out_ = out;
            return;
        }
        float wet[BLOCK];
        for (std::size_t i = 0; i < BLOCK; ++i) {
            in_ += (in - in_) / float(BLOCK - i);
            wet[i] = buf[i] * in_;
        }
        net_.process(wet, wet);
        warm_ = warm_ > BLOCK ? warm_ - BLOCK : 0;
        target_ = want && warm_ == 0 ? 1.0f : 0.0f;
        for (std::size_t i = 0; i < BLOCK; ++i) {
            out_ += (out - out_) / float(BLOCK - i);
            wet_ = target_ > wet_ ? std::min(target_, wet_ + FADE_STEP) : std::max(target_, wet_ - FADE_STEP);
            buf[i] += wet_ * (wet[i] * out_ - buf[i]);
        }
    }

private:
    static constexpr float FADE_STEP = 1000.0f / (AMP_FADE_MS * SAMPLE_RATE);

    float* mem_;
    std::size_t n_;
    Param input_, level_;
    std::atomic<bool> on_{true}, ready_{false};
    std::atomic<const nam::Model*> next_{nullptr};
    const nam::Model* model_ = nullptr;
    nam::WaveNet net_;
    std::size_t warm_ = 0; // samples until the model's history is full
    float in_ = 1.0f, out_ = 1.0f, norm_ = 1.0f, wet_ = 0.0f, target_ = 0.0f;
};

} // namespace spidola
