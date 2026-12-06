// SPDX-License-Identifier: GPL-3.0-or-later
// Gap-free preset switching.
#include "core/chain_switch.h"
#include "core/dsp.h"
#include <cmath>

namespace spidola {

namespace {
constexpr float FADE_STEP = 1.0f / (SWITCH_FADE_MS * 0.001f * SAMPLE_RATE);          // per sample
constexpr float CUT_STEP = 1.0f / (CUT_MS * 0.001f * SAMPLE_RATE);                   // per sample
constexpr int QUIET_BLOCKS = int(SPILL_QUIET_MS * 0.001f * SAMPLE_RATE / float(BLOCK));
constexpr int MAX_BLOCKS = int(SPILL_MAX_S * SAMPLE_RATE / float(BLOCK));
} // namespace

/// Marks the old engine busy before the audio thread picks the swap up, so the UI cannot load into it meanwhile.
void ChainSwitch::swap() noexcept {
    busy_.store(true, std::memory_order_relaxed);
    live_.store(1 - live_.load(std::memory_order_relaxed), std::memory_order_relaxed);
    swap_.store(true, std::memory_order_release);
}

/// No fade, no tail: for when the audio thread is not running.
void ChainSwitch::settle() noexcept {
    swap_.store(false, std::memory_order_relaxed);
    cut_.store(false, std::memory_order_relaxed);
    playing_ = live_.load(std::memory_order_relaxed);
    x_ = 1.0f;
    busy_.store(false, std::memory_order_release);
}

/// The new engine fades in; the old one gets a fading input (spillover) or a fading output, and is released when done.
void ChainSwitch::process(const float* in, float* out, const float* loop_ret, float* loop_send, float* side) noexcept {
    if (swap_.exchange(false, std::memory_order_acquire)) {
        playing_ = live_.load(std::memory_order_relaxed);
        x_ = 0.0f, tail_ = 1.0f, quiet_ = spill_ = 0;
        cut_.store(false, std::memory_order_relaxed);
    }
    if (!busy_.load(std::memory_order_relaxed)) {
        e_[playing_]->process(in, out, loop_ret, loop_send, side);
        return;
    }
    for (std::size_t i = 0; i < BLOCK; ++i) in_[i] = in[i];
    const float x0 = x_;
    for (std::size_t i = 0; i < BLOCK; ++i) old_[i] = SPILLOVER ? in_[i] * (1.0f - std::fmin(1.0f, x0 + FADE_STEP * float(i + 1))) : in_[i];
    e_[1 - playing_]->process(old_, old_, nullptr, nullptr, side != nullptr ? old_side_ : nullptr);
    e_[playing_]->process(in_, out, loop_ret, loop_send, side);
    const bool cutting = cut_.load(std::memory_order_relaxed);
    float peak = 0.0f;
    for (std::size_t i = 0; i < BLOCK; ++i) {
        x_ = std::fmin(1.0f, x_ + FADE_STEP);
        if (cutting) tail_ = std::fmax(0.0f, tail_ - CUT_STEP);
        const float k = tail_ * (SPILLOVER ? 1.0f : 1.0f - x_), o = old_[i] * k;
        peak = std::fmax(peak, std::fabs(o));
        out[i] = out[i] * x_ + o;
        if (side != nullptr) side[i] = side[i] * x_ + old_side_[i] * k;
    }
    quiet_ = peak < db_to_gain(SPILL_QUIET_DB) ? quiet_ + 1 : 0;
    const bool done = tail_ == 0.0f || (x_ == 1.0f && (!SPILLOVER || quiet_ >= QUIET_BLOCKS || ++spill_ >= MAX_BLOCKS));
    if (done) busy_.store(false, std::memory_order_release);
}

} // namespace spidola
