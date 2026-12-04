// SPDX-License-Identifier: GPL-3.0-or-later
// Tests for the core: parameter smoothing, the arena, the engine, bypass crossfades, the FX loop, the registry, the looper, the tuner, automation, the preset switch, the output limiter, preset storage, the USB control protocol.
#include "core/chain_switch.h"
#include "core/control.h"
#include "core/engine.h"
#include "core/looper.h"
#include "core/preset_store.h"
#include "core/tuner.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include "tests/check.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <memory>
#include <string>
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

/// Synced knobs follow the tempo; LFOs sweep their range at their rate, free or locked to the beat; clearing a slot stops them.
void test_automation(Engine& e) {
    float buf[BLOCK] = {};
    e.set_slot(0, *find_effect("analog_delay"));
    e.tempo().set(120.0f);
    Automation& a = e.automation(0, 0);
    a.division = 8; // 1/8
    a.mode = Automation::SYNC;
    e.process(buf, buf, nullptr, nullptr);
    CHECK(std::fabs(e.effect(0)->param(0).get() - 250.0f) < 0.01f, "1/8 at 120 BPM must be 250 ms, got %g", double(e.effect(0)->param(0).get()));
    e.tempo().set(100.0f);
    e.process(buf, buf, nullptr, nullptr);
    CHECK(std::fabs(e.effect(0)->param(0).get() - 300.0f) < 0.01f, "1/8 at 100 BPM must be 300 ms");
    CHECK(DIVISIONS[nearest_division(e.effect(0)->info().params[0], 375.0f, 120.0f)].beats == 0.75f, "375 ms at 120 BPM is a dotted 1/8");
    CHECK(std::fabs(synced_value({"r", "Rate", "Hz", 0.1f, 20.0f, 1.0f, true}, QUARTER, 120.0f) - 2.0f) < 1e-4f, "1/4 at 120 BPM is 2 Hz");

    e.set_slot(0, *find_effect("wah"));
    CHECK(e.automation(0, 0).mode == Automation::OFF, "loading a block must clear its automation");
    for (bool locked : {false, true}) {
        Automation& w = e.automation(0, 0);
        w.lo = 20.0f, w.hi = 80.0f, w.hz = 10.0f, w.division = QUARTER, w.lfo_sync = locked; // free 10 Hz, or 1/4 at 120 = 2 Hz
        w.mode = Automation::LFO;
        e.tempo().set(120.0f);
        float lo = 1e9f, hi = -1e9f, last = 50.0f;
        int rises = 0;
        for (std::size_t b = 0; b < std::size_t(SAMPLE_RATE) / BLOCK; ++b) { // 1 s
            e.process(buf, buf, nullptr, nullptr);
            const float v = e.effect(0)->param(0).get();
            lo = std::fmin(lo, v), hi = std::fmax(hi, v);
            rises += last < 50.0f && v >= 50.0f;
            last = v;
        }
        CHECK(lo < 20.5f && hi > 79.5f && lo >= 20.0f && hi <= 80.0f, "the LFO must sweep 20..80, got %g..%g", double(lo), double(hi));
        CHECK(rises == (locked ? 2 : 10), "%s LFO: %d cycles in 1 s", locked ? "1/4 at 120 BPM" : "10 Hz", rises);
    }
    e.clear_slot(0);
    e.tempo().set(TEMPO.def);
}

/// The preset switch: identical chains crossfade to exactly the input (no gap, no dip); a delay's echoes ring on
/// after switching to an empty chain (spillover); cut() ends a tail within a few ms.
void test_switch() {
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    std::unique_ptr<std::byte[]> ma(new std::byte[bytes]), mb(new std::byte[bytes]);
    auto a = std::make_unique<Engine>(ma.get(), bytes), b = std::make_unique<Engine>(mb.get(), bytes);
    ChainSwitch sw(*a, *b);
    a->set_slot(0, *find_effect("gain"));
    b->set_slot(0, *find_effect("gain"));
    float in[BLOCK], out[BLOCK], err = 0.0f;
    std::size_t n = 0;
    for (std::size_t blk = 0; blk < 100 + std::size_t(2.2f * SAMPLE_RATE) / BLOCK; ++blk) { // free once quiet for SPILL_QUIET_MS
        if (blk == 100) sw.swap();
        for (float& x : in) x = sine(n++);
        sw.process(in, out, nullptr, nullptr);
        for (std::size_t k = 0; k < BLOCK; ++k) err = std::fmax(err, std::fabs(out[k] - in[k]));
    }
    CHECK(err < 1e-5f, "switching between identical chains must not change the signal, error %g", double(err));
    CHECK(&sw.live() == b.get() && sw.spare_free(), "after the switch the spare must be free once quiet");

    sw.spare().clear_slot(0);
    sw.spare().set_slot(0, *find_effect("analog_delay")); // the spare is `a`: load a delay, play into it, then leave it
    sw.swap();
    sw.live().effect(0)->param(1).set(0.0f);              // regen 0: one echo
    sw.live().effect(0)->snap();
    for (std::size_t blk = 0; blk < 20; ++blk) {
        for (float& x : in) x = sine(n++);
        sw.process(in, out, nullptr, nullptr);
    }
    sw.spare().clear_slot(0);                             // the next preset: an empty chain
    sw.swap();
    float echo = 0.0f;
    for (std::size_t blk = 0; blk < std::size_t(0.5f * SAMPLE_RATE) / BLOCK; ++blk) {
        for (float& x : in) x = 0.0f;
        sw.process(in, out, nullptr, nullptr);
        for (float y : out) echo = std::fmax(echo, std::fabs(y));
    }
    CHECK(echo > 0.05f, "the delay's echo must ring on after the switch, peak %g", double(echo));
    CHECK(!sw.spare_free(), "the spare is busy while its tail rings");
    sw.cut();
    for (std::size_t blk = 0; blk < 10 && !sw.spare_free(); ++blk) sw.process(in, out, nullptr, nullptr);
    CHECK(sw.spare_free(), "cut() must free the spare within %g ms", double(CUT_MS));
}

/// The output limiter keeps a signal 12 dB too hot under 0 dBFS and leaves a quiet one untouched.
void test_limiter() {
    Limiter lim;
    float buf[BLOCK], peak = 0.0f, err = 0.0f;
    std::size_t n = 0;
    for (std::size_t blk = 0; blk < 500; ++blk) {
        for (float& x : buf) x = 4.0f * sine(n++);
        lim.process(buf);
        for (float y : buf) peak = std::fmax(peak, std::fabs(y));
    }
    CHECK(peak < 1.0f, "limited output must stay under 0 dBFS, got %g", double(peak));
    Limiter quiet;
    for (std::size_t blk = 0; blk < 100; ++blk) {
        float x[BLOCK];
        for (std::size_t k = 0; k < BLOCK; ++k) x[k] = buf[k] = 0.5f * sine(n++);
        quiet.process(buf);
        for (std::size_t k = 0; k < BLOCK; ++k) err = std::fmax(err, std::fabs(buf[k] - x[k]));
    }
    CHECK(err == 0.0f, "below the ceiling the limiter must not change the signal");
}

/// A NOR flash in RAM with the W25Q128JV's geometry: erase sets a 4 KB block to 0xFF, programming can only clear
/// bits. After `progs_left` programs the power is cut: every later access fails, as on a pedal that was unplugged.
struct RamFlash {
    static constexpr lfs_size_t PAGE = 256, BLOCK_BYTES = 4096, BLOCKS = 4096; // 16 MB
    std::vector<std::uint8_t> data = std::vector<std::uint8_t>(std::size_t(BLOCK_BYTES) * BLOCKS, 0xFF);
    long progs_left = -1; // < 0: no cut
    std::size_t progs = 0, erases = 0;

    /// The device functions for littlefs.
    lfs_config config() {
        lfs_config c{};
        c.context = this;
        c.read = [](const lfs_config* c, lfs_block_t b, lfs_off_t off, void* dst, lfs_size_t n) {
            auto& f = *static_cast<RamFlash*>(c->context);
            if (f.progs_left == 0) return int(LFS_ERR_IO);
            std::memcpy(dst, &f.data[std::size_t(b) * BLOCK_BYTES + off], n);
            return 0;
        };
        c.prog = [](const lfs_config* c, lfs_block_t b, lfs_off_t off, const void* src, lfs_size_t n) {
            auto& f = *static_cast<RamFlash*>(c->context);
            if (f.progs_left == 0) return int(LFS_ERR_IO);
            if (f.progs_left > 0) --f.progs_left;
            ++f.progs;
            const auto* in = static_cast<const std::uint8_t*>(src);
            for (lfs_size_t i = 0; i < n; ++i) f.data[std::size_t(b) * BLOCK_BYTES + off + i] &= in[i];
            return 0;
        };
        c.erase = [](const lfs_config* c, lfs_block_t b) {
            auto& f = *static_cast<RamFlash*>(c->context);
            if (f.progs_left == 0) return int(LFS_ERR_IO);
            ++f.erases;
            std::memset(&f.data[std::size_t(b) * BLOCK_BYTES], 0xFF, BLOCK_BYTES);
            return 0;
        };
        c.sync = [](const lfs_config*) { return 0; };
        c.read_size = 1;
        c.prog_size = PAGE;
        c.block_size = BLOCK_BYTES;
        c.block_count = BLOCKS;
        return c;
    }
};

/// Presets in littlefs: save, read, replace, list, delete, keep across a remount, and survive a power cut at every
/// point of a save with either the old or the new text.
void test_presets() {
    RamFlash flash;
    const std::string a = "volume=0 tempo=120\ngate threshold=-65.9 release=150 range=40\nplate decay=60 mix=25\n";
    const std::string b = a + "golden_drive gain=75 tone=61 volume=-14.3\n" + std::string(600, '#'); // longer than one page
    {
        LfsPresets store(flash.config());
        CHECK(store.mount(), "a blank flash must format and mount");
        CHECK(store.write("Mayer", a) && store.write("Fuzz", b) && store.write("clean", ""), "saving presets failed");
        CHECK(!store.write("../x", a) && !store.write("", a) && !store.write(std::string(PRESET_NAME_MAX + 1, 'x'), a), "bad names must be refused");
        std::string t;
        CHECK(store.read("Mayer", t) && t == a, "read back differs");
        CHECK(store.read("Fuzz", t) && t == b, "a multi-page preset reads back differently");
        CHECK(store.read("clean", t) && t.empty(), "an empty preset must read back empty");
        CHECK(!store.read("none", t), "a missing preset must not read");
        const std::vector<std::string> names = store.names();
        CHECK(names == std::vector<std::string>({"Fuzz", "Mayer", "clean"}), "names must be listed sorted, got %zu", names.size());
        CHECK(store.write("Mayer", b) && store.read("Mayer", t) && t == b, "replacing a preset failed");
        CHECK(store.remove("clean") && !store.remove("clean") && store.names().size() == 2, "deleting a preset failed");
    }
    {
        LfsPresets again(flash.config());
        std::string t;
        CHECK(again.mount() && again.read("Fuzz", t) && t == b, "presets must survive an unmount and a mount");
        const auto t0 = std::chrono::steady_clock::now();
        const std::size_t erases0 = flash.erases;
        for (int i = 0; i < 100; ++i) again.write("p" + std::to_string(i), a);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("presets: 100 saves of %zu B: %zu KB of flash, %zu block erases, %.2f ms on this PC\n", a.size(), again.used_bytes() / 1024,
                    flash.erases - erases0, ms);
    }
    // Power cut at every program step of one save of a 3 KB preset (12 pages): it is then the old or the new text.
    const std::string c = std::string(3000, 'c') + a;
    RamFlash count = flash;
    {
        LfsPresets s(count.config());
        s.mount();
        const std::size_t p0 = count.progs;
        s.write("Mayer", c);
        const long steps = long(count.progs - p0);
        int olds = 0, news = 0;
        for (long cut = 0; cut <= steps; ++cut) {
            RamFlash f = flash;
            {
                LfsPresets s1(f.config());
                s1.mount();
                f.progs_left = cut;
                s1.write("Mayer", c);
            }
            f.progs_left = -1;
            LfsPresets s2(f.config());
            std::string t;
            const bool ok = s2.mount() && s2.read("Mayer", t) && (t == c || t == b);
            CHECK(ok, "power cut after %ld of %ld programs: the preset is broken", cut, steps);
            if (ok) (t == c ? news : olds)++;
            CHECK(s2.read("p7", t) && t == a, "power cut after %ld programs: another preset changed", cut);
        }
        std::printf("presets: power cut at each of %ld program steps of a save: %d times the old text, %d times the new, never broken\n", steps,
                    olds, news);
    }
}

/// The control protocol on a preset store: every command, a preset text with newlines in it, bytes arriving one at
/// a time, and errors.
void test_control() {
    RamFlash flash;
    LfsPresets store(flash.config());
    store.mount();
    std::string played;
    Control ctl(store, [](void* user, const std::string& text) { *static_cast<std::string*>(user) = text; return std::string(); }, &played);
    const std::string text = "volume=0 tempo=120\nscreamer drive=50\nplate mix=25\n";
    const std::string in = "hello\r\nsave " + std::to_string(text.size()) + " My Tone\n" + text + "list\nget My Tone\nload My Tone\n" +
                           "get none\nsave 5 ../x\nab\ncdfrobnicate\ndelete My Tone\nlist\n";
    std::string out;
    for (char c : in) ctl.feed(&c, 1, out); // byte by byte, as a USB serial port may deliver them
    const std::string want = "spidola 1\nok\nok\nMy Tone\nok\ntext " + std::to_string(text.size()) + "\n" + text +
                             "ok\nok\nerror no such preset\nerror bad name\nerror unknown command\nok\nok\n";
    CHECK(out == want, "control replies differ:\n%s", out.c_str());
    CHECK(played == text, "load must play the saved text");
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
    test_automation(*e);
    test_switch();
    test_limiter();
    test_presets();
    test_control();
    std::printf("core: %s\n", check::failures == 0 ? "all passed" : "FAILED");
    return check::failures;
}
