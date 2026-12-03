// SPDX-License-Identifier: GPL-3.0-or-later
// Level: a clean volume change of ±24 dB, and the reference effect: copy this folder to start a new one (docs/firmware.md).
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::gain {

/// Changes the level by up to ±24 dB, ramped per block so knob moves make no zipper noise.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"level", "Level", "dB", -24.0f, 24.0f, 0.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"gain", "Level", PARAMS, std::size(PARAMS), "Utility"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Applies the level, ramping from the last block's gain.
    void process(float* buf) noexcept override {
        const float to = spidola::db_to_gain(param(0).next_block());
        spidola::gain_ramp(buf, spidola::BLOCK, gain_, to);
        gain_ = to;
    }
    /// Takes the gain straight from the current level.
    void reset() noexcept override { gain_ = spidola::db_to_gain(param(0).value()); }

private:
    float gain_ = 1.0f; // linear gain at the end of the last block
};

} // namespace fx::gain
