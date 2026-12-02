// SPDX-License-Identifier: GPL-3.0-or-later
// JACK client loaded with dlopen.
#include "sim/lab/jack.h"
#include <dlfcn.h>

namespace spidola::lab {

namespace {
// The few JACK API pieces we use, as declared in <jack/jack.h>; this ABI has been stable since 2005.
constexpr unsigned long PORT_IS_INPUT = 0x1, PORT_IS_OUTPUT = 0x2, PORT_IS_PHYSICAL = 0x4;
constexpr int NO_START_SERVER = 0x01;
constexpr int CAPTURE_LATENCY = 0, PLAYBACK_LATENCY = 1;
constexpr const char* AUDIO_TYPE = "32 bit float mono audio";
struct LatencyRange {
    std::uint32_t min, max;
};
} // namespace

struct Jack::Api {
    void* (*client_open)(const char*, int, int*, ...);
    int (*client_close)(void*);
    std::uint32_t (*get_sample_rate)(void*);
    std::uint32_t (*get_buffer_size)(void*);
    void* (*port_register)(void*, const char*, const char*, unsigned long, unsigned long);
    int (*set_process_callback)(void*, int (*)(std::uint32_t, void*), void*);
    int (*activate)(void*);
    void* (*port_get_buffer)(void*, std::uint32_t);
    const char** (*get_ports)(void*, const char*, const char*, unsigned long);
    void (*free)(void*);
    int (*connect)(void*, const char*, const char*);
    int (*disconnect)(void*, const char*, const char*);
    const char* (*port_name)(const void*);
    void (*port_get_latency_range)(void*, int, LatencyRange*);
};

namespace {
/// Looks up one JACK function; false if it is missing.
template <class F> bool load(void* lib, F& f, const char* name) {
    f = reinterpret_cast<F>(dlsym(lib, name));
    return f != nullptr;
}
} // namespace

/// Loads libjack, opens a client with one input and one output, starts it and connects it.
Jack::Jack(const char* name, Process process, void* user) : process_(process), user_(user) {
    if (name == nullptr) {
        error_ = "audio is off while taking a screenshot";
        return;
    }
    lib_ = dlopen("libjack.so.0", RTLD_NOW | RTLD_LOCAL);
    if (lib_ == nullptr) {
        error_ = "libjack.so.0 not found (Fedora: pipewire-jack-audio-connection-kit)";
        return;
    }
    api_ = new Api;
    Api& a = *api_;
    if (!(load(lib_, a.client_open, "jack_client_open") && load(lib_, a.client_close, "jack_client_close") &&
          load(lib_, a.get_sample_rate, "jack_get_sample_rate") &&
          load(lib_, a.get_buffer_size, "jack_get_buffer_size") &&
          load(lib_, a.port_register, "jack_port_register") &&
          load(lib_, a.set_process_callback, "jack_set_process_callback") &&
          load(lib_, a.activate, "jack_activate") && load(lib_, a.port_get_buffer, "jack_port_get_buffer") &&
          load(lib_, a.get_ports, "jack_get_ports") && load(lib_, a.free, "jack_free") &&
          load(lib_, a.connect, "jack_connect") && load(lib_, a.disconnect, "jack_disconnect") &&
          load(lib_, a.port_name, "jack_port_name") &&
          load(lib_, a.port_get_latency_range, "jack_port_get_latency_range"))) {
        error_ = "libjack.so.0 lacks a function this program needs";
        return;
    }
    int status = 0;
    void* client = a.client_open(name, NO_START_SERVER, &status);
    if (client == nullptr) {
        error_ = "cannot connect to JACK or PipeWire (status " + std::to_string(status) + ")";
        return;
    }
    in_ = a.port_register(client, "in", AUDIO_TYPE, PORT_IS_INPUT, 0);
    out_ = a.port_register(client, "out", AUDIO_TYPE, PORT_IS_OUTPUT, 0);
    if (in_ == nullptr || out_ == nullptr || a.set_process_callback(client, on_process, this) != 0 ||
        a.activate(client) != 0) {
        a.client_close(client);
        error_ = "cannot start the JACK client";
        return;
    }
    client_ = client;
    const std::vector<std::string> outs = ports(PORT_IS_PHYSICAL | PORT_IS_INPUT);
    for (std::size_t i = 0; i < outs.size() && i < 2; ++i) a.connect(client_, a.port_name(out_), outs[i].c_str());
    const std::vector<std::string> ins = inputs();
    if (!ins.empty()) use_input(ins[0]);
}

/// Stops the client and unloads libjack.
Jack::~Jack() {
    if (client_ != nullptr) api_->client_close(client_);
    delete api_;
    if (lib_ != nullptr) dlclose(lib_);
}

/// The server's sample rate in Hz.
std::uint32_t Jack::sample_rate() const { return ok() ? api_->get_sample_rate(client_) : 0; }
/// Frames per cycle.
std::uint32_t Jack::buffer_size() const { return ok() ? api_->get_buffer_size(client_) : 0; }

/// Capture latency of our input plus playback latency of our output.
std::uint32_t Jack::latency() const {
    if (!ok()) return 0;
    LatencyRange in{0, 0}, out{0, 0};
    api_->port_get_latency_range(in_, CAPTURE_LATENCY, &in);
    api_->port_get_latency_range(out_, PLAYBACK_LATENCY, &out);
    return in.max + out.max;
}

/// The physical capture ports.
std::vector<std::string> Jack::inputs() const { return ports(PORT_IS_PHYSICAL | PORT_IS_OUTPUT); }

/// Reconnects our input to `port`.
void Jack::use_input(const std::string& port) {
    if (!ok()) return;
    const char* me = api_->port_name(in_);
    if (!input_.empty()) api_->disconnect(client_, input_.c_str(), me);
    input_ = api_->connect(client_, port.c_str(), me) == 0 ? port : std::string();
}

/// Lists audio ports with these flags.
std::vector<std::string> Jack::ports(unsigned long flags) const {
    std::vector<std::string> list;
    if (!ok()) return list;
    const char** names = api_->get_ports(client_, nullptr, AUDIO_TYPE, flags);
    for (std::size_t i = 0; names != nullptr && names[i] != nullptr; ++i) list.emplace_back(names[i]);
    if (names != nullptr) api_->free(static_cast<void*>(names));
    return list;
}

/// Passes this cycle's buffers to the user's process function.
int Jack::on_process(std::uint32_t frames, void* self) {
    Jack& j = *static_cast<Jack*>(self);
    const auto* in = static_cast<const float*>(j.api_->port_get_buffer(j.in_, frames));
    auto* out = static_cast<float*>(j.api_->port_get_buffer(j.out_, frames));
    j.process_(in, out, frames, j.user_);
    return 0;
}

} // namespace spidola::lab
