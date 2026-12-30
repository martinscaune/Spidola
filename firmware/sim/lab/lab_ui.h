// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's screen and audio path, shared by the Spidola Lab program and the Spidola plugin.
#pragma once
#include "core/amp.h"
#include "core/chain_switch.h"
#include "core/dsp.h"
#include "core/engine.h"
#include "core/looper.h"
#include "core/metronome.h"
#include "core/tuner.h"
#include "core/tube_amp.h"
#include "sim/preset_folder.h"
#include "sim/wav.h"
#include "sim/lab/update_check.h"
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS // ImVec2 arithmetic
#endif
#include "imgui.h"
#include "sim/lab/theme.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace spidola::lab {

constexpr float WINDOW_W = 1500.0f, WINDOW_H = 860.0f; // px before display scaling
constexpr float MIN_SCALE = 0.5f;                       // smallest drawing scale: text is hard to read below it
constexpr float LOOPER_W = 400.0f;                      // px: the looper panel beside the settings
constexpr float AMP_W = 360.0f;                         // px: the amp panel between the settings and the looper
constexpr Colour AMP_COLOUR{C_AMP};                     // the amp panel's accent
constexpr bool LOOPER_AFTER_CHAIN = true; // true: the loop keeps the tone it was played with (like Kemper's "post"); false: before the chain
constexpr std::size_t SCOPE_N = 4096;     // samples per spectrum: 85 ms, 11.7 Hz per bin
constexpr float MUTE_FADE_MS = 5.0f;      // ms: mute fades in and out this fast, so it does not click

// The screen's colours by role; the theme in use gives each its value.
constexpr Colour BG{C_BG}, PANEL{C_PANEL}, TILE{C_TILE}, EDGE{C_EDGE}, TRACK{C_TRACK}, CORD{C_CORD}, INK{C_INK}, INK2{C_INK2},
    DIM{C_DIM}, ACCENT{C_ACCENT}, ON_ACCENT{C_ON_ACCENT}, CREAM{C_CREAM}, GOOD{C_GOOD}, BAD{C_BAD}, SHADOW{C_SHADOW},
    BUTTON{C_BUTTON}, HOVER{C_HOVER}, PRESSED{C_PRESSED}, ROW{C_ROW}, ROW_HOVER{C_ROW_HOVER}, LINE{C_LINE}, TAB{C_TAB},
    TAB_SELECTED{C_TAB_SELECTED}, HIGHLIGHT{C_HIGHLIGHT}, HALO{C_HALO};
constexpr Colour BEAM[4] = {{C_BEAM1}, {C_BEAM2}, {C_BEAM3}, {C_BEAM4}}; // the top-face beams: the ends to the core

/// A 0xRRGGBB colour with alpha as ImGui's packed colour.
constexpr ImU32 rgb(std::uint32_t c, float a = 1.0f) {
    return IM_COL32((c >> 16) & 255u, (c >> 8) & 255u, c & 255u, unsigned(a * 255.0f));
}
/// The same as a float colour, for the style.
inline ImVec4 vec(std::uint32_t c, float a = 1.0f) { return ImGui::ColorConvertU32ToFloat4(rgb(c, a)); }

/// State shared by the audio thread and the window.
struct Lab {
    Lab();
    std::unique_ptr<std::byte[]> mem[2];
    std::unique_ptr<Engine> engines[2];  // the playing chain and the spare the next preset loads into
    std::unique_ptr<ChainSwitch> sw;     // crossfades between them, with spillover
    Limiter limiter, limiter_r;          // the output's safety limiters (left, right), after the looper
    std::atomic<unsigned> pause_gen{0}, ack_gen{0}; // odd pause_gen: the window is editing, audio is silent
    std::atomic<bool> busy{false};                  // the audio thread is inside process()
    std::atomic<unsigned> chain_gen{0};             // raised when the chain is replaced from outside the window
    sim::Audio file;                                // looped input when use_file is set
    std::size_t file_pos = 0;
    bool use_file = false;
    bool always_buffer = false;              // true: always one block of delay, so a plugin's latency stays constant
    float fin[BLOCK] = {}, fout[2][BLOCK] = {}; // block buffers (input; left, right) for cycles that are not a multiple of BLOCK
    std::size_t fpos = 0;
    std::atomic<bool> direct{true};          // true: cycles are whole blocks, so the lab adds no delay
    std::atomic<bool> mute{false};           // silences the output; the tuner still listens
    float mute_gain = 1.0f;                  // audio thread only: the output's gain on its way to mute
    std::atomic<float> peak_in{0.0f}, peak_out{0.0f}, cpu_avg{0.0f}, cpu_max{0.0f};
    std::atomic<float> scope_in[SCOPE_N], scope_out[SCOPE_N]; // the last samples, for the spectrum
    std::atomic<std::uint32_t> scope_pos{0};                   // next write index into the scope rings
    std::unique_ptr<std::int16_t[]> loop_mem;                  // the looper's memory (SDRAM on the pedal)
    std::unique_ptr<std::int16_t[]> loop_mem_r;                // the right side's loop
    std::unique_ptr<Looper> looper, looper_r;                  // outside the chain: presets never touch them (lab only); commands go to both
    std::unique_ptr<Metronome> metronome;                      // clicks and the looper's count-in, never recorded (lab only)
    std::unique_ptr<float[]> amp_mem;                          // the amp model's history (SDRAM on the pedal)
    std::unique_ptr<float[]> amp_mem_r;
    std::unique_ptr<Amp> amp, amp_r; // after the chain, outside the presets (lab only); amp_r, the right side, follows amp's settings
    std::unique_ptr<TubeAmp> tube, tube_r;   // the modelled amp, the other choice beside the neural one (lab only)
    std::unique_ptr<Cabinet> cab, cab_r;     // after either amp (lab only)
};

/// Which amp plays when the amp is on.
enum class AmpKind { NEURAL, MODELLED };
/// Switches the amps and cabinets on or off for both sides: the amp of `kind` when `on`, the cabinet when `cab_on`.
void set_amps(Lab& lab, bool on, AmpKind kind, bool cab_on);

/// The audio callback: input → chain (stereo at its end) → amp, looper, click, limiter and mute per side → left and right outputs, plus meters and the
/// spectrum rings. No heap, locks or I/O.
void process(const float* in, float* out_l, float* out_r, std::uint32_t frames, void* user);
/// Sends a looper command (press, stop, clear) to both sides' loopers, so they stay in step.
inline void loopers(Lab& lab, void (Looper::*cmd)() noexcept) {
    if (lab.looper) (lab.looper.get()->*cmd)();
    if (lab.looper_r) (lab.looper_r.get()->*cmd)();
}

/// Runs `edit` while the audio thread stays out of the chain, so blocks can be loaded and moved safely: it waits
/// until the audio thread has seen the pause or is not running.
template <class F> void edited(Lab& lab, F edit) {
    const unsigned gen = lab.pause_gen.load() + 1; // odd: pause
    lab.pause_gen.store(gen);
    while (lab.busy.load() && lab.ack_gen.load() != gen) std::this_thread::yield();
    edit();
    lab.pause_gen.store(gen + 1);
}

/// Replaces the playing chain with preset words (from outside the window, e.g. a DAW project); returns an error or "".
std::string load_chain(Lab& lab, const std::string& words);

/// Where the lab keeps its files: %APPDATA%\Spidola, ~/Library/Application Support/Spidola or ~/.config/spidola.
std::filesystem::path config_dir();
/// On the first start on a computer (no presets folder yet), writes the presets and the preset loop the programs
/// come with (`sim/lab/factory/`, the owner's) into config_dir().
void install_factory();
/// The chain a first start shows (`factory/start.txt`).
std::string factory_start();
/// The whole file as text; empty if it cannot be read.
std::string read_file(const std::filesystem::path& p);
/// Writes text to a file, creating its folder; true on success.
bool write_file(const std::filesystem::path& p, const std::string& text);
/// A path from UTF-8 text, so names with letters such as ā work on Windows too.
inline std::filesystem::path utf8(const std::string& s) { return std::filesystem::u8path(s); }

/// The display's scale, made smaller when the window has no room for WINDOW_W x WINDOW_H, so every panel stays whole.
inline float fit_scale(float display, float w, float h) { return std::max(MIN_SCALE, std::min({display, w / WINDOW_W, h / WINDOW_H})); }
/// The window's colours and shapes at a display scale.
void style(float scale);
/// A small dim heading in capitals.
void heading(const char* text);
/// ImGui's own controls with the theme's halo around them.
bool lit_button(const char* label, ImVec2 size = {});
bool lit_small_button(const char* label);
bool lit_combo(const char* label, const char* preview, ImGuiComboFlags flags = 0);
bool lit_slider(const char* label, float* v, float min, float max, const char* format, ImGuiSliderFlags flags = 0);
/// A toggle that shows ON in `colour` and OFF dimmed; true when clicked.
bool toggle(const char* id, bool on, std::uint32_t colour);
/// A slider plus a box to type an exact value; right-click resets. True if `v` changed.
bool param_row(const ParamSpec& s, float& v, float width, float scale);

/// What the program around the screen adds: the lab its audio, amp and looper; the plugin its DAW status.
struct Hooks {
    const char* title;                              // the name at the top
    std::function<void(float s)> status;            // lines under the title: audio and input
    float side_w = 0.0f;                            // px before scaling: the panels beside the pedal's settings
    std::function<void(float s, float h)> side;     // draws them
    std::function<void()> keys;                     // the program's own keys
    std::function<std::string()> report;            // the program's part of a bug report: window, audio, amp, looper
    std::filesystem::path report_dir;               // where bug reports go
    std::function<void(const std::filesystem::path&)> open_folder; // shows a folder; empty: the path is only shown
    std::function<void()> browse_preset;            // opens a file browser; the chosen file goes to Screen::import_preset
    std::function<void(const std::string&)> open_url; // opens a web page in the browser
    const char* hint;                               // the footer's hint
    std::function<void(float s)> settings;          // the program's own tabs in the Settings window (audio, MIDI)
    std::vector<std::pair<const char*, const char*>> key_list; // the program's own keys and what they do, for Settings
};

/// A knob of a pedal type: what MIDI learn remembers, so a mapping works in every preset that has that pedal.
struct KnobRef {
    std::string effect, param; // ids, e.g. "screamer", "drive"; param "on" is the pedal's on/off
    bool operator==(const KnobRef& o) const { return effect == o.effect && param == o.param; }
};

/// One pedal as the window shows it; the engine is rebuilt from these on every structural change.
struct Card {
    const Entry* entry;
    float values[MAX_PARAMS]; // the knobs as set by hand
    bool bypass;
    AutoSettings autos[MAX_PARAMS] = {}; // tempo sync or LFO per knob
};

/// The tuner panel's state between frames.
struct TunerView {
    Tuner tuner;
    std::vector<float> frame = std::vector<float>(Tuner::FRAME);
    float a4 = TUNER_A4_HZ, hz = 0.0f, cents = 0.0f; // the reference, the last pitch, the needle
    int midi = -1;                                   // the last note; -1 until a string is heard
    double heard = -1e9;                             // s: when a pitch was last found
};

/// The lab's screen: header, spectrum, tuner, preset loop, chain, the selected pedal's knobs and the footer. Presets,
/// the preset loop and the tuner's pitch are files in config_dir(), shared by every program that shows it.
class Screen {
public:
    /// Installs the factory presets on a first start, then reads the chain, the preset loop and the tuner's pitch.
    Screen(Lab& lab, Hooks hooks);
    /// Draws one frame into the current ImGui context, filling the whole display.
    void draw(Look& look, float s);
    /// Shows a message in the footer for a few seconds.
    void say(const std::string& m);
    /// Plays a preset file from anywhere and saves it among the presets, under a new name if one is taken.
    void import_preset(const std::filesystem::path& file);
    /// Loads entry k (from 0) of the preset loop, if there is one; true if it did.
    bool play_loop(std::size_t k);
    /// Sets a knob of the first pedal of that type in the chain to a fraction 0..1 of its range (or the pedal on/off
    /// at 0.5); false if the chain has no such pedal.
    bool set_knob(const KnobRef& k, float fraction);
    /// The knob moved last by hand, for MIDI learn; empty effect if none yet.
    const KnobRef& touched() const { return touched_; }
    /// Opens the Settings window.
    void open_settings() { settings_wanted = true; }

private:
    void load_preset(std::string name);
    bool play(const std::string& name, const std::string& text);
    void tap();
    std::filesystem::path write_report(const std::string& words);
    void save_loop();

    Lab& lab;
    Hooks hooks;
    sim::FolderPresets presets;
    std::filesystem::path loop_file, tuner_file;
    std::vector<Card> cards;
    int sel = -1;                    // the selected pedal, whose parameters are shown
    unsigned chain_seen = 0;         // the lab's chain_gen when the cards were read
    std::vector<std::string> loop;   // the preset loop: key k loads loop[k - 1]
    std::string loaded_now, loaded_before; // the last two presets loaded: Space switches between them
    std::vector<double> taps;        // s: the last tap-tempo times
    std::vector<std::pair<double, std::string>> history; // the footer's recent messages, for bug reports
    char report_words[8192] = "";    // the bug report being typed
    std::filesystem::path report_saved; // where the last bug report went
    bool report_sent = false;           // it also went to GitHub's page and the clipboard
    TunerView tuner_view;
    std::string message;
    double message_until = 0.0;
    float shown_in = 0.0f, shown_out = 0.0f, shown_cpu_max = 0.0f;
    std::vector<float> spec_in, spec_out;
    double cpu_max_reset = 0.0;
    char preset[64] = "";
    KnobRef touched_;                // the last knob moved by hand
    bool settings_wanted = false;    // open the Settings window at the next frame
    UpdateCheck updates; // the footer's notice of a newer release
    Look* look = nullptr;            // the window's theme, set by draw()
    std::vector<std::string> themes; // Settings' theme list, read when it opens
    bool theme_picked = false;       // say what is wrong with the new theme at the next frame
};

} // namespace spidola::lab
