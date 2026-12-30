// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's screen and audio path, shared by the Spidola Lab program and the Spidola plugin.
#include "sim/lab/lab_ui.h"
#include "imgui_internal.h" // ImRect and a drop target over the whole chain
#include "core/registry.h"
#include "platform/host/host.h"
#include "sim/chain_args.h"
#include "sim/embedded.h"
#include "sim/lab/pedal_link.h"
#include "sim/lab/report.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

extern const spidola::sim::Embedded FACTORY[]; // sim/lab/factory/, built in by sim/embed.cmake
extern const std::size_t FACTORY_COUNT;

namespace spidola::lab {

constexpr float BOX_W = 72.0f;                          // px: the typed-value box beside each slider
constexpr float HEADER_H = 214.0f;                      // px: the top band (controls, spectrum, tuner, preset loop)
constexpr float SPEC_W = 350.0f, TUNER_W = 250.0f, LOOP_W = 260.0f; // px: the panels in the top band
constexpr float TILE_W = 150.0f, TILE_H = 96.0f;        // px: one pedal in the chain
constexpr float CABLE = 44.0f;                          // px: between pedals, where the cable runs
constexpr float ROW_GAP = 48.0f;                        // px: between the two rows, where the cable returns
constexpr float PARAM_COL_W = 380.0f;                   // px: width of one column of sliders
constexpr float METER_FLOOR_DB = -60.0f;                // dB: bottom of the level meters
constexpr float SPEC_FLOOR_DB = -96.0f;                 // dBFS: bottom of the spectrum
constexpr float SPEC_LO_HZ = 20.0f, SPEC_HI_HZ = 20000.0f;
constexpr float SPEC_FALL_DB = 1.2f;                    // dB per frame: peak fall-back, ≈ 70 dB/s at 60 fps
constexpr float TUNER_IN_CENTS = 2.0f;                  // cents: within this the note lights up as in tune
constexpr double TUNER_HOLD_S = 0.6;                    // s: the last note stays this long after the string fades
constexpr float TUNER_SMOOTH = 0.35f;                   // per frame: needle smoothing, ≈ 50 ms at 60 fps
constexpr float TUNER_NOTE_PX = 66.0f;                  // px: the note name, in the title lettering
constexpr float CORNER_IN = 12.0f;                      // px: from the edges of the theme's corner picture to the panel's corner
constexpr int BACK_TILES = 4;                           // per side: SDL's software renderer drops a window-sized textured triangle
constexpr std::pair<float, float> GLOW_FALL[] = {{0.0f, 0.9f}, {0.12f, 0.5f}, {0.4f, 0.16f}, {1.0f, 0.0f}}; // a halo: part of its reach, opacity there
constexpr float BREATH_WAVE = 0.006f;                   // radians per px: the breathing drifts across the window
constexpr int GLOW_LAYERS = 4;                          // rings of copies in the letters' halo: enough to look soft
constexpr int GLOW_TEXT_WAYS = 16;                      // copies of the letters in a ring: fewer look like ghosts
constexpr float GLOW_TEXT_ALPHA = 0.02f;                // of one copy at glow 1; the copies overlap
constexpr double TAP_RESET_S = 2.0;                     // s: a longer gap between taps starts a new tempo
constexpr std::size_t TAP_COUNT = 5;                    // taps averaged: four beats
constexpr std::size_t LOOP_MAX = 9;                     // presets in the loop: keys 1–9
constexpr std::size_t REPORT_HISTORY = 30;              // footer messages kept for a bug report
constexpr float SETTINGS_W = 760.0f, SETTINGS_H = 540.0f; // px before scaling: the Settings window
/// The screen's own keys, as Settings lists them; the program adds its own (Hooks::key_list).
constexpr std::pair<const char*, const char*> SCREEN_KEYS[] = {
    {"1 – 9", "Load that preset of the preset loop"},
    {"Space", "Back to the preset before (switches between the last two)"},
    {"T", "Tap tempo: tap at least twice"},
    {"M", "Mute, with a short fade (the tuner keeps listening)"},
    {"Delete", "Remove the selected pedal"},
    {", (comma)", "Settings; also Ctrl+comma, or Cmd+comma on a Mac"},
    {"Enter", "Apply a value typed into a box"},
    {"Right-click a slider", "Back to its default"},
    {"Right-click a pedal", "Switch it on or off, or remove it"},
    {"Drag a pedal", "Move it to another place in the chain"},
};
constexpr int SPARE_WAIT_MS = 100;                       // ms: how long a preset load waits for the last tail to fade
#ifdef _WIN32
constexpr const char* HOME_VAR = "USERPROFILE"; // the home folder, hidden in bug reports
#else
constexpr const char* HOME_VAR = "HOME";
#endif
constexpr const char* PEDAL_DEFAULT_NAME = "Lab"; // preset name on the pedal when the name box is empty
constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block
constexpr float MUTE_STEP = 1000.0f / (MUTE_FADE_MS * float(SAMPLE_RATE)); // gain change per sample while muting

/// The tuner's reference pitch as a slider.
constexpr ParamSpec A4_SPEC = {"a4", "A4", "Hz", TUNER_A4_MIN, TUNER_A4_MAX, TUNER_A4_HZ, false};
static_assert(Tuner::FRAME <= SCOPE_N, "the tuner reads its frame from the scope ring");

/// Where the lab keeps its files: %APPDATA%\Spidola on Windows, ~/Library/Application Support/Spidola on macOS,
/// $XDG_CONFIG_HOME/spidola or ~/.config/spidola on Linux.
std::filesystem::path config_dir() {
    const char* home = std::getenv(HOME_VAR);
    const std::filesystem::path h = home != nullptr && *home ? std::filesystem::path(home) : std::filesystem::path(".");
#if defined(_WIN32)
    const char* appdata = std::getenv("APPDATA");
    return (appdata != nullptr && *appdata ? std::filesystem::path(appdata) : h) / "Spidola";
#elif defined(__APPLE__)
    return h / "Library" / "Application Support" / "Spidola";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    return (xdg != nullptr && *xdg ? std::filesystem::path(xdg) : h / ".config") / "spidola";
#endif
}

/// The whole file as text; empty if it cannot be read.
std::string read_file(const std::filesystem::path& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

/// Writes text to a file, creating its folder; true on success.
bool write_file(const std::filesystem::path& p, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p);
    f << text;
    return bool(f);
}

/// `text` cut to `width` px with "..." at the end, or unchanged if it fits.
std::string fit(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    std::string t = text;
    while (!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > width) {
        t.pop_back();
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back(); // whole UTF-8 characters
    }
    return t + "...";
}

/// A name that is safe as a file name: letters, digits, space, '-' and '_' kept, the rest turned into '_'.
std::string clean_name(const char* name) {
    std::string n;
    for (const char* c = name; *c; ++c) n += std::isalnum(static_cast<unsigned char>(*c)) || std::strchr(" -_", *c) ? *c : '_';
    return n;
}

/// The next input sample: the live input, or the looped file.
inline float source(Lab& lab, const float* in, std::uint32_t i) {
    if (!lab.use_file || lab.file.samples.empty()) return in != nullptr ? in[i] : 0.0f;
    const float x = lab.file.samples[lab.file_pos];
    if (++lab.file_pos == lab.file.samples.size()) lab.file_pos = 0;
    return x;
}

/// Raises an atomic peak if `v` is higher (the window takes and clears it).
inline void raise(std::atomic<float>& peak, float v) {
    if (v > peak.load(std::memory_order_relaxed)) peak.store(v, std::memory_order_relaxed);
}

/// Makes both engines, the switch and empty spectrum rings.
Lab::Lab() {
    for (std::size_t i = 0; i < SCOPE_N; ++i) scope_in[i] = scope_out[i] = 0.0f;
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    for (int k = 0; k < 2; ++k) {
        mem[k].reset(new std::byte[bytes]);
        engines[k] = std::make_unique<Engine>(mem[k].get(), bytes);
    }
    sw = std::make_unique<ChainSwitch>(*engines[0], *engines[1]);
}

/// The audio callback: input → chain, amp, looper and clicks in BLOCK pieces → limiter → output, plus meters and the spectrum rings. No heap, locks or I/O.
void process(const float* in, float* out_l, float* out_r, std::uint32_t frames, void* user) {
    Lab& lab = *static_cast<Lab*>(user);
    host::flush_denormals();
    lab.busy.store(true); // before reading the pause: edited() checks the two in the other order
    const unsigned gen = lab.pause_gen.load();
    const bool paused = gen & 1u; // the window is changing the chain: it stays silent, but the looper plays on
    if (paused) lab.ack_gen.store(gen, std::memory_order_release);
    const bool muted = lab.mute.load(std::memory_order_relaxed);
    auto run = [&](float* blk_in, float* l, float* r) { // one block through the chain, then left and right each through amp, looper and limiter
        if (!LOOPER_AFTER_CHAIN && lab.looper) lab.looper->process(blk_in); // before the chain: mono
        float side[BLOCK], click[BLOCK] = {};
        if (paused) std::fill(l, l + BLOCK, 0.0f), std::fill(side, side + BLOCK, 0.0f);
        else lab.sw->process(blk_in, l, nullptr, nullptr, side);
        for (std::size_t j = 0; j < BLOCK; ++j) r[j] = l[j] - side[j], l[j] += side[j]; // the stereo effects' width
        if (lab.amp) { // the right side's amps follow the left one's settings
            if (lab.amp_r) lab.amp_r->input().set(lab.amp->input().get()), lab.amp_r->level().set(lab.amp->level().get()), lab.amp_r->process(r);
            lab.amp->process(l);
        }
        if (lab.tube) {
            if (lab.tube_r) lab.tube_r->input().set(lab.tube->input().get()), lab.tube_r->level().set(lab.tube->level().get()), lab.tube_r->process(r);
            lab.tube->process(l);
        }
        if (lab.cab) {
            if (lab.cab_r) lab.cab_r->level().set(lab.cab->level().get()), lab.cab_r->process(r);
            lab.cab->process(l);
        }
        if (LOOPER_AFTER_CHAIN && lab.looper) lab.looper->process(l);
        if (LOOPER_AFTER_CHAIN && lab.looper_r) lab.looper_r->level().set(lab.looper->level().get()), lab.looper_r->process(r);
        if (lab.metronome && lab.metronome->process(click, lab.sw->live().tempo().get())) loopers(lab, &Looper::press); // count-in over
        lab.limiter.process(l);
        lab.limiter_r.process(r);
        const float target = muted ? 0.0f : 1.0f;
        for (std::size_t j = 0; j < BLOCK; ++j) { // the click, then mute: a straight fade over MUTE_FADE_MS
            lab.mute_gain += std::clamp(target - lab.mute_gain, -MUTE_STEP, MUTE_STEP);
            l[j] = lab.mute_gain * (l[j] + click[j]);
            r[j] = lab.mute_gain * (r[j] + click[j]);
        }
    };
    const std::uint32_t pos = lab.scope_pos.load(std::memory_order_relaxed);
    float pin = 0.0f, pout = 0.0f;
    double us = 0.0;
    std::size_t blocks = 0;
    const bool direct = !lab.always_buffer && frames % BLOCK == 0 && lab.fpos == 0;
    for (std::uint32_t k = 0; k < frames;) {
        if (direct) {
            float buf[BLOCK];
            for (std::size_t j = 0; j < BLOCK; ++j) {
                buf[j] = paused ? 0.0f : source(lab, in, k + std::uint32_t(j)); // the file may be changing
                lab.scope_in[(pos + k + j) & (SCOPE_N - 1)].store(buf[j], std::memory_order_relaxed);
                pin = std::max(pin, std::fabs(buf[j]));
            }
            const auto t0 = std::chrono::steady_clock::now();
            run(buf, out_l + k, out_r + k);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            k += std::uint32_t(BLOCK);
            continue;
        }
        lab.fin[lab.fpos] = paused ? 0.0f : source(lab, in, k);
        lab.scope_in[(pos + k) & (SCOPE_N - 1)].store(lab.fin[lab.fpos], std::memory_order_relaxed);
        pin = std::max(pin, std::fabs(lab.fin[lab.fpos]));
        out_l[k] = lab.fout[0][lab.fpos], out_r[k] = lab.fout[1][lab.fpos];
        if (++lab.fpos == BLOCK) {
            const auto t0 = std::chrono::steady_clock::now();
            run(lab.fin, lab.fout[0], lab.fout[1]);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            lab.fpos = 0;
        }
        ++k;
    }
    for (std::uint32_t k = 0; k < frames; ++k) {
        pout = std::max({pout, std::fabs(out_l[k]), std::fabs(out_r[k])});
        lab.scope_out[(pos + k) & (SCOPE_N - 1)].store(0.5f * (out_l[k] + out_r[k]), std::memory_order_relaxed);
    }
    lab.scope_pos.store(pos + frames, std::memory_order_release);
    lab.direct.store(direct, std::memory_order_relaxed);
    raise(lab.peak_in, pin);
    raise(lab.peak_out, pout);
    if (blocks > 0) {
        const float pct = float(100.0 * us / (double(blocks) * BLOCK_US));
        lab.cpu_avg.store(0.95f * lab.cpu_avg.load(std::memory_order_relaxed) + 0.05f * pct, std::memory_order_relaxed);
        raise(lab.cpu_max, pct);
    }
    lab.busy.store(false);
}

/// Loads the words into the playing engine while the audio stays out of it.
void set_amps(Lab& lab, bool on, AmpKind kind, bool cab_on) {
    for (Amp* a : {lab.amp.get(), lab.amp_r.get()})
        if (a) a->set_on(on && kind == AmpKind::NEURAL);
    for (TubeAmp* t : {lab.tube.get(), lab.tube_r.get()})
        if (t) t->set_on(on && kind == AmpKind::MODELLED);
    for (Cabinet* c : {lab.cab.get(), lab.cab_r.get()})
        if (c) c->set_on(cab_on);
}

std::string load_chain(Lab& lab, const std::string& words) {
    std::string err;
    edited(lab, [&] { err = sim::load_words(lab.sw->live(), words); });
    lab.chain_gen.fetch_add(1);
    return err;
}

/// The engine's chain as cards.
std::vector<Card> read_chain(Engine& e) {
    std::vector<Card> cards;
    for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
        Effect* fx = e.effect(s);
        if (fx == nullptr) continue;
        Card c{find_effect(fx->info().id), {}, e.bypassed(s)};
        for (std::size_t p = 0; p < fx->info().num_params; ++p) {
            c.values[p] = fx->param(p).get();
            c.autos[p] = settings(e.automation(s, p));
        }
        cards.push_back(c);
    }
    return cards;
}

/// Rebuilds the engine's slots from the cards.
void write_chain(Lab& lab, const std::vector<Card>& cards) {
    edited(lab, [&] {
        Engine& e = lab.sw->live();
        for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
            e.clear_slot(s);
            e.set_bypass(s, false);
        }
        for (std::size_t s = 0; s < cards.size(); ++s) {
            e.set_bypass(s, cards[s].bypass);
            e.set_slot(s, *cards[s].entry);
            for (std::size_t p = 0; p < cards[s].entry->info->num_params; ++p) {
                e.effect(s)->param(p).set(cards[s].values[p]);
                apply(e.automation(s, p), cards[s].autos[p]);
            }
        }
        e.snap();
    });
}

/// In-place radix-2 FFT (Cooley-Tukey); the size must be a power of two.
void fft(std::vector<std::complex<float>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) { // bit-reversed order
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const std::complex<float> step = std::polar(1.0f, -TWO_PI / float(len));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f);
            for (std::size_t k = 0; k < len / 2; ++k, w *= step) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

/// The last SCOPE_N samples of a ring as a level per FFT bin in dBFS (Hann window; a full-scale sine reads 0 dB).
void analyse(const std::atomic<float>* ring, std::uint32_t pos, std::vector<float>& db) {
    std::vector<std::complex<float>> a(SCOPE_N);
    for (std::size_t i = 0; i < SCOPE_N; ++i)
        a[i] = ring[(pos + i) & (SCOPE_N - 1)].load(std::memory_order_relaxed) * (0.5f - 0.5f * std::cos(TWO_PI * float(i) / float(SCOPE_N)));
    fft(a);
    db.resize(SCOPE_N / 2);
    for (std::size_t b = 0; b < db.size(); ++b) db[b] = 20.0f * std::log10(4.0f * std::abs(a[b]) / float(SCOPE_N) + 1e-9f);
}

/// The level between two frequencies: the loudest bin, or interpolated where one bin covers several pixels.
float band_level(const std::vector<float>& db, float f0, float f1) {
    const float df = SAMPLE_RATE / float(SCOPE_N);
    const std::size_t last = db.size() - 1, b0 = std::min(last, std::size_t(f0 / df)), b1 = std::min(last, std::size_t(f1 / df));
    if (b1 <= b0 + 1) {
        const float x = std::min(float(last), std::sqrt(f0 * f1) / df), fr = x - std::floor(x);
        const std::size_t i = std::size_t(x);
        return db[i] * (1.0f - fr) + db[std::min(last, i + 1)] * fr;
    }
    return *std::max_element(db.begin() + std::ptrdiff_t(b0), db.begin() + std::ptrdiff_t(b1) + 1);
}

/// The beam colour for a level from 0 (deep red) to 1 (yellow).
ImU32 beam_colour(float t) {
    const float x = std::clamp(t, 0.0f, 1.0f) * 3.0f;
    const int i = std::min(2, int(x));
    const ImVec4 a = vec(BEAM[i]), b = vec(BEAM[i + 1]);
    return ImGui::ColorConvertFloat4ToU32(a + (b - a) * (x - float(i)));
}

/// Live spectrum: the output filled in the beam colours, the input as a cream line; log frequency, dB level.
void spectrum(Lab& lab, std::vector<float>& shown_in, std::vector<float>& shown_out, ImVec2 size, float s) {
    static std::vector<float> db_in, db_out;
    const std::uint32_t pos = lab.scope_pos.load(std::memory_order_acquire);
    analyse(lab.scope_in, pos, db_in);
    analyse(lab.scope_out, pos, db_out);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float bottom = p.y + size.y, ratio = std::log(SPEC_HI_HZ / SPEC_LO_HZ);
    auto x_of = [&](float hz) { return p.x + size.x * std::log(hz / SPEC_LO_HZ) / ratio; };
    auto y_of = [&](float db) { return bottom - size.y * std::clamp((db - SPEC_FLOOR_DB) / -SPEC_FLOOR_DB, 0.0f, 1.0f); };
    dl->AddRectFilled(p, p + size, rgb(BG), std::min(4.0f, theme().numbers[N_CONTROL_ROUNDING]) * s);
    for (float hz : {50.0f, 200.0f, 500.0f, 2000.0f, 5000.0f}) dl->AddLine({x_of(hz), p.y}, {x_of(hz), bottom}, rgb(TRACK));
    for (float db : {-24.0f, -48.0f, -72.0f}) {
        dl->AddLine({p.x, y_of(db)}, {p.x + size.x, y_of(db)}, rgb(TRACK));
        dl->AddText({p.x + 3.0f * s, y_of(db)}, rgb(DIM, 0.8f), std::to_string(int(db)).c_str());
    }
    const std::size_t cols = std::size_t(std::max(1.0f, size.x));
    shown_in.resize(cols, SPEC_FLOOR_DB);
    shown_out.resize(cols, SPEC_FLOOR_DB);
    std::vector<ImVec2> line(cols);
    for (std::size_t c = 0; c < cols; ++c) {
        const float f0 = SPEC_LO_HZ * std::exp(ratio * float(c) / float(cols)), f1 = SPEC_LO_HZ * std::exp(ratio * float(c + 1) / float(cols));
        shown_out[c] = std::max(band_level(db_out, f0, f1), shown_out[c] - SPEC_FALL_DB);
        shown_in[c] = std::max(band_level(db_in, f0, f1), shown_in[c] - SPEC_FALL_DB);
        const float y = y_of(shown_out[c]), x = p.x + float(c);
        const ImU32 top = beam_colour((bottom - y) / size.y), foot = rgb(BEAM[0], 0.25f);
        if (y < bottom) dl->AddRectFilledMultiColor({x, y}, {x + 1.0f, bottom}, top, top, foot, foot);
        line[c] = {x, y_of(shown_in[c])};
    }
    dl->AddPolyline(line.data(), int(cols), rgb(CREAM, 0.55f), ImDrawFlags_None, 1.2f * s);
    for (auto [hz, label] : {std::pair{100.0f, "100"}, {1000.0f, "1k"}, {10000.0f, "10k"}}) {
        dl->AddLine({x_of(hz), p.y}, {x_of(hz), bottom}, rgb(EDGE));
        dl->AddText({x_of(hz) + 3.0f * s, bottom - ImGui::GetFontSize()}, rgb(DIM), label);
    }
    ImGui::Dummy(size);
}

/// The number format for a parameter's range, e.g. "%.0f" for 20..1000 or "%.1f" for -6..6.
const char* digits(const ParamSpec& s) {
    const float range = s.max - s.min;
    return range >= 100.0f ? "%.0f" : range >= 10.0f ? "%.1f" : "%.2f";
}

/// A slider format with the parameter's unit, e.g. "%.0f Hz" or "%.0f %%".
std::string format(const ParamSpec& s) {
    std::string f = digits(s);
    if (*s.unit) f += std::string(" ") + (std::strcmp(s.unit, "%") == 0 ? "%%" : s.unit);
    return f;
}

/// How bright the halo at p is now, around 1: the theme's slow breathing, a little out of step from place to place.
float breath(ImVec2 p) {
    const float* n = theme().numbers;
    return 1.0f + n[N_BREATHE] * float(std::sin(double(TWO_PI) * ImGui::GetTime() / double(n[N_BREATHE_TIME]) - double(BREATH_WAVE * (p.x + p.y))));
}

/// Lets a halo reach sideways past the panel's content, where it would end in a hard line; PopClipRect ends it.
void widen_clip(ImDrawList* dl, float reach) {
    const ImVec2 side(reach, 0.0f), lo = dl->GetClipRectMin() - side, hi = dl->GetClipRectMax() + side;
    dl->PushClipRect(lo, hi);
}

/// A theme's soft halo outside a rounded box of corner radius r, as rings that fade outwards; nothing at strength 0.
void glow_box(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, std::uint32_t col, float s, float strength = theme().numbers[N_GLOW]) {
    const float reach = theme().numbers[N_GLOW_SIZE] * s, level = strength * breath(a) * ImGui::GetStyle().Alpha;
    if (level <= 0.0f || reach <= 0.0f) return;
    constexpr int CORNER = 6, POINTS = 4 * CORNER, RINGS = int(std::size(GLOW_FALL)); // points per rounded corner, per ring
    const ImVec2 centre[] = {{b.x - r, b.y - r}, {a.x + r, b.y - r}, {a.x + r, a.y + r}, {b.x - r, a.y + r}}, uv = ImGui::GetFontTexUvWhitePixel();
    widen_clip(dl, reach);
    dl->PrimReserve(6 * POINTS * (RINGS - 1), POINTS * RINGS);
    const unsigned first = dl->_VtxCurrentIdx;
    for (int k = 0; k < RINGS; ++k)
        for (int i = 0; i < POINTS; ++i) {
            const float angle = 0.25f * TWO_PI * (float(i / CORNER) + float(i % CORNER) / float(CORNER - 1)), d = r + reach * GLOW_FALL[k].first;
            dl->PrimWriteVtx(centre[i / CORNER] + ImVec2(d * std::cos(angle), d * std::sin(angle)), uv, rgb(col, std::min(1.0f, level * GLOW_FALL[k].second)));
        }
    for (int k = 0; k + 1 < RINGS; ++k)
        for (int i = 0; i < POINTS; ++i) {
            const int in = k * POINTS, out = in + POINTS, j = (i + 1) % POINTS;
            for (int v : {in + i, in + j, out + j, in + i, out + j, out + i}) dl->PrimWriteIdx(ImDrawIdx(first + unsigned(v)));
        }
    dl->PopClipRect();
}

/// The halo of a control in the box a..b.
void glow_control(ImVec2 a, ImVec2 b, std::uint32_t col) {
    const float strength = theme().numbers[N_CONTROL_GLOW], r = std::min({ImGui::GetStyle().FrameRounding, 0.5f * (b.x - a.x), 0.5f * (b.y - a.y)});
    glow_box(ImGui::GetWindowDrawList(), a, b, r, col, ImGui::GetStyle().FontScaleDpi, strength);
}

/// A colour of ImGui's style as 0xRRGGBB.
std::uint32_t style_colour(ImGuiCol i) {
    const ImU32 c = ImGui::ColorConvertFloat4ToU32(ImGui::GetStyleColorVec4(i));
    return (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
}

/// The colour a button shines in: its own if it was given one, else the theme's halo.
std::uint32_t button_light() {
    const std::uint32_t own = style_colour(ImGuiCol_Button);
    return own == BUTTON ? std::uint32_t(HALO) : own;
}

/// A slider plus a box to type an exact value (applied with Enter); right-click resets. True if `v` changed.
bool param_row(const ParamSpec& s, float& v, float width, float scale) {
    const float box = BOX_W * scale, gap = ImGui::GetStyle().ItemInnerSpacing.x;
    bool changed = false;
    ImGui::SetNextItemWidth(width - box - gap);
    changed |= lit_slider("##slider", &v, s.min, s.max, format(s).c_str(), s.log ? ImGuiSliderFlags_Logarithmic : 0);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        v = s.def;
        changed = true;
    }
    ImGui::SameLine(0.0f, gap);
    ImGui::SetNextItemWidth(box);
    float typed = v;
    if (ImGui::InputFloat("##box", &typed, 0.0f, 0.0f, digits(s), ImGuiInputTextFlags_EnterReturnsTrue)) {
        v = std::clamp(typed, s.min, s.max);
        changed = true;
    }
    glow_control(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), HALO);
    return changed;
}

/// A value with its unit, as the sliders show it, e.g. "320 ms".
std::string shown(const ParamSpec& sp, float v) {
    char b[48];
    std::snprintf(b, sizeof b, format(sp).c_str(), double(v));
    return b;
}

/// A small switch beside a knob's name, lit in `colour` when on; true when clicked.
bool chip(const char* label, bool on, std::uint32_t colour) {
    ImGui::PushStyleColor(ImGuiCol_Button, on ? vec(colour) : vec(BUTTON));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? vec(colour, 0.85f) : vec(HOVER));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? vec(ON_ACCENT) : vec(DIM));
    const bool clicked = lit_small_button(label);
    ImGui::PopStyleColor(3);
    return clicked;
}

/// One knob of the selected pedal: its name with SYNC (time and rate knobs) and LFO switches, then a slider set by
/// hand, a note value at the tempo, or the LFO's shape, rate and range. Writes the card and the engine; true if moved by hand.
bool knob_row(Engine& e, std::size_t slot, std::size_t p, Card& c, float width, float s, std::uint32_t colour) {
    const ParamSpec& sp = c.entry->info->params[p];
    AutoSettings a = c.autos[p];
    const float bpm = e.tempo().get(), now = e.effect(slot)->param(p).get();
    const bool can_sync = syncable(sp);
    auto at = [&](float u) { return sp.log ? sp.min * std::pow(sp.max / sp.min, u) : sp.min + (sp.max - sp.min) * u; };

    // The name, what the knob is doing, and the switches on the right.
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(vec(INK2), "%s", sp.name);
    ImGui::SameLine();
    if (a.mode == Automation::OFF && can_sync) ImGui::TextColored(vec(DIM), "≈ %s at %.0f BPM", DIVISIONS[nearest_division(sp, c.values[p], bpm)].name, double(bpm));
    else if (a.mode != Automation::OFF) ImGui::TextColored(vec(colour), "%s", shown(sp, now).c_str());
    const float chips = ImGui::CalcTextSize(can_sync ? "SYNCLFO" : "LFO").x + (can_sync ? 4.0f : 2.0f) * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(width - chips);
    bool changed = false;
    if (can_sync) {
        if (chip("SYNC", a.mode == Automation::SYNC, colour)) {
            a.mode = a.mode == Automation::SYNC ? Automation::OFF : Automation::SYNC;
            a.division = std::uint8_t(nearest_division(sp, c.values[p], bpm));
            changed = true;
        }
        ImGui::SetItemTooltip("Follow the tempo: the knob picks a note value (1/4, dotted 1/8, ...)");
        ImGui::SameLine();
    }
    if (chip("LFO", a.mode == Automation::LFO, colour)) {
        if (a.mode != Automation::LFO && a.lo == a.hi) a.lo = at(0.2f), a.hi = at(0.8f);
        a.mode = a.mode == Automation::LFO ? Automation::OFF : Automation::LFO;
        changed = true;
    }
    ImGui::SetItemTooltip("Move this knob by itself: a wave between two values, in Hz or in time with the tempo");

    // The body.
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    bool moved = false;
    if (a.mode == Automation::OFF) {
        if ((moved = param_row(sp, c.values[p], width, s))) e.effect(slot)->param(p).set(c.values[p]);
    } else if (a.mode == Automation::SYNC) {
        const float want = synced_value(sp, a.division, bpm);
        const bool outside = want < sp.min || want > sp.max;
        ImGui::SetNextItemWidth(outside ? width - BOX_W * s - gap : width);
        if (lit_combo("##div", DIVISIONS[a.division].name)) {
            for (std::size_t d = 0; d < NUM_DIVISIONS; ++d)
                if (ImGui::Selectable((std::string(DIVISIONS[d].name) + "   " + shown(sp, synced_value(sp, d, bpm))).c_str(), d == a.division))
                    a.division = std::uint8_t(d), changed = true;
            ImGui::EndCombo();
        }
        if (outside) {
            ImGui::SameLine(0.0f, gap);
            ImGui::TextColored(vec(BAD), "limited");
            ImGui::SetItemTooltip("%s at %.0f BPM is %s, outside this knob's range", DIVISIONS[a.division].name, double(bpm), shown(sp, want).c_str());
        }
    } else {
        ImGui::SetNextItemWidth(100.0f * s);
        if (lit_combo("##shape", SHAPE_NAMES[a.shape])) {
            for (std::uint8_t k = 0; k < NUM_SHAPES; ++k)
                if (ImGui::Selectable(SHAPE_NAMES[k], k == a.shape)) a.shape = k, changed = true;
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, gap);
        if (chip(a.lfo_sync ? "BPM" : "Hz", true, colour)) a.lfo_sync = !a.lfo_sync, changed = true;
        ImGui::SetItemTooltip("Rate in Hz (cycles per second), or one cycle per note value at the tempo");
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(width - 100.0f * s - ImGui::CalcTextSize("BPM").x - 2.0f * ImGui::GetStyle().FramePadding.x - 2.0f * gap);
        if (a.lfo_sync) {
            if (lit_combo("##rate", DIVISIONS[a.division].name)) {
                for (std::size_t d = 0; d < NUM_DIVISIONS; ++d)
                    if (ImGui::Selectable((std::string(DIVISIONS[d].name) + " per cycle").c_str(), d == a.division)) a.division = std::uint8_t(d), changed = true;
                ImGui::EndCombo();
            }
        } else {
            char fmt[48];
            std::snprintf(fmt, sizeof fmt, "%%.2f Hz · %.0f ms", 1000.0 / double(a.hz));
            changed |= lit_slider("##hz", &a.hz, LFO_RATE.min, LFO_RATE.max, fmt, ImGuiSliderFlags_Logarithmic);
        }
        ImGui::SetNextItemWidth(width);
        const std::string f = format(sp);
        changed |= ImGui::DragFloatRange2("##range", &a.lo, &a.hi, (sp.max - sp.min) / 400.0f, sp.min, sp.max, ("from " + f).c_str(), ("to " + f).c_str(),
                                          ImGuiSliderFlags_AlwaysClamp | (sp.log ? ImGuiSliderFlags_Logarithmic : 0));
    }
    if (!changed) return moved;
    c.autos[p] = a;
    apply(e.automation(slot, p), a);
    if (a.mode == Automation::OFF) e.effect(slot)->param(p).set(c.values[p]); // back to the hand-set value
    return moved;
}

/// A horizontal level meter from METER_FLOOR_DB to 0 dBFS: green, orange above −12 dB, red above −1 dB.
void meter(const char* label, float peak, float width) {
    const float db = 20.0f * std::log10(std::max(peak, 1e-6f));
    ImGui::TextColored(vec(DIM), "%s", label);
    ImGui::SameLine();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = std::min(3.0f, theme().numbers[N_CONTROL_ROUNDING]);
    dl->AddRectFilled(p, {p.x + width, p.y + h}, rgb(TRACK), r);
    const float fill = std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0f, 1.0f) * width;
    const ImU32 col = db > -1.0f ? rgb(BEAM[1]) : db > -12.0f ? rgb(BEAM[2]) : rgb(GOOD);
    dl->AddRectFilled(p, {p.x + fill, p.y + h}, col, r);
    ImGui::Dummy({width, h});
    ImGui::SameLine();
    ImGui::Text(db <= METER_FLOOR_DB ? " -inf" : "%5.1f", double(db));
}

bool lit_button(const char* label, ImVec2 size) {
    const bool clicked = ImGui::Button(label, size);
    glow_control(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), button_light());
    return clicked;
}

bool lit_small_button(const char* label) {
    const bool clicked = ImGui::SmallButton(label);
    glow_control(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), button_light());
    return clicked;
}

bool lit_combo(const char* label, const char* preview, ImGuiComboFlags flags) {
    const ImVec2 p = ImGui::GetCursorScreenPos(); // before it: an open list is a window of its own
    glow_control(p, p + ImVec2(ImGui::CalcItemWidth(), ImGui::GetFrameHeight()), HALO);
    return ImGui::BeginCombo(label, preview, flags);
}

bool lit_slider(const char* label, float* v, float min, float max, const char* format, ImGuiSliderFlags flags) {
    const bool changed = ImGui::SliderFloat(label, v, min, max, format, flags);
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    glow_control(a, b, HALO);
    // The handle shines too; ImGui does not tell where it is, so this repeats its sum (SliderBehaviorT).
    const float pad = 2.0f, grab = ImGui::GetStyle().GrabMinSize, x = std::clamp(*v, min, max);
    const float t = flags & ImGuiSliderFlags_Logarithmic ? std::log(x / min) / std::log(max / min) : (x - min) / (max - min);
    const float left = a.x + pad + t * (b.x - a.x - 2.0f * pad - grab);
    glow_control({left, a.y + pad}, {left + grab, b.y - pad}, style_colour(ImGuiCol_SliderGrab));
    return changed;
}

/// The window's colours and shapes: the theme's, on a fresh style, as scaling adds up.
void style(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    const float* n = theme().numbers;
    if ((BG >> 8 & 0xff) > 127) ImGui::StyleColorsLight(); // the few colours a theme does not set
    else ImGui::StyleColorsDark();
    s.WindowRounding = 0.0f;
    s.ChildRounding = n[N_PANEL_ROUNDING];
    s.FrameRounding = s.GrabRounding = n[N_CONTROL_ROUNDING];
    s.PopupRounding = n[N_POPUP_ROUNDING];
    s.ChildBorderSize = n[N_PANEL_BORDER];
    s.FramePadding = {10.0f, 6.0f};
    s.ItemSpacing = {10.0f, 8.0f};
    s.WindowPadding = {16.0f, 14.0f};
    s.GrabMinSize = 14.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = vec(INK);
    c[ImGuiCol_TextDisabled] = vec(DIM);
    c[ImGuiCol_WindowBg] = vec(BG);
    c[ImGuiCol_ChildBg] = vec(PANEL, n[N_PANEL_OPACITY]);
    c[ImGuiCol_PopupBg] = vec(TILE);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = vec(BUTTON);
    c[ImGuiCol_Border] = vec(EDGE);
    c[ImGuiCol_FrameBg] = vec(TRACK);
    c[ImGuiCol_FrameBgHovered] = vec(HOVER);
    c[ImGuiCol_FrameBgActive] = vec(PRESSED);
    c[ImGuiCol_SliderGrab] = vec(ACCENT);
    c[ImGuiCol_SliderGrabActive] = vec(BEAM[3]);
    c[ImGuiCol_Button] = vec(BUTTON);
    c[ImGuiCol_ButtonHovered] = vec(HOVER);
    c[ImGuiCol_ButtonActive] = vec(CORD);
    c[ImGuiCol_Header] = vec(ROW);
    c[ImGuiCol_HeaderHovered] = vec(ROW_HOVER);
    c[ImGuiCol_HeaderActive] = vec(CORD);
    c[ImGuiCol_Separator] = vec(LINE);
    c[ImGuiCol_CheckMark] = vec(ACCENT);
    c[ImGuiCol_DragDropTarget] = vec(ACCENT);
    c[ImGuiCol_ScrollbarBg] = vec(PANEL);
    c[ImGuiCol_ScrollbarGrab] = vec(EDGE);
    c[ImGuiCol_Tab] = vec(TAB);
    c[ImGuiCol_Tab].w = 0.862f; // ImGui's own, which vec() would round down
    c[ImGuiCol_TabSelected] = vec(TAB_SELECTED);
    c[ImGuiCol_TabHovered] = vec(HIGHLIGHT, 0.8f);
    c[ImGuiCol_TextSelectedBg] = vec(HIGHLIGHT, 0.35f);
    c[ImGuiCol_NavCursor] = vec(HIGHLIGHT);
    s.ScaleAllSizes(scale);
    s.FontScaleDpi = scale;
    s.FontSizeBase = n[N_FONT_SIZE];
}

/// A toggle that shows ON in `colour` and OFF dimmed; returns true when clicked.
bool toggle(const char* id, bool on, std::uint32_t colour) {
    ImGui::PushStyleColor(ImGuiCol_Button, on ? vec(colour) : vec(BUTTON));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? vec(colour, 0.85f) : vec(HOVER));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? vec(ON_ACCENT) : vec(DIM));
    ImGui::PushID(id);
    const bool clicked = lit_button(on ? " ON " : "OFF");
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    return clicked;
}

/// A small dim heading in capitals.
void heading(const char* text) {
    ImGui::PushFont(nullptr, theme().numbers[N_FONT_SIZE] * 0.85f);
    ImGui::TextColored(vec(DIM), "%s", text);
    ImGui::PopFont();
}

/// The same halo around lettering.
void glow_text(ImDrawList* dl, ImFont* font, float size, ImVec2 p, const char* text, std::uint32_t col, float s) {
    const float strength = theme().numbers[N_GLOW] * breath(p), reach = theme().numbers[N_GLOW_SIZE] * s;
    if (strength <= 0.0f) return;
    widen_clip(dl, reach);
    float alpha = 0.0f; // of 255; what rounding leaves goes to the next copy, so the breathing has no steps
    for (int k = GLOW_LAYERS; k > 0; --k)
        for (int i = 0; i < GLOW_TEXT_WAYS; ++i) {
            alpha = alpha - std::floor(alpha) + 255.0f * strength * GLOW_TEXT_ALPHA;
            const float a = TWO_PI * float(i) / GLOW_TEXT_WAYS, d = reach * float(k) / GLOW_LAYERS;
            dl->AddText(font, size, p + ImVec2(d * std::cos(a), d * std::sin(a)), (rgb(col) & ~IM_COL32_A_MASK) | ImU32(alpha) << IM_COL32_A_SHIFT, text);
        }
    dl->PopClipRect();
}

/// The tuner: the note in the title lettering, a cents scale in the beam colours with a cream needle, then cents and Hz.
/// It detects on the dry input here in the window's thread, so the audio callback does no extra work. True if A4 changed.
bool tuner(Lab& lab, TunerView& t, ImFont* lettering, float s) {
    const std::uint32_t pos = lab.scope_pos.load(std::memory_order_acquire);
    for (std::size_t i = 0; i < Tuner::FRAME; ++i)
        t.frame[i] = lab.scope_in[(pos + SCOPE_N - Tuner::FRAME + i) & (SCOPE_N - 1)].load(std::memory_order_relaxed);
    const double now = ImGui::GetTime();
    if (const float hz = t.tuner.detect(t.frame.data()).hz; hz > 0.0f) {
        const Note n = nearest_note(hz, t.a4);
        t.cents = n.midi == t.midi && now - t.heard < TUNER_HOLD_S ? t.cents + TUNER_SMOOTH * (n.cents - t.cents) : n.cents;
        t.midi = n.midi, t.hz = hz, t.heard = now;
    }
    const bool live = now - t.heard < 0.1, held = now - t.heard < TUNER_HOLD_S, in_tune = held && std::fabs(t.cents) < TUNER_IN_CENTS;

    // Heading, and the reference pitch on the right; it opens a window to change it.
    bool changed = false;
    heading("TUNER");
    char ref[32];
    std::snprintf(ref, sizeof ref, "A4 %.0f Hz", double(t.a4));
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(ref).x - 2.0f * ImGui::GetStyle().FramePadding.x);
    ImGui::PushStyleColor(ImGuiCol_Text, t.a4 == TUNER_A4_HZ ? vec(DIM) : vec(ACCENT));
    if (lit_small_button(ref)) ImGui::OpenPopup("reference");
    ImGui::PopStyleColor();
    ImGui::SetNextWindowPos({ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y + 4.0f * s}, ImGuiCond_Appearing, {1.0f, 0.0f}); // under the button
    if (ImGui::BeginPopup("reference")) {
        heading("REFERENCE PITCH");
        changed |= param_row(A4_SPEC, t.a4, 320.0f * s, s);
        for (float f : {432.0f, 440.0f, 442.0f, 444.0f}) {
            if (f != 432.0f) ImGui::SameLine();
            ImGui::PushID(int(f));
            if (lit_button(f == TUNER_A4_HZ ? "440 standard" : std::to_string(int(f)).c_str())) t.a4 = f, changed = true;
            ImGui::PopID();
        }
        ImGui::TextColored(vec(DIM), "A4 = 440 Hz is the standard (ISO 16).\nRight-click the slider to go back to it.");
        ImGui::EndPopup();
    }

    // The note, centred: yellow (the beams' core) when in tune, cream when not, dim while held after the string fades.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const std::string note = held ? note_name(t.midi) : "-", octave = held ? std::to_string(t.midi / 12 - 1) : "";
    ImGui::PushFont(lettering, TUNER_NOTE_PX);
    const ImVec2 sz = ImGui::CalcTextSize(note.c_str());
    ImFont* font = ImGui::GetFont();
    ImGui::PopFont();
    const ImVec2 at = {p.x + 0.5f * (w - sz.x), p.y};
    const ImU32 col = !held ? rgb(DIM, 0.5f) : rgb(in_tune ? BEAM[3] : CREAM, live ? 1.0f : 0.5f);
    if (held) { // not under the waiting dash: a coloured shadow would split it in two
        glow_text(dl, font, TUNER_NOTE_PX, at, note.c_str(), in_tune ? BEAM[3] : CREAM, s);
        dl->AddText(font, TUNER_NOTE_PX, at + ImVec2(2.5f * s, 3.0f * s), rgb(SHADOW), note.c_str());
    }
    dl->AddText(font, TUNER_NOTE_PX, at, col, note.c_str());
    dl->AddText({at.x + sz.x + 4.0f * s, at.y + sz.y - ImGui::GetFontSize() - 6.0f * s}, rgb(DIM, live ? 1.0f : 0.5f), octave.c_str());
    ImGui::Dummy({w, sz.y + 4.0f * s});

    // The scale: −50…+50 cents, deep red at the ends to the yellow core in the middle, ticks every 10 cents.
    p = ImGui::GetCursorScreenPos();
    const float h = 32.0f * s, mid = p.x + 0.5f * w;
    auto x_of = [&](float c) { return mid + 0.5f * w * std::clamp(c, -50.0f, 50.0f) / 50.0f; };
    constexpr int SEGMENTS = 50;
    for (int i = 0; i < SEGMENTS; ++i) {
        const float c0 = -50.0f + 100.0f * float(i) / SEGMENTS, c1 = c0 + 100.0f / SEGMENTS;
        const ImU32 c = beam_colour(1.0f - std::fabs(0.5f * (c0 + c1)) / 50.0f);
        dl->AddRectFilled({x_of(c0), p.y + 0.35f * h}, {x_of(c1), p.y + 0.65f * h}, (c & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, in_tune ? 230 : 110));
    }
    for (int c = -50; c <= 50; c += 10) {
        const float th = c == 0 ? 0.5f * h : 0.2f * h;
        dl->AddLine({x_of(float(c)), p.y + 0.5f * h - th}, {x_of(float(c)), p.y + 0.5f * h + th}, rgb(c == 0 ? INK : DIM, c == 0 ? 0.9f : 0.5f), 1.0f * s);
    }
    if (held) { // the needle: a cream bar with a small head
        const float x = x_of(t.cents), a = live ? 1.0f : 0.5f;
        dl->AddRectFilled({x - 1.5f * s, p.y}, {x + 1.5f * s, p.y + h}, rgb(in_tune ? BEAM[3] : CREAM, a), 1.0f * s);
        dl->AddTriangleFilled({x - 5.0f * s, p.y - 2.0f * s}, {x + 5.0f * s, p.y - 2.0f * s}, {x, p.y + 5.0f * s}, rgb(in_tune ? BEAM[3] : CREAM, a));
    }
    ImGui::Dummy({w, h});

    // Cents and Hz, centred.
    char line[48] = "Play a string";
    if (held) std::snprintf(line, sizeof line, "%+.0f cents  ·  %.1f Hz", double(t.cents), double(t.hz));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 0.5f * (w - ImGui::CalcTextSize(line).x));
    ImGui::TextColored(vec(held ? INK2 : DIM, live || !held ? 1.0f : 0.6f), "%s", line);
    return changed;
}

/// The name in the concept's lettering: cream with a black outline and a hard black shadow.
void title(const char* text, ImFont* lettering, float s) {
    ImGui::PushFont(lettering, theme().numbers[N_TITLE_SIZE]);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize(), o = 1.4f * s;
    glow_text(dl, font, fs, p, text, ACCENT, s);
    dl->AddText(font, fs, p + ImVec2(3.0f * s, 3.5f * s), rgb(SHADOW), text);
    for (ImVec2 d : {ImVec2(-o, 0), ImVec2(o, 0), ImVec2(0, -o), ImVec2(0, o)}) dl->AddText(font, fs, p + d, rgb(SHADOW), text);
    dl->AddText(font, fs, p, rgb(CREAM), text);
    ImGui::Dummy(ImGui::CalcTextSize(text) + ImVec2(4.0f * s, 4.0f * s));
    ImGui::PopFont();
}

/// The beams in miniature: a band of stripes across the top, yellow core outwards to deep red.
void beam_band(ImVec2 p, float width, float s) {
    constexpr int ORDER[] = {0, 1, 2, 3, 2, 1, 0};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    glow_box(dl, p, {p.x + width, p.y + 7.0f * s}, 0.0f, BEAM[1], s);
    for (int i = 0; i < 7; ++i) dl->AddRectFilled({p.x, p.y + float(i) * s}, {p.x + width, p.y + float(i + 1) * s}, rgb(BEAM[ORDER[i]]));
}

/// One pedal of the chain: colour stripe (or filled when selected), or the theme's pictures; number, name, category and its
/// on/off light.
void draw_tile(ImDrawList* dl, const Look& look, ImVec2 p, ImVec2 sz, std::size_t i, const EffectInfo& info, bool on, bool selected, ImVec2 led, float s) {
    const std::uint32_t col = category_colour(info.category);
    const float r = theme().numbers[N_PEDAL_ROUNDING] * s, border = theme().numbers[N_PEDAL_BORDER] * s, pad = 10.0f * s, a = on ? 1.0f : 0.45f;
    ImTextureData* picture = look.picture(F_PEDAL);
    ImTextureData* light = look.picture(F_PEDAL_LIGHT);
    const bool filled = selected && picture == nullptr; // the whole tile in its colour, so the ink on it changes
    if (on) glow_box(dl, p, p + sz, r, col, s);
    if (picture != nullptr) {
        dl->AddImage(picture->GetTexRef(), p, p + sz);
    } else {
        dl->AddRectFilled(p, p + sz, selected ? rgb(col) : rgb(TILE), r);
        if (!selected) {
            if (border > 0.0f) dl->AddRect(p, p + sz, rgb(EDGE), r, ImDrawFlags_None, border);
            dl->AddRectFilled(p, {p.x + sz.x, p.y + 6.0f * s}, rgb(col, a), r, ImDrawFlags_RoundCornersTop);
        }
    }
    if (light != nullptr) dl->AddImage(light->GetTexRef(), p, p + sz, {0, 0}, {1, 1}, rgb(col, a));
    if (selected && picture != nullptr) dl->AddRect(p, p + sz, rgb(col), r, ImDrawFlags_None, 2.0f * s);
    const ImU32 ink = filled ? rgb(ON_ACCENT) : rgb(INK, a), dim = filled ? rgb(ON_ACCENT, 0.7f) : rgb(DIM, a);
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    dl->AddText(font, fs * 0.85f, {p.x + pad, p.y + pad + 2.0f * s}, dim, std::to_string(i + 1).c_str());
    dl->AddText(font, fs * 1.05f, {p.x + pad, p.y + pad + fs * 1.05f}, ink, info.name, nullptr, sz.x - 2.0f * pad);
    dl->AddText(font, fs * 0.8f, {p.x + pad, p.y + sz.y - pad - fs * 0.8f}, dim, info.category);
    const float lr = 6.0f * s;
    if (on) glow_box(dl, led - ImVec2(lr, lr), led + ImVec2(lr, lr), lr, col, s);
    if (on && !filled) dl->AddCircleFilled(led, lr * 2.0f, rgb(col, 0.22f));
    dl->AddCircleFilled(led, lr, on ? (filled ? rgb(CREAM) : rgb(col)) : rgb(CORD));
    dl->AddCircle(led, lr, rgb(SHADOW, 0.7f), 0, 1.4f * s);
}

/// A cable along the given points, with a small arrow halfway along each horizontal run showing the signal's way.
void draw_cable(ImDrawList* dl, std::vector<ImVec2> pts, float s) {
    dl->AddPolyline(pts.data(), int(pts.size()), rgb(CORD), ImDrawFlags_None, theme().numbers[N_CABLE_WIDTH] * s);
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        const ImVec2 a = pts[i], b = pts[i + 1];
        if (std::fabs(a.y - b.y) > 0.5f || std::fabs(a.x - b.x) < 24.0f * s) continue;
        const float d = b.x > a.x ? 1.0f : -1.0f, mx = 0.5f * (a.x + b.x), k = 5.0f * s;
        dl->AddTriangleFilled({mx + d * k, a.y}, {mx - d * k, a.y - k}, {mx - d * k, a.y + k}, rgb(DIM));
    }
}

/// A jack socket with its label above.
void draw_jack(ImDrawList* dl, ImVec2 c, const char* label, float s) {
    dl->AddCircleFilled(c, 9.0f * s, rgb(TRACK));
    dl->AddCircle(c, 9.0f * s, rgb(INK2), 0, 2.0f * s);
    dl->AddCircleFilled(c, 4.0f * s, rgb(SHADOW));
    const ImVec2 t = ImGui::CalcTextSize(label);
    dl->AddText({c.x - t.x / 2.0f, c.y - 14.0f * s - t.y}, rgb(DIM), label);
}

/// Writes every factory file except the start chain, if the presets folder does not exist yet.
void install_factory() {
    std::error_code ec;
    if (std::filesystem::exists(config_dir() / "presets", ec)) return;
    for (std::size_t i = 0; i < FACTORY_COUNT; ++i)
        if (std::strcmp(FACTORY[i].name, "start.txt") != 0) write_file(config_dir() / utf8(FACTORY[i].name), sim::text(&FACTORY[i]));
}

/// The factory's start chain.
std::string factory_start() { return sim::text(sim::find(FACTORY, FACTORY_COUNT, "start.txt")); }

Screen::Screen(Lab& lab_, Hooks hooks_)
    : lab(lab_), hooks(std::move(hooks_)), presets(config_dir() / "presets"), loop_file(config_dir() / "loop.txt"),
      tuner_file(config_dir() / "tuner.txt"), updates(config_dir() / "updates.txt") {
    install_factory();
    cards = read_chain(lab.sw->live());
    sel = cards.empty() ? -1 : 0;
    chain_seen = lab.chain_gen.load();
    std::istringstream in(read_file(loop_file));
    for (std::string line; std::getline(in, line) && loop.size() < LOOP_MAX;) {
        if (!line.empty() && line.back() == '\r') line.pop_back(); // a file saved with Windows line endings
        if (!line.empty()) loop.push_back(line);
    }
    if (const float a4 = std::strtof(read_file(tuner_file).c_str(), nullptr); a4 >= TUNER_A4_MIN && a4 <= TUNER_A4_MAX) tuner_view.a4 = a4;
}

void Screen::say(const std::string& m) {
    message = m;
    message_until = ImGui::GetTime() + 6.0;
}

/// Loads a saved preset into the spare chain and crossfades to it, so playing never stops; the old preset's delay and
/// reverb tails ring on. Remembers it as one of the last two.
void Screen::load_preset(std::string name) { // a copy: Space passes loaded_before, which this changes
    std::string text;
    presets.read(name, text);
    if (play(name, text)) say("Loaded \"" + name + "\"");
}

/// Loads preset text into the spare chain and switches to it; false (and a message) if it does not load.
bool Screen::play(const std::string& name, const std::string& text) {
    std::string err = text.empty() ? "the file is missing or empty" : "";
    ChainSwitch& sw = *lab.sw;
    if (!sw.spare_free()) sw.cut(); // a tail from the last switch is still ringing: fade it out
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(SPARE_WAIT_MS);
    while (!sw.spare_free() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (!sw.spare_free()) edited(lab, [&] { sw.settle(); }); // the audio is not running, so nothing fades: drop the tail
    if (err.empty()) err = sim::load_words(sw.spare(), text);
    if (err.empty()) sw.swap();
    cards = read_chain(sw.live());
    sel = cards.empty() ? -1 : std::clamp(sel, 0, int(cards.size()) - 1);
    if (!err.empty()) {
        say("Preset \"" + name + "\": " + err);
        return false;
    }
    std::snprintf(preset, sizeof preset, "%s", name.c_str());
    if (name != loaded_now) loaded_before = loaded_now, loaded_now = name;
    return true;
}

void Screen::import_preset(const std::filesystem::path& file) {
    const std::string text = read_file(file);
    std::string base = clean_name(file.stem().u8string().c_str()), old;
    if (base.empty()) base = "Imported";
    std::string name = base;
    for (int k = 2; presets.read(name, old) && old != text; ++k) name = base + " " + std::to_string(k); // never overwrite a different preset
    if (!play(name, text)) return;
    say(presets.write(name, text) ? "Imported \"" + name + "\" into " + presets.dir().string() : "Could not write the preset to " + presets.dir().string());
}

bool Screen::play_loop(std::size_t k) {
    if (k >= loop.size()) return false;
    load_preset(loop[k]);
    return true;
}

bool Screen::set_knob(const KnobRef& k, float fraction) {
    for (std::size_t i = 0; i < cards.size(); ++i) {
        Card& c = cards[i];
        const EffectInfo& info = *c.entry->info;
        if (k.effect != info.id) continue;
        if (k.param == "on") {
            c.bypass = fraction < 0.5f;
            lab.sw->live().set_bypass(i, c.bypass);
            return true;
        }
        for (std::size_t p = 0; p < info.num_params; ++p) {
            const ParamSpec& sp = info.params[p];
            if (k.param != sp.id) continue;
            c.values[p] = sp.log ? sp.min * std::pow(sp.max / sp.min, fraction) : sp.min + (sp.max - sp.min) * fraction;
            if (c.autos[p].mode == Automation::OFF) lab.sw->live().effect(i)->param(p).set(c.values[p]);
            return true;
        }
    }
    return false;
}

/// One tap of tap tempo: the average of the last TAP_COUNT taps sets the live preset's tempo.
void Screen::tap() {
    const double t = ImGui::GetTime();
    if (!taps.empty() && t - taps.back() > TAP_RESET_S) taps.clear();
    taps.push_back(t);
    if (taps.size() > TAP_COUNT) taps.erase(taps.begin());
    if (taps.size() >= 2) lab.sw->live().tempo().set(float(60.0 * double(taps.size() - 1) / (taps.back() - taps.front())));
}

/// Writes the loop to its file.
void Screen::save_loop() {
    std::string text;
    for (const std::string& n : loop) text += n + "\n";
    write_file(loop_file, text);
}

/// A bug report: their words, the program's part, then everything needed to rebuild the chain. Returns the file, or empty.
std::filesystem::path Screen::write_report(const std::string& words) {
    const char* home = std::getenv(HOME_VAR);
    auto tidy = [&](std::string t) { // no user names: the home folder becomes ~
        for (std::size_t at; home != nullptr && *home && (at = t.find(home)) != std::string::npos;) t.replace(at, std::strlen(home), "~");
        return t;
    };
    const std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
    Engine& e = lab.sw->live();
    std::ostringstream r;
    r << "Spidola bug report\n"
      << "version: " << LAB_VERSION << " (commit " << LAB_COMMIT << ")\n"
      << "time: " << stamp << "\n"
      << "system: " << os_name() << "\n"
      << "\n--- What happened (their words) ---\n" << words << "\n"
      << "\n--- Computer ---\n" << computer_words()
      << hooks.report()
      << "\n--- Chain (preset words; save as a .txt in the presets folder to load it) ---\n" << sim::chain_words(e)
      << "selected pedal: " << (sel >= 0 ? std::to_string(sel + 1) + " " + cards[std::size_t(sel)].entry->info->name : std::string("none")) << "\n"
      << "CPU: " << lab.cpu_avg.load() << " % average, " << shown_cpu_max << " % peak\n"
      << "preset switch: " << (lab.sw->spare_free() ? "idle" : "a tail is ringing") << "\n"
      << "\n--- Presets ---\n"
      << "loaded now: " << (loaded_now.empty() ? "-" : loaded_now) << ", before: " << (loaded_before.empty() ? "-" : loaded_before) << "\n"
      << "preset loop:";
    for (const std::string& n : loop) r << " [" << n << "]";
    r << "\n";
    for (const std::string& n : presets.names()) {
        std::string text;
        presets.read(n, text);
        r << "[" << n << "]\n" << text;
    }
    r << "\n--- Tuner ---\nA4 = " << tuner_view.a4 << " Hz, last note " << (tuner_view.midi >= 0 ? note_name(tuner_view.midi) : "-") << " at " << tuner_view.hz << " Hz\n"
      << "\n--- Settings ---\nconfig folder: " << tidy(config_dir().string()) << "\nblock " << BLOCK << " samples at " << SAMPLE_RATE
      << " Hz, " << MAX_SLOTS << " blocks per chain, spillover " << (SPILLOVER ? "on" : "off") << "\n"
      << "theme: " << look->name() << (look->problem().empty() ? "" : " (" + look->problem() + ")") << "\n"
      << "\n--- Recent messages ---\n";
    for (const auto& [t, m] : history) r << "[" << int(t) << " s] " << m << "\n";
    const std::filesystem::path file = hooks.report_dir / (std::string(LAB_VERSION) + "_" + stamp + ".txt");
    return write_file(file, tidy(r.str())) ? file : std::filesystem::path();
}

/// One frame: the keys, then every panel from the header down to the footer.
void Screen::draw(Look& window_look, float s) {
    look = &window_look;
    ImFont* const lettering = look->lettering();
    if (theme_picked && !look->problem().empty()) say(look->problem());
    theme_picked = false;
    ImGuiIO& io = ImGui::GetIO();
    bool rebuild = false;
    if (const unsigned g = lab.chain_gen.load(); g != chain_seen) { // the chain was replaced, e.g. by the DAW
        chain_seen = g;
        cards = read_chain(lab.sw->live());
        sel = cards.empty() ? -1 : std::clamp(sel, 0, int(cards.size()) - 1);
    }

    // Keys, unless a text box has them: Space = the other of the last two presets, 1–9 = the preset loop, T = tap tempo,
    // M = mute, comma = Settings, Delete = remove the selected pedal; the program adds its own (SCREEN_KEYS, hooks.key_list).
    if (!message.empty() && (history.empty() || history.back().second != message)) { // remember what the footer said
        history.emplace_back(ImGui::GetTime(), message);
        if (history.size() > REPORT_HISTORY) history.erase(history.begin());
    }
    if (!io.WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !loaded_before.empty()) load_preset(loaded_before);
        for (int k = 0; k < 9; ++k)
            if ((ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_1 + k), false) || ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_Keypad1 + k), false)) &&
                std::size_t(k) < loop.size())
                load_preset(loop[std::size_t(k)]);
        if (ImGui::IsKeyPressed(ImGuiKey_T, false)) tap();
        if (ImGui::IsKeyPressed(ImGuiKey_M, false)) lab.mute.store(!lab.mute.load());
        if (ImGui::IsKeyPressed(ImGuiKey_Comma, false)) settings_wanted = true; // also Ctrl+, (Cmd+, on a Mac), the usual place
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && sel >= 0) {
            cards.erase(cards.begin() + sel);
            sel = std::min(sel, int(cards.size()) - 1);
            rebuild = true;
        }
        if (hooks.keys) hooks.keys();
    }

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("lab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImVec2 uv, uv_px; // the background picture's coordinates at the window's corner, and per px
    if (ImTextureData* back = look->picture(F_BACKGROUND)) { // fills the window; what does not fit is cut off both sides
        const float fit = std::max(io.DisplaySize.x / float(back->Width), io.DisplaySize.y / float(back->Height));
        uv_px = ImVec2(1.0f / (fit * float(back->Width)), 1.0f / (fit * float(back->Height)));
        uv = ImVec2(0.5f, 0.5f) - io.DisplaySize * uv_px * 0.5f;
        const ImVec2 cell = io.DisplaySize / BACK_TILES, step = cell * uv_px;
        for (int i = 0; i < BACK_TILES * BACK_TILES; ++i) {
            const ImVec2 n(float(i % BACK_TILES), float(i / BACK_TILES)), m = n + ImVec2(1.0f, 1.0f);
            ImGui::GetWindowDrawList()->AddImage(back->GetTexRef(), n * cell, m * cell, uv + n * step, uv + m * step);
        }
    }
    ImDrawList* below = ImGui::GetWindowDrawList();
    ImDrawListSplitter layers; // 0: the frost, drawn last, when the panels' places are known; 1: everything else
    layers.Split(below, 2);
    layers.SetCurrentChannel(below, 1);
    beam_band({0, 0}, io.DisplaySize.x, s);
    ImGui::Dummy({0, 2.0f * s});
    const float band_w = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    const float head_h = HEADER_H * s, left_w = band_w - (SPEC_W + TUNER_W + LOOP_W) * s - 3.0f * gap;

    // Top left: name, audio, input, volume, meters, CPU, presets.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, vec(BG, look->picture(F_BACKGROUND) ? 0.0f : 1.0f)); // let a picture show
    ImGui::BeginChild("head", {left_w, head_h}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    title(hooks.title, lettering, s);
    hooks.status(s);
    ImGui::SameLine(0.0f, 18.0f * s);
    float vol = lab.sw->live().volume().get();
    ImGui::PushID("volume");
    if (param_row(Engine::VOLUME, vol, 150.0f * s, s)) lab.sw->live().volume().set(vol);
    ImGui::PopID();
    ImGui::SameLine();
    ImGui::TextColored(vec(DIM), "Volume");
    ImGui::SameLine(0.0f, 12.0f * s);
    const bool muted = lab.mute.load();
    ImGui::PushStyleColor(ImGuiCol_Button, muted ? vec(BAD) : ImGui::GetStyleColorVec4(ImGuiCol_Button));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, muted ? vec(BAD, 0.85f) : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    if (lit_button(muted ? "MUTED" : "Mute")) lab.mute.store(!muted);
    ImGui::PopStyleColor(2);
    ImGui::SetItemTooltip("Silences the output, e.g. while talking (key M). The tuner still listens");

    shown_in = std::max(lab.peak_in.exchange(0.0f), shown_in * 0.93f);
    shown_out = std::max(lab.peak_out.exchange(0.0f), shown_out * 0.93f);
    if (ImGui::GetTime() > cpu_max_reset) {
        shown_cpu_max = lab.cpu_max.exchange(0.0f);
        cpu_max_reset = ImGui::GetTime() + 1.0;
    }
    meter("In", shown_in, 110.0f * s);
    ImGui::SameLine(0.0f, 16.0f * s);
    meter("Out", shown_out, 110.0f * s);
    ImGui::SameLine(0.0f, 16.0f * s);
    ImGui::TextColored(vec(DIM), "CPU %.2f %% · peak %.2f %%", double(lab.cpu_avg.load()), double(shown_cpu_max));

    ImGui::SetNextItemWidth(170.0f * s);
    const bool enter = ImGui::InputTextWithHint("##name", "preset name", preset, sizeof preset, ImGuiInputTextFlags_EnterReturnsTrue);
    glow_control(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), HALO);
    ImGui::SameLine();
    if ((lit_button("Save") || enter) && *preset) {
        const std::string name = clean_name(preset);
        std::snprintf(preset, sizeof preset, "%s", name.c_str());
        say(presets.write(name, sim::chain_words(lab.sw->live())) ? "Saved preset \"" + name + "\" in " + presets.dir().string()
                                                               : "Could not write the preset to " + presets.dir().string());
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150.0f * s);
    if (lit_combo("##load", "Load", ImGuiComboFlags_HeightLarge)) {
        const std::vector<std::string> names = presets.names();
        for (const std::string& name : names)
            if (ImGui::Selectable(name.c_str(), name == loaded_now)) load_preset(name);
        if (names.empty()) ImGui::TextColored(vec(DIM), "No presets yet: type a name and press Save");
        ImGui::Separator();
        if (hooks.browse_preset && ImGui::Selectable("Import a preset file...")) hooks.browse_preset();
        if (hooks.open_folder && ImGui::Selectable("Open the presets folder")) {
            std::error_code ec;
            std::filesystem::create_directories(presets.dir(), ec);
            hooks.open_folder(presets.dir());
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (lit_button("Clear")) {
        load_chain(lab, "");
        cards.clear();
        sel = -1;
    }
    ImGui::SameLine();
    if (lit_button("Send to pedal")) { // saves the chain on the pedal under the name in the box and plays it
        const std::string name = clean_name(*preset ? preset : PEDAL_DEFAULT_NAME), port = lab::find_pedal();
        const std::string err = port.empty() ? "no pedal found: connect it over USB" : lab::send_preset(port, name, sim::chain_words(lab.sw->live()));
        say(err.empty() ? "Sent \"" + name + "\" to the pedal on " + port : "Send to pedal: " + err);
    }
    ImGui::SetItemTooltip("Saves this chain on the pedal under the preset name and plays it");
    ImGui::EndChild();
    ImGui::PopStyleColor();

    // Top middle: the spectrum.
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginChild("spectrum", {SPEC_W * s, head_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
    heading("SPECTRUM");
    ImGui::SameLine();
    ImGui::TextColored(vec(BEAM[2]), " output");
    ImGui::SameLine();
    ImGui::TextColored(vec(CREAM, 0.7f), " input");
    spectrum(lab, spec_in, spec_out, ImGui::GetContentRegionAvail(), s);
    ImGui::EndChild();

    // Beside it: the tuner, always on, on the dry input.
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginChild("tuner", {TUNER_W * s, head_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
    if (tuner(lab, tuner_view, lettering, s)) {
        char text[16];
        std::snprintf(text, sizeof text, "%.1f\n", double(tuner_view.a4));
        write_file(tuner_file, text);
    }
    ImGui::EndChild();

    // Top right: the preset loop.
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginChild("loop", {LOOP_W * s, head_h}, ImGuiChildFlags_Borders);
    heading("PRESET LOOP");
    ImGui::SameLine();
    ImGui::TextColored(vec(DIM, 0.7f), " keys 1-9, Space");
    int move = -1, dir = 0, drop = -1, loop_from = -1, loop_to = -1;
    { // one column, or two when the list would push the Add button out of the panel
        const ImVec2 top = ImGui::GetCursorPos();
        const float row_h = ImGui::GetTextLineHeightWithSpacing(), spacing = ImGui::GetStyle().ItemSpacing.x;
        const float room = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing();
        const std::size_t rows = loop.size() * row_h <= room ? std::max<std::size_t>(loop.size(), 1) : (loop.size() + 1) / 2;
        const float col_w = loop.size() > rows ? (ImGui::GetContentRegionAvail().x - spacing) / 2.0f : ImGui::GetContentRegionAvail().x;
        for (std::size_t k = 0; k < loop.size(); ++k) {
            const bool now = loop[k] == loaded_now, before = loop[k] == loaded_before;
            ImGui::PushID(int(k));
            ImGui::SetCursorPos({top.x + float(k / rows) * (col_w + spacing), top.y + float(k % rows) * row_h});
            if (now) {
                ImGui::PushStyleColor(ImGuiCol_Header, vec(ACCENT));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, vec(ACCENT, 0.85f));
                ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
            }
            const float space_w = before ? ImGui::CalcTextSize("Space").x + 8.0f * s : 0.0f;
            const std::string label = std::to_string(k + 1) + "  " + loop[k], shown = fit(label, col_w - space_w - 4.0f * s);
            if (ImGui::Selectable((shown + "##item").c_str(), now, ImGuiSelectableFlags_None, {col_w, 0.0f})) load_preset(loop[k]);
            if (now) ImGui::PopStyleColor(3);
            if (shown != label) ImGui::SetItemTooltip("%s", loop[k].c_str());
            if (before) {
                const ImVec2 r = ImGui::GetItemRectMax(), t = ImGui::CalcTextSize("Space");
                ImGui::GetWindowDrawList()->AddText({r.x - t.x - 6.0f * s, r.y - t.y - 2.0f * s}, rgb(ACCENT), "Space");
            }
            if (ImGui::BeginDragDropSource()) { // drag onto another entry to take its place
                const int from = int(k);
                ImGui::SetDragDropPayload("SPIDOLA_LOOP", &from, sizeof from);
                ImGui::TextUnformatted(loop[k].c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("SPIDOLA_LOOP")) loop_from = *static_cast<const int*>(pl->Data), loop_to = int(k);
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem("menu")) {
                if (ImGui::MenuItem("Move up", nullptr, false, k > 0)) move = int(k), dir = -1;
                if (ImGui::MenuItem("Move down", nullptr, false, k + 1 < loop.size())) move = int(k), dir = 1;
                if (ImGui::MenuItem("Remove from the loop")) drop = int(k);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::SetCursorPos({top.x, top.y + float(loop.empty() ? 0 : rows) * row_h});
    }
    if (move >= 0) loop_from = move, loop_to = move + dir;
    if (loop_from >= 0 && loop_from != loop_to) {
        const std::string moved = loop[std::size_t(loop_from)];
        loop.erase(loop.begin() + loop_from);
        loop.insert(loop.begin() + loop_to, moved);
        save_loop();
    }
    if (drop >= 0) {
        loop.erase(loop.begin() + drop);
        save_loop();
    }
    if (loop.empty()) ImGui::TextWrapped("Save presets, then add them here. Keys 1–9 load them; Space goes back to the one before.");
    const std::string name = clean_name(preset);
    const bool can_add = !name.empty() && loop.size() < LOOP_MAX && std::find(loop.begin(), loop.end(), name) == loop.end() &&
                         presets.exists(name);
    ImGui::BeginDisabled(!can_add);
    if (lit_button(name.empty() ? "+ Add the current preset" : ("+ Add \"" + name + "\"").c_str())) {
        loop.push_back(name);
        save_loop();
    }
    ImGui::EndDisabled();
    if (!can_add && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Save the chain as a preset first. The loop holds up to 9 presets, each once.");
    ImGui::EndChild();

    // The chain: pedals left to right, in one row or two balanced rows joined by a cable.
    ImGui::Spacing();
    const float footer = ImGui::GetTextLineHeightWithSpacing() * 1.6f;
    const float chain_h = (2.0f * TILE_H + ROW_GAP + 76.0f) * s;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, vec(PANEL, theme().numbers[N_CHAIN_OPACITY]));
    ImGui::BeginChild("chain", {0, chain_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleColor();
    const ImGuiWindow* chain = ImGui::GetCurrentWindow();
    heading("CHAIN");
    ImGui::SameLine();
    ImGui::BeginDisabled(cards.size() >= MAX_SLOTS);
    ImGui::PushStyleColor(ImGuiCol_Button, vec(ACCENT));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(BEAM[3]));
    ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
    if (lit_button("+ Add effect")) ImGui::OpenPopup("add");
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(vec(DIM, 0.8f), "  Click a pedal to edit it · drag it to move it · click its light · right-click for more");
    { // the preset's tempo, typed, dragged or tapped (key T)
        const float tap_w = ImGui::CalcTextSize("Tap").x + 2.0f * ImGui::GetStyle().FramePadding.x, bpm_w = 110.0f * s;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - tap_w - bpm_w - ImGui::CalcTextSize("TEMPO").x - 2.0f * ImGui::GetStyle().ItemSpacing.x);
        heading("TEMPO");
        ImGui::SameLine();
        float bpm = lab.sw->live().tempo().get();
        ImGui::SetNextItemWidth(bpm_w);
        if (ImGui::DragFloat("##bpm", &bpm, 0.25f, TEMPO.min, TEMPO.max, "%.1f BPM", ImGuiSliderFlags_AlwaysClamp)) lab.sw->live().tempo().set(bpm);
        ImGui::SetItemTooltip("Saved with the preset. Drag, double-click to type, or tap (key T)");
        ImGui::SameLine();
        if (lit_button("Tap")) tap();
    }
    if (ImGui::BeginPopup("add")) {
        std::vector<const char*> shown; // categories already in the menu
        for (std::size_t r = 0; r < REGISTRY_SIZE; ++r) { // categories in registry order, each once
            const char* cat = REGISTRY[r].info->category;
            if (REGISTRY[r].info->hidden || std::any_of(shown.begin(), shown.end(), [&](const char* c) { return std::strcmp(c, cat) == 0; })) continue;
            shown.push_back(cat);
            ImGui::PushStyleColor(ImGuiCol_Text, vec(category_colour(cat)));
            const bool open = ImGui::BeginMenu(cat);
            ImGui::PopStyleColor();
            if (!open) continue;
            for (std::size_t e = 0; e < REGISTRY_SIZE; ++e) {
                const EffectInfo& info = *REGISTRY[e].info;
                if (info.hidden || std::strcmp(info.category, cat) != 0 || !ImGui::MenuItem(info.name)) continue;
                Card c{&REGISTRY[e], {}, false};
                for (std::size_t p = 0; p < info.num_params; ++p) c.values[p] = info.params[p].def;
                cards.push_back(c);
                sel = int(cards.size()) - 1;
                rebuild = true;
            }
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }

    const ImVec2 o = ImGui::GetCursorScreenPos(), area = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::size_t n = cards.size();
    float tw = TILE_W * s, cg = CABLE * s;
    const float th = TILE_H * s, end = 2.0f * CABLE * s; // end: room for a jack and its cable
    auto row_w = [&](std::size_t k) { return k == 0 ? 0.0f : float(k) * tw + float(k - 1) * cg; };
    const bool two = n > 1 && row_w(n) + 2.0f * end > area.x;
    const std::size_t top = two ? (n + 1) / 2 : n; // equal rows, or the upper one longer by one
    if (row_w(top) + 2.0f * end > area.x) { // a narrow window: shrink the pedals until a row fits
        const float f = std::max(0.4f, (area.x - 2.0f * end) / row_w(top));
        tw *= f, cg *= f;
    }
    const float y0 = o.y + (area.y - (two ? 2.0f * th + ROW_GAP * s : th)) / 2.0f, y1 = y0 + th + ROW_GAP * s;
    auto tile_pos = [&](std::size_t i) {
        const bool lower = i >= top;
        const std::size_t k = lower ? n - top : top, j = lower ? i - top : i;
        return ImVec2(o.x + (area.x - row_w(k)) / 2.0f + float(j) * (tw + cg), lower ? y1 : y0);
    };
    if (n == 0) {
        const float ym = o.y + area.y / 2.0f;
        const char* hint = "The chain is empty: press + Add effect";
        draw_cable(dl, {{o.x + end / 2, ym}, {o.x + area.x - end / 2, ym}}, s);
        draw_jack(dl, {o.x + end / 2, ym}, "IN", s);
        draw_jack(dl, {o.x + area.x - end / 2, ym}, "OUT", s);
        const ImVec2 t = ImGui::CalcTextSize(hint);
        dl->AddText({o.x + (area.x - t.x) / 2, ym - t.y - 12.0f * s}, rgb(DIM), hint);
    } else {
        const ImVec2 first_p = tile_pos(0), last_p = tile_pos(n - 1);
        const ImVec2 in_j{first_p.x - cg - 10.0f * s, first_p.y + th / 2}, out_j{last_p.x + tw + cg + 10.0f * s, last_p.y + th / 2};
        draw_cable(dl, {in_j, {first_p.x, in_j.y}}, s);
        draw_cable(dl, {{last_p.x + tw, out_j.y}, out_j}, s);
        for (std::size_t i = 0; i + 1 < n; ++i) {
            const ImVec2 a = tile_pos(i), b = tile_pos(i + 1);
            if (a.y == b.y) {
                draw_cable(dl, {{a.x + tw, a.y + th / 2}, {b.x, b.y + th / 2}}, s);
            } else { // the return: right of the upper row, down, back left between the rows, down into the lower row
                const float xr = a.x + tw + cg / 2, xl = b.x - cg / 2, ym = a.y + th + ROW_GAP * s / 2;
                draw_cable(dl, {{a.x + tw, a.y + th / 2}, {xr, a.y + th / 2}, {xr, ym}, {xl, ym}, {xl, b.y + th / 2}, {b.x, b.y + th / 2}}, s);
            }
        }
        draw_jack(dl, in_j, "IN", s);
        draw_jack(dl, out_j, "OUT", s);
    }
    int drag_from = -1, drag_to = -1, remove = -1;
    for (std::size_t i = 0; i < n; ++i) {
        Card& c = cards[i];
        const EffectInfo& info = *c.entry->info;
        const ImVec2 p = tile_pos(i), led{p.x + tw - 16.0f * s, p.y + th - 16.0f * s};
        ImGui::PushID(int(i));
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("pedal", {tw, th});
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            const ImVec2 d = io.MousePos - led;
            if (d.x * d.x + d.y * d.y < 196.0f * s * s) { // within 14 px of the light
                c.bypass = !c.bypass;
                lab.sw->live().set_bypass(i, c.bypass);
            } else {
                sel = int(i);
            }
        }
        if (ImGui::BeginDragDropSource()) {
            const int from = int(i);
            ImGui::SetDragDropPayload("SPIDOLA_PEDAL", &from, sizeof from);
            ImGui::TextColored(vec(category_colour(info.category)), "%s", info.name);
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginPopupContextItem("menu")) {
            if (ImGui::MenuItem(c.bypass ? "Switch on" : "Switch off")) {
                c.bypass = !c.bypass;
                lab.sw->live().set_bypass(i, c.bypass);
            }
            if (ImGui::MenuItem("Remove")) remove = int(i);
            ImGui::EndPopup();
        }
        draw_tile(dl, *look, p, {tw, th}, i, info, !c.bypass, int(i) == sel, led, s);
        if (ImGui::IsItemHovered() && int(i) != sel) dl->AddRect(p, p + ImVec2(tw, th), rgb(INK2, 0.5f), theme().numbers[N_PEDAL_ROUNDING] * s, ImDrawFlags_None, 1.5f * s);
        ImGui::PopID();
    }
    if (const ImGuiPayload* dragged = ImGui::GetDragDropPayload(); dragged != nullptr && dragged->IsDataType("SPIDOLA_PEDAL") && n > 0) {
        // A pedal is being dragged: it goes into the gap nearest the mouse in the row under it, shown by a bar.
        const bool lower = two && io.MousePos.y > y0 + th + ROW_GAP * s / 2.0f;
        const std::size_t first = lower ? top : 0, last = lower ? n : top;
        std::size_t gap = first;
        while (gap < last && tile_pos(gap).x + tw / 2.0f < io.MousePos.x) ++gap;
        const float bx = gap < last ? tile_pos(gap).x - cg / 2.0f : tile_pos(last - 1).x + tw + cg / 2.0f, by = lower ? y1 : y0;
        const int from = *static_cast<const int*>(dragged->Data);
        if (ImRect(o, o + area).Contains(io.MousePos) && int(gap) != from && int(gap) != from + 1) // a move, not its own place
            dl->AddRectFilled({bx - 3.0f * s, by - 6.0f * s}, {bx + 3.0f * s, by + th + 6.0f * s}, rgb(ACCENT), std::min(3.0f, theme().numbers[N_CONTROL_ROUNDING]) * s);
        if (ImGui::BeginDragDropTargetCustom(ImRect(o, o + area), ImGui::GetID("chain_drop"))) {
            if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("SPIDOLA_PEDAL", ImGuiDragDropFlags_AcceptNoDrawDefaultRect))
                drag_from = *static_cast<const int*>(pl->Data), drag_to = int(gap);
            ImGui::EndDragDropTarget();
        }
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(area);
    ImGui::EndChild();
    if (drag_from >= 0 && drag_to != drag_from && drag_to != drag_from + 1) { // drag_to: the gap before card drag_to
        const Card moved = cards[std::size_t(drag_from)];
        cards.erase(cards.begin() + drag_from);
        const int at = drag_to > drag_from ? drag_to - 1 : drag_to;
        cards.insert(cards.begin() + at, moved);
        sel = at;
        rebuild = true;
    }
    if (remove >= 0) {
        cards.erase(cards.begin() + remove);
        sel = std::min(sel, int(cards.size()) - 1);
        rebuild = true;
    }

    // The selected pedal's parameters.
    const float bottom_h = std::max(150.0f * s, ImGui::GetContentRegionAvail().y - footer);
    ImGui::BeginChild("params", {ImGui::GetContentRegionAvail().x - hooks.side_w * s - (hooks.side ? gap : 0.0f), bottom_h}, ImGuiChildFlags_Borders);
    if (sel >= 0 && sel < int(cards.size()) && !rebuild) {
        Card& c = cards[std::size_t(sel)];
        const EffectInfo& info = *c.entry->info;
        const std::uint32_t col = category_colour(info.category);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(6.0f * s, ImGui::GetFrameHeight() * 1.25f), rgb(col), std::min(3.0f, theme().numbers[N_CONTROL_ROUNDING]) * s);
        ImGui::Indent(16.0f * s);
        ImGui::PushFont(nullptr, theme().numbers[N_FONT_SIZE] * 1.35f);
        ImGui::Text("%s", info.name);
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(vec(col), "%s", info.category);
        ImGui::SameLine(0.0f, 20.0f * s);
        if (toggle("on", !c.bypass, col)) {
            c.bypass = !c.bypass;
            lab.sw->live().set_bypass(std::size_t(sel), c.bypass);
            touched_ = {info.id, "on"};
        }
        ImGui::SameLine();
        const bool removing = lit_button("Remove");
        ImGui::Unindent(16.0f * s);
        ImGui::Separator();
        const float avail = ImGui::GetContentRegionAvail().x;
        const int ncol = std::clamp(int(avail / (PARAM_COL_W * s)), 1, 3);
        const float col_w = avail / float(ncol);
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, vec(col));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, vec(CREAM));
        for (std::size_t p = 0; p < info.num_params; ++p) {
            if (p % std::size_t(ncol) != 0) ImGui::SameLine(float(p % std::size_t(ncol)) * col_w + ImGui::GetStyle().WindowPadding.x);
            ImGui::PushID(int(p));
            ImGui::BeginGroup();
            if (knob_row(lab.sw->live(), std::size_t(sel), p, c, col_w - 24.0f * s, s, col)) touched_ = {info.id, info.params[p].id};
            ImGui::EndGroup();
            ImGui::PopID();
        }
        ImGui::PopStyleColor(2);
        if (removing) {
            cards.erase(cards.begin() + sel);
            sel = std::min(sel, int(cards.size()) - 1);
            rebuild = true;
        }
    } else {
        ImGui::TextColored(vec(DIM), "Click a pedal in the chain to see its settings here.");
    }
    ImGui::EndChild();

    if (hooks.side) { // the program's panels beside the settings
        ImGui::SameLine(0.0f, gap);
        hooks.side(s, bottom_h);
    }
    layers.SetCurrentChannel(below, 0);
    if (ImTextureData* frost = look->frost()) // behind the panels with text
        for (const ImGuiWindow* w : ImGui::GetCurrentWindow()->DC.ChildWindows)
            if ((w->ChildFlags & ImGuiChildFlags_Borders) && w != chain)
                below->AddImageRounded(frost->GetTexRef(), w->Pos, w->Pos + w->Size, uv + w->Pos * uv_px, uv + (w->Pos + w->Size) * uv_px,
                                       IM_COL32_WHITE, w->WindowRounding);
    layers.Merge(below);
    if (ImTextureData* corner = look->picture(F_CORNER)) { // over the top left corner of every panel, turned half round at the bottom right
        const ImVec2 in = ImVec2(CORNER_IN, CORNER_IN) * s, size = ImVec2(float(corner->Width), float(corner->Height)) * (0.5f * s);
        for (ImGuiWindow* w : ImGui::GetCurrentWindow()->DC.ChildWindows) {
            if (!(w->ChildFlags & ImGuiChildFlags_Borders)) continue;
            const ImVec2 a = w->Pos - in, b = w->Pos + w->Size + in;
            w->DrawList->PushClipRect(a, b); // the leaves reach over the border
            w->DrawList->AddImage(corner->GetTexRef(), a, a + size);
            w->DrawList->AddImage(corner->GetTexRef(), b - size, b, {1, 1}, {0, 0});
            w->DrawList->PopClipRect();
        }
    }
    if (rebuild) {
        write_chain(lab, cards);
        cards = read_chain(lab.sw->live());
        sel = std::min(sel, int(cards.size()) - 1);
    }

    // Footer: messages and hints (cut before the buttons), the version, and the bug report.
    {
        const ImGuiStyle& st = ImGui::GetStyle();
        const std::string avail = updates.available(), notice = avail.empty() ? "" : "Version " + avail + " is out";
        const float sp = st.ItemSpacing.x, bug_w = ImGui::CalcTextSize("Report a bug").x + 2.0f * st.FramePadding.x;
        const float set_w = ImGui::CalcTextSize("Settings").x + 2.0f * st.FramePadding.x + sp;
        const float new_w = notice.empty() ? 0.0f : ImGui::CalcTextSize(notice.c_str()).x + 2.0f * st.FramePadding.x + sp;
        const float right_x = ImGui::GetWindowContentRegionMax().x - new_w - set_w - ImGui::CalcTextSize(LAB_VERSION).x - bug_w - sp;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::PushClipRect(at, {ImGui::GetWindowPos().x + right_x - sp, at.y + ImGui::GetFrameHeight()}, true);
        if (!message.empty() && ImGui::GetTime() < message_until) ImGui::TextColored(vec(ACCENT), "%s", message.c_str());
        else ImGui::TextColored(vec(DIM), "%s", hooks.hint);
        ImGui::PopClipRect();
        ImGui::SameLine(right_x);
        if (!notice.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Button, vec(ACCENT));
            ImGui::PushStyleColor(ImGuiCol_Text, vec(BG));
            if (lit_small_button(notice.c_str()) && hooks.open_url) hooks.open_url(RELEASES_PAGE + avail);
            ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Opens the download page");
            ImGui::SameLine();
        }
        if (lit_small_button("Settings")) settings_wanted = true;
        ImGui::SetItemTooltip("Audio, MIDI, keys and updates (comma, or Ctrl+comma / Cmd+comma)");
        ImGui::SameLine();
        ImGui::TextColored(vec(DIM, 0.8f), LAB_VERSION);
        ImGui::SameLine();
        if (lit_small_button("Report a bug")) ImGui::OpenPopup("Report a bug"), report_saved.clear(), report_sent = false;
    }
    // Settings: the program's tabs (audio, MIDI), then the keys and general settings.
    if (settings_wanted) ImGui::OpenPopup("Settings"), settings_wanted = false;
    ImGui::SetNextWindowSize({SETTINGS_W * s, SETTINGS_H * s});
    bool settings_open = true;
    if (ImGui::BeginPopupModal("Settings", &settings_open, ImGuiWindowFlags_NoResize)) {
        if (ImGui::BeginTabBar("tabs")) {
            if (hooks.settings) hooks.settings(s);
            if (ImGui::BeginTabItem("Keys")) {
                if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, {-FLT_MIN, -FLT_MIN})) {
                    ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, 170.0f * s);
                    ImGui::TableSetupColumn("What it does");
                    ImGui::TableHeadersRow();
                    auto row = [](const char* k, const char* what) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextColored(vec(ACCENT), "%s", k);
                        ImGui::TableNextColumn();
                        ImGui::TextWrapped("%s", what);
                    };
                    for (const auto& [k, what] : SCREEN_KEYS) row(k, what);
                    for (const auto& [k, what] : hooks.key_list) row(k, what);
                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("General")) {
                ImGui::SetNextItemWidth(250.0f * s);
                if (lit_combo("Theme", look->name().c_str())) {
                    if (ImGui::IsWindowAppearing()) themes = theme_names();
                    for (const std::string& n : themes)
                        if (ImGui::Selectable(n.c_str(), n == look->name())) look->choose(n), theme_picked = true;
                    ImGui::EndCombo();
                }
                if (hooks.open_folder && lit_button("Open the themes folder")) hooks.open_folder(utf8(themes_folder()));
                ImGui::TextColored(vec(DIM), "A theme is a folder there: copy it, rename it and change it.");
                if (!look->problem().empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, vec(BAD));
                    ImGui::TextWrapped("%s", look->problem().c_str());
                    ImGui::PopStyleColor();
                }
                ImGui::Spacing();
                bool on = updates.on();
                if (ImGui::Checkbox("Look for new versions", &on)) updates.set_on(on);
                ImGui::TextColored(vec(DIM), "On start, at most once a day, ask GitHub whether a newer version is out. It never updates by itself.");
                ImGui::Spacing();
                ImGui::TextColored(vec(INK2), "Settings, presets and the preset loop are kept in");
                ImGui::TextWrapped("%s", config_dir().u8string().c_str());
                if (hooks.open_folder && lit_button("Open the folder")) hooks.open_folder(config_dir());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowSize({620.0f * s, 0.0f});
    if (ImGui::BeginPopupModal("Report a bug", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::TextWrapped("What happened, and what did you expect? What did you do just before? The report also saves the whole "
                           "lab as it is now (chain, settings, presets, version) and what it runs on (system, processor, sound devices), so leave everything as it is.");
        ImGui::InputTextMultiline("##words", report_words, sizeof report_words, {-FLT_MIN, 200.0f * s});
        if (report_saved.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, vec(DIM));
            ImGui::TextWrapped("GitHub needs a free account, and everyone can read the report there. Without an account, save it as a file.");
            ImGui::PopStyleColor();
            const bool send = lit_button("Send through GitHub");
            ImGui::SameLine();
            if (lit_button("Save as a file") || send) {
                report_saved = write_report(report_words);
                if (report_saved.empty()) say("Could not save the report");
                else {
                    const std::string words = report_words, text = read_file(report_saved);
                    if (send) {
                        ImGui::SetClipboardText(("```\n" + text + "\n```\n").c_str());
                        hooks.open_url(issue_url(std::string(LAB_VERSION) + ": " + words.substr(0, words.find('\n')), text));
                    }
                    report_sent = send;
                    report_words[0] = 0;
                    say("Bug report saved: " + report_saved.filename().string());
                }
            }
            ImGui::SameLine();
            if (lit_button("Cancel")) ImGui::CloseCurrentPopup();
        } else {
            if (report_sent) {
                ImGui::PushStyleColor(ImGuiCol_Text, vec(GOOD));
                ImGui::TextWrapped("Your browser opens GitHub. Click into the text there, paste the whole report (Ctrl+V, on a Mac Cmd+V) and press Create.");
                ImGui::PopStyleColor();
            }
            ImGui::TextColored(vec(report_sent ? DIM : GOOD), report_sent ? "If that does not work, send this file to the developer:" : "Saved. Send this file to the developer:");
            ImGui::TextWrapped("%s", report_saved.string().c_str());
            if (hooks.open_folder && lit_button("Open the folder")) hooks.open_folder(report_saved.parent_path());
            if (hooks.open_folder) ImGui::SameLine();
            if (lit_button("Close")) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::End();
}

} // namespace spidola::lab
