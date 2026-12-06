// SPDX-License-Identifier: GPL-3.0-or-later
// Small DSP helpers shared by the engine and the effects.
#pragma once
#include "core/config.h"
#include "core/effect.h"
#include <cmath>
#include <cstddef>

namespace spidola {

/// Converts dB to a linear gain.
inline float db_to_gain(float db) noexcept { return std::pow(10.0f, db * 0.05f); }

/// Multiplies a block by a gain that moves linearly from `from` to `to`, so gain changes make no zipper noise.
inline void gain_ramp(float* buf, std::size_t n, float from, float to) noexcept {
    const float step = (to - from) / float(n);
    for (std::size_t i = 0; i < n; ++i) {
        from += step;
        buf[i] *= from;
    }
}

/// A value that moves linearly to a new target over one block, so per-block parameter steps never click.
struct Ramp {
    float value = 0.0f, step = 0.0f;
    /// Starts moving towards `target` over the next BLOCK samples.
    void to(float target) noexcept { step = (target - value) / float(BLOCK); }
    /// The next sample's value.
    float next() noexcept { return value += step; }
    /// Jumps to `v` without moving.
    void jump(float v) noexcept {
        value = v;
        step = 0.0f;
    }
};

constexpr float TWO_PI = 6.28318531f;

/// One-pole low-pass coefficient for a cut-off frequency in Hz.
inline float lp_coef(float hz) noexcept { return 1.0f - std::exp(-TWO_PI * hz / SAMPLE_RATE); }

/// One-pole filter: an RC low-pass, or the high-pass left over (x minus the low-pass).
struct OnePole {
    float s = 0.0f;
    /// Low-pass with coefficient `a` from lp_coef().
    float lp(float x, float a) noexcept { return s += a * (x - s); }
    /// High-pass with coefficient `a` from lp_coef().
    float hp(float x, float a) noexcept { return x - lp(x, a); }
};

/// An op-amp output running into its supply rails, `limit` volts from the bias point.
inline float rail(float v, float limit) noexcept { return limit * std::tanh(v / limit); }

/// A diode-style clipper that bends around `vt` volts: cheaper than tanh (one square root).
inline float clip(float v, float vt) noexcept { return v / std::sqrt(1.0f + (v * v) / (vt * vt)); }

/// A logarithmic ("A") pot: position 0..1 to the fraction of its resistance.
inline float audio_taper(float pos) noexcept { return (std::pow(10.0f, 2.0f * pos) - 1.0f) / 99.0f; }

/// A biquad filter (transposed direct form II) with the RBJ cookbook peak, high-shelf, low-pass and high-pass designs.
struct Biquad {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
    /// Filters one sample.
    float run(float x) noexcept {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    /// Peak/dip of `db` at `hz` with quality `q`.
    void peak(float hz, float q, float db) noexcept {
        const float A = std::pow(10.0f, db / 40.0f), w = TWO_PI * hz / SAMPLE_RATE, al = std::sin(w) / (2.0f * q);
        set(1.0f + al * A, -2.0f * std::cos(w), 1.0f - al * A, 1.0f + al / A, -2.0f * std::cos(w), 1.0f - al / A);
    }
    /// High shelf of `db` above `hz` (slope 1).
    void high_shelf(float hz, float db) noexcept {
        const float A = std::pow(10.0f, db / 40.0f), w = TWO_PI * hz / SAMPLE_RATE, c = std::cos(w);
        const float al = std::sin(w) / 2.0f * std::sqrt(2.0f), sq = 2.0f * std::sqrt(A) * al;
        set(A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
            (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
    /// Low pass at `hz` with quality `q` (0.7071: Butterworth; two in a row: Linkwitz-Riley).
    void lowpass(float hz, float q) noexcept {
        const float w = TWO_PI * hz / SAMPLE_RATE, c = std::cos(w), al = std::sin(w) / (2.0f * q);
        set((1.0f - c) / 2.0f, 1.0f - c, (1.0f - c) / 2.0f, 1.0f + al, -2.0f * c, 1.0f - al);
    }
    /// High pass at `hz` with quality `q`.
    void highpass(float hz, float q) noexcept {
        const float w = TWO_PI * hz / SAMPLE_RATE, c = std::cos(w), al = std::sin(w) / (2.0f * q);
        set((1.0f + c) / 2.0f, -(1.0f + c), (1.0f + c) / 2.0f, 1.0f + al, -2.0f * c, 1.0f - al);
    }
    /// Empties the filter state.
    void clear() noexcept { z1 = z2 = 0.0f; }

private:
    /// Normalises and stores the coefficients.
    void set(float nb0, float nb1, float nb2, float na0, float na1, float na2) noexcept {
        b0 = nb0 / na0, b1 = nb1 / na0, b2 = nb2 / na0, a1 = na1 / na0, a2 = na2 / na0;
    }
};

/// Starts a ramp towards `target`, or jumps there (from reset()).
inline void ramp(Ramp& r, float target, bool jump) noexcept { jump ? r.jump(target) : r.to(target); }

/// One-pole coefficient for a time constant in ms (envelopes, smoothing).
inline float time_coef(float ms) noexcept { return 1.0f - std::exp(-1000.0f / (ms * SAMPLE_RATE)); }

/// Unipolar LFO shapes for a phase 0..1.
inline float sine01(float p) noexcept { return 0.5f - 0.5f * std::cos(TWO_PI * p); }
inline float tri01(float p) noexcept { return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p; }

/// LFO phase accumulator; tick() advances by one sample and returns the phase 0..1.
struct Phase {
    float p = 0.0f;
    /// Advances by one sample at `hz`.
    float tick(float hz) noexcept {
        p += hz / SAMPLE_RATE;
        if (p >= 1.0f) p -= 1.0f;
        return p;
    }
};

/// A delay line in slot memory (power-of-two length) with linear-interpolated fractional reads.
struct DelayLine {
    float* buf = nullptr;
    std::size_t mask = 0, w = 0;
    /// Takes room for at least `samples` from the arena; false if it does not fit.
    bool init(Arena& mem, std::size_t samples) noexcept {
        std::size_t n = 1;
        while (n < samples + 2) n <<= 1;
        mask = n - 1;
        return (buf = mem.floats(n)) != nullptr;
    }
    /// Writes the next sample.
    void push(float x) noexcept {
        buf[w] = x;
        w = (w + 1) & mask;
    }
    /// The sample written `d` samples ago (d ≥ 1, fractional allowed).
    float read(float d) const noexcept {
        const float pos = float(w + mask + 1) - d;
        const std::size_t i = std::size_t(pos);
        const float f = pos - float(i);
        const float a = buf[i & mask], b = buf[(i + 1) & mask];
        return a + f * (b - a);
    }
    /// The sample written exactly `d` samples ago.
    float tap(std::size_t d) const noexcept { return buf[(w + mask + 1 - d) & mask]; }
    /// Empties the line.
    void clear() noexcept {
        for (std::size_t i = 0; buf != nullptr && i <= mask; ++i) buf[i] = 0.0f;
    }
};

/// Stereo width for a mono effect's wet signal: half the difference between it and a copy WIDEN_MS later, as the
/// side signal, so left and right hear the repeats or the reverb a little apart (the Haas effect).
struct Widener {
    static constexpr std::size_t D = std::size_t(11.0f * 0.001f * SAMPLE_RATE); // samples: 11 ms, decorrelates without an echo
    DelayLine line;
    /// Takes its line from the effect's memory.
    bool init(Arena& mem) noexcept { return line.init(mem, D); }
    /// The side signal for this wet sample.
    float side(float wet) noexcept {
        const float late = line.tap(D);
        line.push(wet);
        return 0.5f * (wet - late);
    }
};

/// First-order all-pass (one phaser stage); coefficient from allpass_coef().
struct AllPass1 {
    float z = 0.0f;
    /// One sample through the stage.
    float run(float x, float a) noexcept {
        const float y = a * x + z;
        z = x - a * y;
        return y;
    }
};
/// All-pass coefficient that puts the stage's 90° point at `hz`.
inline float allpass_coef(float hz) noexcept {
    const float t = std::tan(TWO_PI * 0.5f * std::fmin(hz, 0.45f * SAMPLE_RATE) / SAMPLE_RATE);
    return (t - 1.0f) / (t + 1.0f);
}

/// State-variable filter (trapezoidal, after A. Simper): low-, band- and high-pass at once, stable under modulation.
struct Svf {
    float s1 = 0.0f, s2 = 0.0f, lp = 0.0f, bp = 0.0f, hp = 0.0f;
    /// One sample with g = tan(pi f / fs) (see svf_g) and k = 1 / Q.
    void run(float x, float g, float k) noexcept {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        lp = v2, bp = v1, hp = x - k * v1 - v2;
    }
};
/// The SVF's frequency coefficient for `hz`.
inline float svf_g(float hz) noexcept { return std::tan(TWO_PI * 0.5f * std::fmin(hz, 0.45f * SAMPLE_RATE) / SAMPLE_RATE); }

/// Envelope follower: rises with `att`, falls with `rel` (coefficients from time_coef()).
struct Follower {
    float env = 0.0f;
    /// Follows |x| for one sample.
    float run(float x, float att, float rel) noexcept {
        const float a = std::fabs(x);
        env += (a > env ? att : rel) * (a - env);
        return env;
    }
};

/// A sharper clipper than clip(): silicon diodes to ground (two square roots).
inline float hard_clip(float v, float vt) noexcept {
    const float x = v / vt;
    return vt * x / std::sqrt(std::sqrt(1.0f + x * x * x * x));
}

/// Above `knee`, bends the signal smoothly towards `limit` without ever reaching it: a ceiling that never hard-clips.
inline float soft_ceiling(float v, float knee, float limit) noexcept {
    const float a = std::fabs(v);
    return a <= knee ? v : std::copysign(knee + (limit - knee) * std::tanh((a - knee) / (limit - knee)), v);
}

/// The output's safety limiter: turns down at once when a peak passes the ceiling, recovers over
/// OUT_RELEASE_MS, and a soft knee catches the very first sample. Nothing reaches 0 dBFS.
struct Limiter {
    float gain = 1.0f;
    const float ceiling = db_to_gain(OUT_CEILING_DB), rel = time_coef(OUT_RELEASE_MS);
    /// Limits one block in place.
    void process(float* buf) noexcept {
        for (std::size_t i = 0; i < BLOCK; ++i) {
            const float a = std::fabs(buf[i]) * gain;
            if (a > ceiling) gain *= ceiling / a;
            buf[i] = soft_ceiling(buf[i] * gain, ceiling, 1.0f);
            gain += rel * (1.0f - gain);
        }
    }
};

/// Codec full scale in volts peak (2 Vrms): the drive models work in circuit volts.
constexpr float VOLTS_FS = 2.83f;

} // namespace spidola
