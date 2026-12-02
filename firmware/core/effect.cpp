// SPDX-License-Identifier: GPL-3.0-or-later
// The slot memory arena.
#include "core/effect.h"

namespace spidola {

namespace {
constexpr std::size_t ALIGN = 32; // bytes: the Cortex-M7 cache line, so buffers never share a line
}

/// Returns `n` zeroed floats from the slot's memory, or nullptr when it is used up.
float* Arena::floats(std::size_t n) noexcept {
    const std::size_t start = (used_ + ALIGN - 1) & ~(ALIGN - 1);
    const std::size_t bytes = n * sizeof(float);
    if (base_ == nullptr || start + bytes > size_) return nullptr;
    used_ = start + bytes;
    float* p = reinterpret_cast<float*>(base_ + start);
    for (std::size_t i = 0; i < n; ++i) p[i] = 0.0f;
    return p;
}

} // namespace spidola
