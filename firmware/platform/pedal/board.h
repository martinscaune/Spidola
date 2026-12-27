// SPDX-License-Identifier: GPL-3.0-or-later
// What the pedal's hardware offers the rest of the firmware.
#pragma once
#include "lfs.h"
#include <cstdint>

namespace board {

/// Starts the crystal and the PLLs: 480 MHz CPU, 100 MHz SDRAM, 48 kHz audio. False on an old chip
/// or a dead crystal.
bool init_clocks() noexcept;
/// Sets the memory protection, starts the SDRAM and the caches.
bool init_memory() noexcept;
/// Writes and reads back the whole SDRAM, then clears it; false on the first wrong word.
bool test_sdram() noexcept;
/// Starts the QSPI flash; false if the chip does not answer with its ID.
bool init_flash() noexcept;
/// The flash as littlefs sees it, for LfsPresets.
lfs_config flash_config() noexcept;
/// Starts the codec's clocks and the audio interrupt, which calls audio_block() every BLOCK
/// samples.
bool start_audio() noexcept;
/// One block of audio (interrupt: no heap, locks or I/O); defined in main.cpp.
void audio_block(const float* in, float* out, const float* loop_ret, float* loop_send) noexcept;
/// The audio stopped with an error: bypasses the pedal for good; defined in main.cpp.
[[noreturn]] void audio_failed() noexcept;

} // namespace board
