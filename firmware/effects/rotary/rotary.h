// SPDX-License-Identifier: GPL-3.0-or-later
// Rotary Speaker: a model of a rotating-speaker cabinet (Leslie 122 type): a spinning horn and drum, each with its own inertia.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::rotary {
using namespace spidola;

/// A tube preamp, then an 800 Hz crossover: highs to the horn, lows to the drum. Each rotor is a delay line whose
/// length follows the rotor's distance to the microphone (Doppler pitch wobble), a gain that follows where it points
/// (loud when facing the mic), and a second tap for the sound reflected off the cabinet, half a turn out of step. The
/// horn also turns darker when facing away. Slow/Fast changes the rotors' target speeds; each rotor speeds up and
/// slows down at its own rate (the light horn in about a second, the heavy drum in several), which is the sound of
/// the switch. Speeds and times are approximate published 122 figures, to be tuned by ear.
class Effect final : public spidola::Effect {
public:
    static constexpr ParamSpec PARAMS[] = {
        {"fast", "Slow/Fast", "%", 0.0f, 100.0f, 0.0f, false},
        {"drive", "Drive", "%", 0.0f, 100.0f, 20.0f, false},
        {"balance", "Drum/Horn", "%", 0.0f, 100.0f, 50.0f, false},
        {"ramp", "Ramp", "%", 25.0f, 400.0f, 100.0f, true},
        {"mix", "Mix", "%", 0.0f, 100.0f, 100.0f, false},
    };
    static constexpr EffectInfo INFO = {"rotary", "Rotary Speaker", PARAMS, std::size(PARAMS), "Rotary"};
    Effect() noexcept : spidola::Effect(INFO) {
        for (Biquad* b : {&lo_[0], &lo_[1]}) b->lowpass(CROSS_HZ, 0.7071f);
        for (Biquad* b : {&hi_[0], &hi_[1]}) b->highpass(CROSS_HZ, 0.7071f);
    }

    /// 10 ms of delay line per rotor.
    bool prepare(Arena& mem) noexcept override { return horn_.line.init(mem, LINE) && drum_.line.init(mem, LINE); }

    /// Preamp, crossover, both rotors, mix.
    void process(float* buf) noexcept override {
        const bool fast = knob(0, false) > 50.0f;
        const float k = 1.0f + 7.0f * knob(1, false) * 0.01f; // preamp gain into the tubes
        const float horn_share = knob(2, false) * 0.01f, ramp_scale = knob(3, false) * 0.01f;
        ramp(mix_, knob(4, false) * 0.01f, false);
        horn_.spin(fast ? HORN_FAST : HORN_SLOW, fast ? HORN_UP_S : HORN_DOWN_S, ramp_scale);
        drum_.spin(fast ? DRUM_FAST : DRUM_SLOW, fast ? DRUM_UP_S : DRUM_DOWN_S, ramp_scale);
        const float hg = 2.0f * horn_share, dg = 2.0f * (1.0f - horn_share), makeup = 1.0f / k; // unity for small signals
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float x = clip(buf[i] * k, 1.0f) * makeup;
            horn_.line.push(hi_[1].run(hi_[0].run(x)));
            drum_.line.push(lo_[1].run(lo_[0].run(x)));
            const float ch = horn_.turn(), cd = drum_.turn();
            const float h = horn_.hear(ch, horn_.tone, HORN_DOPPLER, HORN_AM, HORN_REFL, A_DARK, A_BRIGHT);
            const float d = drum_.hear(cd, drum_.tone, DRUM_DOPPLER, DRUM_AM, DRUM_REFL, 1.0f, 1.0f);
            const float m = mix_.next();
            buf[i] = (1.0f - m) * buf[i] + m * LEVEL * (hg * h + dg * d);
            if (side_ != nullptr) { // a second microphone on the far side of the cabinet: the rotors face it half a turn later
                const float h2 = horn_.hear(-ch, horn_.tone2, HORN_DOPPLER, HORN_AM, HORN_REFL, A_DARK, A_BRIGHT);
                const float d2 = drum_.hear(-cd, drum_.tone2, DRUM_DOPPLER, DRUM_AM, DRUM_REFL, 1.0f, 1.0f);
                side_[i] += m * LEVEL * 0.5f * (hg * (h - h2) + dg * (d - d2));
            }
        }
    }
    /// Empties the lines and filters; the rotors start at the knob's speed.
    void reset() noexcept override {
        horn_.line.clear(), drum_.line.clear();
        for (Biquad* b : {&lo_[0], &lo_[1], &hi_[0], &hi_[1]}) b->clear();
        const bool fast = knob(0, true) > 50.0f;
        horn_.hz = fast ? HORN_FAST : HORN_SLOW, drum_.hz = fast ? DRUM_FAST : DRUM_SLOW;
        horn_.tone = drum_.tone = horn_.tone2 = drum_.tone2 = 0.0f;
        mix_.jump(knob(4, true) * 0.01f);
    }
    /// The horn's speed in turns per second, for tests and readouts.
    float horn_hz() const noexcept { return horn_.hz; }
    /// The drum's speed in turns per second.
    float drum_hz() const noexcept { return drum_.hz; }

private:
    static constexpr float CROSS_HZ = 800.0f;                         // Hz: the 122's crossover
    static constexpr float HORN_SLOW = 0.83f, HORN_FAST = 6.7f;       // turns/s: chorale and tremolo (≈ 50 and 400 rpm)
    static constexpr float DRUM_SLOW = 0.67f, DRUM_FAST = 5.7f;       // turns/s (≈ 40 and 340 rpm)
    static constexpr float HORN_UP_S = 0.25f, HORN_DOWN_S = 0.45f;    // s: time constants; the horn is light
    static constexpr float DRUM_UP_S = 1.4f, DRUM_DOWN_S = 1.0f;      // s: the drum is heavy
    static constexpr float HORN_DOPPLER = 0.44e-3f * SAMPLE_RATE;     // samples: 15 cm horn radius / speed of sound
    static constexpr float DRUM_DOPPLER = 0.15e-3f * SAMPLE_RATE;     // samples: the baffle moves the sound less
    static constexpr float HORN_AM = 0.5f, DRUM_AM = 0.3f;            // level dip when facing away: −6 dB and −3 dB
    static constexpr float HORN_REFL = 0.3f, DRUM_REFL = 0.2f;        // level of the cabinet reflection
    static constexpr float REFL_DELAY = 1.3e-3f * SAMPLE_RATE;        // samples: the reflection's longer path
    static constexpr float BASE = 1.0e-3f * SAMPLE_RATE;              // samples: the delay when facing the mic
    static constexpr std::size_t LINE = 480;                          // samples: 10 ms, longer than any tap
    static constexpr float LEVEL = 1.0f;                              // overall level: unity loudness at the default balance
    const float A_DARK = lp_coef(2500.0f), A_BRIGHT = lp_coef(16000.0f); // the horn's tone facing away and facing the mic

    /// One rotor: its speed, its angle, its delay line and (for the horn) its tone filter.
    struct Rotor {
        DelayLine line;
        Phase angle;
        float hz = 0.0f, tone = 0.0f, tone2 = 0.0f; // speed; tone filter per microphone
        /// Moves the speed towards `target` for one block, with time constant `tau_s` scaled by `scale`.
        void spin(float target, float tau_s, float scale) noexcept {
            hz += (target - hz) * (1.0f - std::exp(-float(BLOCK) / (tau_s * scale * SAMPLE_RATE)));
        }
        /// Turns by one sample; the cosine of the angle to the microphone (1: facing it).
        float turn() noexcept { return std::cos(TWO_PI * angle.tick(hz)); }
        /// What a microphone hears at cosine `c`: the direct tap and the reflection, with Doppler, level and tone (low
        /// pass from `dark` facing away to `bright` facing the mic; 1 and 1: none) following the angle.
        float hear(float c, float& tone, float doppler, float am, float refl, float dark, float bright) const noexcept {
            const float face = 0.5f + 0.5f * c;
            const float direct = (1.0f - am * (1.0f - face)) * line.read(BASE + doppler * (1.0f - c));
            const float back = refl * (1.0f - am * face) * line.read(BASE + REFL_DELAY + doppler * (1.0f + c));
            return tone += (dark + (bright - dark) * face) * (direct + back - tone);
        }
    };

    Biquad lo_[2], hi_[2];
    Rotor horn_, drum_;
    Ramp mix_;
};

} // namespace fx::rotary
