// SPDX-License-Identifier: GPL-3.0-or-later
// Effect parameters: ranges, thread-safe targets and smoothing on the audio thread.
#pragma once
#include "core/config.h"
#include <atomic>
#include <cmath>

namespace spidola {

/// Static description of one parameter, as the screen, presets and plugins show it.
struct ParamSpec {
    const char* id;    // stable key for presets, e.g. "time"
    const char* name;  // label on the screen, e.g. "Time"
    const char* unit;  // "dB", "ms", "Hz", "%" or ""
    float min, max, def;
    bool log;          // true: the knob moves on a logarithmic scale (frequencies, times)
};

static_assert(std::atomic<float>::is_always_lock_free, "parameters need lock-free float atomics");

/// One live parameter: any thread sets the target, the audio thread reads a smoothed value.
class Param {
public:
    /// Binds the description, sets the default and the smoothing time.
    void init(const ParamSpec& spec, float smooth_ms = PARAM_SMOOTH_MS) noexcept {
        spec_ = &spec;
        coef_ = 1.0f - std::exp(-1000.0f / (smooth_ms * SAMPLE_RATE));
        coef_block_ = 1.0f - std::pow(1.0f - coef_, float(BLOCK));
        target_.store(spec.def, std::memory_order_relaxed);
        goal_ = cur_ = spec.def;
    }
    /// Sets a new target, clamped to the range (any thread).
    void set(float v) noexcept {
        v = v < spec_->min ? spec_->min : v > spec_->max ? spec_->max : v;
        target_.store(v, std::memory_order_relaxed);
    }
    /// The current target (any thread).
    float get() const noexcept { return target_.load(std::memory_order_relaxed); }
    /// Takes the target for this block (audio thread; the engine calls it).
    void latch() noexcept { goal_ = target_.load(std::memory_order_relaxed); }
    /// Next smoothed value, once per sample (audio thread).
    float next() noexcept { return cur_ += coef_ * (goal_ - cur_); }
    /// Smoothed value at the end of this block, once per block (audio thread). Use either this or next().
    float next_block() noexcept { return cur_ += coef_block_ * (goal_ - cur_); }
    /// Jumps straight to the target, e.g. when a block is loaded (audio thread or audio stopped).
    void snap() noexcept { latch(); cur_ = goal_; }
    /// The last smoothed value (audio thread).
    float value() const noexcept { return cur_; }
    /// The description.
    const ParamSpec& spec() const noexcept { return *spec_; }

private:
    const ParamSpec* spec_ = nullptr;
    std::atomic<float> target_{0.0f};
    float goal_ = 0.0f, cur_ = 0.0f, coef_ = 1.0f, coef_block_ = 1.0f;
};

} // namespace spidola
