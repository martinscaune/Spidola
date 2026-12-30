// SPDX-License-Identifier: GPL-3.0-or-later
// How the lab and the plugin look: colours, shapes, fonts, pictures and glow, read from a theme folder (docs/themes.md).
#pragma once
#include "imgui.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace spidola::lab {

constexpr const char* DEFAULT_THEME = "Spidola";    // built in (sim/lab/themes/); every value a theme leaves out comes from it
constexpr std::size_t THEME_FILE_MAX = 32u << 20;   // bytes: larger pictures and fonts are refused
constexpr int THEME_PICTURE_MAX = 4096;             // px per side: what every graphics card can take

/// The colours by role; their names in theme.txt are COLOUR_KEYS in theme.cpp, in this order. The pedal categories come last.
enum ColourIndex : std::uint8_t {
    C_BG, C_PANEL, C_TILE, C_EDGE, C_TRACK, C_CORD, C_INK, C_INK2, C_DIM, C_ACCENT, C_ON_ACCENT, C_CREAM, C_GOOD, C_BAD,
    C_BEAM1, C_BEAM2, C_BEAM3, C_BEAM4, C_SHADOW, C_BUTTON, C_HOVER, C_PRESSED, C_ROW, C_ROW_HOVER, C_LINE, C_TAB, C_TAB_SELECTED,
    C_HIGHLIGHT, C_AMP, C_HALO, C_CATEGORIES, C_COUNT = C_CATEGORIES + 14
};

/// The numbers of a theme; their names, ranges and order in theme.txt are NUMBER_KEYS in theme.cpp.
enum NumberIndex : std::uint8_t {
    N_FONT_SIZE, N_TITLE_SIZE, N_PANEL_ROUNDING, N_CONTROL_ROUNDING, N_POPUP_ROUNDING, N_PEDAL_ROUNDING, N_PANEL_BORDER,
    N_PEDAL_BORDER, N_CABLE_WIDTH, N_PANEL_OPACITY, N_PANEL_BLUR, N_CHAIN_OPACITY, N_GLOW, N_GLOW_SIZE, N_CONTROL_GLOW, N_BREATHE, N_BREATHE_TIME, N_COUNT
};

/// The files a theme may bring, each a plain file name in its folder; "" for none.
enum FileIndex : std::uint8_t { F_FONT, F_TITLE_FONT, F_BACKGROUND, F_PEDAL, F_PEDAL_LIGHT, F_CORNER, F_COUNT };

/// One theme as its theme.txt says it.
struct Theme {
    std::uint32_t colours[C_COUNT] = {}; // 0xRRGGBB
    float numbers[N_COUNT] = {};         // px before display scaling, or 0..1
    std::string files[F_COUNT];
};

/// Reads theme.txt text over `t`: "key = value" lines, "#" starts a comment line, colours as RRGGBB or #RRGGBB.
/// A line it cannot use leaves `t`'s value; returns the first such line and why, or "".
std::string parse_theme(const std::string& text, Theme& t);
/// The built-in default theme.
const Theme& default_theme();
/// Whether these bytes are a TrueType/OpenType font whose tables all lie inside the file (ImGui's font reader does not check).
bool font_ok(const std::string& bytes);
/// A PNG or JPEG decoded to RGBA; empty pixels if it is damaged or larger than THEME_PICTURE_MAX.
struct Picture {
    int w = 0, h = 0;
    std::vector<unsigned char> rgba;
};
Picture decode_picture(const std::string& bytes);

/// The theme of the window being drawn (set by Look::begin_frame, like ImGui's current context).
const Theme& theme();
/// A colour role; reads as 0xRRGGBB from the theme in use, so changing the theme changes every place that uses it.
struct Colour {
    ColourIndex i;
    operator std::uint32_t() const { return theme().colours[i]; }
};

/// The colour of an effect's category by its name in any case; DIM if the theme has no such category.
std::uint32_t category_colour(const char* category);

/// The built-in themes, then every folder with a theme.txt in config_dir()/themes, by name.
std::vector<std::string> theme_names();
/// config_dir()/themes with a fresh copy of the default theme in it, to copy and change.
std::string themes_folder();

/// One window's theme with its fonts and pictures. Made after the ImGui context and the program's own fonts; destroyed
/// after the renderer backend's shutdown and before the context.
class Look {
public:
    /// `lettering`: the program's title font (null: the text font). Loads the theme chosen last (config_dir()/theme.txt).
    Look(ImFont* lettering, float scale);
    ~Look();
    Look(const Look&) = delete;
    Look& operator=(const Look&) = delete;
    /// Before each ImGui::NewFrame: applies a new choice or scale and makes this window's theme the current one.
    void begin_frame(float scale);
    /// Takes the theme at the next frame and remembers it once it has been drawn for a second; the same name again reads its files again.
    void choose(const std::string& name) { wanted_ = name; }
    const std::string& name() const { return name_; }
    /// What was wrong with the theme's files, for the user; "" if nothing.
    const std::string& problem() const { return problem_; }
    ImFont* lettering() const { return lettering_; }
    /// The picture for F_BACKGROUND, F_PEDAL, F_PEDAL_LIGHT or F_CORNER, or null.
    ImTextureData* picture(FileIndex f) const { return pictures_[f]; }
    /// The background picture blurred, to lie behind the panels with text; null without a picture or blur.
    ImTextureData* frost() const { return frost_; }

private:
    void load(const std::string& name);

    float scale_;
    int remember_in_ = 0; // frames until the choice is saved; 0: nothing to save
    Theme theme_;
    std::string name_, wanted_, problem_;
    ImFont *own_text_, *own_lettering_, *lettering_;
    ImFont *theme_text_ = nullptr, *theme_title_ = nullptr; // from the theme's files
    ImTextureData* pictures_[F_COUNT] = {};
    ImTextureData* frost_ = nullptr;
    std::vector<ImTextureData*> old_; // replaced pictures the renderer still has to free
};

} // namespace spidola::lab
