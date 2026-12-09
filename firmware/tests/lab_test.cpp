// SPDX-License-Identifier: GPL-3.0-or-later
// Checks what the lab and the plugin come with: every factory preset loads, the preset loop names only those, and the
// update check reads GitHub's release list right.
#include "core/config.h"
#include "core/engine.h"
#include "sim/chain_args.h"
#include "sim/embedded.h"
#include "sim/lab/update_check.h"
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

extern const spidola::sim::Embedded FACTORY[];
extern const std::size_t FACTORY_COUNT;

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
    std::printf(failed == 0 ? "lab: all passed\n" : "lab: %d failed\n", failed);
    return failed == 0 ? 0 : 1;
}
