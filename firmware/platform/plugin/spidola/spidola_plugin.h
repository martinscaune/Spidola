// SPDX-License-Identifier: GPL-3.0-or-later
// The Spidola plugin's audio side: the lab's chain and preset switch, with the chain saved in the DAW project.
#pragma once
#include "DistrhoPlugin.hpp"
#include "sim/lab/lab_ui.h"
#include <memory>

START_NAMESPACE_DISTRHO

/// The pedal's chain as one plugin. The window reaches the chain through lab().
class SpidolaPlugin : public Plugin {
public:
    SpidolaPlugin();
    /// The chain, the preset switch and the meters, shared with the window.
    spidola::lab::Lab& lab() noexcept { return *lab_; }

protected:
    const char* getLabel() const override { return "spidola"; }
    const char* getDescription() const override { return "The Spidola pedal's effect chain, running the pedal's code."; }
    const char* getMaker() const override { return "Spidola"; }
    const char* getHomePage() const override { return "https://github.com/martinscaune/Spidola"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(LAB_MAJOR, LAB_MINOR, LAB_PATCH); } // the lab's version
    void initState(uint32_t index, State& state) override;
    String getState(const char* key) const override;
    void setState(const char* key, const char* value) override;
    void activate() override;
    void run(const float** inputs, float** outputs, uint32_t frames) override;

private:
    std::unique_ptr<spidola::lab::Lab> lab_;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpidolaPlugin)
};

END_NAMESPACE_DISTRHO
