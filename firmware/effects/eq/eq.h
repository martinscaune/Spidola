// SPDX-License-Identifier: GPL-3.0-or-later
// EQ: a 7-band graphic equaliser on the classic pedal bands, 100 Hz to 6.4 kHz (±6 dB, fine steps), plus level.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::eq {

/// Seven one-octave peak filters in series; a band's coefficients are recomputed only when it moves.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"b100", "100 Hz", "dB", -6.0f, 6.0f, 0.0f, false},  {"b200", "200 Hz", "dB", -6.0f, 6.0f, 0.0f, false},
        {"b400", "400 Hz", "dB", -6.0f, 6.0f, 0.0f, false},  {"b800", "800 Hz", "dB", -6.0f, 6.0f, 0.0f, false},
        {"b1600", "1.6 kHz", "dB", -6.0f, 6.0f, 0.0f, false}, {"b3200", "3.2 kHz", "dB", -6.0f, 6.0f, 0.0f, false},
        {"b6400", "6.4 kHz", "dB", -6.0f, 6.0f, 0.0f, false}, {"level", "Level", "dB", -12.0f, 12.0f, 0.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"eq", "Graphic EQ", PARAMS, std::size(PARAMS), "Filter"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Updates moved bands, then runs every sample through the seven filters and the level.
    void process(float* buf) noexcept override {
        update(false);
        level_.to(spidola::db_to_gain(param(BANDS).next_block()));
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            float x = buf[i];
            for (spidola::Biquad& b : band_) x = b.run(x);
            buf[i] = x * level_.next();
        }
    }
    /// Empties the filters and sets every band straight to its position.
    void reset() noexcept override {
        for (spidola::Biquad& b : band_) b.clear();
        update(true);
        level_.jump(spidola::db_to_gain(param(BANDS).value()));
    }

private:
    static constexpr std::size_t BANDS = 7;
    static constexpr float HZ[BANDS] = {100.0f, 200.0f, 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f};
    static constexpr float Q = 1.41f; // one octave wide

    /// Redesigns each band whose smoothed gain moved by more than 0.01 dB (or all, when jumping).
    void update(bool all) noexcept {
        for (std::size_t b = 0; b < BANDS; ++b) {
            const float db = all ? param(b).value() : param(b).next_block();
            if (all || std::fabs(db - db_[b]) > 0.01f) {
                band_[b].peak(HZ[b], Q, db);
                db_[b] = db;
            }
        }
    }

    spidola::Biquad band_[BANDS];
    float db_[BANDS] = {};
    spidola::Ramp level_;
};

} // namespace fx::eq
