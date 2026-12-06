// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for every registered effect: finite and bounded output (and side signal, where stereo), bypass = identity, CPU per block.
#include "core/engine.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include "tests/check.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>

using namespace spidola;

namespace {

constexpr float LIMIT = 64.0f;   // linear, +36 dBFS: far above any sane output; catches runaway feedback
constexpr std::size_t SECONDS = 2; // s of audio per check
constexpr std::size_t BLOCKS = std::size_t(SAMPLE_RATE) * SECONDS / BLOCK;
constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block
constexpr float PI = 3.14159265f;

enum Sig { SILENCE, IMPULSE, SINE, NOISE, SQUARE, NUM_SIGS };
const char* const SIG_NAMES[] = {"silence", "impulse", "1 kHz sine", "noise", "square"};
enum Setting { DEFAULT, ALL_MIN, ALL_MAX, NUM_SETTINGS };
const char* const SETTING_NAMES[] = {"default", "all minimum", "all maximum"};

/// One block of test signal `s`; `n` counts samples since the start, `rng` is the noise state.
void make(Sig s, float* buf, std::size_t& n, std::uint32_t& rng) {
    for (std::size_t k = 0; k < BLOCK; ++k, ++n) {
        rng = rng * 1664525u + 1013904223u;
        const float t = float(n) / SAMPLE_RATE;
        buf[k] = s == IMPULSE ? (n == 0 ? 1.0f : 0.0f)
               : s == SINE    ? 0.5f * std::sin(2.0f * PI * 1000.0f * t)
               : s == NOISE   ? float(std::int32_t(rng)) / 2147483648.0f
               : s == SQUARE  ? (std::fmod(t * 100.0f, 1.0f) < 0.5f ? 1.0f : -1.0f)
                              : 0.0f;
    }
}

/// Sets every parameter of `fx` to its default, minimum or maximum, without smoothing.
void apply(Effect& fx, Setting set) {
    for (std::size_t p = 0; p < fx.info().num_params; ++p) {
        const ParamSpec& s = fx.param(p).spec();
        fx.param(p).set(set == ALL_MIN ? s.min : set == ALL_MAX ? s.max : s.def);
    }
    fx.snap();
}

/// Runs `blocks` blocks of `sig`. Returns the peak output, or -1 if any sample is not finite.
/// With `identity`, also checks that the output equals the input sample for sample (and the side signal is silent).
/// With `side`, the stereo side signal goes there and counts towards the peak; `side_peak` gets its own peak.
float run(Engine& e, Sig sig, std::size_t blocks, bool* identity = nullptr, float* side_peak = nullptr) {
    float in[BLOCK], out[BLOCK], side[BLOCK] = {}, peak = 0.0f;
    std::size_t n = 0;
    std::uint32_t rng = 1;
    for (std::size_t b = 0; b < blocks; ++b) {
        make(sig, in, n, rng);
        e.process(in, out, nullptr, nullptr, side_peak != nullptr ? side : nullptr);
        if (identity != nullptr && std::memcmp(in, out, sizeof(in)) != 0) *identity = false;
        for (std::size_t i = 0; i < BLOCK; ++i) {
            if (!std::isfinite(out[i]) || !std::isfinite(side[i])) return -1.0f;
            if (identity != nullptr && side[i] != 0.0f) *identity = false;
            peak = std::fmax(peak, std::fmax(std::fabs(out[i]), std::fabs(side[i])));
            if (side_peak != nullptr) *side_peak = std::fmax(*side_peak, std::fabs(side[i]));
        }
    }
    return peak;
}

/// Average and worst time per block over `blocks` blocks of noise, in µs on this PC.
void cpu(Engine& e, std::size_t blocks, double& avg_us, double& worst_us, bool stereo = false) {
    float in[BLOCK], out[BLOCK], side[BLOCK];
    std::size_t n = 0;
    std::uint32_t rng = 1;
    double total = 0.0;
    worst_us = 0.0;
    for (std::size_t b = 0; b < blocks; ++b) {
        make(NOISE, in, n, rng);
        const auto t0 = std::chrono::steady_clock::now();
        e.process(in, out, nullptr, nullptr, stereo ? side : nullptr);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        total += us;
        worst_us = us > worst_us ? us : worst_us;
    }
    avg_us = total / double(blocks);
}

} // namespace

/// Checks every registered effect (the FX loop has its own core test); the exit code is the failure count.
int main() {
    host::flush_denormals();
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    std::unique_ptr<std::byte[]> mem(new std::byte[bytes]);
    auto e = std::make_unique<Engine>(mem.get(), bytes);
    std::printf("%-12s %-28s %-34s\n", "effect", "checks", "CPU on this PC (not the pedal)");
    for (std::size_t i = 0; i < REGISTRY_SIZE; ++i) {
        const Entry& entry = REGISTRY[i];
        if (entry.loop) continue;
        const char* id = entry.info->id;
        const int before = check::failures;

        for (int set = 0; set < NUM_SETTINGS; ++set)
            for (int sig = 0; sig < NUM_SIGS; ++sig) {
                CHECK(e->set_slot(0, entry), "%s does not load", id);
                apply(*e->effect(0), Setting(set));
                const float peak = run(*e, Sig(sig), BLOCKS);
                CHECK(peak >= 0.0f, "%s: output not finite (%s, %s)", id, SIG_NAMES[sig], SETTING_NAMES[set]);
                CHECK(peak <= LIMIT, "%s: output %g exceeds %g (%s, %s)", id, double(peak), double(LIMIT),
                      SIG_NAMES[sig], SETTING_NAMES[set]);
            }

        float side_peak = 0.0f; // stereo: the side signal on a stereo platform (lab, plugin)
        for (int set = 0; set < NUM_SETTINGS; ++set)
            for (int sig = 0; sig < NUM_SIGS; ++sig) {
                e->set_slot(0, entry);
                apply(*e->effect(0), Setting(set));
                const float peak = run(*e, Sig(sig), BLOCKS, nullptr, &side_peak);
                CHECK(peak >= 0.0f && peak <= LIMIT, "%s in stereo: output or side signal not finite or above %g (%s, %s)", id,
                      double(LIMIT), SIG_NAMES[sig], SETTING_NAMES[set]);
            }
        const bool stereo = side_peak > 1e-4f;

        e->set_bypass(0, true);
        e->set_slot(0, entry);
        apply(*e->effect(0), ALL_MAX);
        bool identity = true;
        float bypass_side = 0.0f;
        run(*e, NOISE, BLOCKS, &identity, &bypass_side);
        CHECK(identity, "%s: bypass must pass the signal unchanged", id);
        e->set_bypass(0, false);

        e->set_slot(0, entry);
        double avg = 0.0, worst = 0.0, avg_st = 0.0, worst_st = 0.0;
        cpu(*e, BLOCKS, avg, worst);
        if (stereo) cpu(*e, BLOCKS, avg_st, worst_st, true);
        e->clear_slot(0);
        std::printf("%-12s %-28s %.3f µs/block avg (%.3f %% of %.0f µs), worst %.2f µs", id,
                    check::failures == before ? "finite, bounded, bypass ok" : "FAILED", avg, 100.0 * avg / BLOCK_US, BLOCK_US, worst);
        if (stereo) std::printf("; stereo %.3f µs", avg_st);
        std::printf("\n");
    }
    std::printf("effects: %s\n", check::failures == 0 ? "all passed" : "FAILED");
    return check::failures;
}
