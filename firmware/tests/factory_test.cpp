// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the presets the lab and the plugin come with: every one loads, and the preset loop names only those.
#include "core/config.h"
#include "core/engine.h"
#include "sim/chain_args.h"
#include "sim/embedded.h"
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

extern const spidola::sim::Embedded FACTORY[];
extern const std::size_t FACTORY_COUNT;

/// Loads every factory chain into an engine and checks the loop's names.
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
    std::printf(failed == 0 ? "factory: all passed\n" : "factory: %d failed\n", failed);
    return failed == 0 ? 0 : 1;
}
