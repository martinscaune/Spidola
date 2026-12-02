// SPDX-License-Identifier: GPL-3.0-or-later
// The FX loop block: sends the chain's signal out of SEND and continues with what comes back on RETURN.
#pragma once
#include "core/effect.h"
#include <iterator>

namespace spidola {

/// External pedals as a block anywhere in the chain; the engine connects it to the SEND/RETURN buffers.
class FxLoop final : public Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"return", "Return level", "dB", -24.0f, 12.0f, 0.0f, false},
    };
    static constexpr EffectInfo INFO = {"fx_loop", "FX Loop", PARAMS, std::size(PARAMS), "Utility"};

    FxLoop() noexcept : Effect(INFO) {}
    /// Points the block at this block period's converter buffers; nullptr means no hardware (pass through).
    void connect(const float* ret, float* send) noexcept {
        ret_ = ret;
        send_ = send;
    }
    void process(float* buf) noexcept override;
    /// Takes the return gain straight from the current level.
    void reset() noexcept override;

private:
    const float* ret_ = nullptr;
    float* send_ = nullptr;
    float gain_ = 1.0f; // return gain at the end of the last block
};

} // namespace spidola
