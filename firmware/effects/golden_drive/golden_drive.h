// SPDX-License-Identifier: GPL-3.0-or-later
// GoldenDrive: a model of the owner's two-op-amp overdrive with MOSFET clipping between the stages.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::golden_drive {

/// The circuit stage by stage, in volts, with each RC network as a one-pole filter:
/// gain stage (above ~1 kHz) → 10 kΩ/1 nF → MOSFET clip → ×4.9 stage → tone low-pass → volume.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"gain", "Gain", "%", 0.0f, 100.0f, 50.0f, false},
        {"tone", "Tone", "%", 0.0f, 100.0f, 50.0f, false},
        {"volume", "Volume", "dB", -40.0f, 12.0f, -24.0f, false}, // default ≈ unity at default gain
    };
    static constexpr spidola::EffectInfo INFO = {"golden_drive", "GoldenDrive", PARAMS, std::size(PARAMS), "Overdrive"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Runs one block through the circuit model; pot positions are ramped across the block.
    void process(float* buf) noexcept override {
        set_targets(false);
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            float v = buf[i] * spidola::VOLTS_FS;
            v = spidola::rail(v + fb1_.lp(gain_.next() * in1_.hp(v, A_HP1), rf_lp_.next()), RAIL);
            v = spidola::clip(rc_.lp(v, A_RC), V_CLIP);
            v = spidola::rail(v + fb2_.lp(GAIN2 * in2_.hp(v, A_HP2), A_LP2), RAIL);
            buf[i] = tone_.lp(v, tone_a_.next()) * volume_.next();
        }
    }
    /// Empties every filter and jumps the pots to their positions.
    void reset() noexcept override {
        in1_ = fb1_ = rc_ = in2_ = fb2_ = tone_ = spidola::OnePole{};
        set_targets(true);
    }

private:
    // Component values from the schematic.
    static constexpr float R_FIXED = 6.8e3f; // Ω: fixed part of the stage-1 feedback
    static constexpr float R_POT = 1.0e6f;   // Ω: gain pot (800k + 200k in the drawing)
    static constexpr float R_GND = 2.2e3f;   // Ω and 68 nF to ground: full gain only above ~1.06 kHz
    static constexpr float C_FB = 220e-12f;  // F: across the feedback, rolls off the top as gain rises
    static constexpr float V_CLIP = 1.5f;    // V: MOSFET clipping knee (simulator default threshold)
    static constexpr float RAIL = 4.0f;      // V: op-amp swing from the 4.5 V bias on 9 V
    static constexpr float GAIN2 = 150.0f / 39.0f; // stage 2: 1 + 150k/39k
    static constexpr float R_TONE = 1.0e3f, R_TONE_POT = 10.0e3f, C_TONE = 47e-9f; // tone: 1k + pot, 47 nF

    /// Sets the targets (or jumps to them) for gain, its feedback roll-off, tone and volume.
    void set_targets(bool jump) noexcept {
        const float g = jump ? param(0).value() : param(0).next_block();
        const float t = jump ? param(1).value() : param(1).next_block();
        const float db = jump ? param(2).value() : param(2).next_block();
        const float rf = R_FIXED + R_POT * spidola::audio_taper(g * 0.01f);
        const float tone_hz = 1.0f / (spidola::TWO_PI * (R_TONE + R_TONE_POT * (1.0f - t * 0.01f)) * C_TONE);
        const float targets[] = {rf / R_GND, spidola::lp_coef(1.0f / (spidola::TWO_PI * rf * C_FB)),
                                 spidola::lp_coef(tone_hz), spidola::db_to_gain(db) / spidola::VOLTS_FS};
        spidola::Ramp* ramps[] = {&gain_, &rf_lp_, &tone_a_, &volume_};
        for (int k = 0; k < 4; ++k) jump ? ramps[k]->jump(targets[k]) : ramps[k]->to(targets[k]);
    }

    const float A_HP1 = spidola::lp_coef(1.0f / (spidola::TWO_PI * R_GND * 68e-9f));
    const float A_RC = spidola::lp_coef(1.0f / (spidola::TWO_PI * 10e3f * 1e-9f));   // 10 kΩ, 1 nF: 15.9 kHz
    const float A_HP2 = spidola::lp_coef(1.0f / (spidola::TWO_PI * 39e3f * 100e-9f)); // 39 kΩ, 100 nF: 41 Hz
    const float A_LP2 = spidola::lp_coef(1.0f / (spidola::TWO_PI * 150e3f * 220e-12f)); // 150 kΩ, 220 pF: 4.8 kHz
    spidola::OnePole in1_, fb1_, rc_, in2_, fb2_, tone_;
    spidola::Ramp gain_, rf_lp_, tone_a_, volume_;
};

} // namespace fx::golden_drive
