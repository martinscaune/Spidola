// SPDX-License-Identifier: GPL-3.0-or-later
// DPF wrapper: one effect as a VST3/CLAP/LV2 plugin, processed in pedal-sized blocks at the pedal's rate.
#include "DistrhoPlugin.hpp"
#include "core/config.h"
#include "core/engine.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include <memory>

START_NAMESPACE_DISTRHO

namespace {
const spidola::Entry& ENTRY = *spidola::find_effect(SPIDOLA_EFFECT_ID);
const std::size_t NUM = ENTRY.info->num_params; // effect parameters; then bypass, then volume
} // namespace

/// One registered effect in a one-slot engine, with the engine's bypass and master volume.
class SpidolaPlugin : public Plugin {
public:
    /// Loads the effect and reports one block of latency: the host's buffers are cut into BLOCK pieces.
    SpidolaPlugin()
        : Plugin(uint32_t(NUM + 2), 0, 0), mem_(new std::byte[spidola::MAX_SLOTS * spidola::SLOT_MEM]),
          engine_(new spidola::Engine(mem_.get(), spidola::MAX_SLOTS * spidola::SLOT_MEM)) {
        engine_->set_slot(0, ENTRY);
        setLatency(uint32_t(spidola::BLOCK));
    }

protected:
    /// Plugin identity, as hosts show it.
    const char* getLabel() const override { return SPIDOLA_EFFECT_ID; }
    const char* getDescription() const override { return "A Spidola pedal effect, running the pedal's code."; }
    const char* getMaker() const override { return "Spidola"; }
    const char* getHomePage() const override { return "https://github.com/martinscaune/Spidola"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    /// Describes the effect's parameters from its ParamSpec list, then bypass and volume.
    void initParameter(uint32_t index, Parameter& p) override {
        if (index == NUM) {
            p.initDesignation(kParameterDesignationBypass);
            return;
        }
        const spidola::ParamSpec& s = index < NUM ? ENTRY.info->params[index] : spidola::Engine::VOLUME;
        p.hints = kParameterIsAutomatable | (s.log ? kParameterIsLogarithmic : 0);
        p.name = s.name;
        p.symbol = s.id;
        p.unit = s.unit;
        p.ranges.min = s.min;
        p.ranges.max = s.max;
        p.ranges.def = s.def;
    }

    /// Reads a parameter's target.
    float getParameterValue(uint32_t index) const override {
        if (index == NUM) return engine_->bypassed(0) ? 1.0f : 0.0f;
        return index < NUM ? engine_->effect(0)->param(index).get() : engine_->volume().get();
    }

    /// Sets a parameter's target; the engine smooths it on the audio thread.
    void setParameterValue(uint32_t index, float value) override {
        if (index == NUM) engine_->set_bypass(0, value > 0.5f);
        else if (index < NUM) engine_->effect(0)->param(index).set(value);
        else engine_->volume().set(value);
    }

    /// Starts clean: empty block buffers, parameters at their targets.
    void activate() override {
        pos_ = 0;
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) in_[i] = out_[i] = 0.0f;
        engine_->snap();
    }

    /// Feeds the host's samples through BLOCK-sized pieces, as the pedal processes them.
    void run(const float** inputs, float** outputs, uint32_t frames) override {
        spidola::host::flush_denormals();
        const float* in = inputs[0];
        float* out = outputs[0];
        for (uint32_t i = 0; i < frames; ++i) {
            in_[pos_] = in[i]; // read before write: hosts may pass the same buffer for both
            out[i] = out_[pos_];
            if (++pos_ == spidola::BLOCK) {
                engine_->process(in_, out_, nullptr, nullptr);
                pos_ = 0;
            }
        }
    }

private:
    std::unique_ptr<std::byte[]> mem_;
    std::unique_ptr<spidola::Engine> engine_;
    float in_[spidola::BLOCK] = {}, out_[spidola::BLOCK] = {};
    std::size_t pos_ = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpidolaPlugin)
};

/// Called by DPF to create the plugin.
Plugin* createPlugin() { return new SpidolaPlugin(); }

END_NAMESPACE_DISTRHO
