// SPDX-License-Identifier: GPL-3.0-or-later
// Reads themes and hands their colours, shapes, fonts and pictures to the lab's screen.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "sim/lab/theme.h"
#include "sim/embedded.h"
#include "sim/lab/lab_ui.h"
#include "imgui_internal.h" // RegisterUserTexture
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <locale>
#include <sstream>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC // DPF brings its own copy
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

extern const spidola::sim::Embedded THEMES[]; // sim/lab/themes/, built in by sim/embed.cmake
extern const std::size_t THEMES_COUNT;

namespace spidola::lab {
namespace {

constexpr const char* THEME_TXT = "theme.txt"; // in a theme's folder; in config_dir() it holds the chosen theme's name
constexpr int REMEMBER_FRAMES = 60;            // about 1 s: a theme whose font crashes the program is not picked again at the next start
constexpr float BLUR_WIDTH = 1500.0f;          // px: panel_blur is meant for a window this wide, the size the lab opens with
constexpr int BLUR_PASSES = 4;                 // of 1-2-1 smoothing on cells of blur / sqrt(BLUR_PASSES / 2) px
constexpr std::size_t QUOTE_MAX = 32;          // bytes of a bad line shown back, so a message stays one line

constexpr const char* COLOUR_KEYS[] = {
    "background", "panel",     "tile",     "edge",      "track",   "cord",       "ink",    "ink_2",  "dim",      "accent",
    "on_accent",  "cream",     "good",     "bad",       "beam_1",  "beam_2",     "beam_3", "beam_4", "shadow",   "button",
    "hover",      "pressed",   "row",      "row_hover", "line",    "tab",        "tab_selected",     "highlight", "amp",    "halo",
    "utility",    "dynamics",  "overdrive", "distortion", "fuzz",  "octave",     "filter", "chorus", "flanger",  "phaser",
    "tremolo",    "delay",     "rotary",   "reverb"};
static_assert(std::size(COLOUR_KEYS) == C_COUNT);

struct NumberKey {
    const char* name;
    float min, max;
};
constexpr NumberKey NUMBER_KEYS[] = {
    {"font_size", 13, 20},    {"title_size", 30, 60},     {"panel_rounding", 0, 30}, {"control_rounding", 0, 30},
    {"popup_rounding", 0, 30}, {"pedal_rounding", 0, 30}, {"panel_border", 0, 4},    {"pedal_border", 0, 4},
    {"cable_width", 1, 8},    {"panel_opacity", 0, 1},    {"panel_blur", 0, 40},     {"chain_opacity", 0, 1},
    {"glow", 0, 1},           {"glow_size", 0, 40},       {"control_glow", 0, 1},  {"breathe", 0, 1},
    {"breathe_time", 1, 30}};
static_assert(std::size(NUMBER_KEYS) == N_COUNT);

constexpr const char* FILE_KEYS[] = {"font", "title_font", "background_picture", "pedal_picture", "pedal_light_picture",
                                      "panel_corner_picture"};
static_assert(std::size(FILE_KEYS) == F_COUNT);

const Theme* current = nullptr; // the theme of the window being drawn

/// Without the spaces, tabs and line ends around it.
std::string trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// Whether theme `name` is built into the program.
bool built_in(const std::string& name) { return sim::find(THEMES, THEMES_COUNT, (name + "/" + THEME_TXT).c_str()) != nullptr; }

/// The bytes of a file on disk, unchanged; false if it is not a file, or larger than THEME_FILE_MAX.
bool read_bytes(const std::filesystem::path& p, std::string& out) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return false; // a pipe would never end
    const auto n = std::filesystem::file_size(p, ec);
    if (ec || n > THEME_FILE_MAX) return false;
    std::ifstream f(p, std::ios::binary);
    out.assign(std::size_t(n), '\0');
    f.read(out.data(), std::streamsize(n));
    return bool(f);
}

/// A file of a theme: from the program for a built-in name, else from its folder in config_dir()/themes.
bool theme_file(const std::string& name, const std::string& file, std::string& out) {
    if (built_in(name)) {
        const sim::Embedded* f = sim::find(THEMES, THEMES_COUNT, (name + "/" + file).c_str());
        out = sim::text(f);
        return f != nullptr;
    }
    try { // on Windows a name that is not UTF-8 throws
        return read_bytes(config_dir() / "themes" / utf8(name) / utf8(file), out);
    } catch (const std::exception&) {
        return false;
    }
}

/// Uses one line's value; returns why it could not, or "".
std::string apply_line(const std::string& key, const std::string& value, Theme& t) {
    const std::string quoted = "\"" + value.substr(0, QUOTE_MAX) + "\"";
    for (int i = 0; i < C_COUNT; ++i) {
        if (key != COLOUR_KEYS[i]) continue;
        const std::string hex = value.substr(!value.empty() && value[0] == '#' ? 1 : 0);
        if (hex.size() != 6 || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return quoted + " is not a colour (RRGGBB)";
        t.colours[i] = std::uint32_t(std::stoul(hex, nullptr, 16));
        return "";
    }
    for (int i = 0; i < N_COUNT; ++i) {
        const NumberKey& k = NUMBER_KEYS[i];
        if (key != k.name) continue;
        std::istringstream in(value);
        in.imbue(std::locale::classic()); // a dot, whatever the computer's language
        float v = 0.0f;
        if (!(in >> v) || in.peek() != EOF || !std::isfinite(v)) return quoted + " is not a number";
        t.numbers[i] = std::clamp(v, k.min, k.max);
        if (v == t.numbers[i]) return "";
        std::ostringstream why;
        why << k.name << " must be " << k.min << " to " << k.max;
        return why.str();
    }
    for (int i = 0; i < F_COUNT; ++i) {
        if (key != FILE_KEYS[i]) continue;
        if (value.find_first_of("/\\:") != std::string::npos || value.find("..") != std::string::npos) return quoted + " is not a file name in the theme's folder";
        t.files[i] = value;
        return "";
    }
    return "unknown name \"" + key.substr(0, QUOTE_MAX) + "\"";
}

/// The picture blurred by `blur` px of a BLUR_WIDTH window: averaged into cells and smoothed, so it is small.
Picture blurred(const Picture& p, float blur) {
    const float cell = std::max(1.0f, blur / std::sqrt(0.5f * BLUR_PASSES) * float(p.w) / BLUR_WIDTH);
    Picture out;
    out.w = std::max(1, int(float(p.w) / cell)), out.h = std::max(1, int(float(p.h) / cell));
    const std::size_t w = std::size_t(out.w), h = std::size_t(out.h);
    std::vector<float> sum(w * h * 4), count(w * h);
    for (std::size_t i = 0; i < p.rgba.size() / 4; ++i) {
        const std::size_t x = i % std::size_t(p.w) * w / std::size_t(p.w), y = i / std::size_t(p.w) * h / std::size_t(p.h);
        for (std::size_t c = 0; c < 4; ++c) sum[(y * w + x) * 4 + c] += float(p.rgba[i * 4 + c]);
        count[y * w + x] += 1.0f;
    }
    for (std::size_t i = 0; i < sum.size(); ++i) sum[i] /= count[i / 4];
    for (int pass = 0; pass < 2 * BLUR_PASSES; ++pass) { // across, then down
        const std::vector<float> from = sum;
        const std::size_t step = pass % 2 == 0 ? 4 : 4 * w, n = pass % 2 == 0 ? w : h;
        for (std::size_t i = 0; i < sum.size(); ++i) {
            const std::size_t at = i / step % n; // along the line; its ends repeat
            sum[i] = 0.25f * (from[at > 0 ? i - step : i] + 2.0f * from[i] + from[at + 1 < n ? i + step : i]);
        }
    }
    for (float v : sum) out.rgba.push_back(static_cast<unsigned char>(v + 0.5f));
    return out;
}

/// Hands a picture to the renderer.
ImTextureData* texture(const Picture& p) {
    ImTextureData* tex = IM_NEW(ImTextureData)();
    tex->Create(ImTextureFormat_RGBA32, p.w, p.h);
    std::memcpy(tex->GetPixels(), p.rgba.data(), p.rgba.size());
    tex->UseColors = true;
    tex->SetStatus(ImTextureStatus_WantCreate);
    ImGui::RegisterUserTexture(tex);
    return tex;
}

/// Marks a picture for the renderer to free; it stays in `old` until that is done.
void retire(ImTextureData*& tex, std::vector<ImTextureData*>& old) {
    if (tex == nullptr) return;
    tex->WantDestroyNextFrame = true;
    old.push_back(tex);
    tex = nullptr;
}

} // namespace

std::string parse_theme(const std::string& text, Theme& t) {
    std::istringstream in(text.rfind("\xEF\xBB\xBF", 0) == 0 ? text.substr(3) : text); // without a byte order mark
    std::string first, line;
    for (int n = 1; std::getline(in, line); ++n) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const std::size_t eq = line.find('=');
        const std::string why = eq == std::string::npos ? "expected \"name = value\"" : apply_line(trim(line.substr(0, eq)), trim(line.substr(eq + 1)), t);
        if (!why.empty() && first.empty()) first = "line " + std::to_string(n) + ": " + why;
    }
    return first;
}

const Theme& default_theme() {
    static const Theme theme = [] {
        Theme t;
        std::string text;
        theme_file(DEFAULT_THEME, THEME_TXT, text);
        parse_theme(text, t);
        return t;
    }();
    return theme;
}

bool font_ok(const std::string& bytes) {
    const std::size_t size = bytes.size();
    auto be = [&](std::size_t at, int n) { // a big-endian number of n bytes
        std::uint32_t v = 0;
        for (int i = 0; i < n; ++i) v = v << 8 | static_cast<unsigned char>(bytes[at + std::size_t(i)]);
        return v;
    };
    if (size <= 100 || size > THEME_FILE_MAX) return false; // ImGui insists on more than 100 bytes
    if (const std::uint32_t tag = be(0, 4); tag != 0x00010000 && tag != 0x4F54544F /* OTTO */ && tag != 0x74727565 /* true */) return false;
    const std::size_t tables = be(4, 2);
    if (12 + 16 * tables > size) return false;
    constexpr const char* NEEDED[] = {"cmap", "head", "hhea", "hmtx", "maxp", "glyf", "loca", "CFF "};
    bool has[std::size(NEEDED)] = {};
    for (std::size_t i = 0; i < tables; ++i) {
        const std::size_t at = 12 + 16 * i, offset = be(at + 8, 4), length = be(at + 12, 4);
        if (offset > size || length > size - offset) return false;
        for (std::size_t k = 0; k < std::size(NEEDED); ++k) has[k] = has[k] || bytes.compare(at, 4, NEEDED[k]) == 0;
    }
    return has[0] && has[1] && has[2] && has[3] && has[4] && ((has[5] && has[6]) || has[7]);
}

Picture decode_picture(const std::string& bytes) {
    Picture p;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const int size = int(std::min<std::size_t>(bytes.size(), THEME_FILE_MAX));
    int w = 0, h = 0, n = 0;
    if (!stbi_info_from_memory(data, size, &w, &h, &n) || w < 1 || h < 1 || w > THEME_PICTURE_MAX || h > THEME_PICTURE_MAX) return p;
    unsigned char* px = stbi_load_from_memory(data, size, &w, &h, &n, 4);
    if (px == nullptr) return p;
    p.w = w, p.h = h;
    p.rgba.assign(px, px + std::size_t(w) * std::size_t(h) * 4);
    stbi_image_free(px);
    return p;
}

const Theme& theme() { return current != nullptr ? *current : default_theme(); }

std::uint32_t category_colour(const char* category) {
    std::string key = category;
    for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (int i = C_CATEGORIES; i < C_COUNT; ++i)
        if (key == COLOUR_KEYS[i]) return theme().colours[i];
    return theme().colours[C_DIM];
}

std::vector<std::string> theme_names() {
    std::vector<std::string> names, own;
    for (std::size_t i = 0; i < THEMES_COUNT; ++i) {
        const std::string file = THEMES[i].name, name = file.substr(0, file.find('/'));
        if (file == name + "/" + THEME_TXT) names.push_back(name);
    }
    std::error_code ec;
    for (std::filesystem::directory_iterator it(config_dir() / "themes", ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code missing;
        const std::string name = it->path().filename().u8string();
        if (!built_in(name) && std::filesystem::is_regular_file(it->path() / THEME_TXT, missing)) own.push_back(name);
    }
    std::sort(own.begin(), own.end());
    names.insert(names.end(), own.begin(), own.end());
    return names;
}

std::string themes_folder() {
    const std::filesystem::path dir = config_dir() / "themes";
    for (std::size_t i = 0; i < THEMES_COUNT; ++i) {
        const std::filesystem::path file = dir / utf8(THEMES[i].name);
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        std::ofstream(file, std::ios::binary) << sim::text(&THEMES[i]); // binary: a picture or font must not change
    }
    return dir.u8string();
}

Look::Look(ImFont* lettering, float scale) : scale_(scale), own_lettering_(lettering), lettering_(lettering) {
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    if (fonts->Fonts.empty()) fonts->AddFontDefault(); // the program's font files are missing
    own_text_ = fonts->Fonts[0];
    std::string chosen;
    read_bytes(config_dir() / THEME_TXT, chosen);
    chosen = trim(chosen.substr(0, chosen.find('\n')));
    load(chosen.empty() || chosen.find_first_of("/\\") != std::string::npos ? std::string(DEFAULT_THEME) : chosen);
}

Look::~Look() {
    for (ImTextureData*& p : pictures_) retire(p, old_);
    retire(frost_, old_);
    for (ImTextureData* t : old_) {
        ImGui::UnregisterUserTexture(t);
        IM_DELETE(t);
    }
    if (current == &theme_) current = nullptr;
}

void Look::begin_frame(float scale) {
    current = &theme_;
    if (scale != scale_) style(scale_ = scale);
    for (std::size_t i = old_.size(); i-- > 0;) {
        if (old_[i]->Status != ImTextureStatus_Destroyed) continue;
        ImGui::UnregisterUserTexture(old_[i]);
        IM_DELETE(old_[i]);
        old_.erase(old_.begin() + std::ptrdiff_t(i));
    }
    if (remember_in_ > 0 && --remember_in_ == 0) write_file(config_dir() / THEME_TXT, name_ + "\n");
    if (wanted_.empty()) return;
    load(wanted_);
    wanted_.clear();
    remember_in_ = REMEMBER_FRAMES;
}

void Look::load(const std::string& name) {
    name_ = name;
    problem_.clear();
    auto report = [&](const std::string& why) { // the first problem is the one shown
        if (problem_.empty()) problem_ = why;
    };
    Theme t = default_theme();
    std::string text;
    if (!theme_file(name_, THEME_TXT, text)) {
        report("Theme \"" + name_ + "\" has no readable theme.txt; showing " + DEFAULT_THEME);
        name_ = DEFAULT_THEME;
    } else if (const std::string why = parse_theme(text, t); !why.empty()) {
        report("theme.txt, " + why);
    }
    theme_ = t;
    current = &theme_;

    ImGuiIO& io = ImGui::GetIO();
    /// The bytes of the theme's file f; false (and a problem, if it names one) without it.
    auto file = [&](FileIndex f, std::string& out) {
        if (theme_.files[f].empty()) return false;
        if (theme_file(name_, theme_.files[f], out)) return true;
        report(std::string(FILE_KEYS[f]) + " \"" + theme_.files[f] + "\" is missing or too large");
        return false;
    };
    auto font = [&](FileIndex f, ImFont*& slot) {
        if (slot != nullptr) io.Fonts->RemoveFont(slot);
        slot = nullptr;
        std::string bytes;
        if (!file(f, bytes)) return;
        if (font_ok(bytes)) {
            void* data = ImGui::MemAlloc(bytes.size()); // the font atlas owns and frees it
            std::memcpy(data, bytes.data(), bytes.size());
            const bool asserts = io.ConfigErrorRecoveryEnableAssert;
            io.ConfigErrorRecoveryEnableAssert = false; // a font ImGui cannot read gives null, not an abort
            slot = io.Fonts->AddFontFromMemoryTTF(data, int(bytes.size()));
            io.ConfigErrorRecoveryEnableAssert = asserts;
        }
        if (slot == nullptr) report(std::string(FILE_KEYS[f]) + " \"" + theme_.files[f] + "\" is not a usable font");
    };
    font(F_FONT, theme_text_);
    font(F_TITLE_FONT, theme_title_);
    io.FontDefault = theme_text_ != nullptr ? theme_text_ : own_text_;
    lettering_ = theme_title_ != nullptr ? theme_title_ : own_lettering_;

    retire(frost_, old_);
    for (FileIndex f : {F_BACKGROUND, F_PEDAL, F_PEDAL_LIGHT, F_CORNER}) {
        retire(pictures_[f], old_);
        std::string bytes;
        if (!file(f, bytes)) continue;
        const Picture p = decode_picture(bytes);
        if (p.rgba.empty()) {
            report(std::string(FILE_KEYS[f]) + " \"" + theme_.files[f] + "\" is not a PNG or JPEG of at most " + std::to_string(THEME_PICTURE_MAX) + " px");
            continue;
        }
        pictures_[f] = texture(p);
        if (f == F_BACKGROUND && theme_.numbers[N_PANEL_BLUR] > 0.0f) frost_ = texture(blurred(p, theme_.numbers[N_PANEL_BLUR]));
    }
    style(scale_);
}

} // namespace spidola::lab
