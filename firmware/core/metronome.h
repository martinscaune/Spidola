// SPDX-License-Identifier: GPL-3.0-or-later
// The metronome: a click on every beat at the preset's tempo, and the looper's count-in.
#pragma once
#include "core/config.h"
#include "core/param.h"
#include <atomic>

namespace spidola {

/// Clicks on the beat (higher on the bar's first beat). A count-in clicks for whole bars even when the metronome is off
/// and ends on a bar line, where the platform starts the looper. Controls work from any thread; process() runs on the
/// audio thread only. The platform adds the clicks after the looper, so they are never recorded.
class Metronome {
public:
    static constexpr int BEATS_PER_BAR = 4;           // 4/4
    static constexpr float CLICK_HZ = 1000.0f;        // Hz: the beat's click
    static constexpr float ACCENT_HZ = 1500.0f;       // Hz: the bar's first beat
    static constexpr float CLICK_MS = 15.0f;          // ms: decay time constant; the click lasts five of them
    static constexpr ParamSpec LEVEL = {"click_level", "Click level", "dB", -40.0f, 0.0f, -12.0f, false};

    Metronome() noexcept { level_.init(LEVEL); }
    /// Clicks or not (any thread); switching on starts a bar.
    void set_on(bool on) noexcept {
        if (on && !on_.load()) restart_.store(true, std::memory_order_release);
        on_.store(on, std::memory_order_relaxed);
    }
    bool on() const noexcept { return on_.load(std::memory_order_relaxed); }
    /// Starts a count-in of `bars` bars now (any thread).
    void count_in(int bars) noexcept { count_.store(bars * BEATS_PER_BAR, std::memory_order_release); }
    /// Drops a running count-in, so nothing starts (any thread).
    void cancel() noexcept { count_.store(-1, std::memory_order_release); }
    /// True while a count-in runs (any thread).
    bool counting() const noexcept { return left_.load(std::memory_order_relaxed) > 0 || count_.load(std::memory_order_relaxed) > 0; }
    /// Beats still to come in the count-in, the current one included (any thread).
    int beats_left() const noexcept { return left_.load(std::memory_order_relaxed); }
    /// The click's level in dB (any thread).
    Param& level() noexcept { return level_; }
    /// Adds the clicks to one block at `bpm`; true if a count-in ended in this block (its next downbeat started).
    bool process(float* buf, float bpm) noexcept;

private:
    Param level_;
    std::atomic<bool> on_{false}, restart_{false};
    std::atomic<int> count_{0}, left_{0}; // a new count-in's beats (-1: cancel); beats left in the running one
    double since_beat_ = 0.0;             // samples since the last beat
    int beat_ = 0;                        // the beat in the bar, 0 = the first
    bool counting_ = false;               // audio thread: a count-in's last beat is playing or done, its downbeat not yet
    float click_t_ = 1e9f;                // samples since the click started
    float click_hz_ = CLICK_HZ;
};

} // namespace spidola
