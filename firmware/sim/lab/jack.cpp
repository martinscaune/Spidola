// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's audio on Linux: a JACK client, loaded with dlopen so no JACK headers are needed.
#include "sim/lab/audio.h"
#include <chrono>
#include <dlfcn.h>
#include <future>
#include <memory>
#include <optional>
#include <thread>

namespace spidola::lab {

namespace {
// The few JACK API pieces we use, as declared in <jack/jack.h>; this ABI has been stable since 2005.
constexpr unsigned long PORT_IS_INPUT = 0x1, PORT_IS_OUTPUT = 0x2, PORT_IS_PHYSICAL = 0x4;
constexpr int NO_START_SERVER = 0x01;
constexpr int CAPTURE_LATENCY = 0, PLAYBACK_LATENCY = 1;
constexpr const char* AUDIO_TYPE = "32 bit float mono audio";
constexpr int ANSWER_MS = 3000; // ms: longest wait for PipeWire before the lab gives up on audio and keeps running
constexpr const char* STUCK = "PipeWire stopped answering. Restart it: systemctl --user restart wireplumber pipewire pipewire-pulse";
struct LatencyRange {
    std::uint32_t min, max;
};
struct Api {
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

/// Looks up one JACK function; false if it is missing.
template <class F> bool load(void* lib, F& f, const char* name) {
    f = reinterpret_cast<F>(dlsym(lib, name));
    return f != nullptr;
}

/// Runs `f` on a helper thread and returns its result, or nothing if it has not returned within ANSWER_MS (a stuck
/// PipeWire would otherwise freeze the window); the helper is then left to finish on its own.
template <class T, class F> std::optional<T> in_time(F f) {
    auto result = std::make_shared<std::promise<T>>();
    std::future<T> answer = result->get_future();
    std::thread([result, f] { result->set_value(f()); }).detach();
    if (answer.wait_for(std::chrono::milliseconds(ANSWER_MS)) != std::future_status::ready) return std::nullopt;
    return answer.get();
}
} // namespace

/// The loaded library, its functions, and our client with its two ports.
struct Audio::Impl {
    Api a{};
    void* lib = nullptr;
    void* client = nullptr;
    void* in = nullptr;
    void* out = nullptr;
    Audio* owner = nullptr;
    bool stuck = false; // PipeWire stopped answering: never call it again, and never free what a helper may still use

    /// Physical audio ports with these flags.
    std::vector<std::string> ports(unsigned long flags) const {
        std::vector<std::string> list;
        const char** names = a.get_ports(client, nullptr, AUDIO_TYPE, flags);
        for (std::size_t i = 0; names != nullptr && names[i] != nullptr; ++i) list.emplace_back(names[i]);
        if (names != nullptr) a.free(static_cast<void*>(names));
        return list;
    }
    /// JACK's process callback: passes this cycle's port buffers to the lab.
    static int on_process(std::uint32_t frames, void* self) {
        Impl& d = *static_cast<Impl*>(self);
        const auto* in = static_cast<const float*>(d.a.port_get_buffer(d.in, frames));
        auto* out = static_cast<float*>(d.a.port_get_buffer(d.out, frames));
        d.owner->process_(in, out, frames, d.owner->user_);
        return 0;
    }
};

/// Loads libjack, opens a client with one input and one output, starts it and connects it.
Audio::Audio(const char* name, Process process, void* user) : process_(process), user_(user) {
    if (name == nullptr) {
        error_ = "audio is off while taking a screenshot";
        return;
    }
    d_ = new Impl;
    d_->owner = this;
    d_->lib = dlopen("libjack.so.0", RTLD_NOW | RTLD_LOCAL);
    if (d_->lib == nullptr) {
        error_ = "libjack.so.0 not found (Fedora: pipewire-jack-audio-connection-kit)";
        return;
    }
    Api& a = d_->a;
    void* lib = d_->lib;
    if (!(load(lib, a.client_open, "jack_client_open") && load(lib, a.client_close, "jack_client_close") &&
          load(lib, a.get_sample_rate, "jack_get_sample_rate") && load(lib, a.get_buffer_size, "jack_get_buffer_size") &&
          load(lib, a.port_register, "jack_port_register") && load(lib, a.set_process_callback, "jack_set_process_callback") &&
          load(lib, a.activate, "jack_activate") && load(lib, a.port_get_buffer, "jack_port_get_buffer") &&
          load(lib, a.get_ports, "jack_get_ports") && load(lib, a.free, "jack_free") && load(lib, a.connect, "jack_connect") &&
          load(lib, a.disconnect, "jack_disconnect") && load(lib, a.port_name, "jack_port_name") &&
          load(lib, a.port_get_latency_range, "jack_port_get_latency_range"))) {
        error_ = "libjack.so.0 lacks a function this program needs";
        return;
    }
    // Opening, starting and connecting all wait for PipeWire, so they run on a helper with a time limit.
    struct Opened {
        void* client;
        int status;
    };
    const std::optional<Opened> opened = in_time<Opened>([d = d_, n = std::string(name)] {
        const Api& a = d->a;
        int status = 0;
        void* client = a.client_open(n.c_str(), NO_START_SERVER, &status);
        if (client == nullptr) return Opened{nullptr, status};
        d->in = a.port_register(client, "in", AUDIO_TYPE, PORT_IS_INPUT, 0);
        d->out = a.port_register(client, "out", AUDIO_TYPE, PORT_IS_OUTPUT, 0);
        if (d->in == nullptr || d->out == nullptr || a.set_process_callback(client, Impl::on_process, d) != 0 || a.activate(client) != 0) {
            a.client_close(client);
            return Opened{nullptr, -1};
        }
        const char** outs = a.get_ports(client, nullptr, AUDIO_TYPE, PORT_IS_PHYSICAL | PORT_IS_INPUT);
        for (std::size_t i = 0; outs != nullptr && outs[i] != nullptr && i < 2; ++i) a.connect(client, a.port_name(d->out), outs[i]);
        if (outs != nullptr) a.free(static_cast<void*>(outs));
        return Opened{client, 0};
    });
    if (!opened) {
        d_->stuck = true;
        error_ = STUCK;
        return;
    }
    if (opened->client == nullptr) {
        error_ = opened->status < 0 ? "cannot start the JACK client" : "cannot connect to JACK or PipeWire (status " + std::to_string(opened->status) + ")";
        return;
    }
    d_->client = opened->client;
    const std::vector<std::string> ins = inputs();
    if (!ins.empty()) use_input(ins[0]);
}

/// Stops the client and unloads libjack.
Audio::~Audio() {
    if (d_ == nullptr || d_->stuck) return; // a stuck helper may still use d_: leave it, the process ends anyway
    if (d_->client != nullptr) d_->a.client_close(d_->client);
    if (d_->lib != nullptr) dlclose(d_->lib);
    delete d_;
}

/// True once the client runs.
bool Audio::ok() const { return d_ != nullptr && d_->client != nullptr && !d_->stuck; }
/// JACK, which PipeWire provides.
std::string Audio::backend() const { return "JACK"; }
/// The server's sample rate in Hz.
std::uint32_t Audio::sample_rate() const { return ok() ? d_->a.get_sample_rate(d_->client) : 0; }
/// Frames per cycle.
std::uint32_t Audio::buffer_size() const { return ok() ? d_->a.get_buffer_size(d_->client) : 0; }

/// Capture latency of our input plus playback latency of our output.
std::uint32_t Audio::latency() const {
    if (!ok()) return 0;
    LatencyRange in{0, 0}, out{0, 0};
    d_->a.port_get_latency_range(d_->in, CAPTURE_LATENCY, &in);
    d_->a.port_get_latency_range(d_->out, PLAYBACK_LATENCY, &out);
    return in.max + out.max;
}

/// The physical capture ports.
std::vector<std::string> Audio::inputs() const { return ok() ? d_->ports(PORT_IS_PHYSICAL | PORT_IS_OUTPUT) : std::vector<std::string>(); }

/// Reconnects our input to `port`; gives up on audio if PipeWire does not answer.
void Audio::use_input(const std::string& port) {
    if (!ok()) return;
    const std::optional<bool> done = in_time<bool>([d = d_, from = input_, port] {
        const char* me = d->a.port_name(d->in);
        if (!from.empty()) d->a.disconnect(d->client, from.c_str(), me);
        return d->a.connect(d->client, port.c_str(), me) == 0;
    });
    if (!done) {
        d_->stuck = true;
        error_ = STUCK;
        input_.clear();
        return;
    }
    input_ = *done ? port : std::string();
}

} // namespace spidola::lab
