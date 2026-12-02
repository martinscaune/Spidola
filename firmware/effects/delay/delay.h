// SPDX-License-Identifier: GPL-3.0-or-later
// Delay: echoes with feedback, up to one second, the delay line in the slot's SDRAM.
#pragma once
#include "core/dsp.h"
#include "core/effect.h"
#include <iterator>

namespace fx::delay {

/// A single delay line with feedback; turning the time knob glides the pitch like a tape delay.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"time", "Time", "ms", 20.0f, 1000.0f, 350.0f, true},
        {"feedback", "Feedback", "%", 0.0f, 90.0f, 35.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 30.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"delay", "Delay", PARAMS, std::size(PARAMS)};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Takes the delay line from the slot's memory.
    bool prepare(spidola::Arena& mem) noexcept override {
        line_ = mem.floats(SIZE);
        return line_ != nullptr;
    }
    /// Reads the echo with linear interpolation, writes input plus feedback, adds the echo to the dry signal.
    void process(float* buf) noexcept override {
        feedback_.to(param(1).next_block() * 0.01f);
        mix_.to(param(2).next_block() * 0.01f);
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            const float d = param(0).next() * 0.001f * spidola::SAMPLE_RATE; // samples, smoothed per sample
            const float pos = float(write_) - d + float(SIZE);
            const std::size_t a = std::size_t(pos) & MASK;
            const float frac = pos - float(std::size_t(pos));
            const float echo = line_[a] + frac * (line_[(a + 1) & MASK] - line_[a]);
            line_[write_] = buf[i] + feedback_.next() * echo;
            write_ = (write_ + 1) & MASK;
            buf[i] += mix_.next() * echo;
        }
    }
    /// Empties the delay line and takes feedback and mix straight from their parameters.
    void reset() noexcept override {
        for (std::size_t i = 0; line_ != nullptr && i < SIZE; ++i) line_[i] = 0.0f;
        feedback_.jump(param(1).value() * 0.01f);
        mix_.jump(param(2).value() * 0.01f);
    }

private:
    static constexpr std::size_t SIZE = 65536; // samples: a power of two above 1 s at 48 kHz (256 KB)
    static constexpr std::size_t MASK = SIZE - 1;

    float* line_ = nullptr;
    std::size_t write_ = 0;
    spidola::Ramp feedback_, mix_;
};

} // namespace fx::delay
