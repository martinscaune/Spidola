// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's MIDI input through RtMidi (ALSA on Linux, CoreMIDI on macOS, WinMM on Windows).
#include "sim/lab/midi_port.h"
#include <chrono>
#ifdef SPIDOLA_MIDI
#include "RtMidi.h"
#endif

namespace spidola::lab {

double midi_now() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

#ifdef SPIDOLA_MIDI
struct MidiPort::Impl {
    RtMidiIn rt{RtMidi::UNSPECIFIED, "Spidola Lab"};
    /// RtMidi's thread: one message in.
    static void on_message(double, std::vector<unsigned char>* m, void* user) {
        if (m != nullptr && !m->empty()) static_cast<MidiIn*>(user)->feed(m->data(), m->size(), midi_now());
    }
};

MidiPort::MidiPort(MidiIn& in) : in_(in) {
    try {
        d_ = std::make_unique<Impl>();
        d_->rt.ignoreTypes(true, false, true); // keep the clock, drop SysEx and active sensing
    } catch (const RtMidiError&) {
        d_.reset();
    }
}
MidiPort::~MidiPort() = default;
bool MidiPort::available() { return true; }

std::vector<std::string> MidiPort::ports() {
    std::vector<std::string> list;
    if (!d_) return list;
    try {
        for (unsigned i = 0, n = d_->rt.getPortCount(); i < n; ++i) list.push_back(d_->rt.getPortName(i));
    } catch (const RtMidiError&) {
    }
    return list;
}

std::string MidiPort::open(const std::string& name) {
    if (!d_) return "the computer's MIDI system did not start";
    try {
        if (d_->rt.isPortOpen()) d_->rt.cancelCallback(), d_->rt.closePort();
        name_.clear();
        if (name.empty()) return "";
        const std::vector<std::string> list = ports();
        for (unsigned i = 0; i < list.size(); ++i)
            if (list[i] == name) {
                d_->rt.setCallback(&Impl::on_message, &in_);
                d_->rt.openPort(i, "in");
                name_ = name;
                return "";
            }
        return name + " is not connected";
    } catch (const RtMidiError& e) {
        return e.getMessage();
    }
}
#else
struct MidiPort::Impl {};
MidiPort::MidiPort(MidiIn& in) : in_(in) {}
MidiPort::~MidiPort() = default;
bool MidiPort::available() { return false; }
std::vector<std::string> MidiPort::ports() { return {}; }
std::string MidiPort::open(const std::string&) { return "this build has no MIDI"; }
#endif

} // namespace spidola::lab
