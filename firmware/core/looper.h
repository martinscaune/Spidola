// SPDX-License-Identifier: GPL-3.0-or-later
// The looper: records what you play and plays it back underneath, outside the chain and its presets.
#pragma once
#include "core/dsp.h"
#include "core/param.h"
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace spidola {

/// A one-button looper (record → play → overdub → play …) with stop and clear. It is not a block of the chain:
/// the platform runs it after the chain (the loop keeps the tone it was played with, whatever preset comes next)
/// or before it. Controls and readouts work from any thread; process() runs on the audio thread only.
class Looper {
public:
    enum State : int { EMPTY, RECORDING, PLAYING, OVERDUBBING, STOPPED };
    static constexpr ParamSpec LEVEL = {"loop_level", "Loop level", "dB", -40.0f, 6.0f, 0.0f, false};

    /// Records into `samples` 16-bit values at `mem` (SDRAM on the pedal).
    Looper(std::int16_t* mem, std::size_t samples) noexcept : mem_(mem), cap_(samples) { level_.init(LEVEL); }
    /// The one button: record, then play (closing the loop), then overdub and play in turn; plays a stopped loop.
    void press() noexcept { cmd_.store(PRESS, std::memory_order_release); }
    /// Stops (a first recording is kept); when stopped, plays again from the start.
    void stop() noexcept { cmd_.store(STOP, std::memory_order_release); }
    /// Fades out and forgets the loop.
    void clear() noexcept { cmd_.store(CLEAR, std::memory_order_release); }
    /// Playback level in dB (any thread).
    Param& level() noexcept { return level_; }
    /// What it is doing (any thread).
    State state() const noexcept { return State(state_.load(std::memory_order_relaxed)); }
    /// Playback or recording position in seconds (any thread).
    float position_s() const noexcept { return float(pos_out_.load(std::memory_order_relaxed)) / SAMPLE_RATE; }
    /// Loop length in seconds, 0 until the first recording is closed (any thread).
    float length_s() const noexcept { return float(len_out_.load(std::memory_order_relaxed)) / SAMPLE_RATE; }
    /// The longest loop in seconds.
    float capacity_s() const noexcept { return float(cap_) / SAMPLE_RATE; }
    /// One block in place: adds the loop to `buf` and records `buf` while recording or overdubbing.
    void process(float* buf) noexcept;

private:
    enum Command : int { NONE, PRESS, STOP, CLEAR };
    static constexpr float HEADROOM = 2.0f; // the loop is stored at half level: 6 dB above full scale before it clips
    static constexpr float FADE_STEP = 1000.0f / (LOOP_FADE_MS * SAMPLE_RATE);
    /// Ends the first recording: its length is what was recorded.
    void close() noexcept;
    std::int16_t* mem_;
    std::size_t cap_, len_ = 0, pos_ = 0;
    State st_ = EMPTY;
    float play_ = 0.0f, rec_ = 0.0f; // fades of playback and recording, 0..1
    Param level_;
    Ramp gain_;
    std::atomic<int> cmd_{NONE}, state_{EMPTY};
    std::atomic<std::size_t> pos_out_{0}, len_out_{0};
};

} // namespace spidola
