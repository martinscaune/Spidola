// SPDX-License-Identifier: GPL-3.0-or-later
// Spidola Lab: a graphical test bench that runs the pedal's effect chain live through the audio interface.
#include "sim/lab/lab_ui.h"
#include "core/registry.h"
#include "sim/chain_args.h"
#include "sim/lab/audio.h"
#include "sim/lab/midi_port.h"
#include "sim/nam_file.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // on Windows, starts the lab as a window program
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace spidola;
using namespace spidola::lab;

constexpr const char* REPORT_DIR = "Spidola reports"; // in the user's Documents folder
#ifdef __linux__
constexpr const char* QUANTUM = "64/48000"; // frames/Hz asked of PipeWire while the lab runs: 1.3 ms cycles
#endif
constexpr std::uint32_t MAX_FRAMES = 128;   // frames per cycle above which the window suggests a shorter one
constexpr double AUTOSAVE_S = 1.0;          // s: how often a changed chain is written to the autosave
constexpr const char* UI_FONT = "fonts/Roboto-Regular.ttf";        // beside the program; made by tools/lab_fonts.py
constexpr const char* TITLE_FONT = "fonts/ClimateCrisis-2015.ttf"; // the concept art's lettering
constexpr float SCREEN_PART = 0.94f;         // most of the screen a new window takes: leaves room for the title bar
constexpr double AUDIO_RETRY_S = 3.0;        // s: without audio, look for an interface this often
#ifdef _WIN32
constexpr std::launch AUDIO_OPEN = std::launch::deferred; // on the window's thread: ASIO drivers are COM objects of the thread that loads them
#else
constexpr std::launch AUDIO_OPEN = std::launch::async;    // in the background: a stuck PipeWire may take 3 s to give up
#endif
constexpr SDL_DialogFileFilter NAM_FILTER = {"Neural Amp Modeler model", "nam"};
constexpr SDL_DialogFileFilter IR_FILTER = {"Cabinet impulse response (48 kHz WAV)", "wav"};
constexpr SDL_DialogFileFilter PRESET_FILTER = {"Spidola preset", "txt"};

std::mutex picked_mutex; // the file dialog answers on its own thread
std::string picked;      // the chosen file, or "!" and the reason it failed
bool picked_ir = false;  // the chosen file is a cabinet impulse response

/// The file dialog's answer: the chosen file, kept for the window's next frame. A non-null `ir` marks an impulse response.
void on_picked(void* ir, const char* const* files, int) {
    const std::lock_guard<std::mutex> lock(picked_mutex);
    if (files == nullptr) picked = std::string("!") + SDL_GetError();
    else if (files[0] != nullptr) picked = files[0], picked_ir = ir != nullptr; // empty list: cancelled
}

} // namespace

/// The value of `key=` in a line of settings, or `def` if it is not there.
float setting(const std::string& text, const char* key, float def) {
    const std::size_t at = (" " + text).find(std::string(" ") + key + "=");
    return at == std::string::npos ? def : std::strtof(text.c_str() + at + std::strlen(key) + 1, nullptr);
}

/// Opens the window and audio, then runs the interface until the window closes.
int main(int argc, char** argv) {
    std::string screenshot, file_arg, message;
    int size[2] = {0, 0}; // --size: the window's size, to see how the screen fits it
    int first = 1;
    while (first + 1 < argc && argv[first][0] == '-' && argv[first][1] == '-') {
        if (std::strcmp(argv[first], "--screenshot") == 0) screenshot = argv[first + 1];
        else if (std::strcmp(argv[first], "--file") == 0) file_arg = argv[first + 1];
        else if (std::strcmp(argv[first], "--size") == 0) std::sscanf(argv[first + 1], "%dx%d", &size[0], &size[1]);
        else break;
        first += 2;
    }
    if (first < argc && std::strcmp(argv[first], "--help") == 0) {
        std::printf("usage: spidola-lab [--file IN.wav] [--screenshot OUT.bmp] [--size WxH] [BLOCK [param=value ...]] ...\n\nblocks:\n");
        sim::list_blocks();
        return 0;
    }

    Lab lab;
    lab.loop_mem.reset(new std::int16_t[LOOP_SAMPLES]());
    lab.looper = std::make_unique<Looper>(lab.loop_mem.get(), LOOP_SAMPLES);
    lab.loop_mem_r.reset(new std::int16_t[LOOP_SAMPLES]());
    lab.looper_r = std::make_unique<Looper>(lab.loop_mem_r.get(), LOOP_SAMPLES);
    lab.metronome = std::make_unique<Metronome>();
    int count_bars = 1; // the looper's count-in in bars; 0: none
    /// The looper's one button: a first recording waits for the count-in; pressed during it, the count-in is dropped.
    auto loop_press = [&] {
        if (lab.metronome->counting()) return lab.metronome->cancel();
        if (lab.looper->state() == Looper::EMPTY && count_bars > 0) return lab.metronome->count_in(count_bars);
        loopers(lab, &Looper::press);
    };
    lab.amp_mem.reset(new float[AMP_MEM_FLOATS]());
    lab.amp = std::make_unique<Amp>(lab.amp_mem.get(), AMP_MEM_FLOATS);
    lab.amp_mem_r.reset(new float[AMP_MEM_FLOATS]());
    lab.amp_r = std::make_unique<Amp>(lab.amp_mem_r.get(), AMP_MEM_FLOATS); // the right side: the same model, a second time
    lab.tube = std::make_unique<TubeAmp>();
    lab.tube_r = std::make_unique<TubeAmp>();
    lab.cab = std::make_unique<Cabinet>();
    lab.cab_r = std::make_unique<Cabinet>();
    const std::filesystem::path autosave = config_dir() / "autosave.txt";
    if (first < argc) {
        const std::string err = sim::build_chain(lab.sw->live(), argc, argv, first);
        if (!err.empty()) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 2;
        }
    } else {
        const std::string saved = read_file(autosave);
        message = saved.empty() ? "" : sim::load_words(lab.sw->live(), saved);
        if (!message.empty()) message = "Could not load the last session (" + message + "); started with the factory chain";
        else if (!saved.empty()) message = "Restored the last session";
        if (saved.empty() || message.rfind("Could", 0) == 0) sim::load_words(lab.sw->live(), factory_start());
    }
    if (!file_arg.empty()) {
        message = sim::read_wav(file_arg, lab.file);
        if (message.empty() && lab.file.rate != int(SAMPLE_RATE)) message = file_arg + " is not 48 kHz";
        lab.use_file = message.empty();
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
    SDL_Rect room{0, 0, 0, 0}; // the screen without its panels; not asked for a picture of the lab
    if (screenshot.empty()) SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room);
    const int win_w = room.w > 0 ? std::min(int(WINDOW_W * scale), int(float(room.w) * SCREEN_PART)) : int(WINDOW_W * scale);
    const int win_h = room.h > 0 ? std::min(int(WINDOW_H * scale), int(float(room.h) * SCREEN_PART)) : int(WINDOW_H * scale);
    SDL_Window* window = SDL_CreateWindow("Spidola Lab", win_w, win_h,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (renderer == nullptr) {
        std::fprintf(stderr, "cannot open a window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(window, int(WINDOW_W * MIN_SCALE), int(WINDOW_H * MIN_SCALE));
    if (size[0] > 0 && size[1] > 0) SDL_SetWindowSize(window, size[0], size[1]);
    SDL_SetRenderVSync(renderer, 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    const char* base = SDL_GetBasePath(); // the program's folder, where the build puts fonts/
    const std::string dir = base != nullptr ? base : "";
    if (std::filesystem::exists(utf8(dir + UI_FONT))) io.Fonts->AddFontFromFileTTF((dir + UI_FONT).c_str());
    ImFont* lettering = std::filesystem::exists(utf8(dir + TITLE_FONT)) ? io.Fonts->AddFontFromFileTTF((dir + TITLE_FONT).c_str()) : nullptr;
    auto look = std::make_unique<Look>(lettering, scale); // the theme: colours, shapes, fonts and pictures
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

#ifdef __linux__
    setenv("PIPEWIRE_QUANTUM", QUANTUM, 0); // PipeWire's default 1024-frame cycle adds ~64 ms; kept if already set
#endif
    auto sound_ptr = std::make_unique<lab::Audio>(screenshot.empty() ? "spidola-lab" : nullptr, process, &lab);
    std::future<std::unique_ptr<lab::Audio>> next_sound; // a new attempt, started in the background
    double sound_retry_at = AUDIO_RETRY_S;
    const bool audio = sound_ptr->ok();
    if (audio) std::printf("audio: %s at %u Hz, %u frames per cycle, input %s\n", sound_ptr->backend().c_str(), sound_ptr->sample_rate(), sound_ptr->buffer_size(),
                           sound_ptr->input().empty() ? "none" : sound_ptr->input().c_str());
    else std::printf("no audio: %s\n", sound_ptr->error().c_str());
    /// Why there is no sound, if so, and what was tried, for a bug report.
    auto audio_tried = [&] { return (sound_ptr->ok() ? "" : "off: " + sound_ptr->error() + "\n") + sound_ptr->tried(); };
    std::string last_try; // the same from the attempt before, while a new one runs
    /// Starts the audio again in the background (the old one stops first), to find an interface plugged in since.
    auto restart_audio = [&] {
        if (next_sound.valid() || !screenshot.empty()) return;
        last_try = audio_tried();
        sound_ptr.reset();
        sound_ptr = std::make_unique<lab::Audio>(nullptr, process, &lab); // a placeholder while the new one opens
        next_sound = std::async(AUDIO_OPEN, [&lab] { return std::make_unique<lab::Audio>("spidola-lab", process, &lab); });
    };
    if (!audio && lab.use_file) { // e.g. a screenshot: run the file through the chain once so the spectrum shows it
        std::vector<float> l(SCOPE_N), r(SCOPE_N);
        process(nullptr, l.data(), r.data(), std::uint32_t(SCOPE_N), &lab);
    }
    double autosave_at = 0.0;
    std::string autosaved = read_file(autosave);

    // The amps and the cabinet: which one plays, their knobs, the neural model and the impulse response, remembered across starts.
    const std::filesystem::path model_file = config_dir() / "amp_model.txt", amp_file = config_dir() / "amp.txt", ir_file = config_dir() / "cab_ir.txt";
    bool amp_on = true, cab_on = false;
    AmpKind amp_kind = AmpKind::NEURAL;
    auto amp_words = [&] {
        char t[256];
        std::snprintf(t, sizeof t, "on=%d kind=%d input=%.1f level=%.1f tube_input=%.1f tube_level=%.1f cab=%d cab_level=%.1f\n", amp_on ? 1 : 0,
                      int(amp_kind), double(lab.amp->input().get()), double(lab.amp->level().get()), double(lab.tube->input().get()),
                      double(lab.tube->level().get()), cab_on ? 1 : 0, double(lab.cab->level().get()));
        return std::string(t);
    };
    {
        const std::string a = read_file(amp_file); // older files have only on, input and level
        amp_on = setting(a, "on", 1.0f) != 0.0f;
        amp_kind = setting(a, "kind", 0.0f) != 0.0f ? AmpKind::MODELLED : AmpKind::NEURAL;
        cab_on = setting(a, "cab", 0.0f) != 0.0f;
        lab.amp->input().set(setting(a, "input", 0.0f));
        lab.amp->level().set(setting(a, "level", 0.0f));
        lab.tube->input().set(setting(a, "tube_input", 0.0f));
        lab.tube->level().set(setting(a, "tube_level", 0.0f));
        lab.cab->level().set(setting(a, "cab_level", 0.0f));
        set_amps(lab, amp_on, amp_kind, cab_on);
    }
    std::string amp_saved = amp_words();
    std::vector<std::unique_ptr<std::vector<float>>> irs; // every impulse response of this session, like the models
    std::vector<std::unique_ptr<CabIr>> ir_views;
    std::string ir_path;

    // MIDI: one input port, its channel, program changes to the preset loop, the clock to the tempo, and learned knobs.
    const std::filesystem::path midi_file = config_dir() / "midi.txt";
    MidiIn midi;
    MidiPort midi_port(midi);
    bool midi_programs = true, midi_clock = true, midi_learning = false;
    std::vector<std::pair<int, KnobRef>> midi_map; // controller number → knob
    std::string midi_last;                        // the last message, shown in Settings
    auto midi_words = [&] {
        std::string w = "port=" + midi_port.name() + "\nchannel=" + std::to_string(midi.channel()) + "\nprograms=" + (midi_programs ? "1" : "0") +
                        "\nclock=" + (midi_clock ? "1" : "0") + "\n";
        for (const auto& [cc, k] : midi_map) w += "cc=" + std::to_string(cc) + " " + k.effect + " " + k.param + "\n";
        return w;
    };
    {
        std::istringstream in(read_file(midi_file));
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), val = line.substr(eq + 1);
            if (key == "port" && !val.empty() && screenshot.empty()) midi_port.open(val);
            else if (key == "channel") midi.set_channel(std::clamp(std::atoi(val.c_str()), 0, 16));
            else if (key == "programs") midi_programs = val != "0";
            else if (key == "clock") midi_clock = val != "0";
            else if (key == "cc") {
                std::istringstream ws(val);
                int cc = -1;
                KnobRef k;
                if (ws >> cc >> k.effect >> k.param && cc >= 0 && cc < 128) midi_map.emplace_back(cc, k);
            }
        }
    }
    std::string midi_saved = midi_words();
    std::vector<std::unique_ptr<sim::NamFile>> models; // every model of this session: the audio thread may still read an older one
    std::string model_path;

    Hooks hooks;
    hooks.title = "SPĪDOLA LAB";
    hooks.hint = "Type a value and press Enter · right-click a slider to reset it · Delete removes the selected pedal · drop a 48 kHz WAV to loop it, a .nam model for the amp, or a preset file";
    /// The input and output menu: the interface's inputs, the looped file, the outputs.
    auto audio_menu = [&](float width) {
        ImGui::SetNextItemWidth(width);
        const std::string current = lab.use_file ? "File: " + std::filesystem::path(file_arg).filename().string()
                                                 : sound_ptr->input().empty() ? std::string("No input") : "Live: " + sound_ptr->input();
        if (lit_combo("##input", current.c_str(), ImGuiComboFlags_HeightLarge)) {
            heading("INPUT");
            for (const std::string& port : sound_ptr->inputs())
                if (ImGui::Selectable(("Live: " + port).c_str(), !lab.use_file && port == sound_ptr->input())) {
                    sound_ptr->use_input(port);
                    edited(lab, [&] { lab.use_file = false; });
                }
            if (!lab.file.samples.empty() && ImGui::Selectable(("File: " + std::filesystem::path(file_arg).filename().string()).c_str(), lab.use_file))
                edited(lab, [&] { lab.use_file = true; });
            ImGui::TextColored(vec(DIM), "Drop a 48 kHz WAV file on the window to add it");
            ImGui::Separator();
            heading("OUTPUT");
            for (const std::string& out : sound_ptr->outputs())
                if (ImGui::Selectable(("Out: " + out).c_str(), out == sound_ptr->output())) sound_ptr->use_output(out);
            ImGui::EndCombo();
        }
    };
    /// The audio system, its cycle and the input choice.
    hooks.status = [&](float s) {
        if (sound_ptr->ok()) { // not `audio`: PipeWire may stop answering later
            const std::uint32_t rate = sound_ptr->sample_rate(), buf = sound_ptr->buffer_size();
            ImGui::TextColored(rate == std::uint32_t(SAMPLE_RATE) ? vec(GOOD) : vec(BAD), "%u Hz", rate);
            ImGui::SameLine();
            ImGui::TextColored(vec(INK2), "· %u frames (%.2f ms) · round trip %.1f ms · lab adds %s", buf, 1000.0 * buf / std::max(rate, 1u),
                               1000.0 * sound_ptr->latency() / std::max(rate, 1u), lab.direct.load() ? "nothing" : "32 samples");
            if (rate != std::uint32_t(SAMPLE_RATE)) ImGui::TextColored(vec(BAD), "Set 48 kHz:  pw-metadata -n settings 0 clock.force-rate 48000");
            if (buf > MAX_FRAMES) ImGui::TextColored(vec(ACCENT), "Shorter cycle:  pw-metadata -n settings 0 clock.force-quantum 64");
        } else if (next_sound.valid()) {
            ImGui::TextColored(vec(DIM), "Looking for an audio interface...");
        } else {
            ImGui::TextColored(vec(BAD), "No audio: %s", sound_ptr->error().c_str());
            ImGui::SetItemTooltip("%s", sound_ptr->error().c_str()); // the line may be cut
        }
        audio_menu(250.0f * s);
    };
    /// The amp and the looper, beside the pedal's settings: both outside the chain, so presets never touch them.
    hooks.side_w = AMP_W + LOOPER_W;
    bool amp_tab_first = true; // open the tab of the saved amp once
    hooks.side = [&](float s, float bottom_h) {
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        ImGui::BeginChild("amp", {AMP_W * s, bottom_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        const float w = ImGui::GetContentRegionAvail().x;
        heading("AMP");
        ImGui::SetItemTooltip("After the chain, on both sides; not in presets");
        ImGui::SameLine();
        /// A labelled knob row for a level in dB.
        auto knob = [&](const char* id, const char* label, const ParamSpec& spec, Param& p) {
            float v = p.get();
            ImGui::TextColored(vec(INK2), "%s", label);
            ImGui::PushID(id);
            if (param_row(spec, v, w, s)) p.set(v);
            ImGui::PopID();
        };
        /// The on toggle, a name and an optional button at the right; true if the button was pressed.
        auto top_row = [&](const char* id, bool on, const std::string& name, const char* button) {
            if (toggle(id, on, AMP_COLOUR)) {
                if (std::strcmp(id, "cab_on") == 0) cab_on = !cab_on;
                else amp_on = !amp_on;
                set_amps(lab, amp_on, amp_kind, cab_on);
            }
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(vec(INK), "%s", name.c_str());
            if (button == nullptr) return false;
            ImGui::SameLine(w - ImGui::CalcTextSize(button).x - 2.0f * ImGui::GetStyle().FramePadding.x);
            return lit_button(button);
        };
        /// A tab that, when chosen, makes its amp the one that plays.
        auto amp_tab = [&](const char* label, AmpKind kind) {
            const ImGuiTabItemFlags f = amp_tab_first && amp_kind == kind ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            if (!ImGui::BeginTabItem(label, nullptr, f)) return false;
            if (amp_kind != kind && !amp_tab_first) { // on the first frame ImGui shows the first tab, whatever was saved
                amp_kind = kind;
                set_amps(lab, amp_on, amp_kind, cab_on);
            }
            return true;
        };
        if (ImGui::BeginTabBar("amp_tabs")) {
            if (amp_tab("Neural", AmpKind::NEURAL)) {
                Amp& amp = *lab.amp;
                if (top_row("amp_on", amp_on, models.empty() ? "No model" : models.back()->name, "Load model..."))
                    SDL_ShowOpenFileDialog(on_picked, nullptr, window, &NAM_FILTER, 1, nullptr, false);
                ImGui::TextColored(vec(DIM, 0.8f), "%s", models.empty() ? "Load a .nam file, or drop one on the window" : models.back()->info.c_str());
                knob("ampin", "Input", Amp::INPUT, amp.input());
                knob("amplevel", "Level", Amp::LEVEL, amp.level());
                ImGui::EndTabItem();
            }
            if (amp_tab("Modelled", AmpKind::MODELLED)) {
                TubeAmp& t = *lab.tube;
                top_row("amp_on", amp_on, t.voicing().name, nullptr);
                ImGui::TextColored(vec(DIM, 0.8f), "Fitted to a capture · 1/20 of the neural CPU");
                knob("tubein", "Input", TubeAmp::INPUT, t.input());
                knob("tubelevel", "Level", TubeAmp::LEVEL, t.level());
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Cabinet")) {
                const std::string name = ir_path.empty() ? std::string(lab.cab->voicing().name) : utf8(ir_path).filename().string();
                if (top_row("cab_on", cab_on, name, "Load IR..."))
                    SDL_ShowOpenFileDialog(on_picked, const_cast<SDL_DialogFileFilter*>(&IR_FILTER), window, &IR_FILTER, 1, nullptr, false);
                if (ir_path.empty()) {
                    ImGui::TextColored(vec(DIM, 0.8f), "Built in. Full-rig captures already have a cabinet");
                } else {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(vec(DIM, 0.8f), "Impulse response, %.0f ms", 1000.0 * double(ir_views.back()->n) / SAMPLE_RATE);
                    ImGui::SameLine();
                    if (lit_small_button("Built-in")) {
                        lab.cab->use_ir(nullptr);
                        lab.cab_r->use_ir(nullptr);
                        ir_path.clear();
                        write_file(ir_file, "");
                    }
                }
                knob("cablevel", "Level", Cabinet::LEVEL, lab.cab->level());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            amp_tab_first = false;
        }
        ImGui::EndChild();

        // The looper. It is not in the chain, so presets and their tones never change a recorded loop.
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
            constexpr Colour STATE_COL[] = {DIM, BEAM[1], GOOD, BEAM[3], DIM};
            constexpr Colour NEXT_COL[] = {BEAM[1], GOOD, BEAM[3], GOOD, GOOD};
            const float len = lp.length_s(), pos = lp.position_s(), w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
            const float frac = st == Looper::RECORDING ? pos / lp.capacity_s() : len > 0.0f ? pos / len : 0.0f;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList* ld = ImGui::GetWindowDrawList();
            const float rounding = std::min(6.0f, theme().numbers[N_CONTROL_ROUNDING]) * s;
            ld->AddRectFilled(p, p + ImVec2(w, h), rgb(TRACK), rounding);
            if (frac > 0.0f) ld->AddRectFilled(p, p + ImVec2(w * std::min(frac, 1.0f), h), rgb(STATE_COL[st], 0.85f), rounding);
            char label[64];
            if (lab.metronome->counting()) std::snprintf(label, sizeof label, "Count-in: %d", lab.metronome->beats_left());
            else if (st == Looper::RECORDING) std::snprintf(label, sizeof label, "Recording  %.1f s of %.0f s", double(pos), double(lp.capacity_s()));
            else if (len > 0.0f) std::snprintf(label, sizeof label, "%s  %.1f / %.1f s", STATE[st], double(pos), double(len));
            else std::snprintf(label, sizeof label, "Empty: up to %.0f s", double(lp.capacity_s()));
            const ImVec2 t = ImGui::CalcTextSize(label);
            ld->AddText(p + ImVec2((w - t.x) / 2.0f, (h - t.y) / 2.0f), rgb(INK), label);
            ImGui::Dummy({w, h});
            ImGui::PushStyleColor(ImGuiCol_Button, vec(NEXT_COL[st]));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, vec(NEXT_COL[st], 0.85f));
            ImGui::PushStyleColor(ImGuiCol_Text, vec(ON_ACCENT));
            if (lit_button(lab.metronome->counting() ? "Cancel" : NEXT[st], {130.0f * s, 0})) loop_press();
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            ImGui::BeginDisabled(st == Looper::EMPTY);
            if (lit_button(st == Looper::STOPPED ? "Start" : "Stop", {90.0f * s, 0})) loopers(lab, &Looper::stop);
            ImGui::SameLine();
            if (lit_button("Clear", {-FLT_MIN, 0})) loopers(lab, &Looper::clear);
            ImGui::EndDisabled();
            ImGui::TextColored(vec(INK2), "Loop level");
            float lv = lp.level().get();
            ImGui::PushID("looplevel");
            if (param_row(Looper::LEVEL, lv, w, s)) lp.level().set(lv);
            ImGui::PopID();
            Metronome& mt = *lab.metronome;
            if (toggle("click_on", mt.on(), ACCENT)) mt.set_on(!mt.on());
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(vec(INK2), "Click");
            ImGui::SetItemTooltip("A metronome at the preset's tempo (C). Not recorded into the loop");
            ImGui::SameLine();
            constexpr const char* COUNTS[] = {"No count-in", "Count-in 1 bar", "Count-in 2 bars"};
            ImGui::SetNextItemWidth(150.0f * s);
            if (lit_combo("##count", COUNTS[count_bars])) {
                for (int k = 0; k < 3; ++k)
                    if (ImGui::Selectable(COUNTS[k], k == count_bars)) count_bars = k;
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Clicks before the first recording starts, at the preset's tempo");
            ImGui::SameLine();
            float cl = mt.level().get();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (lit_slider("##clicklevel", &cl, Metronome::LEVEL.min, Metronome::LEVEL.max, "%.0f dB")) mt.level().set(cl);
            ImGui::SetItemTooltip("Click level");
            ImGui::TextColored(vec(DIM, 0.8f), "Keys: L record / play / overdub · K stop / start · C click");
        }
        ImGui::EndChild();
    };
    /// L = looper record/play/overdub, K = looper stop/start, C = click.
    hooks.keys = [&] {
        if (ImGui::IsKeyPressed(ImGuiKey_L, false)) loop_press();
        if (ImGui::IsKeyPressed(ImGuiKey_C, false)) lab.metronome->set_on(!lab.metronome->on());
        if (ImGui::IsKeyPressed(ImGuiKey_K, false)) loopers(lab, &Looper::stop);
    };
    Screen* shown = nullptr; // the screen, made below from these hooks
    hooks.key_list = {{"L", "Looper: record, play, overdub"}, {"K", "Looper: stop or start"}, {"C", "Click on or off"}};
    /// The Settings window's own tabs: the audio interface and MIDI.
    hooks.settings = [&](float s) {
        if (ImGui::BeginTabItem("Audio")) {
            ImGui::TextColored(vec(INK2), "Input and output");
            audio_menu(-FLT_MIN);
            if (sound_ptr->ok())
                ImGui::TextColored(vec(DIM), "%s · %u Hz · %u frames per cycle · round trip %.1f ms", sound_ptr->backend().c_str(), sound_ptr->sample_rate(),
                                   sound_ptr->buffer_size(), 1000.0 * sound_ptr->latency() / std::max(sound_ptr->sample_rate(), 1u));
            else {
                ImGui::PushStyleColor(ImGuiCol_Text, vec(next_sound.valid() ? DIM : BAD));
                ImGui::TextWrapped("%s", next_sound.valid() ? "Looking for an audio interface..." : sound_ptr->error().c_str());
                ImGui::PopStyleColor();
            }
            ImGui::BeginDisabled(next_sound.valid() || !screenshot.empty());
            if (lit_button("Look for interfaces again")) restart_audio();
            ImGui::EndDisabled();
            ImGui::TextColored(vec(DIM, 0.8f), "Without audio, the lab looks every %.0f s by itself. An interface plugged in later shows up here.", AUDIO_RETRY_S);
            ImGui::TextColored(vec(DIM, 0.8f), "macOS: an aggregate device (Audio MIDI Setup) joins two devices into one input and output.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("MIDI")) {
            if (!MidiPort::available()) ImGui::TextColored(vec(BAD), "This build has no MIDI (on Linux it needs the ALSA headers to build).");
            ImGui::BeginDisabled(!MidiPort::available());
            ImGui::TextColored(vec(INK2), "Input port");
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (lit_combo("##midiport", midi_port.name().empty() ? "None" : midi_port.name().c_str())) {
                if (ImGui::Selectable("None", midi_port.name().empty())) midi_port.open("");
                for (const std::string& n : midi_port.ports())
                    if (ImGui::Selectable(n.c_str(), n == midi_port.name()))
                        if (const std::string err = midi_port.open(n); !err.empty()) shown->say("MIDI " + n + ": " + err);
                ImGui::EndCombo();
            }
            int ch = midi.channel();
            ImGui::TextColored(vec(INK2), "Channel");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f * s);
            if (lit_combo("##midich", ch == 0 ? "Omni" : std::to_string(ch).c_str())) {
                for (int k = 0; k <= 16; ++k)
                    if (ImGui::Selectable(k == 0 ? "Omni" : std::to_string(k).c_str(), k == ch)) midi.set_channel(k);
                ImGui::EndCombo();
            }
            ImGui::Checkbox("Program change plays preset loop entry 1, 2, 3...", &midi_programs);
            ImGui::Checkbox("Follow the MIDI clock (tempo of delays, LFOs and the click)", &midi_clock);
            ImGui::Separator();
            if (lit_button(midi_learning ? "Cancel learn" : "Learn")) midi_learning = !midi_learning;
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            if (midi_learning && shown->touched().effect.empty()) ImGui::TextColored(vec(ACCENT), "Move a knob in the lab, then a control on the MIDI device");
            else if (midi_learning) ImGui::TextColored(vec(ACCENT), "Now move a control for %s %s", shown->touched().effect.c_str(), shown->touched().param.c_str());
            else ImGui::TextColored(vec(DIM), "A control moves the knob in the first pedal of that type");
            for (std::size_t k = 0; k < midi_map.size(); ++k) {
                ImGui::PushID(int(k));
                if (lit_small_button("Remove")) {
                    midi_map.erase(midi_map.begin() + long(k));
                    ImGui::PopID();
                    break;
                }
                ImGui::SameLine();
                ImGui::TextColored(vec(INK), "CC %d:  %s %s", midi_map[k].first, midi_map[k].second.effect.c_str(), midi_map[k].second.param.c_str());
                ImGui::PopID();
            }
            ImGui::Separator();
            ImGui::TextColored(vec(DIM), "Last message: %s", midi_last.empty() ? "-" : midi_last.c_str());
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
    };
    /// The window, the audio, the amp and the looper, for a bug report.
    hooks.report = [&] {
        static constexpr const char* LOOPER_STATES[] = {"empty", "recording", "playing", "overdubbing", "stopped"};
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window, &ww, &wh);
        const int sdl = SDL_GetVersion();
        const Looper& lp = *lab.looper;
        std::ostringstream r;
        r << "\n--- Window ---\nSDL " << SDL_VERSIONNUM_MAJOR(sdl) << "." << SDL_VERSIONNUM_MINOR(sdl) << "." << SDL_VERSIONNUM_MICRO(sdl)
          << ", video " << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?") << ", display scale " << scale << ", drawn at " << fit_scale(scale, float(ww), float(wh)) << ", window " << ww << " x " << wh << ", drawn by " << SDL_GetRendererName(renderer) << "\n";
        int count = 0;
        SDL_DisplayID* displays = SDL_GetDisplays(&count);
        for (int i = 0; i < count; ++i)
            if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(displays[i]); m != nullptr)
                r << "display " << i + 1 << ": " << m->w << " x " << m->h << ", pixel density " << m->pixel_density << ", scale " << SDL_GetDisplayContentScale(displays[i]) << "\n";
        SDL_free(displays);
        r << "\n--- Audio ---\n";
        if (sound_ptr->ok())
            r << "running: " << sound_ptr->backend() << ", " << sound_ptr->sample_rate() << " Hz, " << sound_ptr->buffer_size() << " frames per cycle, round trip " << sound_ptr->latency() << " frames, input "
              << (sound_ptr->input().empty() ? "none" : sound_ptr->input()) << ", output " << (sound_ptr->output().empty() ? "none" : sound_ptr->output()) << ", whole blocks per cycle: " << (lab.direct ? "yes" : "no") << "\n";
        r << (next_sound.valid() ? last_try : audio_tried());
        r << "input: " << (lab.use_file ? "file " + std::filesystem::path(file_arg).filename().string() : std::string("live")) << "\n"
          << "PIPEWIRE_QUANTUM: " << (std::getenv("PIPEWIRE_QUANTUM") ? std::getenv("PIPEWIRE_QUANTUM") : "-") << "\n"
          << "\n--- Amp ---\n" << amp_words() << "model: " << (model_path.empty() ? "-" : model_path + " (" + models.back()->info + ")") << "\n"
          << "cabinet IR: " << (ir_path.empty() ? "built-in" : ir_path) << "\n"
          << "\n--- MIDI ---\n" << (MidiPort::available() ? midi_words() : std::string("not in this build\n"))
          << "\n--- Looper ---\n" << LOOPER_STATES[lp.state()] << ", length " << lp.length_s() << " s, at " << lp.position_s() << " s, level "
          << lab.looper->level().get() << " dB, " << (LOOPER_AFTER_CHAIN ? "after" : "before") << " the chain\n";
        return r.str();
    };
    const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    hooks.report_dir = (docs != nullptr ? utf8(docs) : config_dir()) / REPORT_DIR;
    hooks.open_folder = [](const std::filesystem::path& p) { SDL_OpenURL(("file://" + p.string()).c_str()); };
    hooks.open_url = [](const std::string& u) { SDL_OpenURL(u.c_str()); };
    hooks.browse_preset = [&] { SDL_ShowOpenFileDialog(on_picked, nullptr, window, &PRESET_FILTER, 1, nullptr, false); };
    Screen screen(lab, std::move(hooks));
    shown = &screen;
    if (!message.empty()) screen.say(message);

    /// Loads a model and hands it to the amp.
    auto load_model = [&](const std::string& path) {
        auto m = std::make_unique<sim::NamFile>();
        const std::string err = sim::read_nam(utf8(path), *m);
        if (!err.empty()) return screen.say("Model " + utf8(path).filename().string() + ": " + err);
        lab.amp->use_model(&m->model);
        lab.amp_r->use_model(&m->model);
        models.push_back(std::move(m));
        model_path = path;
        write_file(model_file, path);
        screen.say("Amp model: " + models.back()->name + " (" + models.back()->info + ")");
    };
    if (const std::string p = read_file(model_file); !p.empty() && screenshot.empty()) load_model(p);
    /// Loads a cabinet impulse response and hands it to both cabinets, which switch it in at their next silence.
    auto load_ir = [&](const std::string& path) {
        auto taps = std::make_unique<std::vector<float>>();
        const std::string err = sim::read_ir(path, CAB_IR_MAX, *taps);
        if (!err.empty()) return screen.say("Impulse response " + utf8(path).filename().string() + ": " + err);
        ir_views.push_back(std::make_unique<CabIr>(CabIr{taps->data(), taps->size()}));
        irs.push_back(std::move(taps));
        lab.cab->use_ir(ir_views.back().get());
        lab.cab_r->use_ir(ir_views.back().get());
        ir_path = path;
        write_file(ir_file, path);
        cab_on = true;
        set_amps(lab, amp_on, amp_kind, cab_on);
        screen.say("Cabinet: " + utf8(path).filename().string() + ", " + std::to_string(ir_views.back()->n) + " taps");
    };
    if (const std::string p = read_file(ir_file); !p.empty() && screenshot.empty()) {
        const bool was_on = cab_on;
        load_ir(p);
        cab_on = was_on;
        set_amps(lab, amp_on, amp_kind, cab_on);
    }

    /// A dropped or chosen file: a .nam model for the amp, a .txt preset, or a WAV to loop as the input.
    auto open_file = [&](const std::string& path) {
        const std::string ext = utf8(path).extension().string();
        if (ext == ".nam" || ext == ".NAM") return load_model(path);
        if (ext == ".txt" || ext == ".TXT") return screen.import_preset(utf8(path));
        sim::Audio a;
        std::string err = sim::read_wav(path, a);
        if (err.empty() && a.rate != int(SAMPLE_RATE)) err = path + " is " + std::to_string(a.rate) + " Hz; convert it to 48 kHz first";
        if (err.empty()) {
            edited(lab, [&] {
                lab.file = std::move(a);
                lab.file_pos = 0;
                lab.use_file = true;
            });
            file_arg = path;
            err = "Playing " + utf8(path).filename().u8string() + " in a loop";
        }
        screen.say(err);
    };

    for (int frame = 0, done = 0; !done; ++frame) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) done = 1;
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data != nullptr) open_file(ev.drop.data);
        }
        {
            const std::lock_guard<std::mutex> lock(picked_mutex);
            if (!picked.empty() && picked[0] == '!') screen.say("Cannot open the file browser: " + picked.substr(1));
            else if (!picked.empty() && picked_ir) load_ir(picked);
            else if (!picked.empty()) open_file(picked);
            picked.clear();
        }
        // The audio: take a new attempt when it is ready, and without audio start one every few seconds.
        if (next_sound.valid() && next_sound.wait_for(std::chrono::seconds(0)) != std::future_status::timeout) { // deferred: opens now
            const std::string in = sound_ptr->input(), out = sound_ptr->output();
            sound_ptr = next_sound.get();
            if (!in.empty()) sound_ptr->use_input(in); // the choice before, if that interface is still there
            if (!out.empty()) sound_ptr->use_output(out);
            screen.say(sound_ptr->ok() ? "Audio: " + sound_ptr->backend() + (sound_ptr->input().empty() ? "" : ", input " + sound_ptr->input())
                                       : "No audio: " + sound_ptr->error());
            sound_retry_at = ImGui::GetTime() + AUDIO_RETRY_S;
        }
        if (!sound_ptr->ok() && !next_sound.valid() && screenshot.empty() && ImGui::GetTime() > sound_retry_at &&
            sound_ptr->error().find("stopped answering") == std::string::npos) // a stuck PipeWire needs a restart by hand
            restart_audio();
        // MIDI: program changes, learned controls and the clock.
        for (MidiEvent e; midi.pop(e);) {
            constexpr const char* KIND[] = {"program change", "control change", "start", "stop"};
            midi_last = std::string(KIND[int(e.kind)]) + (e.kind <= MidiEvent::CONTROL ? " " + std::to_string(e.number) : "") +
                        (e.kind == MidiEvent::CONTROL ? " = " + std::to_string(e.value) : "");
            if (e.kind == MidiEvent::PROGRAM && midi_programs) screen.play_loop(e.number);
            if (e.kind != MidiEvent::CONTROL) continue;
            if (midi_learning && !screen.touched().effect.empty()) {
                midi_map.erase(std::remove_if(midi_map.begin(), midi_map.end(), [&](const auto& m) { return m.first == e.number || m.second == screen.touched(); }),
                               midi_map.end());
                midi_map.emplace_back(e.number, screen.touched());
                midi_learning = false;
                screen.say("MIDI CC " + std::to_string(e.number) + " moves " + screen.touched().effect + " " + screen.touched().param);
                continue;
            }
            for (const auto& [cc, k] : midi_map)
                if (cc == e.number) screen.set_knob(k, float(e.value) / 127.0f);
        }
        if (const float bpm = midi_clock ? midi.tempo(midi_now()) : 0.0f; bpm > 0.0f) lab.sw->live().tempo().set(bpm);
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        const float fitted = fit_scale(scale, io.DisplaySize.x, io.DisplaySize.y);
        look->begin_frame(fitted);
        ImGui::NewFrame();
        screen.draw(*look, fitted);
        if (screenshot.empty() && ImGui::GetTime() > autosave_at) { // a cheap check; writes only when something changed
            const std::string words = sim::chain_words(lab.sw->live());
            if (words != autosaved && write_file(autosave, words)) autosaved = words;
            if (const std::string a = amp_words(); a != amp_saved && write_file(amp_file, a)) amp_saved = a;
            if (const std::string m = midi_words(); m != midi_saved && write_file(midi_file, m)) midi_saved = m;
            autosave_at = ImGui::GetTime() + AUTOSAVE_S;
        }
        ImGui::Render();
        const ImVec4 bg = vec(BG);
        SDL_SetRenderDrawColorFloat(renderer, bg.x, bg.y, bg.z, bg.w);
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
    look.reset();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
