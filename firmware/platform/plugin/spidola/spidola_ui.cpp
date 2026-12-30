// SPDX-License-Identifier: GPL-3.0-or-later
// The Spidola plugin's window: the lab's screen, drawn with Dear ImGui on DPF's OpenGL view.
#ifndef NOMINMAX // DPF sets it on Windows; windows.h must not turn std::max into a macro
#define NOMINMAX
#endif
#include "DistrhoPluginUtils.hpp"
#include "DistrhoUI.hpp"
#include "imgui_impl_opengl2.h"
#include "sim/embedded.h"
#include "spidola_plugin.h"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
#ifdef __APPLE__
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

extern const spidola::sim::Embedded FONTS[]; // the lab's fonts, built in by sim/embed.cmake
extern const std::size_t FONTS_COUNT;

START_NAMESPACE_DISTRHO

namespace {
using namespace spidola::lab;

constexpr float MIN_W = 1100.0f, MIN_H = 700.0f; // px before scaling: the smallest window that still shows every panel

/// DPF's key as an ImGui key; ImGuiKey_None for keys the screen does not use.
ImGuiKey key_of(uint k) {
    if (k >= 'a' && k <= 'z') return ImGuiKey(ImGuiKey_A + int(k - 'a'));
    if (k >= 'A' && k <= 'Z') return ImGuiKey(ImGuiKey_A + int(k - 'A'));
    if (k >= '0' && k <= '9') return ImGuiKey(ImGuiKey_0 + int(k - '0'));
    switch (k) {
    case kKeyBackspace: return ImGuiKey_Backspace;
    case kKeyTab: return ImGuiKey_Tab;
    case kKeyEnter: return ImGuiKey_Enter;
    case kKeyEscape: return ImGuiKey_Escape;
    case kKeyDelete: return ImGuiKey_Delete;
    case kKeySpace: return ImGuiKey_Space;
    case kKeyLeft: return ImGuiKey_LeftArrow;
    case kKeyRight: return ImGuiKey_RightArrow;
    case kKeyUp: return ImGuiKey_UpArrow;
    case kKeyDown: return ImGuiKey_DownArrow;
    case kKeyHome: return ImGuiKey_Home;
    case kKeyEnd: return ImGuiKey_End;
    default: return ImGuiKey_None;
    }
}

/// Hands a folder or a web address (UTF-8) to the system: the file manager or the browser.
void open_with_system(const std::string& what) {
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", std::filesystem::u8path(what).wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
#ifdef __APPLE__
    const char* opener = "open";
#else
    const char* opener = "xdg-open";
#endif
    const int rc = std::system((std::string(opener) + " \"" + what + "\" &").c_str()); // no quotes in these paths and addresses
    (void)rc; // the shell only starts the other program; there is nothing to do if it fails
#endif
}
} // namespace

/// One ImGui context per window, fed with DPF's mouse and key events and redrawn at the host's idle rate.
class SpidolaUI : public UI {
public:
    /// Sizes the window for the display, loads the fonts and opens the lab's screen on the plugin's chain.
    SpidolaUI() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT), ctx_(ImGui::CreateContext()) {
        scale_ = std::max(1.0f, float(getScaleFactor()));
        setGeometryConstraints(uint(MIN_W * scale_), uint(MIN_H * scale_));
        if (scale_ != 1.0f) setSize(uint(WINDOW_W * scale_), uint(WINDOW_H * scale_));
        ImGui::SetCurrentContext(ctx_);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false; // the arrays are part of the program
        auto font = [&](const char* name) {
            const spidola::sim::Embedded* f = spidola::sim::find(FONTS, FONTS_COUNT, name);
            return io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(f->data), int(f->size), 0.0f, &cfg);
        };
        font("Roboto-Regular.ttf");
        look_.reset(new Look(font("ClimateCrisis-2015.ttf"), scale_));
        ImGui_ImplOpenGL2_Init();
        io.BackendPlatformUserData = this;
        ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
            static_cast<SpidolaUI*>(ImGui::GetIO().BackendPlatformUserData)->setClipboard("text/plain", text, std::strlen(text) + 1);
        };

        Hooks hooks;
        hooks.title = "SPĪDOLA";
        hooks.hint = "Type a value and press Enter · right-click a slider to reset it · Delete removes the selected pedal · presets are shared with Spidola Lab";
        hooks.status = [this](float) { // the effects are made for 48 kHz; at another rate every time and pitch is off
            const double rate = getSampleRate();
            if (rate == double(spidola::SAMPLE_RATE)) {
                ImGui::TextColored(vec(GOOD), "%.0f Hz", rate);
                ImGui::SameLine();
                ImGui::TextColored(vec(INK2), "· adds %u samples (%.2f ms), reported to the DAW", unsigned(spidola::BLOCK), 1000.0 * double(spidola::BLOCK) / rate);
            } else {
                ImGui::TextColored(vec(BAD), "The project runs at %.0f Hz: set it to 48000 Hz", rate);
            }
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(vec(DIM), "Chain saved with the project");
        };
        hooks.report = [this] {
            return "\n--- Window ---\n" + std::string(getPluginFormatName()) + " plugin in a DAW at " + std::to_string(getSampleRate()) + " Hz, window " + std::to_string(getWidth()) + " x " +
                   std::to_string(getHeight()) + ", display scale " + std::to_string(scale_) + "\n";
        };
        hooks.report_dir = config_dir() / "reports";
        hooks.open_folder = [](const std::filesystem::path& p) { open_with_system(p.u8string()); };
        hooks.open_url = open_with_system;
        hooks.browse_preset = [this] {
            FileBrowserOptions opts;
            opts.title = "Import a Spidola preset (.txt)";
            openFileBrowser(opts);
        };
        screen_.reset(new Screen(static_cast<SpidolaPlugin*>(getPluginInstancePointer())->lab(), std::move(hooks)));
        last_ = std::chrono::steady_clock::now();
    }

    /// Frees the window's ImGui context.
    ~SpidolaUI() override {
        ImGui::SetCurrentContext(ctx_);
        ImGui_ImplOpenGL2_Shutdown();
        look_.reset();
        ImGui::DestroyContext(ctx_);
    }

protected:
    /// No parameters: the window reads the chain directly.
    void parameterChanged(uint32_t, float) override {}

    /// One frame of the lab's screen.
    void onDisplay() override {
        ImGui::SetCurrentContext(ctx_);
        ImGuiIO& io = ImGui::GetIO();
        const auto now = std::chrono::steady_clock::now();
        io.DeltaTime = std::max(1e-4f, std::chrono::duration<float>(now - last_).count());
        last_ = now;
        io.DisplaySize = {float(getWidth()), float(getHeight())};
        ImGui_ImplOpenGL2_NewFrame();
        const float fitted = fit_scale(scale_, io.DisplaySize.x, io.DisplaySize.y);
        look_->begin_frame(fitted);
        ImGui::NewFrame();
        screen_->draw(*look_, fitted);
        ImGui::Render();
        glViewport(0, 0, GLsizei(getWidth()), GLsizei(getHeight()));
        const ImVec4 bg = vec(BG);
        glClearColor(bg.x, bg.y, bg.z, bg.w);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
    }

    /// The file chosen in the file browser, as a preset to import.
    void uiFileBrowserSelected(const char* filename) override {
        if (filename != nullptr) screen_->import_preset(utf8(filename));
    }

    /// Redraws at the host's idle rate, so meters, spectrum and tuner move.
    void uiIdle() override { repaint(); }

    bool onMouse(const MouseEvent& ev) override {
        ImGuiIO& io = use(ev.mod);
        io.AddMousePosEvent(float(ev.pos.getX()), float(ev.pos.getY()));
        const int b = ev.button == 1 ? 0 : ev.button == 3 ? 1 : ev.button == 2 ? 2 : -1; // DPF: 1 left, 2 middle, 3 right
        if (b >= 0) io.AddMouseButtonEvent(b, ev.press);
        repaint();
        return true;
    }
    bool onMotion(const MotionEvent& ev) override {
        use(ev.mod).AddMousePosEvent(float(ev.pos.getX()), float(ev.pos.getY()));
        repaint();
        return true;
    }
    bool onScroll(const ScrollEvent& ev) override {
        use(ev.mod).AddMouseWheelEvent(float(ev.delta.getX()), float(ev.delta.getY()));
        repaint();
        return true;
    }
    bool onKeyboard(const KeyboardEvent& ev) override {
        const ImGuiKey k = key_of(ev.key);
        if (k == ImGuiKey_None) return false; // leave it to the DAW
        use(ev.mod).AddKeyEvent(k, ev.press);
        repaint();
        return true;
    }
    bool onCharacterInput(const CharacterInputEvent& ev) override {
        use(ev.mod).AddInputCharactersUTF8(ev.string);
        repaint();
        return true;
    }

private:
    /// Makes this window's context current and passes the modifier keys on.
    ImGuiIO& use(uint mod) {
        ImGui::SetCurrentContext(ctx_);
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, (mod & kModifierControl) != 0);
        io.AddKeyEvent(ImGuiMod_Shift, (mod & kModifierShift) != 0);
        io.AddKeyEvent(ImGuiMod_Alt, (mod & kModifierAlt) != 0);
        io.AddKeyEvent(ImGuiMod_Super, (mod & kModifierSuper) != 0);
        return io;
    }

    ImGuiContext* ctx_;
    std::unique_ptr<Look> look_;
    float scale_ = 1.0f;
    std::unique_ptr<Screen> screen_;
    std::chrono::steady_clock::time_point last_;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpidolaUI)
};

/// Called by DPF to create the window.
UI* createUI() { return new SpidolaUI(); }

END_NAMESPACE_DISTRHO
