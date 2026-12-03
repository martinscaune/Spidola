// SPDX-License-Identifier: GPL-3.0-or-later
// Volume leveler: brings any sound to the same loudness while you play, with the loudest peaks at 70 % of full scale.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace fx::leveler {
using namespace spidola;

/// Measures the loudness (RMS) and the recent peaks of the playing over Window seconds and glides the gain so the
/// loudness reaches TARGET_RMS, unless that would put the peaks above CEILING. It listens only while you play
/// (blocks within 20 dB of the playing's loudness, after EBU R128's gating), so pauses and hiss do not pull the
/// gain up. Cuts within a block, lifts at UP_DB_S. A soft knee above CEILING catches a sudden harder pick.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"window", "Window", "s", 1.0f, 10.0f, 3.0f, true},
        {"max_boost", "Max boost", "dB", 0.0f, 30.0f, 24.0f, false},
    };
    static constexpr EffectInfo INFO = {"leveler", "Volume Leveler", PARAMS, std::size(PARAMS), "Utility"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Measures this block, moves the gain towards its target, applies it, then the safety knee.
    void process(float* buf) noexcept override {
        float ms = 0.0f, pk = 0.0f;
        for (std::size_t i = 0; i < BLOCK; ++i) {
            ms += buf[i] * buf[i];
            pk = std::max(pk, std::fabs(buf[i]));
        }
        ms /= float(BLOCK);
        const float a = 1.0f - std::exp(-float(BLOCK) / (param(0).next_block() * SAMPLE_RATE));
        const float most = db_to_gain(param(1).next_block());
        float to = gain_;
        if (ms > FLOOR_MS && ms > loud_ms_ * REL_GATE) { // playing: learn, then aim
            loud_ms_ = loud_ms_ > 0.0f ? loud_ms_ + a * (ms - loud_ms_) : ms;
            peak_ = std::max(pk, peak_ * (1.0f - 0.5f * a)); // the peaks fade at half the speed of the loudness
            const float aim = std::clamp(std::min(std::sqrt(TARGET_MS / loud_ms_), CEILING / peak_), MIN_GAIN, most);
            to = aim < gain_ ? aim : std::min(aim, gain_ * UP_PER_BLOCK);
        }
        to = std::min(to, most); // Max boost turned down takes effect at once
        gain_ramp(buf, BLOCK, gain_, to);
        gain_ = to;
        for (std::size_t i = 0; i < BLOCK; ++i) { // above CEILING, bend smoothly towards LIMIT: never a hard clip
            const float v = std::fabs(buf[i]);
            if (v > CEILING) buf[i] = std::copysign(CEILING + (LIMIT - CEILING) * std::tanh((v - CEILING) / (LIMIT - CEILING)), buf[i]);
        }
    }
    /// Forgets the measurements and starts at 0 dB.
    void reset() noexcept override {
        gain_ = 1.0f;
        loud_ms_ = peak_ = 0.0f;
    }

private:
    static constexpr float CEILING = 0.7f;                // linear, −3.1 dBFS: where the loudest peaks go (owner)
    static constexpr float LIMIT = 0.9f;                  // linear, −0.9 dBFS: the knee's top; output never reaches 0 dBFS
    static inline const float TARGET_MS = db_to_gain(-23.0f) * db_to_gain(-23.0f); // −23 dBFS RMS: a clean guitar (crest ≈ 20 dB) peaks near CEILING
    static inline const float FLOOR_MS = db_to_gain(-70.0f) * db_to_gain(-70.0f);  // below −70 dBFS RMS: never playing
    static inline const float REL_GATE = db_to_gain(-20.0f) * db_to_gain(-20.0f);  // blocks 20 dB under the loudness: a pause
    static inline const float MIN_GAIN = db_to_gain(-40.0f);                       // the most it turns down
    static constexpr float UP_DB_S = 6.0f;                                         // dB/s: how fast it lifts, so it never pumps
    static inline const float UP_PER_BLOCK = db_to_gain(UP_DB_S * float(BLOCK) / SAMPLE_RATE);

    float gain_ = 1.0f, loud_ms_ = 0.0f, peak_ = 0.0f;
};

} // namespace fx::leveler
