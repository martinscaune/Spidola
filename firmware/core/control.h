// SPDX-License-Identifier: GPL-3.0-or-later
// The pedal's side of the USB control protocol (docs/usb-protocol.md): text commands over a serial port.
#pragma once
#include "core/preset_store.h"
#include <cstddef>
#include <string>

namespace spidola {

constexpr int PROTOCOL_VERSION = 1;
constexpr std::size_t PRESET_MAX_BYTES = 8192; // bytes: the longest preset text taken; 12 blocks are about 1 KB

/// Reads commands from the computer byte by byte and writes the replies. Not for the audio thread.
class Control {
public:
    /// Plays a preset's text on the pedal; returns "" or an error.
    using Load = std::string (*)(void* user, const std::string& text);

    Control(PresetStore& store, Load load, void* user) noexcept : store_(store), load_(load), user_(user) {}
    /// Takes received bytes and appends every reply to `out`.
    void feed(const char* data, std::size_t n, std::string& out);

private:
    /// Runs one command line.
    void command(const std::string& line, std::string& out);
    /// Ends a "save" once its text is in.
    void finish_save(std::string& out);

    PresetStore& store_;
    Load load_;
    void* user_;
    std::string line_, body_, name_;
    std::size_t want_ = 0; // bytes of a preset text still to come after "save"
};

} // namespace spidola
