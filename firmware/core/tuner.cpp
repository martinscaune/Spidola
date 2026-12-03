// SPDX-License-Identifier: GPL-3.0-or-later
// YIN pitch detection and note naming.
#include "core/tuner.h"
#include <cmath>

namespace spidola {

/// Decimates, gates on level, then YIN: difference function, its cumulative mean normalisation, the first dip
/// below the threshold, and a parabola through that dip for a fractional period.
Tuner::Reading Tuner::detect(const float* x) noexcept {
    float energy = 0.0f;
    for (std::size_t i = 0; i < HALF; ++i) {
        half_[i] = 0.5f * (x[2 * i] + x[2 * i + 1]); // a pair average: a gentle low-pass before dropping every other sample
        energy += half_[i] * half_[i];
    }
    if (energy < GATE * GATE * float(HALF)) return {};
    constexpr std::size_t W = HALF - MAX_LAG; // samples compared at each lag
    float sum = 0.0f;
    cmnd_[0] = 1.0f;
    for (std::size_t lag = 1; lag <= MAX_LAG; ++lag) {
        float d = 0.0f;
        for (std::size_t j = 0; j < W; ++j) {
            const float e = half_[j] - half_[j + lag];
            d += e * e;
        }
        sum += d;
        cmnd_[lag] = sum > 0.0f ? d * float(lag) / sum : 1.0f;
    }
    std::size_t lag = MIN_LAG;
    while (lag <= MAX_LAG && cmnd_[lag] >= THRESHOLD) ++lag;
    if (lag > MAX_LAG) return {};
    while (lag < MAX_LAG && cmnd_[lag + 1] < cmnd_[lag]) ++lag; // down to the bottom of the dip
    // Refine at the full rate: a parabola through the raw difference at the three lags around twice the coarse
    // period. At high notes the decimated period is only ~24 samples and a parabola on it is off by ~2 cents.
    float period = float(lag);
    if (lag < MAX_LAG) {
        const float a = cmnd_[lag - 1], b = cmnd_[lag], c = cmnd_[lag + 1], den = a - 2.0f * b + c;
        if (den > 0.0f) period += 0.5f * (a - c) / den;
    }
    const std::size_t full = std::size_t(std::lround(2.0f * period));
    auto diff = [x](std::size_t l) {
        float d = 0.0f;
        for (std::size_t j = 0; j < FULL_W; ++j) d += (x[j] - x[j + l]) * (x[j] - x[j + l]);
        return d;
    };
    const float a = diff(full - 1), b = diff(full), c = diff(full + 1), den = a - 2.0f * b + c;
    float fine = float(full);
    if (den > 0.0f && b <= a && b <= c) fine += 0.5f * (a - c) / den;
    else fine = 2.0f * period; // the full-rate minimum is a neighbour: keep the coarse estimate
    return {SAMPLE_RATE / fine, 1.0f - cmnd_[lag]};
}

/// Rounds the pitch, in semitones from A4, to the nearest note.
Note nearest_note(float hz, float a4) noexcept {
    const float semis = 69.0f + 12.0f * std::log2(hz / a4);
    const int midi = int(std::lround(semis));
    return {midi, 100.0f * (semis - float(midi))};
}

/// Sharps, as tuners show them.
const char* note_name(int midi) noexcept {
    static constexpr const char* NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return NAMES[((midi % 12) + 12) % 12];
}

} // namespace spidola
