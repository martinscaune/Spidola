// SPDX-License-Identifier: GPL-3.0-or-later
// Duplex audio through JACK (PipeWire provides it on Fedora), loaded at run time so no JACK headers are needed.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace spidola::lab {

/// One mono input and one mono output port; JACK's real-time thread calls `process` once per cycle.
class Jack {
public:
    using Process = void (*)(const float* in, float* out, std::uint32_t frames, void* user);

    /// Connects to the JACK server and to the first physical input and outputs; see ok() and error().
    /// A null `name` keeps audio off.
    Jack(const char* name, Process process, void* user);
    ~Jack();
    Jack(const Jack&) = delete;
    Jack& operator=(const Jack&) = delete;

    /// True if audio is running.
    bool ok() const { return client_ != nullptr; }
    /// Why audio is not running.
    const std::string& error() const { return error_; }
    /// The server's sample rate in Hz.
    std::uint32_t sample_rate() const;
    /// Frames per cycle.
    std::uint32_t buffer_size() const;
    /// Round-trip latency of the current connections as JACK reports it, in frames.
    std::uint32_t latency() const;
    /// The physical capture ports, e.g. the interface's inputs.
    std::vector<std::string> inputs() const;
    /// Connects our input to `port` instead of the current one.
    void use_input(const std::string& port);
    /// The capture port our input is connected to.
    const std::string& input() const { return input_; }

private:
    struct Api;
    Api* api_ = nullptr;
    void* lib_ = nullptr;
    void* client_ = nullptr;
    void* in_ = nullptr;
    void* out_ = nullptr;
    Process process_;
    void* user_;
    std::string input_, error_;

    /// JACK's process callback: hands the port buffers to `process_`.
    static int on_process(std::uint32_t frames, void* self);
    /// Physical ports with these JACK flags.
    std::vector<std::string> ports(unsigned long flags) const;
};

} // namespace spidola::lab
