// SPDX-License-Identifier: GPL-3.0-or-later
// The effect API: every effect is one class derived from Effect, in its own folder under effects/.
#pragma once
#include "core/config.h"
#include "core/param.h"
#include <cstddef>

namespace spidola {

/// Hands out zeroed memory for long buffers (delay lines, reverb tails); used only while preparing.
class Arena {
public:
    Arena() = default;
    /// Uses `bytes` of memory at `mem` (SDRAM on the pedal).
    Arena(void* mem, std::size_t bytes) noexcept : base_(static_cast<std::byte*>(mem)), size_(bytes) {}
    /// Returns `n` zeroed floats, or nullptr when this slot's memory is used up.
    float* floats(std::size_t n) noexcept;
    /// Bytes handed out so far.
    std::size_t used() const noexcept { return used_; }
    /// Forgets everything handed out, for the next effect in this slot.
    void reset() noexcept { used_ = 0; }

private:
    std::byte* base_ = nullptr;
    std::size_t size_ = 0, used_ = 0;
};

/// Static description of an effect.
struct EffectInfo {
    const char* id;          // the folder name, also the key in presets, e.g. "gain"
    const char* name;        // shown on the screen, e.g. "Gain"
    const ParamSpec* params; // its parameters, at most MAX_PARAMS
    std::size_t num_params;
    const char* category = ""; // menu group and colour, e.g. "Delay"; effects of one category are listed together
    bool hidden = false;     // true: a template for developers, not offered in menus
};

/// Base class of every effect block.
class Effect {
public:
    virtual ~Effect() = default;
    /// One-time setup before audio runs: take long buffers from `mem`. False if they do not fit.
    virtual bool prepare(Arena& mem) noexcept {
        (void)mem;
        return true;
    }
    /// Processes one block of BLOCK samples in place (audio thread: no heap, locks or I/O).
    virtual void process(float* buf) noexcept = 0;
    /// Clears the sound state (delay lines, filters) and recomputes values cached from the parameters.
    virtual void reset() noexcept {}

    /// The effect's description.
    const EffectInfo& info() const noexcept { return info_; }
    /// Parameter `i`, in the order of info().params.
    Param& param(std::size_t i) noexcept { return params_[i]; }
    /// Takes every parameter's target for the next block (the engine calls it).
    void latch() noexcept {
        for (std::size_t i = 0; i < info_.num_params; ++i) params_[i].latch();
    }
    /// Where a stereo effect adds its side signal ((left − right) / 2) for the next block; null on a mono platform such
    /// as the pedal, where stereo effects skip that work (the engine calls it).
    void set_side(float* side) noexcept { side_ = side; }
    /// Jumps every parameter to its target and resets the state to match (no ramp from old values).
    void snap() noexcept {
        for (std::size_t i = 0; i < info_.num_params; ++i) params_[i].snap();
        reset();
    }

protected:
    float* side_ = nullptr; // BLOCK samples to add the side signal to, or null
    /// Parameter `i` for this block: the smoothed end-of-block value, or the target itself when `jump` (reset).
    float knob(std::size_t i, bool jump) noexcept { return jump ? params_[i].value() : params_[i].next_block(); }
    /// Binds the description and sets every parameter to its default.
    explicit Effect(const EffectInfo& info) noexcept : info_(info) {
        for (std::size_t i = 0; i < info.num_params; ++i) params_[i].init(info.params[i]);
    }

private:
    const EffectInfo& info_;
    Param params_[MAX_PARAMS];
};

} // namespace spidola
