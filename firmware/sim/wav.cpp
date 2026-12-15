// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal WAV reader and writer.
#include "sim/wav.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace spidola::sim {

namespace {
/// Little-endian unsigned integer of `n` bytes at `p`.
std::uint32_t le(const unsigned char* p, int n) {
    std::uint32_t v = 0;
    for (int i = n - 1; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}
/// Appends a little-endian integer of `n` bytes.
void put(std::string& s, std::uint32_t v, int n) {
    for (int i = 0; i < n; ++i) s.push_back(char((v >> (8 * i)) & 0xff));
}
} // namespace

/// Reads PCM 16/24/32 or float 32 WAV, any channel count, into mono floats.
std::string read_wav(const std::string& path, Audio& out) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary); // UTF-8 names work on Windows too
    if (!f) return "cannot open " + path;
    const std::vector<unsigned char> d{std::istreambuf_iterator<char>(f), {}};
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(&d[8], "WAVE", 4) != 0)
        return path + " is not a WAV file";
    int format = 0, channels = 0, bits = 0;
    const unsigned char* data = nullptr;
    std::size_t data_len = 0;
    for (std::size_t p = 12; p + 8 <= d.size();) {
        const std::size_t len = le(&d[p + 4], 4);
        if (p + 8 + len > d.size()) break;
        if (std::memcmp(&d[p], "fmt ", 4) == 0 && len >= 16) {
            format = int(le(&d[p + 8], 2));
            channels = int(le(&d[p + 10], 2));
            out.rate = int(le(&d[p + 12], 4));
            bits = int(le(&d[p + 22], 2));
            if (format == 0xFFFE && len >= 26) format = int(le(&d[p + 32], 2)); // extensible: sub-format
        } else if (std::memcmp(&d[p], "data", 4) == 0) {
            data = &d[p + 8];
            data_len = len;
        }
        p += 8 + len + (len & 1);
    }
    const bool pcm = format == 1 && (bits == 16 || bits == 24 || bits == 32);
    const bool flt = format == 3 && bits == 32;
    if (data == nullptr || channels < 1 || !(pcm || flt))
        return path + ": only PCM 16/24/32-bit or 32-bit float WAV is supported";
    const int bytes = bits / 8;
    const std::size_t frames = data_len / std::size_t(bytes * channels);
    out.samples.assign(frames, 0.0f);
    for (std::size_t i = 0; i < frames; ++i) {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) {
            const unsigned char* s = data + (i * channels + c) * bytes;
            const std::uint32_t u = le(s, bytes);
            float v;
            if (flt) std::memcpy(&v, &u, 4);
            else if (bits == 16) v = float(std::int16_t(u)) / 32768.0f;
            else if (bits == 24) v = float(std::int32_t(u << 8) >> 8) / 8388608.0f;
            else v = float(std::int32_t(u)) / 2147483648.0f;
            sum += v;
        }
        out.samples[i] = sum / float(channels);
    }
    return {};
}

/// Writes mono 32-bit float WAV with a fact chunk.
std::string write_wav(const std::string& path, const Audio& in) {
    const std::uint32_t data_len = std::uint32_t(in.samples.size() * 4);
    std::string h;
    h += "RIFF";
    put(h, 4 + 26 + 12 + 8 + data_len, 4);
    h += "WAVEfmt ";
    put(h, 18, 4);
    put(h, 3, 2); // IEEE float
    put(h, 1, 2);
    put(h, std::uint32_t(in.rate), 4);
    put(h, std::uint32_t(in.rate) * 4, 4);
    put(h, 4, 2);
    put(h, 32, 2);
    put(h, 0, 2);
    h += "fact";
    put(h, 4, 4);
    put(h, std::uint32_t(in.samples.size()), 4);
    h += "data";
    put(h, data_len, 4);
    std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) return "cannot write " + path;
    f.write(h.data(), std::streamsize(h.size()));
    f.write(reinterpret_cast<const char*>(in.samples.data()), std::streamsize(data_len));
    return f ? std::string() : "write failed: " + path;
}

/// Reads the response, cuts it and measures its gain at log-spaced frequencies (a plain DFT: the IR is short).
std::string read_ir(const std::string& path, std::size_t max_taps, std::vector<float>& taps) {
    constexpr int FREQS = 200;                          // frequencies measured for the scaling
    constexpr double F_LO = 40.0, F_HI = 12000.0;       // Hz: the guitar's range, where the scaling is judged
    Audio a;
    if (std::string err = read_wav(path, a); !err.empty()) return err;
    if (a.rate != 48000) return std::filesystem::u8path(path).filename().u8string() + " is " + std::to_string(a.rate) + " Hz; the cabinet needs a 48 kHz impulse response";
    if (a.samples.empty()) return "the impulse response is empty";
    a.samples.resize(std::min(a.samples.size(), max_taps));
    double peak = 0.0;
    for (int k = 0; k < FREQS; ++k) {
        const double w = 2.0 * 3.14159265358979 * F_LO * std::pow(F_HI / F_LO, k / double(FREQS - 1)) / 48000.0;
        double re = 0.0, im = 0.0;
        for (std::size_t n = 0; n < a.samples.size(); ++n) re += a.samples[n] * std::cos(w * double(n)), im -= a.samples[n] * std::sin(w * double(n));
        peak = std::max(peak, std::hypot(re, im));
    }
    if (peak <= 0.0) return "the impulse response is silent";
    taps.resize(a.samples.size());
    for (std::size_t n = 0; n < taps.size(); ++n) taps[n] = float(a.samples[n] / peak);
    return "";
}

} // namespace spidola::sim
