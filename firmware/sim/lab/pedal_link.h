// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's side of the USB control protocol (docs/usb-protocol.md): finds the pedal and sends it presets.
#pragma once
#include <string>
#include <vector>

namespace spidola::lab {

/// Serial ports that may be the pedal: Linux /dev/serial/by-id names with "Spidola", macOS /dev/cu.usbmodem*,
/// Windows COM ports of the USB serial driver.
std::vector<std::string> pedal_candidates();
/// The first candidate that answers "hello" as a Spīdola, or "" if none does.
std::string find_pedal();
/// Saves `text` as preset `name` on the pedal at `port` and plays it; returns "" or what went wrong.
std::string send_preset(const std::string& port, const std::string& name, const std::string& text);

} // namespace spidola::lab
