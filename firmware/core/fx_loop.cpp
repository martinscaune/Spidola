// SPDX-License-Identifier: GPL-3.0-or-later
// The FX loop block.
#include "core/fx_loop.h"
#include "core/dsp.h"

namespace spidola {

/// Copies the signal to SEND, replaces it with RETURN and applies the return level.
void FxLoop::process(float* buf) noexcept {
    if (send_ != nullptr)
        for (std::size_t i = 0; i < BLOCK; ++i) send_[i] = buf[i];
    if (ret_ != nullptr)
        for (std::size_t i = 0; i < BLOCK; ++i) buf[i] = ret_[i];
    const float to = db_to_gain(param(0).next_block());
    gain_ramp(buf, BLOCK, gain_, to);
    gain_ = to;
}

/// Takes the return gain straight from the current level.
void FxLoop::reset() noexcept { gain_ = db_to_gain(param(0).value()); }

} // namespace spidola
