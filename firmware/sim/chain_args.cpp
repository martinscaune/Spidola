// SPDX-License-Identifier: GPL-3.0-or-later
// Builds a chain from command-line words.
#include "sim/chain_args.h"
#include "core/registry.h"
#include <algorithm>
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

/// The index of a note value such as "1/8d", or -1.
int division_of(const std::string& w) {
    for (std::size_t d = 0; d < NUM_DIVISIONS; ++d)
        if (w == DIVISIONS[d].name) return int(d);
    return -1;
}

/// Splits "a:b:c" at the colons.
std::vector<std::string> split(const std::string& w) {
    std::vector<std::string> parts(1);
    for (char c : w)
        if (c == ':') parts.emplace_back();
        else parts.back().push_back(c);
    return parts;
}

/// Sets knob `p` of `slot` from a value word: a number, a note value or lfo:shape:rate:low:high. True if it is valid.
bool set_knob(Engine& e, std::size_t slot, std::size_t p, const std::string& w) {
    Param& knob = e.effect(slot)->param(p);
    Automation& a = e.automation(slot, p);
    const ParamSpec& s = knob.spec();
    if (const int d = division_of(w); d >= 0) {
        if (!syncable(s)) return false;
        a.division = std::uint8_t(d);
        a.mode = Automation::SYNC;
        return true;
    }
    if (w.rfind("lfo:", 0) == 0) {
        const std::vector<std::string> f = split(w);
        if (f.size() != 5) return false;
        int shape = -1;
        for (int k = 0; k < NUM_SHAPES; ++k)
            if (f[1] == SHAPE_NAMES[k]) shape = k;
        const int d = division_of(f[2]);
        const float hz = std::strtof(f[2].c_str(), nullptr);
        if (shape < 0 || (d < 0 && (hz < LFO_RATE.min || hz > LFO_RATE.max))) return false;
        a.shape = std::uint8_t(shape);
        a.lfo_sync = d >= 0;
        if (d >= 0) a.division = std::uint8_t(d);
        else a.hz = hz;
        a.lo = std::clamp(std::strtof(f[3].c_str(), nullptr), s.min, s.max);
        a.hi = std::clamp(std::strtof(f[4].c_str(), nullptr), s.min, s.max);
        a.mode = Automation::LFO;
        return true;
    }
    knob.set(std::strtof(w.c_str(), nullptr));
    return true;
}

/// A knob as a value word, the inverse of set_knob.
std::string knob_word(Engine& e, std::size_t slot, std::size_t p) {
    Automation& a = e.automation(slot, p);
    switch (a.mode.load()) {
    case Automation::SYNC: return DIVISIONS[a.division.load()].name;
    case Automation::LFO:
        return std::string("lfo:") + SHAPE_NAMES[a.shape.load()] + ":" +
               (a.lfo_sync ? std::string(DIVISIONS[a.division.load()].name) : num(a.hz.load()) + "Hz") + ":" + num(a.lo) + ":" + num(a.hi);
    default: return num(e.effect(slot)->param(p).get());
    }
}
} // namespace

/// A word without '=' adds a block; key=value sets a knob (or bypass=1) of the last block, or the volume or tempo before any block.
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
        const std::string key(argv[a], std::size_t(eq - argv[a])), word(eq + 1);
        const float value = std::strtof(eq + 1, nullptr);
        bool ok = slot < 0 && (set_if(e.volume(), key, value) || set_if(e.tempo(), key, value));
        if (slot >= 0 && key == "bypass") {
            e.set_bypass(std::size_t(slot), value != 0.0f);
            continue;
        }
        if (slot >= 0) {
            Effect& fx = *e.effect(std::size_t(slot));
            for (std::size_t p = 0; p < fx.info().num_params && !ok; ++p)
                if (key == fx.info().params[p].id) {
                    if (!set_knob(e, std::size_t(slot), p, word)) return "bad value '" + word + "' for '" + key + "'";
                    ok = true;
                }
        }
        if (!ok) return "unknown parameter '" + key + "'";
    }
    e.snap();
    return {};
}

/// Volume and tempo, then per block its id, every knob and bypass=1 if it is off.
std::string chain_words(Engine& e) {
    std::string w = "volume=" + num(e.volume().get()) + " tempo=" + num(e.tempo().get());
    for (std::size_t s = 0; s < MAX_SLOTS; ++s) {
        Effect* fx = e.effect(s);
        if (fx == nullptr) continue;
        w += std::string("\n") + fx->info().id;
        for (std::size_t p = 0; p < fx->info().num_params; ++p)
            w += std::string(" ") + fx->info().params[p].id + "=" + knob_word(e, s, p);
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
    e.tempo().set(TEMPO.def);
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
