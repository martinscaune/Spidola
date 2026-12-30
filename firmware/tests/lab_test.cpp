// SPDX-License-Identifier: GPL-3.0-or-later
// Checks what the lab and the plugin come with: every factory preset loads, the preset loop names only those, the update
// check reads GitHub's release list right, and themes are read safely.
#include "core/config.h"
#include "core/engine.h"
#include "sim/chain_args.h"
#include "sim/embedded.h"
#include "sim/lab/report.h"
#include "sim/lab/theme.h"
#include "sim/lab/update_check.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>

extern const spidola::sim::Embedded FACTORY[];
extern const std::size_t FACTORY_COUNT;
extern const spidola::sim::Embedded THEMES[];
extern const std::size_t THEMES_COUNT;

/// The update check: the first fw-v tag in GitHub's list wins, hardware tags are skipped, versions compare by number.
int check_updates() {
    using namespace spidola::lab;
    int failed = 0;
    const std::string list = R"([{"tag_name": "hw-spidola-revA", "draft": false}, {"tag_name": "fw-v1.10.2"}, {"tag_name":"fw-v1.9.0"}])";
    failed += newest_version(list) != "1.10.2";
    failed += !newest_version("[]").empty() + !newest_version("<html>rate limited</html>").empty();
    const std::string here = std::to_string(LAB_MAJOR) + "." + std::to_string(LAB_MINOR) + "." + std::to_string(LAB_PATCH);
    failed += newer_than_this(here) + !newer_than_this(std::to_string(LAB_MAJOR) + "." + std::to_string(LAB_MINOR + 1) + ".0");
    failed += !newer_than_this(std::to_string(LAB_MAJOR) + "." + std::to_string(LAB_MINOR) + "." + std::to_string(LAB_PATCH + 1));
    failed += newer_than_this(std::to_string(LAB_MAJOR - 1) + ".99.99") + newer_than_this("") + newer_than_this("garbage");
    std::printf("update check: %s\n", failed == 0 ? "reads releases right" : "FAILED");
    return failed;
}

/// Bug reports: the system has a name, and the address stays short, whole and without raw characters.
int check_report() {
    using namespace spidola::lab;
    int failed = 0;
    std::printf("%s", computer_words().c_str());
    failed += os_name().empty() || os_name().find('?') != std::string::npos;
    std::string text;
    for (int i = 0; i < 3000; ++i) text += "ī\"&\n";
    const std::string url = issue_url("SL: \"x\" & y", text);
    failed += url.size() > REPORT_URL_MAX || url.size() < REPORT_URL_MAX / 2 || url.find("?title=SL%3A%20%22x%22%20%26%20y&body=") == std::string::npos;
    failed += url.find_first_of(" \"'\n`$") != std::string::npos || url.find("%C4%0A") != std::string::npos;
    failed += issue_url("a", "short").find("short") == std::string::npos;
    std::printf("bug report: %s\n", failed == 0 ? "complete" : "FAILED");
    return failed;
}

/// A 2 x 1 PNG: opaque red, then half-transparent green.
constexpr unsigned char TINY_PNG[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0xf4, 0x22, 0x7f,
    0x8a, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
    0x9f, 0xe1, 0x3f, 0x43, 0x03, 0x00, 0x10, 0x79, 0x03, 0x7e, 0x21, 0xc0, 0xfd, 0x8d, 0x00, 0x00,
    0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

/// Themes: Spidola sets every key, every built-in theme is whole, bad lines keep the defaults, and damaged fonts and pictures are refused.
int check_themes() {
    using namespace spidola::lab;
    int failed = 0;
    Theme t;
    std::fill(std::begin(t.colours), std::end(t.colours), 0xdeadbeefu);
    std::fill(std::begin(t.numbers), std::end(t.numbers), -1.0f);
    std::fill(std::begin(t.files), std::end(t.files), "unset");
    const std::string built_in = spidola::sim::text(spidola::sim::find(THEMES, THEMES_COUNT, "Spidola/theme.txt"));
    failed += !parse_theme(built_in, t).empty();
    for (std::uint32_t c : t.colours) failed += c == 0xdeadbeefu;
    for (float n : t.numbers) failed += n < 0.0f;
    for (const std::string& f : t.files) failed += f == "unset";

    const Theme& d = default_theme();
    for (std::size_t i = 0; i < THEMES_COUNT; ++i) {
        const std::string file = THEMES[i].name, name = file.substr(0, file.find('/'));
        if (file != name + "/theme.txt") continue;
        Theme b = d;
        failed += !parse_theme(spidola::sim::text(&THEMES[i]), b).empty();
        for (int k = 0; k < F_COUNT; ++k) {
            if (b.files[k].empty()) continue;
            const auto* e = spidola::sim::find(THEMES, THEMES_COUNT, (name + "/" + b.files[k]).c_str());
            const std::string bytes = e != nullptr ? spidola::sim::text(e) : "";
            failed += !(k == F_FONT || k == F_TITLE_FONT ? font_ok(bytes) : !decode_picture(bytes).rgba.empty());
        }
    }

    Theme bad = d;
    failed += parse_theme("# comment\n\nfoo = 1\npanel = zz\nglow = nan\nfont = ../x.ttf\nno equals sign\n", bad) != "line 3: unknown name \"foo\"";
    failed += bad.colours[C_PANEL] != d.colours[C_PANEL] || bad.numbers[N_GLOW] != d.numbers[N_GLOW] || !bad.files[F_FONT].empty();
    failed += parse_theme("ink = 123456\npanel = zz\n", bad) != "line 2: \"zz\" is not a colour (RRGGBB)" || bad.colours[C_INK] != 0x123456;
    failed += parse_theme("glow = inf", bad) != "line 1: \"inf\" is not a number" || parse_theme("glow = 1x", bad).empty();
    failed += parse_theme("font_size = 99", bad) != "line 1: font_size must be 13 to 20" || bad.numbers[N_FONT_SIZE] != 20.0f;
    failed += !parse_theme("\xEF\xBB\xBF" "panel = #abcdef\r\n  glow=0.5  \r\nfont = my font.ttf\r\n", bad).empty();
    failed += bad.colours[C_PANEL] != 0xabcdef || bad.numbers[N_GLOW] != 0.5f || bad.files[F_FONT] != "my font.ttf";

    std::ifstream f(LAB_FONT, std::ios::binary);
    const std::string font((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string noise(4096, '\0');
    for (std::size_t i = 0; i < noise.size(); ++i) noise[i] = char((i * 2654435761u) >> 13);
    failed += !font_ok(font) + font_ok(font.substr(0, font.size() / 2)) + font_ok("") + font_ok(noise);

    const std::string png(reinterpret_cast<const char*>(TINY_PNG), sizeof TINY_PNG);
    const Picture p = decode_picture(png);
    failed += p.w != 2 || p.h != 1 || p.rgba != std::vector<unsigned char>{255, 0, 0, 255, 0, 255, 0, 128};
    failed += !decode_picture(noise).rgba.empty() + !decode_picture("").rgba.empty() + !decode_picture(png.substr(0, 20)).rgba.empty();
    std::printf("themes: %s\n", failed == 0 ? "read right" : "FAILED");
    return failed;
}

/// Loads every factory chain into an engine and checks the loop's names, then the update check.
int main() {
    const std::size_t bytes = spidola::MAX_SLOTS * spidola::SLOT_MEM;
    std::unique_ptr<std::byte[]> mem(new std::byte[bytes]);
    spidola::Engine e(mem.get(), bytes);
    int failed = 0;
    for (std::size_t i = 0; i < FACTORY_COUNT; ++i) {
        const std::string name = FACTORY[i].name;
        if (name == "loop.txt") continue;
        const std::string err = spidola::sim::load_words(e, spidola::sim::text(&FACTORY[i]));
        std::printf("%-24s %s\n", name.c_str(), err.empty() ? "loads" : err.c_str());
        failed += !err.empty();
    }
    std::istringstream loop(spidola::sim::text(spidola::sim::find(FACTORY, FACTORY_COUNT, "loop.txt")));
    for (std::string line; std::getline(loop, line);)
        if (!line.empty() && spidola::sim::find(FACTORY, FACTORY_COUNT, ("presets/" + line + ".txt").c_str()) == nullptr) {
            std::printf("loop.txt names \"%s\", which is not a factory preset\n", line.c_str());
            ++failed;
        }
    failed += check_updates();
    failed += check_themes();
    failed += check_report();
    std::printf(failed == 0 ? "lab: all passed\n" : "lab: %d failed\n", failed);
    return failed == 0 ? 0 : 1;
}
