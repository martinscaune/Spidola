// SPDX-License-Identifier: GPL-3.0-or-later
// A minimal test helper: CHECK prints each failure, and main returns non-zero if any failed.
#pragma once
#include <cstdio>

namespace check {
inline int failures = 0;
} // namespace check

#define CHECK(cond, ...)                                                                            \
    do {                                                                                            \
        if (!(cond)) {                                                                              \
            ++check::failures;                                                                      \
            std::printf("FAIL %s:%d (%s): ", __FILE__, __LINE__, #cond);                            \
            std::printf(__VA_ARGS__);                                                               \
            std::printf("\n");                                                                      \
        }                                                                                           \
    } while (0)
