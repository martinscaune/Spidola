// SPDX-License-Identifier: GPL-3.0-or-later
// Spidola Lab: a graphical test bench that runs the pedal's effect chain live through the audio interface.
#include "sim/lab/lab_ui.h"
#include "core/registry.h"
#include "sim/chain_args.h"
#include "sim/lab/audio.h"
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
constexpr SDL_DialogFileFilter NAM_FILTER = {"Neural Amp Modeler model", "nam"};
constexpr SDL_DialogFileFilter PRESET_FILTER = {"Spidola preset", "txt"};

std::mutex picked_mutex; // the file dialog answers on its own thread
std::string picked;      // the chosen file, or "!" and the reason it failed

/// The file dialog's answer: the chosen file, kept for the window's next frame.
void on_picked(void*, const char* const* files, int) {
    const std::lock_guard<std::mutex> lock(picked_mutex);
    if (files == nullptr) picked = std::string("!") + SDL_GetError();
    else if (files[0] != nullptr) picked = files[0]; // empty list: cancelled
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
        std::vector<float> l(SCOPE_N), r(SCOPE_N);
        process(nullptr, l.data(), r.data(), std::uint32_t(SCOPE_N), &lab);
    }
    double autosave_at = 0.0;
    std::string autosaved = read_file(autosave);

    // The amp's model (a .nam file dropped on the window) and settings, remembered across starts.
    const std::filesystem::path model_file = config_dir() / "amp_model.txt", amp_file = config_dir() / "amp.txt";
    auto amp_words = [&] {
        char t[96];
        std::snprintf(t, sizeof t, "on=%d input=%.1f level=%.1f\n", lab.amp->on() ? 1 : 0, double(lab.amp->input().get()), double(lab.amp->level().get()));
        return std::string(t);
    };
    {
        int on = 1;
        float in = 0.0f, lv = 0.0f;
        if (std::sscanf(read_file(amp_file).c_str(), "on=%d input=%f level=%f", &on, &in, &lv) == 3) {
            lab.amp->set_on(on != 0);
            lab.amp->input().set(in);
            lab.amp->level().set(lv);
        }
    }
    std::string amp_saved = amp_words();
    std::vector<std::unique_ptr<sim::NamFile>> models; // every model of this session: the audio thread may still read an older one
    std::string model_path;

    Hooks hooks;
    hooks.title = "SPĪDOLA LAB";
    hooks.hint = "Type a value and press Enter · right-click a slider to reset it · Delete removes the selected pedal · drop a 48 kHz WAV to loop it, a .nam model for the amp, or a preset file";
    /// The audio system, its cycle and the input choice.
    hooks.status = [&](float s) {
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
        if (ImGui::BeginCombo("##input", current.c_str(), ImGuiComboFlags_HeightLarge)) {
            heading("INPUT");
            for (const std::string& port : sound.inputs())
                if (ImGui::Selectable(("Live: " + port).c_str(), !lab.use_file && port == sound.input())) {
                    sound.use_input(port);
                    edited(lab, [&] { lab.use_file = false; });
                }
            if (!lab.file.samples.empty() && ImGui::Selectable(("File: " + std::filesystem::path(file_arg).filename().string()).c_str(), lab.use_file))
                edited(lab, [&] { lab.use_file = true; });
            ImGui::TextColored(vec(DIM), "Drop a 48 kHz WAV file on the window to add it");
            ImGui::Separator();
            heading("OUTPUT");
            for (const std::string& out : sound.outputs())
                if (ImGui::Selectable(("Out: " + out).c_str(), out == sound.output())) sound.use_output(out);
            ImGui::EndCombo();
        }
    };
    /// The amp and the looper, beside the pedal's settings: both outside the chain, so presets never touch them.
    hooks.side_w = AMP_W + LOOPER_W;
    hooks.side = [&](float s, float bottom_h) {
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        ImGui::BeginChild("amp", {AMP_W * s, bottom_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
        heading("AMP");
        ImGui::SameLine();
        ImGui::TextColored(vec(DIM, 0.7f), " after the chain · not in presets");
        {
            Amp& amp = *lab.amp;
            const float w = ImGui::GetContentRegionAvail().x;
            if (toggle("amp_on", amp.on(), AMP_COLOUR)) amp.set_on(!amp.on());
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            if (models.empty()) ImGui::TextColored(vec(DIM), "No model");
            else ImGui::TextColored(vec(INK), "%s", models.back()->name.c_str());
            ImGui::SameLine(w - ImGui::CalcTextSize("Load model...").x - 2.0f * ImGui::GetStyle().FramePadding.x);
            if (ImGui::Button("Load model...")) SDL_ShowOpenFileDialog(on_picked, nullptr, window, &NAM_FILTER, 1, nullptr, false);
            ImGui::TextColored(vec(DIM, 0.8f), "%s", models.empty() ? "Load a .nam file, or drop one on the window" : models.back()->info.c_str());
            float v = amp.input().get();
            ImGui::TextColored(vec(INK2), "Input");
            ImGui::PushID("ampin");
            if (param_row(Amp::INPUT, v, w, s)) amp.input().set(v);
            ImGui::PopID();
            v = amp.level().get();
            ImGui::TextColored(vec(INK2), "Level");
            ImGui::PushID("amplevel");
            if (param_row(Amp::LEVEL, v, w, s)) amp.level().set(v);
            ImGui::PopID();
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
            constexpr std::uint32_t STATE_COL[] = {DIM, BEAM[1], GOOD, BEAM[3], DIM};
            constexpr std::uint32_t NEXT_COL[] = {BEAM[1], GOOD, BEAM[3], GOOD, GOOD};
            const float len = lp.length_s(), pos = lp.position_s(), w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
            const float frac = st == Looper::RECORDING ? pos / lp.capacity_s() : len > 0.0f ? pos / len : 0.0f;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList* ld = ImGui::GetWindowDrawList();
            ld->AddRectFilled(p, p + ImVec2(w, h), rgb(TRACK), 6.0f * s);
            if (frac > 0.0f) ld->AddRectFilled(p, p + ImVec2(w * std::min(frac, 1.0f), h), rgb(STATE_COL[st], 0.85f), 6.0f * s);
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
            if (ImGui::Button(lab.metronome->counting() ? "Cancel" : NEXT[st], {130.0f * s, 0})) loop_press();
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            ImGui::BeginDisabled(st == Looper::EMPTY);
            if (ImGui::Button(st == Looper::STOPPED ? "Start" : "Stop", {90.0f * s, 0})) loopers(lab, &Looper::stop);
            ImGui::SameLine();
            if (ImGui::Button("Clear", {-FLT_MIN, 0})) loopers(lab, &Looper::clear);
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
            if (ImGui::BeginCombo("##count", COUNTS[count_bars])) {
                for (int k = 0; k < 3; ++k)
                    if (ImGui::Selectable(COUNTS[k], k == count_bars)) count_bars = k;
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Clicks before the first recording starts, at the preset's tempo");
            ImGui::SameLine();
            float cl = mt.level().get();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::SliderFloat("##clicklevel", &cl, Metronome::LEVEL.min, Metronome::LEVEL.max, "%.0f dB")) mt.level().set(cl);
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
    /// The system, the audio, the amp and the looper, for a bug report.
    hooks.report = [&] {
        static constexpr const char* LOOPER_STATES[] = {"empty", "recording", "playing", "overdubbing", "stopped"};
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window, &ww, &wh);
        const int sdl = SDL_GetVersion();
        const Looper& lp = *lab.looper;
        std::ostringstream r;
        r << "\n--- System ---\n" << SDL_GetPlatform() << ", SDL " << SDL_VERSIONNUM_MAJOR(sdl) << "." << SDL_VERSIONNUM_MINOR(sdl) << "." << SDL_VERSIONNUM_MICRO(sdl)
          << ", video " << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?") << ", display scale " << scale << ", window " << ww << " x " << wh << "\n"
          << "\n--- Audio ---\n";
        if (audio)
            r << "running: " << sound.sample_rate() << " Hz, " << sound.buffer_size() << " frames per cycle, round trip " << sound.latency() << " frames, input "
              << (sound.input().empty() ? "none" : sound.input()) << ", output " << (sound.output().empty() ? "none" : sound.output()) << ", whole blocks per cycle: " << (lab.direct ? "yes" : "no") << "\n";
        else r << "off: " << sound.error() << "\n";
        r << "input: " << (lab.use_file ? "file " + std::filesystem::path(file_arg).filename().string() : std::string("live")) << "\n"
          << "PIPEWIRE_QUANTUM: " << (std::getenv("PIPEWIRE_QUANTUM") ? std::getenv("PIPEWIRE_QUANTUM") : "-") << "\n"
          << "\n--- Amp ---\n" << amp_words() << "model: " << (model_path.empty() ? "-" : model_path + " (" + models.back()->info + ")") << "\n"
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
            else if (!picked.empty()) open_file(picked);
            picked.clear();
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        screen.draw(lettering, scale);
        if (screenshot.empty() && ImGui::GetTime() > autosave_at) { // a cheap check; writes only when something changed
            const std::string words = sim::chain_words(lab.sw->live());
            if (words != autosaved && write_file(autosave, words)) autosaved = words;
            if (const std::string a = amp_words(); a != amp_saved && write_file(amp_file, a)) amp_saved = a;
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
