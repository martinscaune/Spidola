// SPDX-License-Identifier: GPL-3.0-or-later
// Rodent: a model of the ProCo RAT, the slow-op-amp distortion with hard diode clipping and a sweepable filter.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::rodent {
using namespace spidola;

/// LM308 stage whose two ground legs (560 Ω/4.7 µF, 47 Ω/2.2 µF) give up to ~67 dB above 1.5 kHz; the slow
/// op-amp's gain-bandwidth darkens it as gain rises. Then silicon diodes to ground and the RC "Filter" knob.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"distortion", "Distortion", "%", 0.0f, 100.0f, 50.0f, false},
        {"filter", "Filter", "%", 0.0f, 100.0f, 40.0f, false},
        {"volume", "Volume", "dB", -40.0f, 12.0f, -8.0f, false},
    };
    static constexpr EffectInfo INFO = {"rodent", "Rodent Distortion", PARAMS, std::size(PARAMS), "Distortion"};
    Effect() noexcept : spidola::Effect(INFO) {}

    /// Op-amp gain stage, rails, hard clip, filter, volume.
    void process(float* buf) noexcept override {
        update(false);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float v = buf[i] * VOLTS_FS;
            const float branch = lo_.next() * leg_lo_.hp(v, A_LO) + hi_.next() * leg_hi_.hp(v, A_HI);
            float x = rail(v + opamp_.lp(branch, a_opamp_.next()), RAIL);
            x = hard_clip(x, V_DIODE);
            buf[i] = filter_.lp(x, a_filter_.next()) * volume_.next();
        }
    }
    /// Empties the filters and jumps the knobs.
    void reset() noexcept override {
        leg_lo_ = leg_hi_ = opamp_ = filter_ = OnePole{};
        update(true);
    }

private:
    static constexpr float R_POT = 100e3f, C_FB = 100e-12f, GBW = 1.0e6f; // Hz: LM308 gain-bandwidth
    static constexpr float V_DIODE = 0.6f, RAIL = 4.0f;
    const float A_LO = lp_coef(60.0f), A_HI = lp_coef(1539.0f); // the two legs to ground

    /// Distortion sets the gain of both legs and the resulting bandwidth; Filter sweeps 32 kHz down to 475 Hz.
    void update(bool jump) noexcept {
        const float rf = 100.0f + R_POT * audio_taper(knob(0, jump) * 0.01f);
        const float bw = std::fmin(1.0f / (TWO_PI * rf * C_FB), GBW / (1.0f + rf / 47.0f));
        ramp(lo_, rf / 560.0f, jump);
        ramp(hi_, rf / 47.0f, jump);
        ramp(a_opamp_, lp_coef(std::fmin(bw, 20000.0f)), jump);
        ramp(a_filter_, lp_coef(1.0f / (TWO_PI * (1.5e3f + 100e3f * knob(1, jump) * 0.01f) * 3.3e-9f)), jump);
        ramp(volume_, db_to_gain(knob(2, jump)) / VOLTS_FS, jump);
    }
    OnePole leg_lo_, leg_hi_, opamp_, filter_;
    Ramp lo_, hi_, a_opamp_, a_filter_, volume_;
};

} // namespace fx::rodent
