// SPDX-License-Identifier: GPL-3.0-or-later
// The looper's state machine and its audio.
#include "core/looper.h"

namespace spidola {

namespace {
/// A float sample, stored at half level, as 16 bits.
std::int16_t pack(float v) noexcept {
    v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
    return std::int16_t(std::lrintf(v * 32767.0f));
}
} // namespace

/// Takes the length from the recording so far; an empty recording forgets the loop.
void Looper::close() noexcept {
    len_ = pos_;
    pos_ = 0;
    st_ = len_ > 0 ? PLAYING : EMPTY;
}

/// Applies a pending command, then per sample: fade, play, record, advance.
void Looper::process(float* buf) noexcept {
    switch (cmd_.exchange(NONE, std::memory_order_acquire)) {
    case PRESS:
        if (st_ == EMPTY) st_ = RECORDING, len_ = pos_ = 0;
        else if (st_ == RECORDING) close();
        else if (st_ == PLAYING) st_ = OVERDUBBING;
        else if (st_ == OVERDUBBING) st_ = PLAYING;
        else if (st_ == STOPPED) st_ = PLAYING, pos_ = 0;
        break;
    case STOP:
        if (st_ == RECORDING) close(), st_ = len_ > 0 ? STOPPED : EMPTY;
        else if (st_ == PLAYING || st_ == OVERDUBBING) st_ = STOPPED;
        else if (st_ == STOPPED) st_ = PLAYING, pos_ = 0;
        break;
    case CLEAR:
        st_ = EMPTY; // the playback fades out, then the loop is forgotten
        break;
    default:
        break;
    }
    level_.latch();
    gain_.to(db_to_gain(level_.next_block()) * HEADROOM / 32767.0f);
    const float play_to = st_ == PLAYING || st_ == OVERDUBBING ? 1.0f : 0.0f;
    const float rec_to = st_ == RECORDING || st_ == OVERDUBBING ? 1.0f : 0.0f;
    for (std::size_t i = 0; i < BLOCK; ++i) {
        play_ = play_to > play_ ? std::fmin(play_to, play_ + FADE_STEP) : std::fmax(play_to, play_ - FADE_STEP);
        rec_ = rec_to > rec_ ? std::fmin(rec_to, rec_ + FADE_STEP) : std::fmax(rec_to, rec_ - FADE_STEP);
        const float x = buf[i], g = gain_.next();
        if (st_ == RECORDING) {
            mem_[pos_] = pack(rec_ * x / HEADROOM);
            if (++pos_ == cap_) close(); // full: play what there is
            continue;
        }
        if (len_ == 0) continue;
        const std::int16_t old = mem_[pos_];
        buf[i] = x + play_ * g * float(old);
        // Overdubs add; the fade after the first recording carries its last notes over the loop point (a crossfade).
        if (rec_ > 0.0f) mem_[pos_] = pack(float(old) / 32767.0f + rec_ * x / HEADROOM);
        if (play_ > 0.0f || rec_ > 0.0f) pos_ = pos_ + 1 == len_ ? 0 : pos_ + 1;
        else if (st_ == EMPTY) len_ = pos_ = 0; // cleared and faded out
    }
    state_.store(st_, std::memory_order_relaxed);
    pos_out_.store(pos_, std::memory_order_relaxed);
    len_out_.store(st_ == RECORDING ? 0 : len_, std::memory_order_relaxed);
}

} // namespace spidola
