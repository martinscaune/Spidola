// SPDX-License-Identifier: GPL-3.0-or-later
// Spidola Lab: a graphical test bench that runs the pedal's effect chain live through the audio interface.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "core/chain_switch.h"
#include "core/dsp.h"
#include "core/engine.h"
#include "core/looper.h"
#include "core/registry.h"
#include "core/tuner.h"
#include "platform/host/host.h"
#include "effects/neural_amp/neural_amp.h"
#include "sim/chain_args.h"
#include "sim/nam_file.h"
#include "sim/preset_folder.h"
#include "sim/lab/audio.h"
#include "sim/lab/pedal_link.h"
#include "sim/wav.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // on Windows, starts the lab as a window program
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace spidola;

constexpr float WINDOW_W = 1500.0f, WINDOW_H = 860.0f; // px before display scaling
constexpr float FONT_PX = 17.0f;                        // px: body text
constexpr float BOX_W = 72.0f;                          // px: the typed-value box beside each slider
constexpr float HEADER_H = 214.0f;                      // px: the top band (controls, spectrum, tuner, preset loop)
constexpr float SPEC_W = 350.0f, TUNER_W = 250.0f, LOOP_W = 260.0f; // px: the panels in the top band
constexpr float TILE_W = 150.0f, TILE_H = 96.0f;        // px: one pedal in the chain
constexpr float CABLE = 44.0f;                          // px: between pedals, where the cable runs
constexpr float ROW_GAP = 48.0f;                        // px: between the two rows, where the cable returns
constexpr float PARAM_COL_W = 380.0f;                   // px: width of one column of sliders
constexpr float LOOPER_W = 400.0f;                      // px: the looper panel beside the settings
constexpr bool LOOPER_AFTER_CHAIN = true; // true: the loop keeps the tone it was played with (like Kemper's "post"); false: before the chain
constexpr float METER_FLOOR_DB = -60.0f;                // dB: bottom of the level meters
constexpr std::size_t SCOPE_N = 4096;                   // samples per spectrum: 85 ms, 11.7 Hz per bin
constexpr float SPEC_FLOOR_DB = -96.0f;                 // dBFS: bottom of the spectrum
constexpr float SPEC_LO_HZ = 20.0f, SPEC_HI_HZ = 20000.0f;
constexpr float SPEC_FALL_DB = 1.2f;                    // dB per frame: peak fall-back, ≈ 70 dB/s at 60 fps
constexpr float TUNER_IN_CENTS = 2.0f;                  // cents: within this the note lights up as in tune
constexpr double TUNER_HOLD_S = 0.6;                    // s: the last note stays this long after the string fades
constexpr float TUNER_SMOOTH = 0.35f;                   // per frame: needle smoothing, ≈ 50 ms at 60 fps
constexpr float TUNER_NOTE_PX = 66.0f;                  // px: the note name, in the title lettering
constexpr double TAP_RESET_S = 2.0;                     // s: a longer gap between taps starts a new tempo
constexpr std::size_t TAP_COUNT = 5;                    // taps averaged: four beats
constexpr std::size_t LOOP_MAX = 9;
constexpr const char* REPORT_DIR = "Spidola reports"; // in the user's Documents folder
constexpr std::size_t REPORT_HISTORY = 30;            // footer messages kept for a bug report
#ifdef _WIN32
constexpr const char* HOME_VAR = "USERPROFILE"; // the home folder, hidden in bug reports
#else
constexpr const char* HOME_VAR = "HOME";
#endif                     // presets in the loop: keys 1–9
constexpr const char* QUANTUM = "64/48000"; // frames/Hz asked of PipeWire while the lab runs: 1.3 ms cycles
constexpr std::uint32_t MAX_FRAMES = 128;   // frames per cycle above which the window suggests a shorter one
constexpr const char* PEDAL_DEFAULT_NAME = "Lab"; // preset name on the pedal when the name box is empty
constexpr double AUTOSAVE_S = 1.0;          // s: how often a changed chain is written to the autosave
constexpr const char* DEMO = "screamer analog_delay plate"; // chain on the very first start, before any autosave
constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block
constexpr const char* UI_FONT = "fonts/Roboto-Regular.ttf";        // beside the program; made by tools/lab_fonts.py
constexpr const char* TITLE_FONT = "fonts/ClimateCrisis-2015.ttf"; // the concept art's lettering
constexpr float TITLE_PX = 46.0f;                                   // px: the name at the top

// Colours of the concept art's screen (0xRRGGBB).
constexpr std::uint32_t BG = 0x0d0e11, PANEL = 0x141519, TILE = 0x1a1b20, EDGE = 0x2c2e35, TRACK = 0x25272d,
                        CORD = 0x3a3c44, INK = 0xf3ede2, INK2 = 0xcfc8bc, DIM = 0x9a958c, ACCENT = 0xff7b0f,
                        ON_ACCENT = 0x140806, CREAM = 0xfff1d2, GOOD = 0x6fd46f, BAD = 0xec3a1e;
constexpr std::uint32_t BEAM[4] = {0xa5141c, 0xec3a1e, 0xff7a14, 0xffc21f}; // the top-face beams: deep red → yellow core

/// One colour per category: the stripe on a pedal, its light and its sliders. COMP, DRV, LOOP and DLY as in the concept.
struct Category {
    const char* name;
    std::uint32_t colour;
};
constexpr Category CATEGORIES[] = {
    {"Utility", 0x4fc1c6}, {"Dynamics", 0xffc81f}, {"Overdrive", 0xe8281e}, {"Distortion", 0xff4d8d},
    {"Fuzz", 0xa646ff},    {"Octave", 0xd68cff},   {"Filter", 0x8bd43a},    {"Chorus", 0x3fa9ff},
    {"Flanger", 0x6a6cff}, {"Phaser", 0x2ed39a},   {"Tremolo", 0xffa3c4},   {"Delay", 0xff7b0f},
    {"Reverb", 0xfff1d2}, {"Amp", 0xc0874f}};

/// A 0xRRGGBB colour with alpha as ImGui's packed colour.
constexpr ImU32 rgb(std::uint32_t c, float a = 1.0f) {
    return IM_COL32((c >> 16) & 255u, (c >> 8) & 255u, c & 255u, unsigned(a * 255.0f));
}
/// The same as a float colour, for the style.
ImVec4 vec(std::uint32_t c, float a = 1.0f) { return ImGui::ColorConvertU32ToFloat4(rgb(c, a)); }

/// The colour of an effect's category (dim grey if the category has none).
std::uint32_t colour_of(const EffectInfo& info) {
    for (const Category& c : CATEGORIES)
        if (std::strcmp(c.name, info.category) == 0) return c.colour;
    return DIM;
}

/// State shared by the audio thread and the window.
struct Lab {
    std::unique_ptr<std::byte[]> mem[2];
    std::unique_ptr<Engine> engines[2];  // the playing chain and the spare the next preset loads into
    std::unique_ptr<ChainSwitch> sw;     // crossfades between them, with spillover
    Limiter limiter;                     // the output's safety limiter, after the looper
    std::atomic<unsigned> pause_gen{0}, ack_gen{0}; // odd pause_gen: the window is editing, audio is silent
    sim::Audio file;                                // looped input when use_file is set
    std::size_t file_pos = 0;
    bool use_file = false;
    float fin[BLOCK] = {}, fout[BLOCK] = {}; // block buffers for cycles that are not a multiple of BLOCK
    std::size_t fpos = 0;
    std::atomic<bool> direct{true};          // true: cycles are whole blocks, so the lab adds no delay
    std::atomic<float> peak_in{0.0f}, peak_out{0.0f}, cpu_avg{0.0f}, cpu_max{0.0f};
    std::atomic<float> scope_in[SCOPE_N], scope_out[SCOPE_N]; // the last samples, for the spectrum
    std::atomic<std::uint32_t> scope_pos{0};                   // next write index into the scope rings
    std::unique_ptr<std::int16_t[]> loop_mem;                  // the looper's memory (SDRAM on the pedal)
    std::unique_ptr<Looper> looper;                            // outside the chain: presets never touch it
};

/// The tuner's reference pitch as a slider.
constexpr ParamSpec A4_SPEC = {"a4", "A4", "Hz", TUNER_A4_MIN, TUNER_A4_MAX, TUNER_A4_HZ, false};
static_assert(Tuner::FRAME <= SCOPE_N, "the tuner reads its frame from the scope ring");

/// The tuner panel's state between frames.
struct TunerView {
    Tuner tuner;
    std::vector<float> frame = std::vector<float>(Tuner::FRAME);
    float a4 = TUNER_A4_HZ, hz = 0.0f, cents = 0.0f; // the reference, the last pitch, the needle
    int midi = -1;                                   // the last note; -1 until a string is heard
    double heard = -1e9;                             // s: when a pitch was last found
};

/// One pedal as the window shows it; the engine is rebuilt from these on every structural change.
struct Card {
    const Entry* entry;
    float values[MAX_PARAMS]; // the knobs as set by hand
    bool bypass;
    AutoSettings autos[MAX_PARAMS] = {}; // tempo sync or LFO per knob
};

/// A path from UTF-8 text (what SDL gives), so names with letters such as ā work on Windows too.
std::filesystem::path utf8(const std::string& s) { return std::filesystem::u8path(s); }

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

/// The audio callback: input → chain and looper in BLOCK pieces → limiter → output, plus meters and the spectrum rings. No heap, locks or I/O.
void process(const float* in, float* out, std::uint32_t frames, void* user) {
    Lab& lab = *static_cast<Lab*>(user);
    host::flush_denormals();
    const unsigned gen = lab.pause_gen.load(std::memory_order_acquire);
    const bool paused = gen & 1u; // the window is changing the chain: it stays silent, but the looper plays on
    if (paused) lab.ack_gen.store(gen, std::memory_order_release);
    auto run = [&](float* blk_in, float* blk_out) { // one block through the looper and the chain, in their order
        if (!LOOPER_AFTER_CHAIN) lab.looper->process(blk_in);
        if (paused) std::fill(blk_out, blk_out + BLOCK, 0.0f);
        else lab.sw->process(blk_in, blk_out, nullptr, nullptr);
        if (LOOPER_AFTER_CHAIN) lab.looper->process(blk_out);
        lab.limiter.process(blk_out);
    };
    const std::uint32_t pos = lab.scope_pos.load(std::memory_order_relaxed);
    float pin = 0.0f, pout = 0.0f;
    double us = 0.0;
    std::size_t blocks = 0;
    const bool direct = frames % BLOCK == 0 && lab.fpos == 0;
    for (std::uint32_t k = 0; k < frames;) {
        if (direct) {
            float buf[BLOCK];
            for (std::size_t j = 0; j < BLOCK; ++j) {
                buf[j] = paused ? 0.0f : source(lab, in, k + std::uint32_t(j)); // the file may be changing
                lab.scope_in[(pos + k + j) & (SCOPE_N - 1)].store(buf[j], std::memory_order_relaxed);
                pin = std::max(pin, std::fabs(buf[j]));
            }
            const auto t0 = std::chrono::steady_clock::now();
            run(buf, out + k);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            k += std::uint32_t(BLOCK);
            continue;
        }
        lab.fin[lab.fpos] = paused ? 0.0f : source(lab, in, k);
        lab.scope_in[(pos + k) & (SCOPE_N - 1)].store(lab.fin[lab.fpos], std::memory_order_relaxed);
        pin = std::max(pin, std::fabs(lab.fin[lab.fpos]));
        out[k] = lab.fout[lab.fpos];
        if (++lab.fpos == BLOCK) {
            const auto t0 = std::chrono::steady_clock::now();
            run(lab.fin, lab.fout);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            lab.fpos = 0;
        }
        ++k;
    }
    for (std::uint32_t k = 0; k < frames; ++k) {
        pout = std::max(pout, std::fabs(out[k]));
        lab.scope_out[(pos + k) & (SCOPE_N - 1)].store(out[k], std::memory_order_relaxed);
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
}

/// Runs `edit` while the audio thread outputs silence for a cycle, so blocks can be loaded and moved safely.
template <class F> void edited(Lab& lab, bool audio_running, F edit) {
    const unsigned gen = lab.pause_gen.load() + 1; // odd: pause
    lab.pause_gen.store(gen, std::memory_order_release);
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (audio_running && lab.ack_gen.load(std::memory_order_acquire) != gen && std::chrono::steady_clock::now() < until)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    edit();
    lab.pause_gen.store(gen + 1, std::memory_order_release);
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
void write_chain(Lab& lab, bool audio_running, const std::vector<Card>& cards) {
    edited(lab, audio_running, [&] {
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
    dl->AddRectFilled(p, p + size, rgb(BG), 4.0f * s);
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

/// A slider plus a box to type an exact value (applied with Enter); right-click resets. True if `v` changed.
bool param_row(const ParamSpec& s, float& v, float width, float scale) {
    const float box = BOX_W * scale, gap = ImGui::GetStyle().ItemInnerSpacing.x;
    bool changed = false;
    ImGui::SetNextItemWidth(width - box - gap);
    changed |= ImGui::SliderFloat("##slider", &v, s.min, s.max, format(s).c_str(), s.log ? ImGuiSliderFlags_Logarithmic : 0);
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
    ImGui::PushStyleColor(ImGuiCol_Button, on ? vec(colour) : vec(0x23252b));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? vec(colour, 0.85f) : vec(0x2f3138));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? vec(ON_ACCENT) : vec(DIM));
    const bool clicked = ImGui::SmallButton(label);
    ImGui::PopStyleColor(3);
    return clicked;
}

/// One knob of the selected pedal: its name with SYNC (time and rate knobs) and LFO switches, then a slider set by
/// hand, a note value at the tempo, or the LFO's shape, rate and range. Writes the card and the engine.
void knob_row(Engine& e, std::size_t slot, std::size_t p, Card& c, float width, float s, std::uint32_t colour) {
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
    if (a.mode == Automation::OFF) {
        if (param_row(sp, c.values[p], width, s)) e.effect(slot)->param(p).set(c.values[p]);
    } else if (a.mode == Automation::SYNC) {
        const float want = synced_value(sp, a.division, bpm);
        const bool outside = want < sp.min || want > sp.max;
        ImGui::SetNextItemWidth(outside ? width - BOX_W * s - gap : width);
        if (ImGui::BeginCombo("##div", DIVISIONS[a.division].name)) {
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
        if (ImGui::BeginCombo("##shape", SHAPE_NAMES[a.shape])) {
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
            if (ImGui::BeginCombo("##rate", DIVISIONS[a.division].name)) {
                for (std::size_t d = 0; d < NUM_DIVISIONS; ++d)
                    if (ImGui::Selectable((std::string(DIVISIONS[d].name) + " per cycle").c_str(), d == a.division)) a.division = std::uint8_t(d), changed = true;
                ImGui::EndCombo();
            }
        } else {
            char fmt[48];
            std::snprintf(fmt, sizeof fmt, "%%.2f Hz · %.0f ms", 1000.0 / double(a.hz));
            changed |= ImGui::SliderFloat("##hz", &a.hz, LFO_RATE.min, LFO_RATE.max, fmt, ImGuiSliderFlags_Logarithmic);
        }
        ImGui::SetNextItemWidth(width);
        const std::string f = format(sp);
        changed |= ImGui::DragFloatRange2("##range", &a.lo, &a.hi, (sp.max - sp.min) / 400.0f, sp.min, sp.max, ("from " + f).c_str(), ("to " + f).c_str(),
                                          ImGuiSliderFlags_AlwaysClamp | (sp.log ? ImGuiSliderFlags_Logarithmic : 0));
    }
    if (!changed) return;
    c.autos[p] = a;
    apply(e.automation(slot, p), a);
    if (a.mode == Automation::OFF) e.effect(slot)->param(p).set(c.values[p]); // back to the hand-set value
}

/// A horizontal level meter from METER_FLOOR_DB to 0 dBFS: green, orange above −12 dB, red above −1 dB.
void meter(const char* label, float peak, float width) {
    const float db = 20.0f * std::log10(std::max(peak, 1e-6f));
    ImGui::TextColored(vec(DIM), "%s", label);
    ImGui::SameLine();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, {p.x + width, p.y + h}, rgb(TRACK), 3.0f);
    const float fill = std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0f, 1.0f) * width;
    const ImU32 col = db > -1.0f ? rgb(BEAM[1]) : db > -12.0f ? rgb(BEAM[2]) : rgb(GOOD);
    dl->AddRectFilled(p, {p.x + fill, p.y + h}, col, 3.0f);
    ImGui::Dummy({width, h});
    ImGui::SameLine();
    ImGui::Text(db <= METER_FLOOR_DB ? " -inf" : "%5.1f", double(db));
}

/// The window's colours and shapes: the concept's dark screen with the pedal's orange as accent.
void style(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 6.0f;
    s.GrabRounding = 6.0f;
    s.PopupRounding = 8.0f;
    s.FramePadding = {10.0f, 6.0f};
    s.ItemSpacing = {10.0f, 8.0f};
    s.WindowPadding = {16.0f, 14.0f};
    s.GrabMinSize = 14.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = vec(INK);
    c[ImGuiCol_TextDisabled] = vec(DIM);
    c[ImGuiCol_WindowBg] = vec(BG);
    c[ImGuiCol_ChildBg] = vec(PANEL);
    c[ImGuiCol_PopupBg] = vec(TILE);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = vec(0x23252b);
    c[ImGuiCol_Border] = vec(EDGE);
    c[ImGuiCol_FrameBg] = vec(TRACK);
    c[ImGuiCol_FrameBgHovered] = vec(0x2f3138);
    c[ImGuiCol_FrameBgActive] = vec(0x383a42);
    c[ImGuiCol_SliderGrab] = vec(ACCENT);
    c[ImGuiCol_SliderGrabActive] = vec(BEAM[3]);
    c[ImGuiCol_Button] = vec(0x23252b);
    c[ImGuiCol_ButtonHovered] = vec(0x2f3138);
    c[ImGuiCol_ButtonActive] = vec(CORD);
    c[ImGuiCol_Header] = vec(0x2a2c33);
    c[ImGuiCol_HeaderHovered] = vec(0x34363e);
    c[ImGuiCol_HeaderActive] = vec(CORD);
    c[ImGuiCol_Separator] = vec(0x2a2b31);
    c[ImGuiCol_CheckMark] = vec(ACCENT);
    c[ImGuiCol_DragDropTarget] = vec(ACCENT);
    c[ImGuiCol_ScrollbarBg] = vec(PANEL);
    c[ImGuiCol_ScrollbarGrab] = vec(EDGE);
    s.ScaleAllSizes(scale);
    s.FontScaleDpi = scale;
    s.FontSizeBase = FONT_PX;
}

/// A toggle that shows ON in `colour` and OFF dimmed; returns true when clicked.
bool toggle(const char* id, bool on, std::uint32_t colour) {
    ImGui::PushStyleColor(ImGuiCol_Button, on ? vec(colour) : vec(0x23252b));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? vec(colour, 0.85f) : vec(0x2f3138));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? vec(ON_ACCENT) : vec(DIM));
    ImGui::PushID(id);
    const bool clicked = ImGui::Button(on ? " ON " : "OFF");
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    return clicked;
}

/// A small dim heading in capitals.
void heading(const char* text) {
    ImGui::PushFont(nullptr, FONT_PX * 0.85f);
    ImGui::TextColored(vec(DIM), "%s", text);
    ImGui::PopFont();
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
    if (ImGui::SmallButton(ref)) ImGui::OpenPopup("reference");
    ImGui::PopStyleColor();
    ImGui::SetNextWindowPos({ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y + 4.0f * s}, ImGuiCond_Appearing, {1.0f, 0.0f}); // under the button
    if (ImGui::BeginPopup("reference")) {
        heading("REFERENCE PITCH");
        changed |= param_row(A4_SPEC, t.a4, 320.0f * s, s);
        for (float f : {432.0f, 440.0f, 442.0f, 444.0f}) {
            if (f != 432.0f) ImGui::SameLine();
            ImGui::PushID(int(f));
            if (ImGui::Button(f == TUNER_A4_HZ ? "440 standard" : std::to_string(int(f)).c_str())) t.a4 = f, changed = true;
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
    dl->AddText(font, TUNER_NOTE_PX, at + ImVec2(2.5f * s, 3.0f * s), rgb(0x000000), note.c_str());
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
    ImGui::PushFont(lettering, TITLE_PX);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize(), o = 1.4f * s;
    dl->AddText(font, fs, p + ImVec2(3.0f * s, 3.5f * s), rgb(0x000000), text);
    for (ImVec2 d : {ImVec2(-o, 0), ImVec2(o, 0), ImVec2(0, -o), ImVec2(0, o)}) dl->AddText(font, fs, p + d, rgb(0x000000), text);
    dl->AddText(font, fs, p, rgb(CREAM), text);
    ImGui::Dummy(ImGui::CalcTextSize(text) + ImVec2(4.0f * s, 4.0f * s));
    ImGui::PopFont();
}

/// The beams in miniature: a band of stripes across the top, yellow core outwards to deep red.
void beam_band(ImVec2 p, float width, float s) {
    constexpr int ORDER[] = {0, 1, 2, 3, 2, 1, 0};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 7; ++i) dl->AddRectFilled({p.x, p.y + float(i) * s}, {p.x + width, p.y + float(i + 1) * s}, rgb(BEAM[ORDER[i]]));
}

/// One pedal of the chain: colour stripe (or filled when selected), number, name, category and its on/off light.
void draw_tile(ImDrawList* dl, ImVec2 p, ImVec2 sz, std::size_t i, const EffectInfo& info, bool on, bool selected, ImVec2 led, float s) {
    const std::uint32_t col = colour_of(info);
    const float r = 8.0f * s, pad = 10.0f * s, a = on ? 1.0f : 0.45f;
    dl->AddRectFilled(p, p + sz, selected ? rgb(col) : rgb(TILE), r);
    if (!selected) {
        dl->AddRect(p, p + sz, rgb(EDGE), r, ImDrawFlags_None, 1.2f * s);
        dl->AddRectFilled(p, {p.x + sz.x, p.y + 6.0f * s}, rgb(col, a), r, ImDrawFlags_RoundCornersTop);
    }
    const ImU32 ink = selected ? rgb(ON_ACCENT) : rgb(INK, a), dim = selected ? rgb(ON_ACCENT, 0.7f) : rgb(DIM, a);
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    dl->AddText(font, fs * 0.85f, {p.x + pad, p.y + pad + 2.0f * s}, dim, std::to_string(i + 1).c_str());
    dl->AddText(font, fs * 1.05f, {p.x + pad, p.y + pad + fs * 1.05f}, ink, info.name, nullptr, sz.x - 2.0f * pad);
    dl->AddText(font, fs * 0.8f, {p.x + pad, p.y + sz.y - pad - fs * 0.8f}, dim, info.category);
    const float lr = 6.0f * s;
    if (on && !selected) dl->AddCircleFilled(led, lr * 2.0f, rgb(col, 0.22f));
    dl->AddCircleFilled(led, lr, on ? (selected ? rgb(CREAM) : rgb(col)) : rgb(CORD));
    dl->AddCircle(led, lr, rgb(0x000000, 0.7f), 0, 1.4f * s);
}

/// A cable along the given points, with a small arrow halfway along each horizontal run showing the signal's way.
void draw_cable(ImDrawList* dl, std::vector<ImVec2> pts, float s) {
    dl->AddPolyline(pts.data(), int(pts.size()), rgb(CORD), ImDrawFlags_None, 3.0f * s);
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
    dl->AddCircleFilled(c, 4.0f * s, rgb(0x000000));
    const ImVec2 t = ImGui::CalcTextSize(label);
    dl->AddText({c.x - t.x / 2.0f, c.y - 14.0f * s - t.y}, rgb(DIM), label);
}

} // namespace

/// Opens the window and audio, then runs the interface until the window closes.
int main(int argc, char** argv) {
    std::string screenshot, file_arg, message;
    int first = 1;
    while (first + 1 < argc && argv[first][0] == '-' && argv[first][1] == '-') {
        if (std::strcmp(argv[first], "--screenshot") == 0) screenshot = argv[first + 1];
        else if (std::strcmp(argv[first], "--file") == 0) file_arg = argv[first + 1];
        else break;
        first += 2;
    }
    if (first < argc && std::strcmp(argv[first], "--help") == 0) {
        std::printf("usage: spidola-lab [--file IN.wav] [--screenshot OUT.bmp] [BLOCK [param=value ...]] ...\n\nblocks:\n");
        sim::list_blocks();
        return 0;
    }

    Lab lab;
    for (std::size_t i = 0; i < SCOPE_N; ++i) lab.scope_in[i] = lab.scope_out[i] = 0.0f;
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    for (int k = 0; k < 2; ++k) {
        lab.mem[k].reset(new std::byte[bytes]);
        lab.engines[k] = std::make_unique<Engine>(lab.mem[k].get(), bytes);
    }
    lab.sw = std::make_unique<ChainSwitch>(*lab.engines[0], *lab.engines[1]);
    lab.loop_mem.reset(new std::int16_t[LOOP_SAMPLES]());
    lab.looper = std::make_unique<Looper>(lab.loop_mem.get(), LOOP_SAMPLES);
    const std::filesystem::path autosave = config_dir() / "autosave.txt", loop_file = config_dir() / "loop.txt";
    sim::FolderPresets presets(config_dir() / "presets");
    if (first < argc) {
        const std::string err = sim::build_chain(lab.sw->live(), argc, argv, first);
        if (!err.empty()) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 2;
        }
    } else {
        const std::string saved = read_file(autosave);
        message = saved.empty() ? "" : sim::load_words(lab.sw->live(), saved);
        if (!message.empty()) message = "Could not load the last session (" + message + "); started with the demo chain";
        else if (!saved.empty()) message = "Restored the last session";
        if (saved.empty() || message.rfind("Could", 0) == 0) sim::load_words(lab.sw->live(), DEMO);
    }
    if (!file_arg.empty()) {
        message = sim::read_wav(file_arg, lab.file);
        if (message.empty() && lab.file.rate != int(SAMPLE_RATE)) message = file_arg + " is not 48 kHz";
        lab.use_file = message.empty();
    }
    std::vector<Card> cards = read_chain(lab.sw->live());
    int sel = cards.empty() ? -1 : 0; // the selected pedal, whose parameters are shown

    std::vector<std::string> loop; // the preset loop: key k loads loop[k - 1]
    {
        std::istringstream in(read_file(loop_file));
        for (std::string line; std::getline(in, line) && loop.size() < LOOP_MAX;)
            if (!line.empty()) loop.push_back(line);
    }
    std::string loaded_now, loaded_before; // the last two presets loaded: Space switches between them
    std::vector<double> taps;              // s: the last tap-tempo times
    std::vector<std::pair<double, std::string>> history; // the footer's recent messages, for bug reports
    char report_words[8192] = "";          // the bug report being typed
    std::filesystem::path report_saved;    // where the last bug report went
    const std::filesystem::path tuner_file = config_dir() / "tuner.txt"; // the tuner's reference pitch in Hz
    TunerView tuner_view;
    if (const float a4 = std::strtof(read_file(tuner_file).c_str(), nullptr); a4 >= TUNER_A4_MIN && a4 <= TUNER_A4_MAX) tuner_view.a4 = a4;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
    SDL_Window* window = SDL_CreateWindow("Spidola Lab", int(WINDOW_W * scale), int(WINDOW_H * scale),
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (renderer == nullptr) {
        std::fprintf(stderr, "cannot open a window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    style(scale);
    const char* base = SDL_GetBasePath(); // the program's folder, where the build puts fonts/
    const std::string dir = base != nullptr ? base : "";
    if (std::filesystem::exists(utf8(dir + UI_FONT))) io.Fonts->AddFontFromFileTTF((dir + UI_FONT).c_str());
    ImFont* lettering = std::filesystem::exists(utf8(dir + TITLE_FONT)) ? io.Fonts->AddFontFromFileTTF((dir + TITLE_FONT).c_str()) : nullptr;
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

#ifdef __linux__
    setenv("PIPEWIRE_QUANTUM", QUANTUM, 0); // PipeWire's default 1024-frame cycle adds ~64 ms; kept if already set
#endif
    lab::Audio sound(screenshot.empty() ? "spidola-lab" : nullptr, process, &lab);
    const bool audio = sound.ok();
    if (audio) std::printf("audio: %s at %u Hz, %u frames per cycle, input %s\n", sound.backend().c_str(), sound.sample_rate(), sound.buffer_size(),
                           sound.input().empty() ? "none" : sound.input().c_str());
    else std::printf("no audio: %s\n", sound.error().c_str());
    if (!audio && lab.use_file) { // e.g. a screenshot: run the file through the chain once so the spectrum shows it
        std::vector<float> out(SCOPE_N);
        process(nullptr, out.data(), std::uint32_t(SCOPE_N), &lab);
    }
    double message_until = message.empty() ? 0.0 : ImGui::GetTime() + 8.0;
    float shown_in = 0.0f, shown_out = 0.0f, shown_cpu_max = 0.0f;
    std::vector<float> spec_in, spec_out;
    double cpu_max_reset = 0.0, autosave_at = 0.0;
    std::string autosaved = read_file(autosave);
    char preset[64] = "";

    /// Shows a message in the footer for a few seconds.
    auto say = [&](const std::string& m) {
        message = m;
        message_until = ImGui::GetTime() + 6.0;
    };
    /// Loads a saved preset into the spare chain and crossfades to it, so playing never stops; the old preset's
    /// delay and reverb tails ring on. Remembers it as one of the last two.
    // The Neural Amp's model: a .nam file dropped on the window, remembered across starts.
    const std::filesystem::path model_file = config_dir() / "amp_model.txt";
    std::vector<std::unique_ptr<sim::NamFile>> models; // every model of this session: the audio thread may still read an older one
    std::string model_path;
    /// Loads a model and hands it to every Neural Amp.
    auto load_model = [&](const std::string& path) {
        auto m = std::make_unique<sim::NamFile>();
        const std::string err = sim::read_nam(utf8(path), *m);
        if (!err.empty()) return say("Model " + utf8(path).filename().string() + ": " + err);
        fx::neural_amp::use_model(&m->model);
        models.push_back(std::move(m));
        model_path = path;
        write_file(model_file, path);
        say("Neural Amp model: " + models.back()->name);
    };
    if (const std::string p = read_file(model_file); !p.empty() && screenshot.empty()) load_model(p);
    auto load_preset = [&](std::string name) { // a copy: Space passes loaded_before, which this changes
        std::string text;
        presets.read(name, text);
        std::string err = text.empty() ? "the file is missing or empty" : "";
        if (!audio) lab.sw->settle();
        if (!lab.sw->spare_free()) lab.sw->cut(); // a tail from the last switch is still ringing: fade it out
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
        while (!lab.sw->spare_free() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (err.empty() && !lab.sw->spare_free()) err = "the audio did not answer; try again";
        if (err.empty()) err = sim::load_words(lab.sw->spare(), text);
        if (err.empty()) {
            lab.sw->swap();
            if (!audio) lab.sw->settle();
        }
        cards = read_chain(lab.sw->live());
        sel = cards.empty() ? -1 : std::clamp(sel, 0, int(cards.size()) - 1);
        if (!err.empty()) return say("Preset \"" + name + "\": " + err);
        std::snprintf(preset, sizeof preset, "%s", name.c_str());
        if (name != loaded_now) loaded_before = loaded_now, loaded_now = name;
        say("Loaded \"" + name + "\"");
    };
    /// One tap of tap tempo: the average of the last TAP_COUNT taps sets the live preset's tempo.
    auto tap = [&] {
        const double t = ImGui::GetTime();
        if (!taps.empty() && t - taps.back() > TAP_RESET_S) taps.clear();
        taps.push_back(t);
        if (taps.size() > TAP_COUNT) taps.erase(taps.begin());
        if (taps.size() >= 2) lab.sw->live().tempo().set(float(60.0 * double(taps.size() - 1) / (taps.back() - taps.front())));
    };
    /// A bug report: their words, then everything needed to see and rebuild what they had. Returns the file, or empty.
    auto write_report = [&](const std::string& words) -> std::filesystem::path {
        const char* home = std::getenv(HOME_VAR);
        auto tidy = [&](std::string t) { // no user names: the home folder becomes ~
            for (std::size_t at; home != nullptr && *home && (at = t.find(home)) != std::string::npos;) t.replace(at, std::strlen(home), "~");
            return t;
        };
        const std::time_t now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window, &ww, &wh);
        const int sdl = SDL_GetVersion();
        Engine& e = lab.sw->live();
        const Looper& lp = *lab.looper;
        static constexpr const char* LOOPER_STATES[] = {"empty", "recording", "playing", "overdubbing", "stopped"};
        std::ostringstream r;
        r << "Spidola Lab bug report\n"
          << "version: " << LAB_VERSION << " (commit " << LAB_COMMIT << ")\n"
          << "time: " << stamp << "\n"
          << "system: " << SDL_GetPlatform() << ", SDL " << SDL_VERSIONNUM_MAJOR(sdl) << "." << SDL_VERSIONNUM_MINOR(sdl) << "." << SDL_VERSIONNUM_MICRO(sdl)
          << ", video " << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?") << ", display scale " << scale << ", window " << ww << " x " << wh << "\n"
          << "\n--- What happened (their words) ---\n" << words << "\n"
          << "\n--- Audio ---\n";
        if (audio)
            r << "running: " << sound.sample_rate() << " Hz, " << sound.buffer_size() << " frames per cycle, round trip " << sound.latency() << " frames, input "
              << (sound.input().empty() ? "none" : sound.input()) << ", whole blocks per cycle: " << (lab.direct ? "yes" : "no") << "\n";
        else r << "off: " << sound.error() << "\n";
        r << "input: " << (lab.use_file ? "file " + std::filesystem::path(file_arg).filename().string() : std::string("live")) << "\n"
          << "CPU: " << lab.cpu_avg.load() << " % average, " << shown_cpu_max << " % peak\n"
          << "preset switch: " << (lab.sw->spare_free() ? "idle" : "a tail is ringing") << "\n"
          << "\n--- Chain (preset words; save as a .txt in the presets folder to load it) ---\n" << sim::chain_words(e)
          << "selected pedal: " << (sel >= 0 ? std::to_string(sel + 1) + " " + cards[std::size_t(sel)].entry->info->name : std::string("none")) << "\n"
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
        r << "\n--- Neural Amp ---\nmodel: " << (model_path.empty() ? "-" : tidy(model_path)) << "\n";
        r << "\n--- Tuner ---\nA4 = " << tuner_view.a4 << " Hz, last note " << (tuner_view.midi >= 0 ? note_name(tuner_view.midi) : "-") << " at " << tuner_view.hz << " Hz\n"
          << "\n--- Looper ---\n" << LOOPER_STATES[lp.state()] << ", length " << lp.length_s() << " s, at " << lp.position_s() << " s, level "
          << lab.looper->level().get() << " dB, " << (LOOPER_AFTER_CHAIN ? "after" : "before") << " the chain\n"
          << "\n--- Settings ---\nconfig folder: " << tidy(config_dir().string()) << "\nPIPEWIRE_QUANTUM: "
          << (std::getenv("PIPEWIRE_QUANTUM") ? std::getenv("PIPEWIRE_QUANTUM") : "-") << "\nblock " << BLOCK << " samples at " << SAMPLE_RATE
          << " Hz, " << MAX_SLOTS << " blocks per chain, spillover " << (SPILLOVER ? "on" : "off") << "\n"
          << "\n--- Recent messages ---\n";
        for (const auto& [t, m] : history) r << "[" << int(t) << " s] " << m << "\n";
        const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
        const std::filesystem::path file = (docs != nullptr ? utf8(docs) : config_dir()) / REPORT_DIR / (std::string(LAB_VERSION) + "_" + stamp + ".txt");
        return write_file(file, tidy(r.str())) ? file : std::filesystem::path();
    };
    /// Writes the loop to its file.
    auto save_loop = [&] {
        std::string text;
        for (const std::string& n : loop) text += n + "\n";
        write_file(loop_file, text);
    };

    for (int frame = 0, done = 0; !done; ++frame) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) done = 1;
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data != nullptr && utf8(ev.drop.data).extension() == ".nam") {
                load_model(ev.drop.data);
            } else if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data != nullptr) {
                sim::Audio a;
                message = sim::read_wav(ev.drop.data, a);
                if (message.empty() && a.rate != int(SAMPLE_RATE))
                    message = std::string(ev.drop.data) + " is " + std::to_string(a.rate) + " Hz; convert it to 48 kHz first";
                if (message.empty()) {
                    edited(lab, audio, [&] {
                        lab.file = std::move(a);
                        lab.file_pos = 0;
                        lab.use_file = true;
                    });
                    file_arg = ev.drop.data;
                    message = "Playing " + std::filesystem::path(file_arg).filename().string() + " in a loop";
                }
                message_until = ImGui::GetTime() + 8.0;
            }
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const float s = scale;
        bool rebuild = false;

        // Keys, unless a text box has them: Space = the other of the last two presets, 1–9 = the preset loop,
        // L = looper record/play/overdub, K = looper stop/start, T = tap tempo, Delete = remove the selected pedal.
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
            if (ImGui::IsKeyPressed(ImGuiKey_L, false)) lab.looper->press();
            if (ImGui::IsKeyPressed(ImGuiKey_K, false)) lab.looper->stop();
            if (ImGui::IsKeyPressed(ImGuiKey_T, false)) tap();
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && sel >= 0) {
                cards.erase(cards.begin() + sel);
                sel = std::min(sel, int(cards.size()) - 1);
                rebuild = true;
            }
        }

        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("lab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        beam_band({0, 0}, io.DisplaySize.x, s);
        ImGui::Dummy({0, 2.0f * s});
        const float band_w = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
        const float head_h = HEADER_H * s, left_w = band_w - (SPEC_W + TUNER_W + LOOP_W) * s - 3.0f * gap;

        // Top left: name, audio, input, volume, meters, CPU, presets.
        ImGui::PushStyleColor(ImGuiCol_ChildBg, vec(BG));
        ImGui::BeginChild("head", {left_w, head_h}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
        title("SPĪDOLA LAB", lettering, s);
        if (sound.ok()) { // not `audio`: PipeWire may stop answering later
            const std::uint32_t rate = sound.sample_rate(), buf = sound.buffer_size();
            ImGui::TextColored(rate == std::uint32_t(SAMPLE_RATE) ? vec(GOOD) : vec(BAD), "%u Hz", rate);
            ImGui::SameLine();
            ImGui::TextColored(vec(INK2), "· %u frames (%.2f ms) · round trip %.1f ms · lab adds %s", buf, 1000.0 * buf / std::max(rate, 1u),
                               1000.0 * sound.latency() / std::max(rate, 1u), lab.direct.load() ? "nothing" : "32 samples");
            if (rate != std::uint32_t(SAMPLE_RATE)) ImGui::TextColored(vec(BAD), "Set 48 kHz:  pw-metadata -n settings 0 clock.force-rate 48000");
            if (buf > MAX_FRAMES) ImGui::TextColored(vec(ACCENT), "Shorter cycle:  pw-metadata -n settings 0 clock.force-quantum 64");
        } else {
            ImGui::TextColored(vec(BAD), "No audio: %s", sound.error().c_str());
        }
        ImGui::SetNextItemWidth(250.0f * s);
        const std::string current = lab.use_file ? "File: " + std::filesystem::path(file_arg).filename().string()
                                                 : sound.input().empty() ? std::string("No input") : "Live: " + sound.input();
        if (ImGui::BeginCombo("##input", current.c_str())) {
            for (const std::string& port : sound.inputs())
                if (ImGui::Selectable(("Live: " + port).c_str(), !lab.use_file && port == sound.input())) {
                    sound.use_input(port);
                    edited(lab, audio, [&] { lab.use_file = false; });
                }
            if (!lab.file.samples.empty() && ImGui::Selectable(("File: " + std::filesystem::path(file_arg).filename().string()).c_str(), lab.use_file))
                edited(lab, audio, [&] { lab.use_file = true; });
            ImGui::TextColored(vec(DIM), "Drop a 48 kHz WAV file on the window to add it");
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, 18.0f * s);
        float vol = lab.sw->live().volume().get();
        ImGui::PushID("volume");
        if (param_row(Engine::VOLUME, vol, 230.0f * s, s)) lab.sw->live().volume().set(vol);
        ImGui::PopID();
        ImGui::SameLine();
        ImGui::TextColored(vec(DIM), "Volume");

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
        ImGui::SameLine();
        if ((ImGui::Button("Save") || enter) && *preset) {
            const std::string name = clean_name(preset);
            std::snprintf(preset, sizeof preset, "%s", name.c_str());
            say(presets.write(name, sim::chain_words(lab.sw->live())) ? "Saved preset \"" + name + "\" in " + presets.dir().string()
                                                                   : "Could not write the preset to " + presets.dir().string());
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f * s);
        if (ImGui::BeginCombo("##load", "Load", ImGuiComboFlags_HeightLarge)) {
            const std::vector<std::string> names = presets.names();
            for (const std::string& name : names)
                if (ImGui::Selectable(name.c_str(), name == loaded_now)) load_preset(name);
            if (names.empty()) ImGui::TextColored(vec(DIM), "No presets yet: type a name and press Save");
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            edited(lab, audio, [&] { sim::load_words(lab.sw->live(), ""); });
            cards.clear();
            sel = -1;
        }
        ImGui::SameLine();
        if (ImGui::Button("Send to pedal")) { // saves the chain on the pedal under the name in the box and plays it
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
        int move = -1, dir = 0, drop = -1;
        for (std::size_t k = 0; k < loop.size(); ++k) {
            const bool now = loop[k] == loaded_now, before = loop[k] == loaded_before;
            ImGui::PushID(int(k));
            if (now) {
                ImGui::PushStyleColor(ImGuiCol_Header, vec(ACCENT));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, vec(ACCENT, 0.85f));
                ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
            }
            if (ImGui::Selectable((std::to_string(k + 1) + "    " + loop[k]).c_str(), now)) load_preset(loop[k]);
            if (now) ImGui::PopStyleColor(3);
            if (before) {
                const ImVec2 r = ImGui::GetItemRectMax(), t = ImGui::CalcTextSize("Space");
                ImGui::GetWindowDrawList()->AddText({r.x - t.x - 6.0f * s, r.y - t.y - 2.0f * s}, rgb(ACCENT), "Space");
            }
            if (ImGui::BeginPopupContextItem("menu")) {
                if (ImGui::MenuItem("Move up", nullptr, false, k > 0)) move = int(k), dir = -1;
                if (ImGui::MenuItem("Move down", nullptr, false, k + 1 < loop.size())) move = int(k), dir = 1;
                if (ImGui::MenuItem("Remove from the loop")) drop = int(k);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (move >= 0) {
            std::swap(loop[std::size_t(move)], loop[std::size_t(move + dir)]);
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
        if (ImGui::Button(name.empty() ? "+ Add the current preset" : ("+ Add \"" + name + "\"").c_str())) {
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
        ImGui::BeginChild("chain", {0, chain_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        heading("CHAIN");
        ImGui::SameLine();
        ImGui::BeginDisabled(cards.size() >= MAX_SLOTS);
        ImGui::PushStyleColor(ImGuiCol_Button, vec(ACCENT));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(BEAM[3]));
        ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
        if (ImGui::Button("+ Add effect")) ImGui::OpenPopup("add");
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
            if (ImGui::Button("Tap")) tap();
        }
        if (ImGui::BeginPopup("add")) {
            const char* shown[REGISTRY_SIZE] = {};
            std::size_t cats = 0;
            for (std::size_t r = 0; r < REGISTRY_SIZE; ++r) { // categories in registry order, each once
                const char* cat = REGISTRY[r].info->category;
                if (REGISTRY[r].info->hidden || std::any_of(shown, shown + cats, [&](const char* c) { return std::strcmp(c, cat) == 0; })) continue;
                shown[cats++] = cat;
                ImGui::PushStyleColor(ImGuiCol_Text, vec(colour_of(*REGISTRY[r].info)));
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
                ImGui::TextColored(vec(colour_of(info)), "%s", info.name);
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("SPIDOLA_PEDAL")) {
                    drag_from = *static_cast<const int*>(pl->Data);
                    drag_to = int(i);
                }
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem("menu")) {
                if (ImGui::MenuItem(c.bypass ? "Switch on" : "Switch off")) {
                    c.bypass = !c.bypass;
                    lab.sw->live().set_bypass(i, c.bypass);
                }
                if (ImGui::MenuItem("Remove")) remove = int(i);
                ImGui::EndPopup();
            }
            draw_tile(dl, p, {tw, th}, i, info, !c.bypass, int(i) == sel, led, s);
            if (ImGui::IsItemHovered() && int(i) != sel) dl->AddRect(p, p + ImVec2(tw, th), rgb(INK2, 0.5f), 8.0f * s, ImDrawFlags_None, 1.5f * s);
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(o);
        ImGui::Dummy(area);
        ImGui::EndChild();
        if (drag_from >= 0 && drag_from != drag_to) {
            const Card moved = cards[std::size_t(drag_from)];
            cards.erase(cards.begin() + drag_from);
            cards.insert(cards.begin() + drag_to, moved);
            sel = drag_to;
            rebuild = true;
        }
        if (remove >= 0) {
            cards.erase(cards.begin() + remove);
            sel = std::min(sel, int(cards.size()) - 1);
            rebuild = true;
        }

        // The selected pedal's parameters.
        const float bottom_h = std::max(150.0f * s, ImGui::GetContentRegionAvail().y - footer);
        ImGui::BeginChild("params", {ImGui::GetContentRegionAvail().x - LOOPER_W * s - gap, bottom_h}, ImGuiChildFlags_Borders);
        if (sel >= 0 && sel < int(cards.size()) && !rebuild) {
            Card& c = cards[std::size_t(sel)];
            const EffectInfo& info = *c.entry->info;
            const std::uint32_t col = colour_of(info);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(6.0f * s, ImGui::GetFrameHeight() * 1.25f), rgb(col), 3.0f * s);
            ImGui::Indent(16.0f * s);
            ImGui::PushFont(nullptr, FONT_PX * 1.35f);
            ImGui::Text("%s", info.name);
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(vec(col), "%s", info.category);
            ImGui::SameLine(0.0f, 20.0f * s);
            if (toggle("on", !c.bypass, col)) {
                c.bypass = !c.bypass;
                lab.sw->live().set_bypass(std::size_t(sel), c.bypass);
            }
            ImGui::SameLine();
            const bool removing = ImGui::Button("Remove");
            ImGui::Unindent(16.0f * s);
            if (std::strcmp(info.id, fx::neural_amp::Effect::INFO.id) == 0) {
                if (models.empty()) ImGui::TextColored(vec(BAD), "No model: drop a .nam file (Neural Amp Modeler, WaveNet) on the window");
                else ImGui::TextColored(vec(INK2), "Model: %s  ·  drop another .nam file to change it", models.back()->name.c_str());
            }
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
                knob_row(lab.sw->live(), std::size_t(sel), p, c, col_w - 24.0f * s, s, col);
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

        // Bottom right: the looper. It is not in the chain, so presets and their tones never change a recorded loop.
        ImGui::SameLine(0.0f, gap);
        ImGui::BeginChild("looper", {LOOPER_W * s, bottom_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        heading("LOOPER");
        ImGui::SameLine();
        ImGui::TextColored(vec(DIM, 0.7f), LOOPER_AFTER_CHAIN ? " after the chain · kept across presets" : " before the chain");
        {
            Looper& lp = *lab.looper;
            const Looper::State st = lp.state();
            constexpr const char* STATE[] = {"Empty", "Recording", "Playing", "Overdubbing", "Stopped"};
            constexpr const char* NEXT[] = {"Record", "Play", "Overdub", "Play", "Play"};      // what the button does now
            constexpr std::uint32_t STATE_COL[] = {DIM, BEAM[1], GOOD, BEAM[3], DIM};
            constexpr std::uint32_t NEXT_COL[] = {BEAM[1], GOOD, BEAM[3], GOOD, GOOD};
            const float len = lp.length_s(), pos = lp.position_s(), w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
            const float frac = st == Looper::RECORDING ? pos / lp.capacity_s() : len > 0.0f ? pos / len : 0.0f;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList* ld = ImGui::GetWindowDrawList();
            ld->AddRectFilled(p, p + ImVec2(w, h), rgb(TRACK), 6.0f * s);
            if (frac > 0.0f) ld->AddRectFilled(p, p + ImVec2(w * std::min(frac, 1.0f), h), rgb(STATE_COL[st], 0.85f), 6.0f * s);
            char label[64];
            if (st == Looper::RECORDING) std::snprintf(label, sizeof label, "Recording  %.1f s of %.0f s", double(pos), double(lp.capacity_s()));
            else if (len > 0.0f) std::snprintf(label, sizeof label, "%s  %.1f / %.1f s", STATE[st], double(pos), double(len));
            else std::snprintf(label, sizeof label, "Empty: up to %.0f s", double(lp.capacity_s()));
            const ImVec2 t = ImGui::CalcTextSize(label);
            ld->AddText(p + ImVec2((w - t.x) / 2.0f, (h - t.y) / 2.0f), rgb(INK), label);
            ImGui::Dummy({w, h});
            ImGui::PushStyleColor(ImGuiCol_Button, vec(NEXT_COL[st]));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(NEXT_COL[st], 0.85f));
            ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
            if (ImGui::Button(NEXT[st], {130.0f * s, 0})) lp.press();
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            ImGui::BeginDisabled(st == Looper::EMPTY);
            if (ImGui::Button(st == Looper::STOPPED ? "Start" : "Stop", {90.0f * s, 0})) lp.stop();
            ImGui::SameLine();
            if (ImGui::Button("Clear", {-FLT_MIN, 0})) lp.clear();
            ImGui::EndDisabled();
            ImGui::TextColored(vec(INK2), "Loop level");
            float lv = lp.level().get();
            ImGui::PushID("looplevel");
            if (param_row(Looper::LEVEL, lv, w, s)) lp.level().set(lv);
            ImGui::PopID();
            ImGui::TextColored(vec(DIM, 0.8f), "Keys: L record / play / overdub · K stop / start");
        }
        ImGui::EndChild();
        if (rebuild) {
            write_chain(lab, audio, cards);
            cards = read_chain(lab.sw->live());
            sel = std::min(sel, int(cards.size()) - 1);
        }

        // Footer: messages and hints, the version, and the bug report.
        if (!message.empty() && ImGui::GetTime() < message_until) ImGui::TextColored(vec(ACCENT), "%s", message.c_str());
        else ImGui::TextColored(vec(DIM), "Type a value and press Enter · right-click a slider to reset it · Delete removes the selected pedal · drop a 48 kHz WAV to loop it, or a .nam model for the Neural Amp");
        {
            const float bug_w = ImGui::CalcTextSize("Report a bug").x + 2.0f * ImGui::GetStyle().FramePadding.x;
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - bug_w - ImGui::CalcTextSize(LAB_VERSION).x - ImGui::GetStyle().ItemSpacing.x);
            ImGui::TextColored(vec(DIM, 0.8f), LAB_VERSION);
            ImGui::SameLine();
            if (ImGui::SmallButton("Report a bug")) ImGui::OpenPopup("Report a bug"), report_saved.clear();
        }
        ImGui::SetNextWindowSize({620.0f * s, 0.0f});
        if (ImGui::BeginPopupModal("Report a bug", nullptr, ImGuiWindowFlags_NoResize)) {
            ImGui::TextWrapped("What happened, and what did you expect? What did you do just before? The report also saves the whole "
                               "lab as it is now (chain, settings, presets, audio setup, version), so leave everything as it is.");
            ImGui::InputTextMultiline("##words", report_words, sizeof report_words, {-FLT_MIN, 200.0f * s});
            if (report_saved.empty()) {
                if (ImGui::Button("Save report")) {
                    report_saved = write_report(report_words);
                    if (report_saved.empty()) say("Could not save the report");
                    else report_words[0] = 0, say("Bug report saved: " + report_saved.filename().string());
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            } else {
                ImGui::TextColored(vec(GOOD), "Saved. Send this file to the developer:");
                ImGui::TextWrapped("%s", report_saved.string().c_str());
                if (ImGui::Button("Open the folder")) SDL_OpenURL(("file://" + report_saved.parent_path().string()).c_str());
                ImGui::SameLine();
                if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();

        if (screenshot.empty() && ImGui::GetTime() > autosave_at) { // a cheap check; writes only when something changed
            const std::string words = sim::chain_words(lab.sw->live());
            if (words != autosaved && write_file(autosave, words)) autosaved = words;
            autosave_at = ImGui::GetTime() + AUTOSAVE_S;
        }

        ImGui::Render();
        SDL_SetRenderDrawColorFloat(renderer, 0.051f, 0.055f, 0.067f, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        if (!screenshot.empty() && frame == 3) {
            SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
            if (shot == nullptr || !SDL_SaveBMP(shot, screenshot.c_str())) std::fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
            SDL_DestroySurface(shot);
            done = 1;
        }
        SDL_RenderPresent(renderer);
    }

    if (screenshot.empty()) write_file(autosave, sim::chain_words(lab.sw->live()));
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
