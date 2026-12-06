// SPDX-License-Identifier: GPL-3.0-or-later
// The metronome's timing and its click sound.
#include "core/metronome.h"
#include "core/dsp.h"
#include <cmath>

namespace spidola {

/// Applies a new count-in, a cancel or a restart, then per sample: a beat starts a click; the click decays.
bool Metronome::process(float* buf, float bpm) noexcept {
    const double per_beat = 60.0 * double(SAMPLE_RATE) / double(bpm);
    bool ended = false;
    if (const int n = count_.exchange(0, std::memory_order_acquire); n > 0) { // a count-in starts a bar now
        left_.store(n, std::memory_order_relaxed);
        since_beat_ = per_beat, beat_ = -1;
    } else if (n < 0) {
        left_.store(0, std::memory_order_relaxed);
        counting_ = false;
    } else if (restart_.exchange(false, std::memory_order_acquire) && left_.load(std::memory_order_relaxed) == 0) {
        since_beat_ = per_beat, beat_ = -1;
    }
    const float gain = std::pow(10.0f, level_.get() / 20.0f), decay = 1000.0f / (CLICK_MS * SAMPLE_RATE);
    const float click_len = 5.0f * CLICK_MS * SAMPLE_RATE / 1000.0f;
    for (std::size_t i = 0; i < BLOCK; ++i) {
        if (since_beat_ >= per_beat) { // a beat starts
            since_beat_ -= per_beat;
            beat_ = (beat_ + 1) % BEATS_PER_BAR;
            bool click = on_.load(std::memory_order_relaxed);
            if (const int left = left_.load(std::memory_order_relaxed); left > 0) { // a count-in beat
                left_.store(left - 1, std::memory_order_relaxed);
                click = counting_ = true;
            } else if (counting_) { // the downbeat after the count-in
                counting_ = false;
                ended = true;
            }
            if (click) click_t_ = 0.0f, click_hz_ = beat_ == 0 ? ACCENT_HZ : CLICK_HZ;
        }
        if (click_t_ < click_len) {
            buf[i] += gain * std::exp(-click_t_ * decay) * std::sin(TWO_PI * click_hz_ * click_t_ / SAMPLE_RATE);
            click_t_ += 1.0f;
        }
        since_beat_ += 1.0;
    }
    return ended;
}

} // namespace spidola
