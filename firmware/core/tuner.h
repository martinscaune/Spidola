// SPDX-License-Identifier: GPL-3.0-or-later
// The tuner: the pitch of the dry input (YIN) and the nearest note. It runs outside the audio thread.
#pragma once
#include "core/config.h"
#include <cstddef>

namespace spidola {

constexpr float TUNER_A4_HZ = 440.0f;                    // Hz: standard concert pitch, the default reference
constexpr float TUNER_A4_MIN = 415.0f, TUNER_A4_MAX = 466.0f; // Hz: reference range, baroque to very high

/// Pitch detection with the YIN method (de Cheveigné and Kawahara, JASA 111(4), 2002) on 2× decimated input.
/// Finds 40 Hz (a bass's low E) to 1.4 kHz. Holds its buffers itself, so it allocates nothing.
class Tuner {
public:
    static constexpr std::size_t FRAME = 4096; // input samples per estimate: 85 ms, over 3 periods of 40 Hz
    /// One estimate: hz = 0 when the input is too quiet or not clearly periodic.
    struct Reading {
        float hz = 0.0f, clarity = 0.0f; // clarity 0..1: how periodic the signal is
    };
    /// The pitch of FRAME input samples, oldest first.
    Reading detect(const float* x) noexcept;

private:
    static constexpr float RATE = SAMPLE_RATE / 2.0f;         // Hz: after decimation
    static constexpr std::size_t HALF = FRAME / 2;
    static constexpr std::size_t MAX_LAG = 600, MIN_LAG = 17; // samples at RATE: 40 Hz and 1.4 kHz
    static constexpr std::size_t FULL_W = FRAME - 2 * MAX_LAG - 2; // samples compared in the full-rate refinement
    static constexpr float THRESHOLD = 0.15f;                 // YIN's absolute threshold on the normalised difference
    static constexpr float GATE = 0.001f;                     // RMS below −60 dBFS: no pitch
    float half_[HALF] = {}, cmnd_[MAX_LAG + 1] = {};
};

/// A note of the equal-tempered scale.
struct Note {
    int midi;    // MIDI number: 69 is A4
    float cents; // how far the pitch is from it, −50…+50
};
/// The nearest note to `hz` with A4 tuned to `a4` Hz.
Note nearest_note(float hz, float a4) noexcept;
/// The note's name without octave: "C", "C#", … "B".
const char* note_name(int midi) noexcept;

} // namespace spidola
