// SPDX-License-Identifier: GPL-3.0-or-later
// The list of all blocks. It is generated from effects/CMakeLists.txt, the one place effects are registered.
#pragma once
#include "core/config.h"
#include "core/effect.h"
#include <cstddef>
#include <new>

namespace spidola {

/// How to build one kind of block in a slot's fixed storage.
struct Entry {
    const EffectInfo* info;
    Effect* (*create)(void* mem); // constructs the block in a SLOT_BYTES buffer
    bool loop;                    // true only for the FX loop block, which the engine wires to SEND/RETURN
};

/// The entry for block class T, which declares `static constexpr EffectInfo INFO`.
template <class T> constexpr Entry entry(bool loop = false) noexcept {
    static_assert(sizeof(T) <= SLOT_BYTES, "effect object too large: move buffers into the arena");
    static_assert(alignof(T) <= alignof(std::max_align_t), "over-aligned effect object");
    return {&T::INFO, [](void* mem) -> Effect* { return new (mem) T(); }, loop};
}

/// All registered blocks, the FX loop first.
extern const Entry REGISTRY[];
/// Number of entries in REGISTRY.
extern const std::size_t REGISTRY_SIZE;
/// The entry with this id, or nullptr.
const Entry* find_effect(const char* id) noexcept;

} // namespace spidola
