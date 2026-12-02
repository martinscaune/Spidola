// SPDX-License-Identifier: GPL-3.0-or-later
// Spidola Lab: a graphical test bench that runs the pedal's effect chain live through the audio interface.
#include "core/engine.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include "sim/chain_args.h"
#include "sim/lab/jack.h"
#include "sim/wav.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace spidola;

constexpr float WINDOW_W = 1280.0f, WINDOW_H = 760.0f; // px before display scaling
constexpr float FONT_PX = 17.0f;                        // px: body text
constexpr float CARD_W = 250.0f;                        // px: width of one block card
constexpr float METER_FLOOR_DB = -60.0f;                // dB: bottom of the level meters
constexpr std::uint32_t MAX_FRAMES = 128;               // frames per cycle above which the window suggests a shorter one
constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block
constexpr const char* FONTS[] = {                       // first one found is used
    "/usr/share/fonts/google-noto-vf/NotoSans[wght].ttf", "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
const ImVec4 ACCENT = {1.00f, 0.48f, 0.08f, 1.0f}; // the pedal's orange
const ImVec4 DIM = {0.62f, 0.56f, 0.50f, 1.0f};
const ImVec4 GOOD = {0.40f, 0.85f, 0.45f, 1.0f};
const ImVec4 BAD = {1.00f, 0.35f, 0.30f, 1.0f};

/// State shared by the audio thread and the window.
struct Lab {
    std::unique_ptr<std::byte[]> mem;
    std::unique_ptr<Engine> engine;
    std::atomic<unsigned> pause_gen{0}, ack_gen{0}; // odd pause_gen: the window is editing, audio is silent
    sim::Audio file;                                // looped input when use_file is set
    std::size_t file_pos = 0;
    bool use_file = false;
    float fin[BLOCK] = {}, fout[BLOCK] = {}; // block buffers for cycles that are not a multiple of BLOCK
    std::size_t fpos = 0;
    std::atomic<bool> direct{true};          // true: cycles are whole blocks, so the lab adds no delay
    std::atomic<float> peak_in{0.0f}, peak_out{0.0f}, cpu_avg{0.0f}, cpu_max{0.0f};
};

/// One block card as the window shows it; the engine is rebuilt from these on every structural change.
struct Card {
    const Entry* entry;
    float values[MAX_PARAMS];
    bool bypass;
};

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

/// The audio callback: input → engine in BLOCK pieces → output, plus meters. No heap, locks or I/O.
void process(const float* in, float* out, std::uint32_t frames, void* user) {
    Lab& lab = *static_cast<Lab*>(user);
    host::flush_denormals();
    const unsigned gen = lab.pause_gen.load(std::memory_order_acquire);
    if (gen & 1u) {
        lab.ack_gen.store(gen, std::memory_order_release);
        std::fill(out, out + frames, 0.0f);
        return;
    }
    float pin = 0.0f, pout = 0.0f;
    double us = 0.0;
    std::size_t blocks = 0;
    const bool direct = frames % BLOCK == 0 && lab.fpos == 0;
    for (std::uint32_t k = 0; k < frames;) {
        if (direct) {
            float buf[BLOCK];
            for (std::size_t j = 0; j < BLOCK; ++j) buf[j] = source(lab, in, k + std::uint32_t(j));
            for (float x : buf) pin = std::max(pin, std::fabs(x));
            const auto t0 = std::chrono::steady_clock::now();
            lab.engine->process(buf, out + k, nullptr, nullptr);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            k += std::uint32_t(BLOCK);
            continue;
        }
        lab.fin[lab.fpos] = source(lab, in, k);
        pin = std::max(pin, std::fabs(lab.fin[lab.fpos]));
        out[k] = lab.fout[lab.fpos];
        if (++lab.fpos == BLOCK) {
            const auto t0 = std::chrono::steady_clock::now();
            lab.engine->process(lab.fin, lab.fout, nullptr, nullptr);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            ++blocks;
            lab.fpos = 0;
        }
        ++k;
    }
    for (std::uint32_t k = 0; k < frames; ++k) pout = std::max(pout, std::fabs(out[k]));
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
        for (std::size_t p = 0; p < fx->info().num_params; ++p) c.values[p] = fx->param(p).get();
        cards.push_back(c);
    }
    return cards;
}

/// Rebuilds the engine's slots from the cards.
void write_chain(Lab& lab, bool audio_running, const std::vector<Card>& cards) {
    edited(lab, audio_running, [&] {
        Engine& e = *lab.engine;
        for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
            e.clear_slot(s);
            e.set_bypass(s, false);
        }
        for (std::size_t s = 0; s < cards.size(); ++s) {
            e.set_bypass(s, cards[s].bypass);
            e.set_slot(s, *cards[s].entry);
            for (std::size_t p = 0; p < cards[s].entry->info->num_params; ++p) e.effect(s)->param(p).set(cards[s].values[p]);
        }
        e.snap();
    });
}

/// A slider format with the parameter's unit, e.g. "%.0f Hz" or "%.0f %%".
std::string format(const ParamSpec& s) {
    const float range = s.max - s.min;
    std::string f = range >= 100.0f ? "%.0f" : range >= 10.0f ? "%.1f" : "%.2f";
    if (*s.unit) f += std::string(" ") + (std::strcmp(s.unit, "%") == 0 ? "%%" : s.unit);
    return f;
}

/// A horizontal level meter from METER_FLOOR_DB to 0 dBFS in three solid colour steps.
void meter(const char* label, float peak, float scale) {
    const float db = 20.0f * std::log10(std::max(peak, 1e-6f));
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = 170.0f * scale, h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(40, 33, 28, 255), 3.0f);
    const float fill = std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0f, 1.0f) * w;
    const ImU32 col = db > -1.0f ? IM_COL32(255, 80, 60, 255) : db > -12.0f ? IM_COL32(255, 160, 40, 255) : IM_COL32(110, 210, 110, 255);
    dl->AddRectFilled(p, {p.x + fill, p.y + h}, col, 3.0f);
    ImGui::Dummy({w, h});
    ImGui::SameLine();
    ImGui::Text(db <= METER_FLOOR_DB ? "  -inf dB" : "%6.1f dB", double(db));
}

/// The window's colours and shapes: dark, warm, with the pedal's orange as accent.
void style(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 6.0f;
    s.GrabRounding = 6.0f;
    s.FramePadding = {10.0f, 6.0f};
    s.ItemSpacing = {10.0f, 8.0f};
    s.WindowPadding = {18.0f, 16.0f};
    s.GrabMinSize = 14.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = {0.075f, 0.060f, 0.050f, 1.0f};
    c[ImGuiCol_ChildBg] = {0.120f, 0.098f, 0.083f, 1.0f};
    c[ImGuiCol_Border] = {0.250f, 0.200f, 0.170f, 1.0f};
    c[ImGuiCol_FrameBg] = {0.180f, 0.150f, 0.128f, 1.0f};
    c[ImGuiCol_FrameBgHovered] = {0.230f, 0.190f, 0.160f, 1.0f};
    c[ImGuiCol_FrameBgActive] = {0.270f, 0.220f, 0.185f, 1.0f};
    c[ImGuiCol_SliderGrab] = ACCENT;
    c[ImGuiCol_SliderGrabActive] = {1.0f, 0.62f, 0.25f, 1.0f};
    c[ImGuiCol_Button] = {0.200f, 0.165f, 0.140f, 1.0f};
    c[ImGuiCol_ButtonHovered] = {0.300f, 0.240f, 0.200f, 1.0f};
    c[ImGuiCol_ButtonActive] = {0.400f, 0.300f, 0.230f, 1.0f};
    c[ImGuiCol_Header] = {0.300f, 0.240f, 0.200f, 1.0f};
    c[ImGuiCol_HeaderHovered] = {0.380f, 0.290f, 0.230f, 1.0f};
    c[ImGuiCol_Separator] = c[ImGuiCol_Border];
    c[ImGuiCol_CheckMark] = ACCENT;
    s.ScaleAllSizes(scale);
    s.FontScaleDpi = scale;
    s.FontSizeBase = FONT_PX;
}

/// A toggle that shows ON in the accent colour and OFF dimmed; returns true when clicked.
bool toggle(const char* id, bool on) {
    ImGui::PushStyleColor(ImGuiCol_Button, on ? ACCENT : ImVec4{0.22f, 0.18f, 0.15f, 1.0f});
    ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4{0.08f, 0.05f, 0.03f, 1.0f} : DIM);
    ImGui::PushID(id);
    const bool clicked = ImGui::Button(on ? " ON " : "OFF");
    ImGui::PopID();
    ImGui::PopStyleColor(2);
    return clicked;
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
    const std::size_t bytes = MAX_SLOTS * SLOT_MEM;
    lab.mem.reset(new std::byte[bytes]);
    lab.engine = std::make_unique<Engine>(lab.mem.get(), bytes);
    char drive[] = "drive", delay[] = "delay";
    char* demo[] = {drive, delay};
    const std::string err = first < argc ? sim::build_chain(*lab.engine, argc, argv, first) : sim::build_chain(*lab.engine, 2, demo, 0);
    if (!err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 2;
    }
    if (!file_arg.empty()) {
        message = sim::read_wav(file_arg, lab.file);
        if (message.empty() && lab.file.rate != int(SAMPLE_RATE)) message = file_arg + " is not 48 kHz";
        lab.use_file = message.empty();
    }
    std::vector<Card> cards = read_chain(*lab.engine);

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
    for (const char* f : FONTS)
        if (std::filesystem::exists(f)) {
            io.Fonts->AddFontFromFileTTF(f);
            break;
        }
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    lab::Jack jack(screenshot.empty() ? "spidola-lab" : nullptr, process, &lab);
    const bool audio = jack.ok();
    if (audio) std::printf("audio: JACK at %u Hz, %u frames per cycle, input %s\n", jack.sample_rate(), jack.buffer_size(),
                           jack.input().empty() ? "none" : jack.input().c_str());
    else std::printf("no audio: %s\n", jack.error().c_str());
    double message_until = message.empty() ? 0.0 : ImGui::GetTime() + 8.0;
    float shown_in = 0.0f, shown_out = 0.0f, shown_cpu_max = 0.0f;
    double cpu_max_reset = 0.0;
    int frame = 0;
    for (bool done = false; !done; ++frame) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) done = true;
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data != nullptr) {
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
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("lab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

        // Title and audio status.
        ImGui::PushFont(nullptr, FONT_PX * 1.7f);
        ImGui::TextColored(ACCENT, "SPĪDOLA LAB");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(DIM, "  the pedal's effect chain, live through your audio interface");
        if (audio) {
            const std::uint32_t rate = jack.sample_rate(), buf = jack.buffer_size();
            ImGui::TextColored(rate == std::uint32_t(SAMPLE_RATE) ? GOOD : BAD, "Audio: %u Hz", rate);
            ImGui::SameLine();
            ImGui::Text("· %u frames per cycle (%.2f ms) · round trip %.1f ms as reported by JACK · the lab adds %s", buf,
                        1000.0 * buf / std::max(rate, 1u), 1000.0 * jack.latency() / std::max(rate, 1u),
                        lab.direct.load() ? "no delay" : "32 samples");
            if (rate != std::uint32_t(SAMPLE_RATE))
                ImGui::TextColored(BAD, "Set PipeWire to 48 kHz like the pedal:  pw-metadata -n settings 0 clock.force-rate 48000");
            if (buf > MAX_FRAMES)
                ImGui::TextColored(ACCENT, "For playing, use a shorter cycle:  pw-metadata -n settings 0 clock.force-quantum 64");
        } else {
            ImGui::TextColored(BAD, "No audio: %s", jack.error().c_str());
        }

        // Input, volume, meters, CPU.
        ImGui::Spacing();
        ImGui::SetNextItemWidth(330.0f * s);
        const std::string current = lab.use_file ? "File: " + std::filesystem::path(file_arg).filename().string()
                                                 : jack.input().empty() ? std::string("No input") : "Live: " + jack.input();
        if (ImGui::BeginCombo("Input", current.c_str())) {
            for (const std::string& port : jack.inputs())
                if (ImGui::Selectable(("Live: " + port).c_str(), !lab.use_file && port == jack.input())) {
                    jack.use_input(port);
                    edited(lab, audio, [&] { lab.use_file = false; });
                }
            if (!lab.file.samples.empty() && ImGui::Selectable(("File: " + std::filesystem::path(file_arg).filename().string()).c_str(), lab.use_file))
                edited(lab, audio, [&] { lab.use_file = true; });
            ImGui::TextColored(DIM, "Drop a 48 kHz WAV file on the window to add it");
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, 24.0f * s);
        float vol = lab.engine->volume().get();
        ImGui::SetNextItemWidth(220.0f * s);
        if (ImGui::SliderFloat("Volume", &vol, Engine::VOLUME.min, Engine::VOLUME.max, "%.1f dB")) lab.engine->volume().set(vol);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) lab.engine->volume().set(Engine::VOLUME.def);

        shown_in = std::max(lab.peak_in.exchange(0.0f), shown_in * 0.93f);
        shown_out = std::max(lab.peak_out.exchange(0.0f), shown_out * 0.93f);
        if (ImGui::GetTime() > cpu_max_reset) {
            shown_cpu_max = lab.cpu_max.exchange(0.0f);
            cpu_max_reset = ImGui::GetTime() + 1.0;
        }
        meter("In ", shown_in, s);
        ImGui::SameLine(0.0f, 24.0f * s);
        meter("Out", shown_out, s);
        ImGui::SameLine(0.0f, 24.0f * s);
        ImGui::Text("CPU %.3f %% (peak %.3f %%) of a %.0f µs block, on this PC", double(lab.cpu_avg.load()), double(shown_cpu_max), BLOCK_US);
        ImGui::Spacing();

        // The chain: one card per block, then the add card.
        const float footer = ImGui::GetTextLineHeightWithSpacing() * 2.5f;
        const float chain_h = std::max(200.0f * s, ImGui::GetContentRegionAvail().y - footer);
        bool rebuild = false;
        int move = -1, dir = 0, remove = -1;
        ImGui::BeginChild("chain", {0, chain_h}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        const float card_h = ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ScrollbarSize;
        for (std::size_t i = 0; i < cards.size(); ++i) {
            Card& c = cards[i];
            const EffectInfo& info = *c.entry->info;
            ImGui::PushID(int(i));
            ImGui::BeginChild("card", {CARD_W * s, card_h}, ImGuiChildFlags_Borders);
            ImGui::TextColored(DIM, "%zu", i + 1);
            ImGui::SameLine();
            ImGui::PushFont(nullptr, FONT_PX * 1.3f);
            ImGui::TextUnformatted(info.name);
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("OFF").x -
                                 ImGui::GetStyle().FramePadding.x * 2.0f);
            if (toggle("bypass", !c.bypass)) {
                c.bypass = !c.bypass;
                lab.engine->set_bypass(i, c.bypass);
            }
            ImGui::Separator();
            for (std::size_t p = 0; p < info.num_params; ++p) {
                const ParamSpec& sp = info.params[p];
                ImGui::PushID(int(p));
                ImGui::TextColored(DIM, "%s", sp.name);
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::SliderFloat("##v", &c.values[p], sp.min, sp.max, format(sp).c_str(), sp.log ? ImGuiSliderFlags_Logarithmic : 0))
                    lab.engine->effect(i)->param(p).set(c.values[p]);
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    c.values[p] = sp.def;
                    lab.engine->effect(i)->param(p).set(sp.def);
                }
                ImGui::PopID();
            }
            ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), card_h - ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().WindowPadding.y));
            if (ImGui::ArrowButton("left", ImGuiDir_Left) && i > 0) move = int(i), dir = -1;
            ImGui::SameLine();
            if (ImGui::ArrowButton("right", ImGuiDir_Right) && i + 1 < cards.size()) move = int(i), dir = 1;
            ImGui::SameLine();
            if (ImGui::Button("Remove")) remove = int(i);
            ImGui::EndChild();
            ImGui::PopID();
            ImGui::SameLine();
        }
        if (cards.size() < MAX_SLOTS) {
            ImGui::BeginChild("add", {CARD_W * 0.8f * s, card_h}, ImGuiChildFlags_Borders);
            ImGui::TextColored(DIM, "Add a block");
            ImGui::Separator();
            for (std::size_t r = 0; r < REGISTRY_SIZE; ++r)
                if (ImGui::Button(REGISTRY[r].info->name, {-FLT_MIN, 0})) {
                    Card c{&REGISTRY[r], {}, false};
                    for (std::size_t p = 0; p < REGISTRY[r].info->num_params; ++p) c.values[p] = REGISTRY[r].info->params[p].def;
                    cards.push_back(c);
                    rebuild = true;
                }
            ImGui::EndChild();
        }
        ImGui::EndChild();
        if (move >= 0) {
            std::swap(cards[std::size_t(move)], cards[std::size_t(move + dir)]);
            rebuild = true;
        }
        if (remove >= 0) {
            cards.erase(cards.begin() + remove);
            rebuild = true;
        }
        if (rebuild) {
            write_chain(lab, audio, cards);
            cards = read_chain(*lab.engine);
        }

        // Footer: hints and messages.
        if (!message.empty() && ImGui::GetTime() < message_until) ImGui::TextColored(ACCENT, "%s", message.c_str());
        else ImGui::TextColored(DIM, "Right-click a slider to reset it, Ctrl+click to type a value. Drop a 48 kHz WAV file on the window to loop it as the input.");
        ImGui::TextColored(DIM, "Same code, 32-sample blocks and 48 kHz as the pedal. Effects: firmware/effects/ (docs/firmware.md).");
        ImGui::End();

        ImGui::Render();
        SDL_SetRenderDrawColorFloat(renderer, 0.075f, 0.06f, 0.05f, 1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        if (!screenshot.empty() && frame == 3) {
            SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
            if (shot == nullptr || !SDL_SaveBMP(shot, screenshot.c_str())) std::fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
            SDL_DestroySurface(shot);
            done = true;
        }
        SDL_RenderPresent(renderer);
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
