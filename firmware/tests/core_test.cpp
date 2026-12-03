// SPDX-License-Identifier: GPL-3.0-or-later
// Tests for the core: parameter smoothing, the arena, the engine, bypass crossfades, the FX loop, the registry, the looper, the tuner.
#include "core/engine.h"
#include "core/looper.h"
#include "core/tuner.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include "tests/check.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

using namespace spidola;

namespace {

constexpr float PI = 3.14159265f;
constexpr ParamSpec UNIT = {"x", "X", "", 0.0f, 1.0f, 0.0f, false};

/// A 100 Hz sine of amplitude 0.25, sample `n`.
float sine(std::size_t n) { return 0.25f * std::sin(2.0f * PI * 100.0f * float(n) / SAMPLE_RATE); }

/// Smoothing reaches the target, clamps to the range, and the per-block form matches the per-sample one.
void test_param() {
    Param a, b;
    a.init(UNIT);
    b.init(UNIT);
    a.set(5.0f);
    CHECK(a.get() == 1.0f, "set() must clamp to the range, got %g", double(a.get()));
    b.set(1.0f);
    a.latch();
    b.latch();
    const std::size_t blocks = std::size_t(5.0f * PARAM_SMOOTH_MS * 0.001f * SAMPLE_RATE) / BLOCK;
    for (std::size_t i = 0; i < blocks; ++i) {
        for (std::size_t k = 0; k < BLOCK; ++k) a.next();
        b.next_block();
    }
    CHECK(a.value() > 0.99f, "5 time constants should reach 99 %%, got %g", double(a.value()));
    CHECK(std::fabs(a.value() - b.value()) < 1e-4f, "per-block %g vs per-sample %g", double(b.value()), double(a.value()));
}

/// The arena hands out aligned, zeroed memory and refuses what does not fit.
void test_arena() {
    alignas(64) static std::byte mem[1024];
    std::memset(mem, 0xff, sizeof(mem));
    Arena a(mem, sizeof(mem));
    float* p = a.floats(10);
    CHECK(p != nullptr && reinterpret_cast<std::uintptr_t>(p) % 32 == 0, "aligned allocation");
    CHECK(p != nullptr && p[0] == 0.0f && p[9] == 0.0f, "allocations must be zeroed");
    CHECK(a.floats(1000) == nullptr, "an allocation larger than the arena must fail");
    a.reset();
    CHECK(a.used() == 0, "reset() must free everything");
}

/// An empty chain is an exact identity; the volume scales and mutes.
void test_engine(Engine& e) {
    float in[BLOCK], out[BLOCK];
    bool same = true;
    for (std::size_t b = 0, n = 0; b < 100; ++b) {
        for (std::size_t k = 0; k < BLOCK; ++k) in[k] = sine(n++);
        e.process(in, out, nullptr, nullptr);
        same = same && std::memcmp(in, out, sizeof(in)) == 0;
    }
    CHECK(same, "an empty chain at 0 dB must not change the signal");
    e.volume().set(-6.0f);
    for (std::size_t b = 0; b < 200; ++b) {
        for (std::size_t k = 0; k < BLOCK; ++k) in[k] = 1.0f;
        e.process(in, out, nullptr, nullptr);
    }
    CHECK(std::fabs(out[BLOCK - 1] - 0.501f) < 0.002f, "-6 dB should give 0.501, got %g", double(out[0]));
    e.volume().set(Engine::VOLUME.min);
    for (std::size_t b = 0; b < 400; ++b) e.process(in, out, nullptr, nullptr);
    CHECK(out[BLOCK - 1] == 0.0f, "the bottom of the volume range must mute, got %g", double(out[0]));
    e.volume().set(0.0f);
    e.volume().snap();
}

/// Bypass crossfades without jumps, and a fully bypassed block passes the signal unchanged.
void test_bypass(Engine& e) {
    e.set_slot(0, *find_effect("gain"));
    e.effect(0)->param(0).set(12.0f);
    e.effect(0)->snap();
    float in[BLOCK], out[BLOCK], last = 0.0f, jump = 0.0f;
    bool identity = true;
    for (std::size_t b = 0, n = 0; b < 200; ++b) {
        if (b == 50) e.set_bypass(0, true);
        for (std::size_t k = 0; k < BLOCK; ++k) in[k] = sine(n++);
        e.process(in, out, nullptr, nullptr);
        for (std::size_t k = 0; k < BLOCK; ++k) {
            jump = std::fabs(out[k] - last) > jump ? std::fabs(out[k] - last) : jump;
            last = out[k];
        }
        if (b > 60) identity = identity && std::memcmp(in, out, sizeof(in)) == 0;
    }
    CHECK(jump < 0.05f, "bypass must crossfade, largest step %g", double(jump));
    CHECK(identity, "a bypassed block must pass the signal unchanged");
    e.set_bypass(0, false);
    e.clear_slot(0);
}

/// The FX loop sends the chain's signal and continues with the return; only one loop per chain.
void test_loop(Engine& e) {
    CHECK(e.set_slot(2, *find_effect("fx_loop")), "the FX loop block must load");
    CHECK(!e.set_slot(5, *find_effect("fx_loop")), "a second FX loop must be refused");
    float in[BLOCK], out[BLOCK], ret[BLOCK], send[BLOCK];
    for (std::size_t k = 0; k < BLOCK; ++k) {
        in[k] = 0.5f;
        ret[k] = -0.25f;
    }
    e.process(in, out, ret, send);
    CHECK(send[0] == 0.5f && out[BLOCK - 1] == -0.25f, "send %g, out %g", double(send[0]), double(out[0]));
    e.clear_slot(2);
}

/// Ids are unique, the FX loop is first, every block has a category and loads.
void test_registry(Engine& e) {
    CHECK(REGISTRY_SIZE >= 2 && REGISTRY[0].loop, "the registry must start with the FX loop");
    for (std::size_t i = 0; i < REGISTRY_SIZE; ++i) {
        for (std::size_t j = i + 1; j < REGISTRY_SIZE; ++j)
            CHECK(std::strcmp(REGISTRY[i].info->id, REGISTRY[j].info->id) != 0, "duplicate id %s", REGISTRY[i].info->id);
        CHECK(REGISTRY[i].info->num_params <= MAX_PARAMS, "%s has too many parameters", REGISTRY[i].info->id);
        CHECK(*REGISTRY[i].info->category != '\0', "%s has no category", REGISTRY[i].info->id);
        CHECK(e.set_slot(0, REGISTRY[i]), "%s does not load", REGISTRY[i].info->id);
        e.clear_slot(0);
    }
}

} // namespace

/// Runs every core test; the exit code is the number of failures.
/// The loop plays back what was recorded, keeps its length, overdubs add, and clear empties it.
void test_looper() {
    std::vector<std::int16_t> mem(static_cast<std::size_t>(SAMPLE_RATE)); // 1 s
    Looper lp(mem.data(), mem.size());
    float buf[BLOCK];
    const std::size_t blocks = 150, fade = std::size_t(LOOP_FADE_MS * 0.001f * SAMPLE_RATE); // 4800 samples = 0.1 s of loop
    lp.press();
    for (std::size_t b = 0; b < blocks; ++b) {
        for (std::size_t i = 0; i < BLOCK; ++i) buf[i] = sine(b * BLOCK + i);
        lp.process(buf);
        CHECK(buf[0] == sine(b * BLOCK), "recording must pass the input unchanged");
    }
    lp.press(); // play from here on, with silence at the input
    float worst = 0.0f;
    for (std::size_t b = 0; b < blocks; ++b) {
        for (float& v : buf) v = 0.0f;
        lp.process(buf);
        for (std::size_t i = 0; i < BLOCK; ++i)
            if (b * BLOCK + i >= fade) worst = std::fmax(worst, std::fabs(buf[i] - sine(b * BLOCK + i)));
    }
    CHECK(lp.state() == Looper::PLAYING, "a second press must play, state %d", int(lp.state()));
    CHECK(std::fabs(lp.length_s() - float(blocks * BLOCK) / SAMPLE_RATE) < 1e-6f, "loop length %g s", double(lp.length_s()));
    CHECK(worst < 1e-3f, "playback differs from the recording by %g", double(worst));
    lp.press(); // overdub the same sine: the loop doubles
    for (std::size_t b = 0; b < blocks; ++b) {
        for (std::size_t i = 0; i < BLOCK; ++i) buf[i] = sine(b * BLOCK + i);
        lp.process(buf);
    }
    lp.press();
    float peak = 0.0f;
    for (std::size_t b = 0; b < blocks; ++b) {
        for (float& v : buf) v = 0.0f;
        lp.process(buf);
        for (float v : buf) peak = std::fmax(peak, std::fabs(v));
    }
    CHECK(std::fabs(peak - 0.5f) < 0.01f, "after an overdub of the same sine the peak should be 0.5, got %g", double(peak));
    lp.clear();
    for (std::size_t b = 0; b < 20; ++b) {
        for (float& v : buf) v = 0.0f;
        lp.process(buf);
    }
    CHECK(lp.state() == Looper::EMPTY && lp.length_s() == 0.0f && buf[BLOCK - 1] == 0.0f, "clear must fade out and empty the loop");
}

/// Guitar-like tones (rich in harmonics) from 41 Hz to 988 Hz are found within 1 cent; silence and noise give none.
void test_tuner() {
    Tuner t;
    std::vector<float> x(Tuner::FRAME);
    for (float hz : {41.2f, 82.41f, 110.0f, 196.0f, 329.63f, 440.0f, 987.77f}) {
        for (std::size_t n = 0; n < x.size(); ++n) { // five harmonics, falling 1/k: close to a plucked string
            x[n] = 0.0f;
            for (int k = 1; k <= 5; ++k) x[n] += 0.2f / float(k) * std::sin(2.0f * PI * hz * float(k) * float(n) / SAMPLE_RATE);
        }
        const float found = t.detect(x.data()).hz, cents = 1200.0f * std::log2(found / hz);
        CHECK(std::fabs(cents) < 1.0f, "%.2f Hz found as %.3f Hz (%.2f cents)", double(hz), double(found), double(cents));
    }
    for (float& v : x) v = 0.0f;
    CHECK(t.detect(x.data()).hz == 0.0f, "silence must give no pitch");
    std::uint32_t seed = 1;
    for (float& v : x) v = 0.3f * (float((seed = seed * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f);
    CHECK(t.detect(x.data()).hz == 0.0f, "noise must give no pitch");
    const Note a = nearest_note(445.0f, TUNER_A4_HZ), b = nearest_note(432.0f, 432.0f), e = nearest_note(82.41f, TUNER_A4_HZ);
    CHECK(a.midi == 69 && std::fabs(a.cents - 19.56f) < 0.05f, "445 Hz: A4 +19.6 cents, got %d %+.2f", a.midi, double(a.cents));
    CHECK(b.midi == 69 && std::fabs(b.cents) < 1e-3f, "432 Hz with A4 = 432 Hz must be A4");
    CHECK(e.midi == 40 && std::strcmp(note_name(e.midi), "E") == 0, "82.41 Hz must be E2");
}

int main() {
    host::flush_denormals();
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    std::unique_ptr<std::byte[]> mem(new std::byte[bytes]);
    auto e = std::make_unique<Engine>(mem.get(), bytes);
    test_param();
    test_arena();
    test_engine(*e);
    test_bypass(*e);
    test_loop(*e);
    test_registry(*e);
    test_looper();
    test_tuner();
    std::printf("core: %s\n", check::failures == 0 ? "all passed" : "FAILED");
    return check::failures;
}
