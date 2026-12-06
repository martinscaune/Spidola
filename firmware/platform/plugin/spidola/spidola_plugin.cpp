// SPDX-License-Identifier: GPL-3.0-or-later
// The Spidola plugin's audio side: the lab's audio path in BLOCK pieces, one block of constant latency.
#include "spidola_plugin.h"
#include "sim/chain_args.h"
#include <algorithm>

START_NAMESPACE_DISTRHO

/// Starts with the factory chain; a saved DAW project replaces it.
SpidolaPlugin::SpidolaPlugin() : Plugin(0, 0, 1), lab_(new spidola::lab::Lab) {
    lab_->always_buffer = true; // the DAW is told one latency, so it must not change with the host's buffer size
    spidola::sim::load_words(lab_->sw->live(), spidola::lab::factory_start());
    setLatency(uint32_t(spidola::BLOCK));
}

/// One state: the chain as preset words.
void SpidolaPlugin::initState(uint32_t, State& state) {
    state.key = "chain";
    state.label = "Chain";
    state.defaultValue = String(spidola::lab::factory_start().c_str());
    state.hints = kStateIsOnlyForDSP;
}

/// The chain as preset words, for the DAW project.
String SpidolaPlugin::getState(const char*) const { return String(spidola::sim::chain_words(lab_->sw->live()).c_str()); }

/// Restores the chain from the DAW project.
void SpidolaPlugin::setState(const char*, const char* value) { spidola::lab::load_chain(*lab_, value); }

/// Starts clean: empty block buffers.
void SpidolaPlugin::activate() {
    lab_->fpos = 0;
    std::fill(lab_->fin, lab_->fin + spidola::BLOCK, 0.0f);
    for (float* f : lab_->fout) std::fill(f, f + spidola::BLOCK, 0.0f);
}

/// The host's samples through the lab's audio path.
void SpidolaPlugin::run(const float** inputs, float** outputs, uint32_t frames) {
    spidola::lab::process(inputs[0], outputs[0], outputs[1], frames, lab_.get());
}

/// Called by DPF to create the plugin.
Plugin* createPlugin() { return new SpidolaPlugin(); }

END_NAMESPACE_DISTRHO
