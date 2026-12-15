// SPDX-License-Identifier: GPL-3.0-or-later
// The modelled amp and the cabinet: filters and two soft-clipping stages fitted to a capture (tools/fit_amp.py), far
// cheaper than a neural model. Both sit after the chain beside the neural amp, outside the presets.
#pragma once
#include "core/config.h"
#include "core/dsp.h"
#include "core/param.h"
#include <atomic>
#include <cmath>
#include <cstddef>

namespace spidola {

constexpr std::size_t CAB_IR_MAX = 2048; // samples: 43 ms of cabinet impulse response, where nearly all of a cab's sound is
constexpr float AMP_SWITCH_MS = 10.0f;   // ms: the modelled amp and the cabinet fade in and out this fast, so they never click

/// A peak or dip filter: centre frequency, quality, gain.
struct Band {
    float hz, q, db;
};

/// A fitted amp: an input high-pass and voicing, a first soft stage (preamp), the tone stack, a second stage (power
/// amp). Each stage is tanh(d (x + b)) shifted and scaled so a small signal passes at gain 1: `d` sets how early it
/// bends, `b` how lopsided it is.
struct AmpVoicing {
    const char* name;
    float hp_hz;   // input coupling high-pass
    Band pre[2];   // before the first stage
    float d1, b1;  // first stage
    Band mid[2];   // between the stages
    float d2, b2;  // second stage
    float out_db;  // to the capture's level
};

/// A fitted or designed cabinet: a resonant high-pass (the speaker's low end), four bands, a two-pole low-pass
/// used twice (the speaker's top end), and a level.
struct CabVoicing {
    const char* name;
    float hp_hz, hp_q;
    Band bands[4];
    float lp_hz, lp_q;
    float out_db;
};

/// Fitted to "Dumble Steel SS Clean Full.nam", a full-rig capture (amp, cab and mic) from TONE3000: run tools/fit_amp.py.
constexpr AmpVoicing STEEL_CLEAN = {"Steel Clean", 11.9803f, {{101.415f, 0.370216f, 5.49868f}, {2858.42f, 1.62019f, 11.1848f}}, 2.0403f, 0.00944282f, {{193.146f, 0.358709f, -3.64151f}, {1973.01f, 0.439419f, 14.9813f}}, 0.112662f, 0.343072f, -6.62768f};
/// The cabinet of the same capture, fitted with it.
constexpr CabVoicing STEEL_CAB = {"Steel 1x12", 168.311f, 1.29039f, {{485.646f, 5.01464f, 1.01368f}, {118.222f, 1.28372f, 3.86897f}, {1783.68f, 3.62607f, -3.82018f}, {260.164f, 0.379539f, 19.1441f}}, 5292.72f, 2.23028f, -6.62767f};

/// One soft stage with a small-signal gain of 1.
inline float stage(float x, float d, float b) noexcept {
    const float t = std::tanh(d * b);
    return (std::tanh(d * (x + b)) - t) / (d * (1.0f - t * t));
}

/// Switches a processed signal in and out over AMP_SWITCH_MS.
struct Fade {
    float wet = 0.0f;
    /// The next sample's share of the processed signal.
    float next(bool on) noexcept {
        constexpr float step = 1000.0f / (AMP_SWITCH_MS * SAMPLE_RATE);
        return wet = on ? std::fmin(1.0f, wet + step) : std::fmax(0.0f, wet - step);
    }
};

/// The modelled amp: one voicing, with an input gain (drive) and an output level. Knobs and on/off from any thread.
class TubeAmp {
public:
    static constexpr ParamSpec INPUT = {"input", "Input", "dB", -24.0f, 24.0f, 0.0f, false};
    static constexpr ParamSpec LEVEL = {"level", "Level", "dB", -24.0f, 24.0f, 0.0f, false};

    explicit TubeAmp(const AmpVoicing& v = STEEL_CLEAN) noexcept : v_(v) {
        input_.init(INPUT);
        level_.init(LEVEL);
        hp_.highpass(v.hp_hz, 0.7071f);
        for (int k = 0; k < 2; ++k) pre_[k].peak(v.pre[k].hz, v.pre[k].q, v.pre[k].db), mid_[k].peak(v.mid[k].hz, v.mid[k].q, v.mid[k].db);
    }
    Param& input() noexcept { return input_; }
    Param& level() noexcept { return level_; }
    const AmpVoicing& voicing() const noexcept { return v_; }
    void set_on(bool on) noexcept { on_.store(on, std::memory_order_relaxed); }
    bool on() const noexcept { return on_.load(std::memory_order_relaxed); }

    /// One block in place (audio thread); no work while off.
    void process(float* buf) noexcept {
        input_.latch();
        level_.latch();
        in_.to(db_to_gain(input_.next_block()));
        out_.to(db_to_gain(level_.next_block() + v_.out_db));
        const bool want = on();
        if (!want && fade_.wet == 0.0f) {
            in_.jump(in_.value + in_.step * float(BLOCK)), out_.jump(out_.value + out_.step * float(BLOCK));
            return;
        }
        for (std::size_t i = 0; i < BLOCK; ++i) {
            float x = hp_.run(buf[i] * in_.next());
            x = stage(pre_[1].run(pre_[0].run(x)), v_.d1, v_.b1);
            x = stage(mid_[1].run(mid_[0].run(x)), v_.d2, v_.b2) * out_.next();
            buf[i] += fade_.next(want) * (x - buf[i]);
        }
    }

private:
    const AmpVoicing& v_;
    Param input_, level_;
    std::atomic<bool> on_{false};
    Biquad hp_, pre_[2], mid_[2];
    Ramp in_{1.0f, 0.0f}, out_{1.0f, 0.0f};
    Fade fade_;
};

/// A cabinet impulse response handed to the audio thread: `n` taps, n ≤ CAB_IR_MAX, kept alive by the caller.
struct CabIr {
    const float* taps;
    std::size_t n;
};

/// The cabinet: a built-in voicing, or an impulse response (a recorded cabinet) when one is loaded. On/off from any thread.
class Cabinet {
public:
    static constexpr ParamSpec LEVEL = {"level", "Level", "dB", -24.0f, 24.0f, 0.0f, false};

    explicit Cabinet(const CabVoicing& v = STEEL_CAB) noexcept : v_(v) {
        level_.init(LEVEL);
        hp_.highpass(v.hp_hz, v.hp_q);
        for (int k = 0; k < 4; ++k) bands_[k].peak(v.bands[k].hz, v.bands[k].q, v.bands[k].db);
        lp_[0].lowpass(v.lp_hz, v.lp_q);
        lp_[1] = lp_[0];
    }
    Param& level() noexcept { return level_; }
    const CabVoicing& voicing() const noexcept { return v_; }
    void set_on(bool on) noexcept { on_.store(on, std::memory_order_relaxed); }
    bool on() const noexcept { return on_.load(std::memory_order_relaxed); }
    /// Plays an impulse response instead of the built-in voicing (nullptr: back to the voicing); taken at the next block.
    void use_ir(const CabIr* ir) noexcept { next_.store(ir, std::memory_order_release); }

    /// One block in place (audio thread); no work while off. A new impulse response fades through the dry sound.
    void process(float* buf) noexcept {
        const CabIr* ir = next_.load(std::memory_order_acquire);
        if (ir != ir_ && fade_.wet == 0.0f) { // swapped only while silent, with an empty history
            ir_ = ir;
            for (float& h : hist_) h = 0.0f;
        }
        level_.latch();
        out_.to(db_to_gain(level_.next_block() + (ir_ == nullptr ? v_.out_db : 0.0f)));
        const bool want = on() && ir == ir_;
        float* x = hist_ + CAB_IR_MAX - 1; // this block's input, after the last CAB_IR_MAX - 1 samples
        for (std::size_t i = 0; i < BLOCK; ++i) x[i] = buf[i];
        if (!want && fade_.wet == 0.0f) {
            out_.jump(out_.value + out_.step * float(BLOCK));
            shift();
            return;
        }
        float y[BLOCK] = {};
        if (ir_ != nullptr) { // tap by tap over the whole block: the inner loop vectorises (one sum per tap would not)
            for (std::size_t k = 0; k < ir_->n; ++k) {
                const float h = ir_->taps[k];
                const float* xk = x - k;
                for (std::size_t i = 0; i < BLOCK; ++i) y[i] += h * xk[i];
            }
        } else {
            for (std::size_t i = 0; i < BLOCK; ++i) {
                float v = hp_.run(x[i]);
                for (Biquad& b : bands_) v = b.run(v);
                y[i] = lp_[1].run(lp_[0].run(v));
            }
        }
        for (std::size_t i = 0; i < BLOCK; ++i) buf[i] += fade_.next(want) * (y[i] * out_.next() - buf[i]);
        shift();
    }

private:
    /// Keeps the last CAB_IR_MAX - 1 input samples at the start of the history.
    void shift() noexcept {
        for (std::size_t i = 0; i + 1 < CAB_IR_MAX; ++i) hist_[i] = hist_[i + BLOCK];
    }

    const CabVoicing& v_;
    Param level_;
    std::atomic<bool> on_{false};
    std::atomic<const CabIr*> next_{nullptr};
    const CabIr* ir_ = nullptr;
    Biquad hp_, bands_[4], lp_[2];
    Ramp out_{1.0f, 0.0f};
    Fade fade_;
    float hist_[CAB_IR_MAX - 1 + BLOCK] = {};
};

} // namespace spidola
