// SPDX-License-Identifier: GPL-3.0-or-later
// Gap-free preset switching: two engines, a crossfade, and spillover of delay and reverb tails.
#pragma once
#include "core/engine.h"
#include <atomic>

namespace spidola {

constexpr bool SPILLOVER = true;        // true: the old preset's tails ring out after a switch (C4); false: plain crossfade
constexpr float SWITCH_FADE_MS = 8.0f;  // ms: the crossfade, under C3's 10 ms and long enough not to click
constexpr float SPILL_MAX_S = 10.0f;    // s: the longest a tail rings on (a long reverb)
constexpr float SPILL_QUIET_DB = -90.0f; // dBFS: below this for SPILL_QUIET_MS, the tail has ended
constexpr float SPILL_QUIET_MS = 2000.0f; // ms: longer than any echo spacing in the library (Tape Echo, 800 ms)
constexpr float CUT_MS = 5.0f;          // ms: fade-out of a tail cut short by the next switch

/// The playing engine and a spare. The next preset loads into the spare while the playing one sounds on; swap()
/// then crossfades. With SPILLOVER the old chain's input fades out but its output rings on until it is quiet.
class ChainSwitch {
public:
    ChainSwitch(Engine& a, Engine& b) noexcept : e_{&a, &b} {}
    /// The engine the UI shows and edits: the one playing, or about to (UI thread).
    Engine& live() noexcept { return *e_[live_.load(std::memory_order_relaxed)]; }
    /// The engine the next preset loads into; use it only when spare_free() (UI thread).
    Engine& spare() noexcept { return *e_[1 - live_.load(std::memory_order_relaxed)]; }
    /// True when the spare is silent and the audio thread no longer touches it.
    bool spare_free() const noexcept { return !busy_.load(std::memory_order_acquire); }
    /// Asks the audio thread to fade out the spare's tail now, so the next preset can load (UI thread).
    void cut() noexcept { cut_.store(true, std::memory_order_relaxed); }
    /// Starts playing the spare: it becomes live() (UI thread, after loading it while spare_free()).
    void swap() noexcept;
    /// With audio stopped: makes the switch state match live() at once.
    void settle() noexcept;
    /// One block (audio thread). The FX loop buffers go to the live engine only.
    /// `side`, if given, receives the stereo side signal, crossfaded like the output.
    void process(const float* in, float* out, const float* loop_ret, float* loop_send, float* side = nullptr) noexcept;

private:
    Engine* e_[2];
    std::atomic<int> live_{0};           // UI's choice
    std::atomic<bool> swap_{false}, cut_{false}, busy_{false};
    int playing_ = 0;                    // audio thread: the engine at full level
    float x_ = 1.0f;                     // audio thread: crossfade position, 0 (old) → 1 (new)
    float tail_ = 1.0f;                  // audio thread: the old engine's output level while it is cut
    int quiet_ = 0, spill_ = 0;          // audio thread: blocks the tail has been quiet, blocks it has rung
    float in_[BLOCK], old_[BLOCK], old_side_[BLOCK];
};

} // namespace spidola
