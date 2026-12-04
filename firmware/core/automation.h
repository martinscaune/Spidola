// SPDX-License-Identifier: GPL-3.0-or-later
// Parameter automation: knobs synced to the tempo (note values) and LFO modulation, applied by the engine each block.
#pragma once
#include "core/config.h"
#include "core/param.h"
#include <atomic>
#include <cstdint>
#include <iterator>

namespace spidola {

constexpr ParamSpec TEMPO = {"tempo", "Tempo", "BPM", 40.0f, 300.0f, 120.0f, false}; // stored per preset (owner)
constexpr ParamSpec LFO_RATE = {"rate", "Rate", "Hz", 0.05f, 20.0f, 1.0f, true};    // a free LFO's speed: 20 s to 50 ms per cycle

/// A note value and its length in beats (quarter notes). "d" is dotted (×1.5), "t" triplet (×2/3).
struct Division {
    const char* name;
    float beats;
};
constexpr Division DIVISIONS[] = {
    {"1/1", 4.0f},     {"1/2d", 3.0f},  {"1/2", 2.0f},     {"1/2t", 4.0f / 3.0f}, {"1/4d", 1.5f},
    {"1/4", 1.0f},     {"1/4t", 2.0f / 3.0f}, {"1/8d", 0.75f}, {"1/8", 0.5f},     {"1/8t", 1.0f / 3.0f},
    {"1/16d", 0.375f}, {"1/16", 0.25f}, {"1/16t", 1.0f / 6.0f}, {"1/32", 0.125f}};
constexpr std::size_t NUM_DIVISIONS = std::size(DIVISIONS);
constexpr std::uint8_t QUARTER = 5; // index of "1/4" in DIVISIONS

/// LFO wave shapes, each 0..1 over one cycle.
enum Shape : std::uint8_t { SINE, TRIANGLE, RAMP, SQUARE, NUM_SHAPES };
constexpr const char* SHAPE_NAMES[NUM_SHAPES] = {"sine", "triangle", "ramp", "square"};

/// How one knob is driven besides by hand. Every field is its own atomic: the UI writes, the audio thread reads.
struct Automation {
    enum Mode : std::uint8_t { OFF, SYNC, LFO };
    std::atomic<std::uint8_t> mode{OFF};
    std::atomic<std::uint8_t> division{QUARTER}; // SYNC: the knob's note value; LFO with lfo_sync: one cycle
    std::atomic<std::uint8_t> shape{SINE};
    std::atomic<bool> lfo_sync{false};           // LFO: true = one cycle per `division`, false = `hz`
    std::atomic<float> hz{LFO_RATE.def};         // LFO: free rate
    std::atomic<float> lo{0.0f}, hi{0.0f};       // LFO: the range it sweeps, in the knob's units
    float phase = 0.0f;                          // audio thread: the free LFO's phase, 0..1

    /// Back to the knob alone (any thread).
    void off() noexcept { mode.store(OFF, std::memory_order_relaxed); }
};

/// A plain copy of an Automation's settings, for presets and screens.
struct AutoSettings {
    std::uint8_t mode = Automation::OFF, division = QUARTER, shape = SINE;
    bool lfo_sync = false;
    float hz = LFO_RATE.def, lo = 0.0f, hi = 0.0f;
};
/// Reads the settings (any thread).
AutoSettings settings(const Automation& a) noexcept;
/// Writes the settings, the mode last, so the audio thread never runs a half-written LFO (any thread).
void apply(Automation& a, const AutoSettings& s) noexcept;

/// True if a knob can follow the tempo: times in ms (one note value long) or rates in Hz (one cycle per note value).
bool syncable(const ParamSpec& s) noexcept;
/// The knob value a note value gives at `bpm`: ms for time knobs, Hz for rate knobs.
float synced_value(const ParamSpec& s, std::size_t division, float bpm) noexcept;
/// The nearest note value to a time or rate knob's value at `bpm`, for showing it beside the ms or Hz.
std::size_t nearest_division(const ParamSpec& s, float value, float bpm) noexcept;
/// The value automation `a` gives `spec` this block (audio thread); `beats` is the beat clock, `bpm` the tempo.
float automate(Automation& a, const ParamSpec& spec, double beats, float bpm) noexcept;

} // namespace spidola
