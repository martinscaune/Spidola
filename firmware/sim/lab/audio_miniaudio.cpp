// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's audio on Windows (an interface's ASIO driver, else WASAPI) and macOS (Core Audio, through miniaudio).
#include "sim/lab/audio.h"
#ifdef SPIDOLA_ASIO
#ifndef NOMINMAX
#define NOMINMAX // windows.h must not turn std::min into a macro
#endif
#include "asiosys.h"
#include "asio.h"
#include "asiodrivers.h"
extern AsioDrivers* asioDrivers; // the SDK's driver list (host/asiodrivers.cpp)
bool loadAsioDriver(char* name); // defined in host/asiodrivers.cpp, declared in no header
#endif
#include "miniaudio.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace spidola::lab {

namespace {
constexpr std::uint32_t RATE = 48000;       // Hz: the pedal's rate; the system converts if the device runs at another
#ifdef __APPLE__
constexpr std::uint32_t PERIOD = 64;        // frames asked per cycle: 1.3 ms; Core Audio normally grants it (owner, 2026-12-09)
#else
constexpr std::uint32_t PERIOD = 128;       // frames asked per cycle: 2.7 ms; WASAPI may give more
#endif
constexpr std::uint32_t OUT_CHANNELS = 2;   // left and right
constexpr std::uint32_t MAX_FRAMES = 4096;  // frames per callback handled in one piece; longer callbacks are split

/// The part of a device name that names the hardware: the text in the last brackets ("Analogue 1 + 2 (Focusrite USB
/// Audio)" → "Focusrite USB Audio"), so an interface's input and output can be paired.
std::string hardware(const std::string& name) {
    const std::size_t a = name.rfind('('), b = name.rfind(')');
    return a != std::string::npos && b != std::string::npos && b > a ? name.substr(a + 1, b - a - 1) : name;
}

/// True for the computer's own sound chip, a webcam or a Bluetooth headset, judged by the name: miniaudio does not
/// say which bus a device is on.
bool builtin(std::string name) {
    static constexpr const char* OWN[] = {"realtek", "high definition audio", "intel", "smart sound", "conexant", "cirrus", "microphone array",
                                          "macbook", "imac", "mac mini", "mac studio", "built-in", "webcam", "camera", "hands-free", "bluetooth", "airpods"};
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return std::any_of(std::begin(OWN), std::end(OWN), [&](const char* w) { return name.find(w) != std::string::npos; });
}

#ifdef SPIDOLA_ASIO
constexpr bool USE_ASIO = true;   // Windows: an interface's own ASIO driver first (Scarlett Solo: 7.8 ms round trip at 64 frames), WASAPI if none starts
constexpr long MAX_CHANNELS = 32; // inputs used per driver: more than a small interface has
constexpr int MAX_DRIVERS = 32;   // installed ASIO drivers looked at

/// True for a driver that wraps the system's audio (ASIO4ALL, FlexASIO …): tried after the interfaces' own drivers.
bool generic(std::string name) {
    static constexpr const char* WRAPPERS[] = {"asio4all", "flexasio", "generic", "asio2wasapi", "voicemeeter"};
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return std::any_of(std::begin(WRAPPERS), std::end(WRAPPERS), [&](const char* w) { return name.find(w) != std::string::npos; });
}

/// True for the sample formats ASIO drivers use on Windows (little-endian integers and floats).
bool readable(ASIOSampleType t) { return (t >= ASIOSTInt16LSB && t <= ASIOSTFloat64LSB) || (t >= ASIOSTInt32LSB16 && t <= ASIOSTInt32LSB24); }

/// Full scale of an integer sample held in 32 bits: Int32LSB uses all 32, Int32LSB16…24 only the low 16…24.
double full_scale(ASIOSampleType t) {
    return t == ASIOSTInt32LSB16 ? 32768.0 : t == ASIOSTInt32LSB18 ? 131072.0 : t == ASIOSTInt32LSB20 ? 524288.0 : t == ASIOSTInt32LSB24 ? 8388608.0 : 2147483648.0;
}

/// `n` samples of one ASIO channel as float.
void read(const void* src, ASIOSampleType t, float* dst, long n) {
    const auto* b = static_cast<const unsigned char*>(src);
    const float scale = float(1.0 / full_scale(t));
    for (long i = 0; i < n; ++i) {
        switch (t) {
        case ASIOSTInt16LSB: dst[i] = float(std::int16_t(b[2 * i] | b[2 * i + 1] << 8)) / 32768.0f; break;
        case ASIOSTInt24LSB: dst[i] = float(std::int32_t(std::uint32_t(b[3 * i]) << 8 | std::uint32_t(b[3 * i + 1]) << 16 | std::uint32_t(b[3 * i + 2]) << 24)) / 2147483648.0f; break;
        case ASIOSTFloat32LSB: dst[i] = static_cast<const float*>(src)[i]; break;
        case ASIOSTFloat64LSB: dst[i] = float(static_cast<const double*>(src)[i]); break;
        default: dst[i] = float(static_cast<const std::int32_t*>(src)[i]) * scale;
        }
    }
}

/// `n` floats into one ASIO channel, clipped to full scale.
void write(const float* src, ASIOSampleType t, void* dst, long n) {
    auto* b = static_cast<unsigned char*>(dst);
    const double scale = full_scale(t) - 1.0;
    for (long i = 0; i < n; ++i) {
        const float x = std::clamp(src[i], -1.0f, 1.0f);
        switch (t) {
        case ASIOSTInt16LSB: static_cast<std::int16_t*>(dst)[i] = std::int16_t(std::lrint(x * 32767.0f)); break;
        case ASIOSTInt24LSB: {
            const long v = std::lrint(x * 8388607.0f);
            b[3 * i] = (unsigned char)(v), b[3 * i + 1] = (unsigned char)(v >> 8), b[3 * i + 2] = (unsigned char)(v >> 16);
            break;
        }
        case ASIOSTFloat32LSB: static_cast<float*>(dst)[i] = x; break;
        case ASIOSTFloat64LSB: static_cast<double*>(dst)[i] = x; break;
        default: static_cast<std::int32_t*>(dst)[i] = std::int32_t(std::lrint(double(x) * scale));
        }
    }
}

/// The installed ASIO drivers to try: the interfaces' own first, wrappers last, built-in sound chips left out.
std::vector<std::string> asio_drivers() {
    static char store[MAX_DRIVERS][128];
    char* names[MAX_DRIVERS];
    for (int i = 0; i < MAX_DRIVERS; ++i) names[i] = store[i];
    const long n = asioDrivers->getDriverNames(names, MAX_DRIVERS);
    std::vector<std::string> list;
    for (long i = 0; i < n; ++i)
        if (!(ONLY_INTERFACES && builtin(names[i]))) list.push_back(names[i]);
    std::stable_partition(list.begin(), list.end(), [](const std::string& d) { return !generic(d); });
    return list;
}

/// One ASIO driver running at 48 kHz with the buffer set in its control panel; the mono output goes to its first two outputs.
struct Asio {
    std::string driver, why;                  // the running driver; why none runs
    std::vector<std::string> names, out_names; // its inputs, "driver · channel", and output pairs
    long inputs = 0, outputs = 0, buffer = 0, in_latency = 0, out_latency = 0;
    ASIOBufferInfo bufs[2 * MAX_CHANNELS] = {};
    ASIOSampleType types[2 * MAX_CHANNELS] = {};
    ASIOCallbacks callbacks{};
    int stage = 0;                            // 1 loaded, 2 initialised, 3 buffers made, 4 running
    bool output_ready = false;
    std::atomic<long> channel{0}, pair{0};    // the input in use, and the first output of the pair in use
    float in[MAX_FRAMES] = {}, out[2][MAX_FRAMES] = {}, silence[MAX_FRAMES] = {};
    Audio::Process process = nullptr;
    void* user = nullptr;
    inline static Asio* active = nullptr;     // the SDK's callbacks carry no pointer of ours

    /// Tries the drivers in order; true once one runs.
    bool start(Audio::Process p, void* u) {
        process = p, user = u;
        asioDrivers = new AsioDrivers; // also starts COM for the drivers
        for (const std::string& d : asio_drivers())
            if (open(d)) return true;
        if (why.empty()) why = "no ASIO driver installed";
        delete asioDrivers; // ends COM again, so WASAPI can start it its own way
        asioDrivers = nullptr;
        return false;
    }

    /// Loads driver `name` and starts it; true if it runs, else `why` says where it stopped.
    bool open(const std::string& name) {
        char copy[128];
        std::snprintf(copy, sizeof copy, "%s", name.c_str());
        if (!loadAsioDriver(copy)) return fail(name, "does not load");
        stage = 1;
        ASIODriverInfo info{};
        info.asioVersion = 2;
        info.sysRef = GetDesktopWindow(); // some drivers want a window handle
        if (ASIOInit(&info) != ASE_OK) return fail(name, info.errorMessage);
        stage = 2;
        long min = 0, max = 0, gran = 0;
        ASIOSampleRate rate = 0;
        if (ASIOGetChannels(&inputs, &outputs) != ASE_OK || inputs < 1 || outputs < 1) return fail(name, "has no inputs or outputs");
        if (ASIOGetBufferSize(&min, &max, &buffer, &gran) != ASE_OK || buffer < 1 || buffer > long(MAX_FRAMES)) return fail(name, "gives no usable buffer size");
        if (ASIOGetSampleRate(&rate) != ASE_OK || rate != double(RATE))
            if (ASIOCanSampleRate(RATE) != ASE_OK || ASIOSetSampleRate(RATE) != ASE_OK) return fail(name, "cannot run at 48 kHz");
        inputs = std::min(inputs, MAX_CHANNELS), outputs = std::min(outputs, MAX_CHANNELS);
        for (long i = 0; i < inputs + outputs; ++i) bufs[i] = {i < inputs ? ASIOTrue : ASIOFalse, i < inputs ? i : i - inputs, {nullptr, nullptr}};
        callbacks = {on_switch, on_rate, on_message, on_switch_time};
        if (ASIOCreateBuffers(bufs, inputs + outputs, buffer, &callbacks) != ASE_OK) return fail(name, "cannot make its buffers");
        stage = 3;
        names.clear(), out_names.clear();
        std::string left;
        for (long i = 0; i < inputs + outputs; ++i) {
            ASIOChannelInfo ci{};
            ci.channel = bufs[i].channelNum, ci.isInput = bufs[i].isInput;
            if (ASIOGetChannelInfo(&ci) != ASE_OK || !readable(ci.type)) return fail(name, "uses a sample format the lab does not read");
            types[i] = ci.type;
            if (i < inputs) names.push_back(name + " · " + ci.name);
            else if ((i - inputs) % 2 == 0) left = ci.name;
            if (i >= inputs && ((i - inputs) % 2 == 1 || i + 1 == inputs + outputs))
                out_names.push_back(name + " · " + left + ((i - inputs) % 2 == 1 ? OUT_PAIR + std::string(ci.name) : ""));
        }
        if (ASIOGetLatencies(&in_latency, &out_latency) != ASE_OK) in_latency = out_latency = buffer;
        output_ready = ASIOOutputReady() == ASE_OK;
        channel.store(0), pair.store(0);
        active = this;
        if (ASIOStart() != ASE_OK) return fail(name, "does not start");
        stage = 4, driver = name;
        return true;
    }

    /// Undoes whatever open() got to and notes why; always false.
    bool fail(const std::string& name, const std::string& reason) {
        why = name + " " + reason;
        close();
        return false;
    }

    /// Stops and unloads the driver.
    void close() {
        if (stage >= 4) ASIOStop();
        if (stage >= 3) ASIODisposeBuffers();
        if (stage >= 2) ASIOExit();
        if (stage >= 1) asioDrivers->removeCurrentDriver();
        stage = 0;
    }

    /// Stops the driver and ends ASIO's use of COM.
    void shutdown() {
        close();
        delete asioDrivers;
        asioDrivers = nullptr;
    }
    ~Asio() { shutdown(); }

    /// The audio callback: one buffer half in, through the lab, left and right to the chosen pair; the other outputs get silence.
    static void on_switch(long half, ASIOBool) {
        Asio& a = *active;
        const long ch = a.channel.load(std::memory_order_relaxed), first = a.inputs + a.pair.load(std::memory_order_relaxed);
        read(a.bufs[ch].buffers[half], a.types[ch], a.in, a.buffer);
        a.process(a.in, a.out[0], a.out[1], std::uint32_t(a.buffer), a.user);
        for (long c = a.inputs; c < a.inputs + a.outputs; ++c)
            write(c == first ? a.out[0] : c == first + 1 ? a.out[1] : a.silence, a.types[c], a.bufs[c].buffers[half], a.buffer);
        if (a.output_ready) ASIOOutputReady();
    }
    static ASIOTime* on_switch_time(ASIOTime*, long half, ASIOBool direct) {
        on_switch(half, direct);
        return nullptr;
    }
    static void on_rate(ASIOSampleRate) {}
    /// Answers the driver's questions: ASIO 2 host, no time info needed.
    static long on_message(long selector, long value, void*, double*) {
        if (selector == kAsioSelectorSupported) return value == kAsioEngineVersion ? 1 : 0;
        return selector == kAsioEngineVersion ? 2 : 0;
    }
};
#endif
} // namespace

/// The context, the open device, and every input jack to choose from.
struct Audio::Impl {
    struct Choice {
        std::string name;
        std::size_t device;  // index into captures
        std::uint32_t channel;
    };
    ma_context ctx{};
    ma_device dev{};
    bool ctx_ok = false, dev_ok = false, exclusive = false;
    std::vector<ma_device_info> captures, playbacks;
    std::vector<Choice> choices;
    std::size_t open_device = SIZE_MAX;          // the capture device the open duplex device uses
    std::size_t play_device = SIZE_MAX;          // the chosen output device; SIZE_MAX: the one on the same hardware
    std::atomic<std::uint32_t> channel{0};       // the input jack on it
    std::uint32_t in_channels = 1;
    float in[MAX_FRAMES] = {}, out[2][MAX_FRAMES] = {};
    Audio* owner = nullptr;
#ifdef SPIDOLA_ASIO
    Asio asio;
#endif
    /// True while an ASIO driver carries the audio.
    bool on_asio() const {
#ifdef SPIDOLA_ASIO
        return asio.stage == 4;
#else
        return false;
#endif
    }

    /// The audio callback: picks our input channel, runs the lab, interleaves left and right.
    static void on_data(ma_device* dev, void* output, const void* input, ma_uint32 frames) {
        Impl& d = *static_cast<Impl*>(dev->pUserData);
        const auto* src = static_cast<const float*>(input);
        auto* dst = static_cast<float*>(output);
        const std::uint32_t ch = d.channel.load(std::memory_order_relaxed), nin = d.in_channels;
        for (ma_uint32 done = 0; done < frames;) {
            const std::uint32_t n = std::min<std::uint32_t>(frames - done, MAX_FRAMES);
            for (std::uint32_t i = 0; i < n; ++i) d.in[i] = src != nullptr ? src[(done + i) * nin + ch] : 0.0f;
            d.owner->process_(d.in, d.out[0], d.out[1], n, d.owner->user_);
            for (std::uint32_t i = 0; i < n; ++i)
                for (std::uint32_t c = 0; c < OUT_CHANNELS; ++c) dst[(done + i) * OUT_CHANNELS + c] = d.out[c][i];
            done += n;
        }
    }

    /// Starts miniaudio's context and lists the interfaces' input jacks; empty, or why it failed.
    std::string list() {
        if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return "cannot start the system's audio";
        ctx_ok = true;
        ma_device_info *play = nullptr, *cap = nullptr;
        ma_uint32 nplay = 0, ncap = 0;
        if (ma_context_get_devices(&ctx, &play, &nplay, &cap, &ncap) != MA_SUCCESS || ncap == 0) return "no audio input found";
        playbacks.assign(play, play + nplay);
        captures.assign(cap, cap + ncap);
        for (std::size_t k = 0; k < captures.size(); ++k) {
            if (ONLY_INTERFACES && (builtin(captures[k].name) || paired(k) == nullptr)) continue; // an interface has both
            ma_device_info info{};
            ma_uint32 channels = 0;
            if (ma_context_get_device_info(&ctx, ma_device_type_capture, &captures[k].id, &info) == MA_SUCCESS)
                for (ma_uint32 f = 0; f < info.nativeDataFormatCount; ++f) channels = std::max(channels, info.nativeDataFormats[f].channels);
            if (channels == 0) channels = 2; // the device takes any count: offer a stereo pair
            for (ma_uint32 c = 0; c < channels; ++c)
                choices.push_back({std::string(captures[k].name) + (channels > 1 ? " · input " + std::to_string(c + 1) : ""), k, c});
        }
        return choices.empty() ? NO_INTERFACE : "";
    }
    /// The input jack to start with: on the system's default input device, else the first.
    const Choice& first_choice() const {
        const auto it = std::find_if(choices.begin(), choices.end(), [&](const Choice& c) { return captures[c.device].isDefault; });
        return it != choices.end() ? *it : choices.front();
    }

    /// The output on the same hardware as capture device `k`, or null.
    const ma_device_info* paired(std::size_t k) const {
        for (const ma_device_info& p : playbacks)
            if (hardware(p.name) == hardware(captures[k].name)) return &p;
        return nullptr;
    }

    /// Opens capture device `k` with its paired output, exclusive mode first; true if it runs.
    bool open(std::size_t k) {
        if (dev_ok) ma_device_uninit(&dev);
        dev_ok = false;
        const ma_device_info* play = play_device < playbacks.size() ? &playbacks[play_device] : paired(k);
        for (ma_share_mode mode : {ma_share_mode_exclusive, ma_share_mode_shared}) {
            ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
            cfg.sampleRate = RATE;
            cfg.periodSizeInFrames = PERIOD;
            cfg.performanceProfile = ma_performance_profile_low_latency;
            cfg.capture.pDeviceID = &captures[k].id;
            cfg.capture.format = ma_format_f32;
            cfg.capture.channels = 0; // all of the device's inputs; we pick one
            cfg.capture.shareMode = mode;
            cfg.playback.pDeviceID = play != nullptr ? &play->id : nullptr;
            cfg.playback.format = ma_format_f32;
            cfg.playback.channels = OUT_CHANNELS;
            cfg.playback.shareMode = mode;
            cfg.dataCallback = on_data;
            cfg.pUserData = this;
            if (ma_device_init(&ctx, &cfg, &dev) != MA_SUCCESS) continue;
            in_channels = dev.capture.channels;
            if (ma_device_start(&dev) != MA_SUCCESS) {
                ma_device_uninit(&dev);
                continue;
            }
            dev_ok = true, exclusive = mode == ma_share_mode_exclusive, open_device = k;
            return true;
        }
        return false;
    }
};

/// Lists the interfaces' inputs (one entry per input jack) and opens the default one, else the first.
Audio::Audio(const char* name, Process process, void* user) : process_(process), user_(user) {
    if (name == nullptr) {
        error_ = "audio is off while taking a screenshot";
        return;
    }
    d_ = new Impl;
    d_->owner = this;
#ifdef SPIDOLA_ASIO
    if (USE_ASIO && d_->asio.start(process, user)) {
        input_ = d_->asio.names.front();
        output_ = d_->asio.out_names.front();
        d_->list(); // only to offer the computer's own outputs, which ASIO cannot reach
        return;
    }
#endif
    if (const std::string err = d_->list(); !err.empty()) {
        error_ = err;
        return;
    }
    const Impl::Choice& start = d_->first_choice();
    use_input(start.name);
    if (!ok()) error_ = "cannot open " + start.name;
    if (const ma_device_info* p = d_->paired(start.device); ok() && p != nullptr) output_ = p->name;
}

/// Stops the device and the context.
Audio::~Audio() {
    if (d_ == nullptr) return;
    if (d_->dev_ok) ma_device_uninit(&d_->dev);
    if (d_->ctx_ok) ma_context_uninit(&d_->ctx);
    delete d_;
}

/// True while the device runs.
bool Audio::ok() const { return d_ != nullptr && (d_->dev_ok || d_->on_asio()); }
/// The system's audio API, and WASAPI's mode, or the ASIO driver.
std::string Audio::backend() const {
#ifdef SPIDOLA_ASIO
    if (d_ != nullptr && d_->on_asio()) return "ASIO (" + d_->asio.driver + ")";
    const std::string no_asio = d_ != nullptr && !d_->asio.why.empty() ? ", no ASIO: " + d_->asio.why : "";
#else
    const std::string no_asio;
#endif
    if (!ok()) return "none" + no_asio;
    const std::string api = ma_get_backend_name(d_->ctx.backend);
    return (d_->ctx.backend == ma_backend_wasapi ? api + (d_->exclusive ? " exclusive" : " shared") : api) + no_asio;
}
/// The API and every device, marked if it is one of the computer's own.
std::string Audio::tried() const {
    std::string text = "backend: " + backend() + "\n";
    if (d_ == nullptr) return text;
    for (const auto* list : {&d_->captures, &d_->playbacks})
        for (const ma_device_info& i : *list)
            text += std::string(list == &d_->captures ? "  input: " : "  output: ") + i.name + (builtin(i.name) ? " (built in)" : "") + (i.isDefault ? " (default)" : "") + "\n";
    return text;
}
/// The device's rate as we see it (the system converts to it).
std::uint32_t Audio::sample_rate() const { return d_ != nullptr && d_->on_asio() ? RATE : ok() ? d_->dev.sampleRate : 0; }
/// The output's period.
std::uint32_t Audio::buffer_size() const {
#ifdef SPIDOLA_ASIO
    if (d_ != nullptr && d_->on_asio()) return std::uint32_t(d_->asio.buffer);
#endif
    return ok() ? d_->dev.playback.internalPeriodSizeInFrames : 0;
}
/// Every buffered period on both sides; for ASIO, the driver's own figures (converters and USB included).
std::uint32_t Audio::latency() const {
#ifdef SPIDOLA_ASIO
    if (d_ != nullptr && d_->on_asio()) return std::uint32_t(d_->asio.in_latency + d_->asio.out_latency);
#endif
    if (!ok()) return 0;
    const ma_device& v = d_->dev;
    return v.capture.internalPeriodSizeInFrames * v.capture.internalPeriods + v.playback.internalPeriodSizeInFrames * v.playback.internalPeriods;
}
/// Every input jack of every device.
std::vector<std::string> Audio::inputs() const {
    std::vector<std::string> list;
#ifdef SPIDOLA_ASIO
    if (d_ != nullptr && d_->on_asio()) return d_->asio.names;
#endif
    if (d_ != nullptr)
        for (const Impl::Choice& c : d_->choices) list.push_back(c.name);
    return list;
}
/// The output devices, the computer's own included, or an output pair of the ASIO driver.
std::vector<std::string> Audio::outputs() const {
    std::vector<std::string> list;
#ifdef SPIDOLA_ASIO
    if (d_ != nullptr && d_->on_asio()) { // the driver's pairs, then the computer's own outputs (choosing one leaves ASIO)
        list = d_->asio.out_names;
        for (const ma_device_info& p : d_->playbacks)
            if (builtin(p.name)) list.push_back(p.name);
        return list;
    }
#endif
    if (d_ != nullptr) // the computer's own outputs too (owner): only inputs must be interfaces
        for (const ma_device_info& p : d_->playbacks) list.push_back(p.name);
    return list;
}

/// ASIO switches pairs at once; WASAPI and Core Audio reopen the device with the new output.
void Audio::use_output(const std::string& name) {
    if (d_ == nullptr) return;
#ifdef SPIDOLA_ASIO
    if (d_->on_asio()) {
        const auto& n = d_->asio.out_names;
        const auto it = std::find(n.begin(), n.end(), name);
        if (it != n.end()) {
            d_->asio.pair.store(2 * long(it - n.begin()), std::memory_order_relaxed), output_ = name;
            return;
        }
        if (d_->choices.empty()) return;
        d_->asio.shutdown(); // a computer output: the interface's input goes on through WASAPI
        const Impl::Choice& start = d_->first_choice();
        for (std::size_t k = 0; k < d_->playbacks.size(); ++k)
            if (name == d_->playbacks[k].name) d_->play_device = k;
        input_.clear();
        use_input(start.name);
        output_ = ok() ? name : std::string();
        if (!ok()) error_ = "cannot open " + start.name + " with " + name;
        return;
    }
#endif
    for (std::size_t k = 0; k < d_->playbacks.size(); ++k) {
        if (name != d_->playbacks[k].name) continue;
        const std::size_t before = d_->play_device;
        d_->play_device = k;
        if (d_->open_device < d_->captures.size() && d_->open(d_->open_device)) {
            output_ = name;
        } else { // the pair did not open: back to the last output
            d_->play_device = before;
            if (d_->open_device < d_->captures.size()) d_->open(d_->open_device);
        }
        return;
    }
}

/// Another jack on the open device switches at once; another device is opened.
void Audio::use_input(const std::string& name) {
    if (d_ == nullptr) return;
#ifdef SPIDOLA_ASIO
    if (d_->on_asio()) {
        const auto& n = d_->asio.names;
        const auto it = std::find(n.begin(), n.end(), name);
        if (it != n.end()) d_->asio.channel.store(long(it - n.begin()), std::memory_order_relaxed), input_ = name;
        return;
    }
#endif
    for (const Impl::Choice& c : d_->choices) {
        if (c.name != name) continue;
        if (!(d_->dev_ok && d_->open_device == c.device) && !d_->open(c.device)) return;
        d_->channel.store(std::min(c.channel, d_->in_channels - 1), std::memory_order_relaxed);
        input_ = name;
        return;
    }
}

} // namespace spidola::lab
