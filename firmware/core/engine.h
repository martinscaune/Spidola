// SPDX-License-Identifier: GPL-3.0-or-later
// The chain engine: effect blocks in order, click-free bypass, the FX loop, the master volume, tempo and automation.
#pragma once
#include "core/automation.h"
#include "core/config.h"
#include "core/effect.h"
#include "core/param.h"
#include "core/registry.h"
#include <atomic>
#include <cstddef>

namespace spidola {

/// Runs up to MAX_SLOTS blocks in order, one BLOCK at a time.
class Engine {
public:
    static constexpr ParamSpec VOLUME = {"volume", "Volume", "dB", -60.0f, 6.0f, 0.0f, false};

    /// Uses `bytes` at `mem` for the slots' long buffers (SDRAM on the pedal), split evenly between slots.
    Engine(void* mem, std::size_t bytes) noexcept;
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// Loads a block into `slot` while audio is stopped. False if its buffers do not fit or it is a second FX loop.
    bool set_slot(std::size_t slot, const Entry& e) noexcept;
    /// Empties `slot` while audio is stopped.
    void clear_slot(std::size_t slot) noexcept;
    /// The block in `slot`, or nullptr.
    Effect* effect(std::size_t slot) noexcept { return slots_[slot].fx; }
    /// Bypasses or engages `slot` with a BYPASS_FADE_MS crossfade (any thread).
    void set_bypass(std::size_t slot, bool on) noexcept {
        slots_[slot].bypass.store(on, std::memory_order_relaxed);
    }
    /// True if `slot` is set to bypass (any thread).
    bool bypassed(std::size_t slot) const noexcept {
        return slots_[slot].bypass.load(std::memory_order_relaxed);
    }
    /// Master volume in dB; the bottom of the range mutes (set it from any thread).
    Param& volume() noexcept { return volume_; }
    /// The tempo in BPM, for synced knobs and LFOs (set it from any thread).
    Param& tempo() noexcept { return tempo_; }
    /// How knob `p` of `slot` is automated (set its fields from any thread; cleared when the slot changes).
    Automation& automation(std::size_t slot, std::size_t p) noexcept { return auto_[slot][p]; }
    /// Jumps the volume and every block's parameters to their targets, e.g. after loading a preset.
    void snap() noexcept;
    /// Processes one block (audio thread). `in` may equal `out`. The loop buffers are this block
    /// period's SEND/RETURN converter buffers, or nullptr where there is no hardware loop. `side`, if given, receives
    /// the stereo effects' side signal ((left − right) / 2), faded and scaled like the main output.
    void process(const float* in, float* out, const float* loop_ret, float* loop_send, float* side = nullptr) noexcept;

private:
    struct Slot {
        alignas(std::max_align_t) std::byte storage[SLOT_BYTES];
        Effect* fx = nullptr;
        bool loop = false;
        std::atomic<bool> bypass{false};
        float mix = 1.0f; // 1: effect fully in, 0: fully bypassed
        Arena mem;
    };
    Slot slots_[MAX_SLOTS];
    Param volume_, tempo_;
    Automation auto_[MAX_SLOTS][MAX_PARAMS];
    double beats_ = 0.0; // the beat clock: beats since start, for synced LFOs
    float gain_ = 1.0f;  // master gain at the end of the last block
    float dry_[BLOCK], side_tmp_[BLOCK];
};

} // namespace spidola
