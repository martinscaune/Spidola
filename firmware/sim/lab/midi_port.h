// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's MIDI input: one port of the computer's MIDI system (RtMidi), feeding core/midi.h.
#pragma once
#include "core/midi.h"
#include <memory>
#include <string>
#include <vector>

namespace spidola::lab {

/// Seconds on the clock MIDI messages are stamped with.
double midi_now();

/// Opens one MIDI input port at a time and passes its messages to a MidiIn.
class MidiPort {
public:
    explicit MidiPort(MidiIn& in);
    ~MidiPort();
    MidiPort(const MidiPort&) = delete;
    MidiPort& operator=(const MidiPort&) = delete;

    /// False when this build has no MIDI (Linux without the ALSA development files).
    static bool available();
    /// The input ports there are now.
    std::vector<std::string> ports();
    /// Listens to the port with this name ("" closes); empty, or why it failed.
    std::string open(const std::string& name);
    /// The open port, or "".
    const std::string& name() const { return name_; }

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
    MidiIn& in_;
    std::string name_;
};

} // namespace spidola::lab
