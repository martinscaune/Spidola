// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's audio on Linux: a JACK client, loaded with dlopen so no JACK headers are needed.
#include "sim/lab/audio.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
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
constexpr const char* LIBRARIES[] = {"libjack.so.0", "/usr/$LIB/pipewire-0.3/jack/libjack.so.0"}; // the system's, then PipeWire's own, which Ubuntu and Debian keep apart ($LIB: filled in by dlopen)
constexpr const char* NO_PIPEWIRE_JACK = "install pipewire-jack (Ubuntu, Debian, Mint: sudo apt install pipewire-jack; Fedora: pipewire-jack-audio-connection-kit), which connects the lab to PipeWire; the sound then starts by itself";
constexpr const char* NO_PIPEWIRE = "cannot reach PipeWire. Check that it runs, and start the lab from a normal terminal, not from inside a Flatpak or Snap app";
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
    const char* (*version)();
};

/// Looks up one JACK function; false if it is missing.
template <class F> bool load(void* lib, F& f, const char* name) {
    f = reinterpret_cast<F>(dlsym(lib, name));
    return f != nullptr;
}

/// The names PipeWire gives the computer's own sound cards (udev's bus is not USB): their ports start with these.
std::vector<std::string> builtin_cards() {
    std::vector<std::string> names;
    std::error_code e;
    for (const auto& f : std::filesystem::directory_iterator("/run/udev/data", e)) {
        if (f.path().filename().string().rfind("+sound:card", 0) != 0) continue;
        std::ifstream in(f.path());
        std::string line, bus;
        std::vector<std::string> card;
        while (std::getline(in, line)) {
            if (line.rfind("E:ID_BUS=", 0) == 0) bus = line.substr(9);
            for (const char* key : {"E:ID_MODEL_FROM_DATABASE=", "E:SOUND_DESCRIPTION="})
                if (line.rfind(key, 0) == 0 && line.size() > std::strlen(key)) card.push_back(line.substr(std::strlen(key)));
        }
        if (bus != "usb") names.insert(names.end(), card.begin(), card.end());
    }
    return names;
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
    void* out[2] = {nullptr, nullptr}; // left, right
    Audio* owner = nullptr;
    std::vector<std::string> builtin; // name starts of the computer's own sound cards, hidden when ONLY_INTERFACES
    std::string tried;  // each library and how it went, then every port of the server, for bug reports
    bool stuck = false; // PipeWire stopped answering: never call it again, and never free what a helper may still use

    /// Physical audio ports with these flags, without the computer's own sound cards.
    std::vector<std::string> ports(void* c, unsigned long flags, bool all = !ONLY_INTERFACES) const {
        std::vector<std::string> list;
        const char** names = a.get_ports(c, nullptr, AUDIO_TYPE, flags);
        for (std::size_t i = 0; names != nullptr && names[i] != nullptr; ++i) {
            const std::string port = names[i];
            const auto own = [&](const std::string& card) { return port.rfind(card, 0) == 0; };
            if (all || !(std::any_of(builtin.begin(), builtin.end(), own))) list.push_back(port);
        }
        if (names != nullptr) a.free(static_cast<void*>(names));
        return list;
    }
    /// Loads this libjack in place of the one before; false if it is missing or lacks a function.
    bool use_library(const char* file) {
        if (lib != nullptr) dlclose(lib);
        lib = dlopen(file, RTLD_NOW | RTLD_LOCAL);
        return lib != nullptr && load(lib, a.client_open, "jack_client_open") && load(lib, a.client_close, "jack_client_close") &&
               load(lib, a.get_sample_rate, "jack_get_sample_rate") && load(lib, a.get_buffer_size, "jack_get_buffer_size") &&
               load(lib, a.port_register, "jack_port_register") && load(lib, a.set_process_callback, "jack_set_process_callback") &&
               load(lib, a.activate, "jack_activate") && load(lib, a.port_get_buffer, "jack_port_get_buffer") &&
               load(lib, a.get_ports, "jack_get_ports") && load(lib, a.free, "jack_free") && load(lib, a.connect, "jack_connect") &&
               load(lib, a.disconnect, "jack_disconnect") && load(lib, a.port_name, "jack_port_name") &&
               load(lib, a.port_get_latency_range, "jack_port_get_latency_range") && load(lib, a.version, "jack_get_version_string");
    }
    /// JACK's process callback: passes this cycle's port buffers to the lab.
    static int on_process(std::uint32_t frames, void* self) {
        Impl& d = *static_cast<Impl*>(self);
        const auto* in = static_cast<const float*>(d.a.port_get_buffer(d.in, frames));
        auto* l = static_cast<float*>(d.a.port_get_buffer(d.out[0], frames));
        auto* r = static_cast<float*>(d.a.port_get_buffer(d.out[1], frames));
        d.owner->process_(in, l, r, frames, d.owner->user_);
        return 0;
    }
};

/// Opens a client with one input and one output through the first libjack that reaches a server, starts it and connects it.
Audio::Audio(const char* name, Process process, void* user) : process_(process), user_(user) {
    if (name == nullptr) {
        error_ = "audio is off while taking a screenshot";
        return;
    }
    d_ = new Impl;
    d_->owner = this;
    d_->builtin = builtin_cards();
    // Opening, starting and connecting all wait for PipeWire, so they run on a helper with a time limit.
    struct Opened {
        void* client;
        int status;
        std::string ports; // every physical port, for bug reports
    };
    const auto open = [d = d_, n = std::string(name)] {
        const Api& a = d->a;
        int status = 0;
        void* client = a.client_open(n.c_str(), NO_START_SERVER, &status);
        if (client == nullptr) return Opened{nullptr, status, ""};
        d->in = a.port_register(client, "in", AUDIO_TYPE, PORT_IS_INPUT, 0);
        d->out[0] = a.port_register(client, "out_l", AUDIO_TYPE, PORT_IS_OUTPUT, 0);
        d->out[1] = a.port_register(client, "out_r", AUDIO_TYPE, PORT_IS_OUTPUT, 0);
        std::string seen;
        for (const std::string& p : d->ports(client, PORT_IS_PHYSICAL, true)) seen += "  " + p + "\n";
        // Not started until an interface with both an input and an output is found, so no other device runs at our cycle.
        const std::vector<std::string> outs = d->ports(client, PORT_IS_PHYSICAL | PORT_IS_INPUT);
        if (outs.empty() || d->ports(client, PORT_IS_PHYSICAL | PORT_IS_OUTPUT).empty()) {
            a.client_close(client);
            return Opened{nullptr, -2, seen};
        }
        if (d->in == nullptr || d->out[0] == nullptr || d->out[1] == nullptr || a.set_process_callback(client, Impl::on_process, d) != 0 || a.activate(client) != 0) {
            a.client_close(client);
            return Opened{nullptr, -1, seen};
        }
        return Opened{client, 0, seen};
    };
    error_ = NO_PIPEWIRE_JACK;
    for (const char* file : LIBRARIES) {
        d_->tried += std::string(file) + ": ";
        if (!d_->use_library(file)) {
            const char* why = dlerror();
            d_->tried += std::string(why != nullptr ? why : "not usable") + "\n";
            continue;
        }
        const std::optional<Opened> opened = in_time<Opened>(open);
        if (!opened) {
            d_->stuck = true;
            d_->tried += "no answer\n";
            error_ = STUCK;
            return;
        }
        d_->tried += std::string("JACK ") + d_->a.version() + ", status " + std::to_string(opened->status) + "\n" + opened->ports;
        d_->client = opened->client;
        if (opened->client == nullptr && opened->status >= 0) { // no server behind this library: try the next one
            const std::string version = d_->a.version();
            error_ = std::string(version.find("PipeWire") != std::string::npos ? NO_PIPEWIRE : NO_PIPEWIRE_JACK) + " (JACK " + version + ", status " + std::to_string(opened->status) + ")";
            continue;
        }
        error_ = opened->status == -2 ? NO_INTERFACE : opened->status < 0 ? "cannot start the JACK client" : "";
        break;
    }
    if (d_->client == nullptr) return;
    const std::vector<std::string> ins = inputs(), outs = outputs();
    if (!ins.empty()) use_input(ins[0]);
    if (!outs.empty()) use_output(outs[0]);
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
/// Every library tried and the server's ports.
std::string Audio::tried() const { return d_ != nullptr ? d_->tried : ""; }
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
    d_->a.port_get_latency_range(d_->out[0], PLAYBACK_LATENCY, &out);
    return in.max + out.max;
}

/// The physical capture ports of audio interfaces.
std::vector<std::string> Audio::inputs() const { return ok() ? d_->ports(d_->client, PORT_IS_PHYSICAL | PORT_IS_OUTPUT) : std::vector<std::string>(); }

/// The physical playback ports of audio interfaces in pairs, "left + right" (a lone last port on its own).
std::vector<std::string> Audio::outputs() const {
    const std::vector<std::string> ports = ok() ? d_->ports(d_->client, PORT_IS_PHYSICAL | PORT_IS_INPUT) : std::vector<std::string>();
    const auto device = [](const std::string& p) { return p.substr(0, p.find(':')); };
    std::vector<std::string> list;
    for (std::size_t i = 0; i < ports.size(); ++i) {
        const bool pair = i + 1 < ports.size() && device(ports[i]) == device(ports[i + 1]);
        list.push_back(pair ? ports[i] + OUT_PAIR + ports[i + 1].substr(ports[i + 1].find(':') + 1) : ports[i]);
        i += pair ? 1 : 0;
    }
    return list;
}

/// Reconnects our output to the ports of `name` (one of outputs()); gives up on audio if PipeWire does not answer.
void Audio::use_output(const std::string& name) {
    if (!ok()) return;
    const auto split = [](const std::string& n) { // "dev:a + b" → {"dev:a", "dev:b"}
        const std::size_t plus = n.find(OUT_PAIR);
        if (plus == std::string::npos) return std::vector<std::string>{n};
        return std::vector<std::string>{n.substr(0, plus), n.substr(0, n.find(':') + 1) + n.substr(plus + std::strlen(OUT_PAIR))};
    };
    const std::optional<bool> done = in_time<bool>([d = d_, from = split(output_), to = split(name), had = !output_.empty()] {
        const char* me[2] = {d->a.port_name(d->out[0]), d->a.port_name(d->out[1])};
        if (had)
            for (std::size_t k = 0; k < from.size(); ++k) d->a.disconnect(d->client, me[k], from[k].c_str());
        bool ok = true;
        for (std::size_t k = 0; k < 2; ++k) // left to the pair's first port, right to its second; a lone port gets both
            ok = d->a.connect(d->client, me[k], to[std::min(k, to.size() - 1)].c_str()) == 0 && ok;
        return ok;
    });
    if (!done) {
        d_->stuck = true;
        error_ = STUCK;
        output_.clear();
        return;
    }
    output_ = *done ? name : std::string();
}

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
