// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from command-line words.
#include "sim/chain_args.h"
#include "core/registry.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace spidola::sim {

namespace {
/// Sets `key=value` on `p` if the key matches; true if it did.
bool set_if(Param& p, const std::string& key, float value) {
    if (key != p.spec().id) return false;
    p.set(value);
    return true;
}
} // namespace

/// A word without '=' adds a block; key=value sets a parameter of the last block, or the volume before any block.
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
        if (slot >= 0) {
            Effect& fx = *e.effect(std::size_t(slot));
            for (std::size_t p = 0; p < fx.info().num_params && !ok; ++p) ok = set_if(fx.param(p), key, value);
        }
        if (!ok) return "unknown parameter '" + key + "'";
    }
    e.snap();
    return {};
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
