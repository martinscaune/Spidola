// SPDX-License-Identifier: GPL-3.0-or-later
// Centaur: a light model of the Klon Centaur circuit (as analysed by ElectroSmash): a clean path blended
// with a germanium-clipped drive path, summed on an 18 V stage, then a treble control.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::centaur {

/// Gain turns the drive path up and the clean path down together, as the dual-gang gain pot does.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"gain", "Gain", "%", 0.0f, 100.0f, 30.0f, false},
        {"treble", "Treble", "%", 0.0f, 100.0f, 50.0f, false},
        {"output", "Output", "dB", -40.0f, 12.0f, -20.0f, false}, // default ≈ unity at default gain
    };
    static constexpr spidola::EffectInfo INFO = {"centaur", "Transparent Drive", PARAMS, std::size(PARAMS), "Overdrive"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Runs one block: both paths, the summing stage, the treble shelf and the output level.
    void process(float* buf) noexcept override {
        set_targets(false);
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            const float v = buf[i] * spidola::VOLTS_FS;
            const float drive = spidola::rail(drive_.next() * drive_hp_.hp(v, A_DRIVE_HP), RAIL_9V);
            const float clipped = spidola::clip(drive, V_GE);
            const float clean = clean_.next() * clean_hp_.hp(v, A_CLEAN_HP);
            const float sum = spidola::rail(clean + SUM_GAIN * clipped, RAIL_18V);
            buf[i] = treble_.run(sum_lp_.lp(sum, A_SUM_LP)) * output_.next();
        }
    }
    /// Empties the filters and jumps the pots to their positions.
    void reset() noexcept override {
        drive_hp_ = clean_hp_ = sum_lp_ = spidola::OnePole{};
        treble_.clear();
        set_targets(true);
    }

private:
    static constexpr float MAX_GAIN = 50.0f;   // drive stage: 1 + 100k pot over ~2 kΩ
    static constexpr float V_GE = 0.3f;        // V: 1N34A germanium diode knee
    static constexpr float RAIL_9V = 4.0f;     // V: drive op-amp swing on 9 V
    static constexpr float RAIL_18V = 8.0f;    // V: summing op-amp swing on the 18 V charge-pump rails
    static constexpr float SUM_GAIN = 392.0f / 47.0f; // summing amp: 392 kΩ over the 47 kΩ from the diodes
    static constexpr float TREBLE_HZ = 1000.0f, TREBLE_DB = 12.0f; // treble control: ±12 dB shelf

    /// Sets the targets (or jumps to them) for both paths, the treble shelf and the output level.
    void set_targets(bool jump) noexcept {
        const float g = (jump ? param(0).value() : param(0).next_block()) * 0.01f;
        const float t = (jump ? param(1).value() : param(1).next_block()) * 0.01f;
        const float db = jump ? param(2).value() : param(2).next_block();
        const float d = 1.0f + (MAX_GAIN - 1.0f) * spidola::audio_taper(g), c = 1.5f * (1.0f - 0.75f * g);
        const float o = spidola::db_to_gain(db) / spidola::VOLTS_FS;
        if (jump) {
            drive_.jump(d), clean_.jump(c), output_.jump(o);
        } else {
            drive_.to(d), clean_.to(c), output_.to(o);
        }
        if (jump || std::fabs(t - treble_pos_) > 0.001f) treble_.high_shelf(TREBLE_HZ, TREBLE_DB * (2.0f * t - 1.0f));
        treble_pos_ = t;
    }

    const float A_DRIVE_HP = spidola::lp_coef(160.0f); // 0.1 µF into 10 kΩ: the drive path's bass cut
    const float A_CLEAN_HP = spidola::lp_coef(80.0f);  // the clean path keeps more lows
    const float A_SUM_LP = spidola::lp_coef(6000.0f);  // overall top roll-off after summing
    spidola::OnePole drive_hp_, clean_hp_, sum_lp_;
    spidola::Biquad treble_;
    spidola::Ramp drive_, clean_, output_;
    float treble_pos_ = -1.0f;
};

} // namespace fx::centaur
