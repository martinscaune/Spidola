// SPDX-License-Identifier: GPL-3.0-or-later
// WaveNet inference: dilated convolutions, 1×1 mixes and a summed head, block by block, in the order NAM's files use.
#include "core/wavenet.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace spidola::nam {

namespace {
constexpr int B = int(BLOCK);

/// The smallest power of two that is at least `n`.
int pow2_at_least(int n) noexcept {
    int p = 1;
    while (p < n) p <<= 1;
    return p;
}

/// Floats a mirrored ring of `rows` takes for a look-back of `back` samples.
std::size_t ring_floats(int rows, int back) noexcept { return 2u * std::size_t(pow2_at_least(back + B)) * std::size_t(rows); }

/// Weights one array takes: rechannel; per layer conv + bias, input mixin, 1×1 + bias; then the head convolution.
std::size_t array_weights(const ArraySpec& a) noexcept {
    const std::size_t c = std::size_t(a.channels);
    std::size_t n = c * std::size_t(a.input_size);
    for (int l = 0; l < a.num_layers; ++l) n += c * c * std::size_t(a.kernels[l]) + c + c * std::size_t(a.condition_size) + c * c + c;
    return n + std::size_t(a.head_size) * c * std::size_t(a.head_kernel) + (a.head_bias ? std::size_t(a.head_size) : 0);
}

/// Floats taken by the layer table at the start of the memory (kept 16-byte aligned).
std::size_t table_floats(const Model& m) noexcept {
    std::size_t layers = 0;
    for (int i = 0; i < m.num_arrays; ++i) layers += std::size_t(m.arrays[i].num_layers);
    return (sizeof(WaveNet::Layer) * layers + 15) / 16 * 4;
}

/// NAM's rational approximation of tanh (NeuralAmpModelerCore, MIT).
inline float fast_tanh(float x) noexcept {
    const float ax = std::fabs(x), x2 = x * x;
    return x * (2.45550750702956f + 2.45550750702956f * ax + (0.893229853513558f + 0.821226666969744f * ax) * x2) /
           (2.44506634652299f + (2.44506634652299f + x2) * std::fabs(x + 0.814642734961073f * x * ax));
}

/// The activation over `n` values in place.
void activate(float* v, int n, Activation a, float slope) noexcept {
    switch (a) {
    case Activation::TANH:
        for (int i = 0; i < n; ++i) v[i] = FAST_TANH ? fast_tanh(v[i]) : std::tanh(v[i]);
        break;
    case Activation::RELU:
        for (int i = 0; i < n; ++i) v[i] = std::max(v[i], 0.0f);
        break;
    case Activation::HARDTANH:
        for (int i = 0; i < n; ++i) v[i] = std::clamp(v[i], -1.0f, 1.0f);
        break;
    case Activation::LEAKY_RELU:
        for (int i = 0; i < n; ++i) v[i] = v[i] > 0.0f ? v[i] : slope * v[i];
        break;
    }
}

/// out[o][t] (+)= Σ_i w[o][i] · in[i][t], rows of B samples; `bias` may be null.
void mix(const float* w, const float* bias, const float* in, int rows_in, float* out, int rows_out, bool add) noexcept {
    for (int o = 0; o < rows_out; ++o) {
        float acc[B];
        const float b0 = bias != nullptr ? bias[o] : 0.0f;
        for (int t = 0; t < B; ++t) acc[t] = (add ? out[o * B + t] : 0.0f) + b0;
        for (int i = 0; i < rows_in; ++i) {
            const float wi = w[o * rows_in + i];
            const float* x = in + i * B;
            for (int t = 0; t < B; ++t) acc[t] += wi * x[t];
        }
        std::memcpy(out + o * B, acc, sizeof acc);
    }
}

/// Writes this block (`rows` × B) into the ring at its position, in both copies.
void push(WaveNet::Ring& r, const float* x) noexcept {
    const int mask = r.size - 1;
    for (int c = 0; c < r.rows; ++c) {
        float* h = r.buf + std::size_t(c) * 2 * std::size_t(r.size);
        for (int t = 0; t < B; ++t) {
            const int s = (r.pos + t) & mask;
            h[s] = h[s + r.size] = x[c * B + t];
        }
    }
}

/// out[o][t] += Σ_i Σ_tap w[o][i][tap] · ring_i[t − (kernel−1−tap)·dilation], then the ring moves on one block.
void causal_conv(WaveNet::Ring& r, const float* w, int rows_out, int kernel, int dilation, float* out) noexcept {
    const int mask = r.size - 1;
    const float* taps[MAX_KERNEL]; // each tap's start in row 0; row i is i × 2 × size further
    for (int tap = 0; tap < kernel; ++tap) taps[tap] = r.buf + ((r.pos - (kernel - 1 - tap) * dilation) & mask);
    const std::size_t stride = 2 * std::size_t(r.size);
    for (int o = 0; o < rows_out; ++o) {
        float acc[B]; // a local sum the compiler keeps in vector registers
        std::memcpy(acc, out + o * B, sizeof acc);
        const float* wk = w + std::size_t(o) * std::size_t(r.rows) * std::size_t(kernel);
        for (int i = 0; i < r.rows; ++i, wk += kernel)
            for (int tap = 0; tap < kernel; ++tap) {
                const float wt = wk[tap];
                const float* src = taps[tap] + std::size_t(i) * stride;
                for (int t = 0; t < B; ++t) acc[t] += wt * src[t];
            }
        std::memcpy(out + o * B, acc, sizeof acc);
    }
    r.pos = (r.pos + B) & mask;
}
} // namespace

/// Limits we lay out for, the chain from one array to the next, and the weight count.
const char* check(const Model& m) noexcept {
    if (m.num_arrays < 1 || m.num_arrays > MAX_ARRAYS) return "too many or no layer arrays";
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        if (a.condition_size != 1) return "only the guitar signal can be the condition";
        if (a.channels < 1 || a.channels > MAX_CH || a.head_size < 1 || a.head_size > MAX_CH || a.input_size < 1 || a.input_size > MAX_CH)
            return "too many channels";
        if (a.num_layers < 1 || a.num_layers > MAX_LAYERS || a.head_kernel < 1 || a.head_kernel > MAX_KERNEL) return "unsupported layer count or head";
        for (int l = 0; l < a.num_layers; ++l)
            if (a.dilations[l] < 1 || a.dilations[l] > 4096 || a.kernels[l] < 1 || a.kernels[l] > MAX_KERNEL) return "unsupported dilation or kernel size";
        if (i == 0 && a.input_size != 1) return "the first array must take the guitar signal";
        if (i > 0 && (a.input_size != m.arrays[i - 1].channels || a.channels != m.arrays[i - 1].head_size)) return "the layer arrays do not chain";
    }
    if (m.arrays[m.num_arrays - 1].head_size != 1) return "the model must have one output";
    std::size_t need = 1; // the head scale is the last weight
    for (int i = 0; i < m.num_arrays; ++i) need += array_weights(m.arrays[i]);
    return m.weights != nullptr && m.num_weights == need ? nullptr : "the weight count does not match the layers";
}

/// Layer table, rings, and the block buffers.
std::size_t memory_floats(const Model& m) noexcept {
    if (check(m) != nullptr) return 0;
    std::size_t n = table_floats(m), ch = 1;
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        for (int l = 0; l < a.num_layers; ++l) n += ring_floats(a.channels, (a.kernels[l] - 1) * a.dilations[l]);
        n += ring_floats(a.channels, a.head_kernel - 1);
        ch = std::max({ch, std::size_t(a.channels), std::size_t(a.head_size)});
    }
    return n + 5 * ch * B + B; // x twice, z, head, head out, condition
}

/// Points every layer at its weights and ring; the last weight is the head scale.
bool WaveNet::build(const Model& m, float* mem, std::size_t n) noexcept {
    m_ = nullptr;
    const std::size_t need = memory_floats(m);
    if (need == 0 || need > n || mem == nullptr) return false;
    Layer* table = reinterpret_cast<Layer*>(mem);
    float* p = mem + table_floats(m);
    rings_ = p;
    auto ring = [&](int rows, int back) {
        Ring r{p, rows, pow2_at_least(back + B), 0};
        p += 2 * std::size_t(r.size) * std::size_t(rows);
        return r;
    };
    const float* w = m.weights;
    std::size_t ch = 1;
    int li = 0;
    field_ = 1;
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        const int c = a.channels;
        Array& arr = arrays_[i];
        arr.rechannel_w = w;
        w += c * a.input_size;
        arr.layers = table + li;
        for (int l = 0; l < a.num_layers; ++l, ++li) {
            Layer& L = *new (table + li) Layer{};
            L.kernel = a.kernels[l];
            L.dilation = a.dilations[l];
            L.act = a.activations[l];
            L.slope = a.slopes[l];
            L.conv_w = w;
            w += c * c * L.kernel;
            L.conv_b = w;
            w += c;
            L.mix_w = w;
            w += c * a.condition_size;
            L.out_w = w;
            w += c * c;
            L.out_b = w;
            w += c;
            L.hist = ring(c, (L.kernel - 1) * L.dilation);
            field_ += std::size_t((L.kernel - 1) * L.dilation);
        }
        arr.head_w = w;
        w += a.head_size * c * a.head_kernel;
        arr.head_b = a.head_bias ? w : nullptr;
        if (a.head_bias) w += a.head_size;
        arr.head_hist = ring(c, a.head_kernel - 1);
        field_ += std::size_t(a.head_kernel - 1);
        ch = std::max({ch, std::size_t(a.channels), std::size_t(a.head_size)});
    }
    head_scale_ = *w;
    ring_floats_ = std::size_t(p - rings_);
    x_[0] = p;
    x_[1] = p + ch * B;
    z_ = p + 2 * ch * B;
    head_ = p + 3 * ch * B;
    head_out_ = p + 4 * ch * B;
    cond_ = p + 5 * ch * B;
    m_ = &m;
    clear();
    return true;
}

/// Zeroes every ring.
void WaveNet::clear() noexcept {
    if (m_ == nullptr) return;
    std::memset(rings_, 0, ring_floats_ * sizeof(float));
    for (int i = 0; i < m_->num_arrays; ++i) {
        arrays_[i].head_hist.pos = 0;
        for (int l = 0; l < m_->arrays[i].num_layers; ++l) arrays_[i].layers[l].hist.pos = 0;
    }
}

/// Each array: rechannel its input, run the layers (each adds its activation to the head and its 1×1 output to the
/// residual), then the head convolution; the next array continues from both. The output is the last head times the
/// head scale.
void WaveNet::process(const float* in, float* out) noexcept {
    if (m_ == nullptr) return;
    std::memcpy(cond_, in, B * sizeof(float));
    const float* layer_in = cond_;
    int cur = 0;
    for (int i = 0; i < m_->num_arrays; ++i) {
        const ArraySpec& a = m_->arrays[i];
        Array& arr = arrays_[i];
        const int c = a.channels;
        float* x = x_[cur];
        mix(arr.rechannel_w, nullptr, layer_in, a.input_size, x, c, false);
        if (i == 0) std::memset(head_, 0, std::size_t(c) * B * sizeof(float));
        else std::memcpy(head_, head_out_, std::size_t(c) * B * sizeof(float));
        for (int l = 0; l < a.num_layers; ++l) {
            Layer& L = arr.layers[l];
            push(L.hist, x);
            for (int o = 0; o < c; ++o) // z starts as bias + the guitar signal mixed in
                for (int t = 0; t < B; ++t) z_[o * B + t] = L.conv_b[o] + L.mix_w[o] * cond_[t];
            causal_conv(L.hist, L.conv_w, c, L.kernel, L.dilation, z_);
            activate(z_, c * B, L.act, L.slope);
            for (int j = 0; j < c * B; ++j) head_[j] += z_[j];
            mix(L.out_w, L.out_b, z_, c, x, c, true); // residual: x += 1×1(z) + bias
        }
        push(arr.head_hist, head_);
        for (int o = 0; o < a.head_size; ++o)
            for (int t = 0; t < B; ++t) head_out_[o * B + t] = arr.head_b != nullptr ? arr.head_b[o] : 0.0f;
        causal_conv(arr.head_hist, arr.head_w, a.head_size, a.head_kernel, 1, head_out_);
        layer_in = x;
        cur ^= 1;
    }
    for (int t = 0; t < B; ++t) out[t] = head_scale_ * head_out_[t];
}

} // namespace spidola::nam
