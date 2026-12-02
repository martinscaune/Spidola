// SPDX-License-Identifier: GPL-3.0-or-later
// PC-only helpers shared by the simulator, the tests and the plugins.
#pragma once
#include <cstdint>
#if defined(__x86_64__) || defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace spidola::host {

/// Flushes denormals to zero on this thread, as the pedal's FPU does after boot.
inline void flush_denormals() noexcept {
#if defined(__x86_64__) || defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040); // FTZ and DAZ bits
#elif defined(__aarch64__)
    std::uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" : : "r"(fpcr | (std::uint64_t(1) << 24)));
#endif
}

} // namespace spidola::host
