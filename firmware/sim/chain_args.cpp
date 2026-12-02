// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from command-line words.
#include "sim/chain_args.h"
#include "core/registry.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

namespace spidola::sim {

namespace {
/// Sets `key=value` on `p` if the key matches; true if it did.
bool set_if(Param& p, const std::string& key, float value) {
    if (key != p.spec().id) return false;
    p.set(value);
    return true;
}

/// A value as short text: "-3", "0.25", "420".
std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", double(v));
    return b;
}
} // namespace

/// A word without '=' adds a block; key=value sets a parameter (or bypass=1) of the last block, or the volume before any block.
std::string build_chain(Engine& e, int argc, char** argv, int first) {
    int slot = -1;
    for (int a = first; a < argc; ++a) {
        const char* eq = std::strchr(argv[a], '=');
        if (eq == nullptr) {
            const Entry* entry = find_effect(argv[a]);
            if (entry == nullptr || ++slot >= int(MAX_SLOTS) || !e.set_slot(std::size_t(slot), *entry))
                return std::string("cannot add block '") + argv[a] + "'";
            continue;
        }
        const std::string key(argv[a], std::size_t(eq - argv[a]));
        const float value = std::strtof(eq + 1, nullptr);
        bool ok = slot < 0 && set_if(e.volume(), key, value);
        if (slot >= 0 && key == "bypass") {
            e.set_bypass(std::size_t(slot), value != 0.0f);
            continue;
        }
        if (slot >= 0) {
            Effect& fx = *e.effect(std::size_t(slot));
            for (std::size_t p = 0; p < fx.info().num_params && !ok; ++p) ok = set_if(fx.param(p), key, value);
        }
        if (!ok) return "unknown parameter '" + key + "'";
    }
    e.snap();
    return {};
}

/// Volume, then per block its id, every parameter and bypass=1 if it is off.
std::string chain_words(Engine& e) {
    std::string w = "volume=" + num(e.volume().get());
    for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
        Effect* fx = e.effect(s);
        if (fx == nullptr) continue;
        w += std::string("\n") + fx->info().id;
        for (std::size_t p = 0; p < fx->info().num_params; ++p)
            w += std::string(" ") + fx->info().params[p].id + "=" + num(fx->param(p).get());
        if (e.bypassed(s)) w += " bypass=1";
    }
    return w + "\n";
}

/// Clears every slot and the volume, splits the text into words and builds the chain from them.
std::string load_words(Engine& e, const std::string& text) {
    for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
        e.clear_slot(s);
        e.set_bypass(s, false);
    }
    e.volume().set(Engine::VOLUME.def);
    std::istringstream in(text);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back(w);
    std::vector<char*> argv;
    for (std::string& w : words) argv.push_back(w.data());
    return build_chain(e, int(argv.size()), argv.data(), 0);
}

/// One line per block: id, name and each parameter's range.
void list_blocks() {
    for (std::size_t i = 0; i < REGISTRY_SIZE; ++i) {
        const EffectInfo& fx = *REGISTRY[i].info;
        std::printf("  %-10s %s:", fx.id, fx.name);
        for (std::size_t p = 0; p < fx.num_params; ++p) {
            const ParamSpec& s = fx.params[p];
            std::printf(" %s=%g..%g%s%s", s.id, double(s.min), double(s.max), *s.unit ? " " : "", s.unit);
        }
        std::printf("\n");
    }
}

} // namespace spidola::sim
