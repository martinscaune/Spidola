// SPDX-License-Identifier: GPL-3.0-or-later
// The lab's audio on Windows (WASAPI) and macOS (Core Audio), through miniaudio.
#include "sim/lab/audio.h"
#include "miniaudio.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <iterator>

namespace spidola::lab {

namespace {
constexpr std::uint32_t RATE = 48000;       // Hz: the pedal's rate; the system converts if the device runs at another
constexpr std::uint32_t PERIOD = 128;       // frames asked per cycle: 2.7 ms; the system may give more
constexpr std::uint32_t OUT_CHANNELS = 2;   // the mono output goes to both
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
    std::atomic<std::uint32_t> channel{0};       // the input jack on it
    std::uint32_t in_channels = 1;
    float in[MAX_FRAMES] = {}, out[MAX_FRAMES] = {};
    Audio* owner = nullptr;

    /// The audio callback: picks our input channel, runs the lab, copies the mono output to every output channel.
    static void on_data(ma_device* dev, void* output, const void* input, ma_uint32 frames) {
        Impl& d = *static_cast<Impl*>(dev->pUserData);
        const auto* src = static_cast<const float*>(input);
        auto* dst = static_cast<float*>(output);
        const std::uint32_t ch = d.channel.load(std::memory_order_relaxed), nin = d.in_channels;
        for (ma_uint32 done = 0; done < frames;) {
            const std::uint32_t n = std::min<std::uint32_t>(frames - done, MAX_FRAMES);
            for (std::uint32_t i = 0; i < n; ++i) d.in[i] = src != nullptr ? src[(done + i) * nin + ch] : 0.0f;
            d.owner->process_(d.in, d.out, n, d.owner->user_);
            for (std::uint32_t i = 0; i < n; ++i)
                for (std::uint32_t c = 0; c < OUT_CHANNELS; ++c) dst[(done + i) * OUT_CHANNELS + c] = d.out[i];
            done += n;
        }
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
        const ma_device_info* play = paired(k);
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
    if (ma_context_init(nullptr, 0, nullptr, &d_->ctx) != MA_SUCCESS) {
        error_ = "cannot start the system's audio";
        return;
    }
    d_->ctx_ok = true;
    ma_device_info *play = nullptr, *cap = nullptr;
    ma_uint32 nplay = 0, ncap = 0;
    if (ma_context_get_devices(&d_->ctx, &play, &nplay, &cap, &ncap) != MA_SUCCESS || ncap == 0) {
        error_ = "no audio input found";
        return;
    }
    d_->playbacks.assign(play, play + nplay);
    d_->captures.assign(cap, cap + ncap);
    for (std::size_t k = 0; k < d_->captures.size(); ++k) {
        if (ONLY_INTERFACES && (builtin(d_->captures[k].name) || d_->paired(k) == nullptr)) continue; // an interface has both
        ma_device_info info{};
        ma_uint32 channels = 0;
        if (ma_context_get_device_info(&d_->ctx, ma_device_type_capture, &d_->captures[k].id, &info) == MA_SUCCESS)
            for (ma_uint32 f = 0; f < info.nativeDataFormatCount; ++f) channels = std::max(channels, info.nativeDataFormats[f].channels);
        if (channels == 0) channels = 2; // the device takes any count: offer a stereo pair
        for (ma_uint32 c = 0; c < channels; ++c)
            d_->choices.push_back({std::string(d_->captures[k].name) + (channels > 1 ? " · input " + std::to_string(c + 1) : ""), k, c});
    }
    if (d_->choices.empty()) {
        error_ = NO_INTERFACE;
        return;
    }
    const auto first = std::find_if(d_->choices.begin(), d_->choices.end(), [&](const Impl::Choice& c) { return d_->captures[c.device].isDefault; });
    const Impl::Choice& start = first != d_->choices.end() ? *first : d_->choices.front();
    use_input(start.name);
    if (!ok()) error_ = "cannot open " + start.name;
}

/// Stops the device and the context.
Audio::~Audio() {
    if (d_ == nullptr) return;
    if (d_->dev_ok) ma_device_uninit(&d_->dev);
    if (d_->ctx_ok) ma_context_uninit(&d_->ctx);
    delete d_;
}

/// True while the device runs.
bool Audio::ok() const { return d_ != nullptr && d_->dev_ok; }
/// The system's audio API, and WASAPI's mode.
std::string Audio::backend() const {
    if (!ok()) return "none";
    const std::string api = ma_get_backend_name(d_->ctx.backend);
    return d_->ctx.backend == ma_backend_wasapi ? api + (d_->exclusive ? " exclusive" : " shared") : api;
}
/// The device's rate as we see it (the system converts to it).
std::uint32_t Audio::sample_rate() const { return ok() ? d_->dev.sampleRate : 0; }
/// The output's period.
std::uint32_t Audio::buffer_size() const { return ok() ? d_->dev.playback.internalPeriodSizeInFrames : 0; }
/// Every buffered period on both sides.
std::uint32_t Audio::latency() const {
    if (!ok()) return 0;
    const ma_device& v = d_->dev;
    return v.capture.internalPeriodSizeInFrames * v.capture.internalPeriods + v.playback.internalPeriodSizeInFrames * v.playback.internalPeriods;
}
/// Every input jack of every device.
std::vector<std::string> Audio::inputs() const {
    std::vector<std::string> list;
    if (d_ != nullptr)
        for (const Impl::Choice& c : d_->choices) list.push_back(c.name);
    return list;
}
/// Another jack on the open device switches at once; another device is opened.
void Audio::use_input(const std::string& name) {
    if (d_ == nullptr) return;
    for (const Impl::Choice& c : d_->choices) {
        if (c.name != name) continue;
        if (!(d_->dev_ok && d_->open_device == c.device) && !d_->open(c.device)) return;
        d_->channel.store(std::min(c.channel, d_->in_channels - 1), std::memory_order_relaxed);
        input_ = name;
        return;
    }
}

} // namespace spidola::lab
