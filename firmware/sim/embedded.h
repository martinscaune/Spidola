// SPDX-License-Identifier: GPL-3.0-or-later
// Files built into a program by sim/embed.cmake: fonts, and the presets the lab and plugin start with.
#pragma once
#include <cstddef>
#include <cstring>
#include <string>

namespace spidola::sim {

/// One file: its path relative to its folder, and its bytes (followed by a 0 that `size` leaves out).
struct Embedded {
    const char* name;
    const unsigned char* data;
    std::size_t size;
};

/// The file called `name` in a list, or null.
inline const Embedded* find(const Embedded* list, std::size_t n, const char* name) {
    for (std::size_t i = 0; i < n; ++i)
        if (std::strcmp(list[i].name, name) == 0) return &list[i];
    return nullptr;
}

/// A file's bytes as text; "" if it is missing.
inline std::string text(const Embedded* f) { return f != nullptr ? std::string(reinterpret_cast<const char*>(f->data), f->size) : std::string(); }

} // namespace spidola::sim
