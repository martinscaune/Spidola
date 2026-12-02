// SPDX-License-Identifier: GPL-3.0-or-later
// Small DSP helpers shared by the engine and the effects.
#pragma once
#include "core/config.h"
#include <cmath>
#include <cstddef>

namespace spidola {

/// Converts dB to a linear gain.
inline float db_to_gain(float db) noexcept { return std::pow(10.0f, db * 0.05f); }

/// Multiplies a block by a gain that moves linearly from `from` to `to`, so gain changes make no zipper noise.
inline void gain_ramp(float* buf, std::size_t n, float from, float to) noexcept {
    const float step = (to - from) / float(n);
    for (std::size_t i = 0; i < n; ++i) {
        from += step;
        buf[i] *= from;
    }
}

/// A value that moves linearly to a new target over one block, so per-block parameter steps never click.
struct Ramp {
    float value = 0.0f, step = 0.0f;
    /// Starts moving towards `target` over the next BLOCK samples.
    void to(float target) noexcept { step = (target - value) / float(BLOCK); }
    /// The next sample's value.
    float next() noexcept { return value += step; }
    /// Jumps to `v` without moving.
    void jump(float v) noexcept {
        value = v;
        step = 0.0f;
    }
};

constexpr float TWO_PI = 6.28318531f;

} // namespace spidola
