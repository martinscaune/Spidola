// SPDX-License-Identifier: GPL-3.0-or-later
// Duplex mono audio for the lab: JACK on Linux (PipeWire provides it), ASIO or WASAPI on Windows, Core Audio on macOS.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace spidola::lab {

constexpr bool ONLY_INTERFACES = true; // inputs (and on Linux outputs) only from external audio interfaces: a laptop's own sound chip may fail at the lab's short cycles
constexpr const char* OUT_PAIR = " + ";  // joins the two outputs of a pair in its name
constexpr const char* NO_INTERFACE = "no audio interface found. Plug in a USB audio interface (such as a Focusrite) and start the lab again";

/// One mono input and a stereo output (an output pair); the system's audio thread calls `process`.
class Audio {
public:
    using Process = void (*)(const float* in, float* out_l, float* out_r, std::uint32_t frames, void* user);

    /// Opens the audio system with the first input and the outputs; see ok() and error(). A null `name` keeps audio off.
    Audio(const char* name, Process process, void* user);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    /// True if audio is running.
    bool ok() const;
    /// Why audio is not running.
    const std::string& error() const { return error_; }
    /// What carries the audio, e.g. "JACK", "ASIO (Focusrite USB ASIO)" or "WASAPI exclusive".
    std::string backend() const;
    /// The sample rate in Hz.
    std::uint32_t sample_rate() const;
    /// Frames per cycle.
    std::uint32_t buffer_size() const;
    /// Round-trip latency of input plus output as the system reports it, in frames.
    std::uint32_t latency() const;
    /// The inputs to choose from, e.g. an interface's input jacks.
    std::vector<std::string> inputs() const;
    /// Takes the input from `name` (one of inputs()) instead of the current one.
    void use_input(const std::string& name);
    /// The input in use.
    const std::string& input() const { return input_; }
    /// The outputs to choose from: an interface's output pairs, or output devices (left and right).
    std::vector<std::string> outputs() const;
    /// Sends the output to `name` (one of outputs()) instead of the current one.
    void use_output(const std::string& name);
    /// The output in use.
    const std::string& output() const { return output_; }
    /// What was tried to get sound and every device seen, hidden ones included, one per line; for bug reports.
    std::string tried() const;

private:
    struct Impl;
    Impl* d_ = nullptr;
    Process process_;
    void* user_;
    std::string input_, output_, error_;
};

} // namespace spidola::lab
