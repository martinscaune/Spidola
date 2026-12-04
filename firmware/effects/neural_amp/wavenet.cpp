// SPDX-License-Identifier: GPL-3.0-or-later
// WaveNet inference: dilated convolutions, 1×1 mixes and a summed head, block by block, in the order NAM's files use.
#include "effects/neural_amp/wavenet.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace fx::neural_amp {

namespace {
constexpr int B = int(spidola::BLOCK);

/// The smallest power of two that is at least `n`.
int pow2_at_least(int n) noexcept {
    int p = 1;
    while (p < n) p <<= 1;
    return p;
}

/// Floats a layer's mirrored history takes.
std::size_t hist_floats(const ArraySpec& a, int dilation) noexcept {
    return 2u * std::size_t(pow2_at_least((a.kernel_size - 1) * dilation + B)) * std::size_t(a.channels);
}

/// Weights one array takes: rechannel, then per layer conv + bias, input mixin, 1×1 + bias, then the head mix.
std::size_t array_weights(const ArraySpec& a) noexcept {
    const std::size_t c = std::size_t(a.channels), k = std::size_t(a.kernel_size);
    const std::size_t layer = c * c * k + c + c * std::size_t(a.condition_size) + c * c + c;
    return c * std::size_t(a.input_size) + layer * std::size_t(a.num_layers) + std::size_t(a.head_size) * c + (a.head_bias ? std::size_t(a.head_size) : 0);
}

/// Layers in the whole model.
int total_layers(const Model& m) noexcept {
    int n = 0;
    for (int i = 0; i < m.num_arrays; ++i) n += m.arrays[i].num_layers;
    return n;
}

/// Floats taken by the layer table at the start of the memory (kept 16-byte aligned).
std::size_t table_floats(const Model& m) noexcept {
    const std::size_t bytes = sizeof(WaveNet::Layer) * std::size_t(total_layers(m));
    return (bytes + 15) / 16 * 4;
}

/// NAM's rational approximation of tanh (NeuralAmpModelerCore, MIT).
inline float fast_tanh(float x) noexcept {
    const float ax = std::fabs(x), x2 = x * x;
    return x * (2.45550750702956f + 2.45550750702956f * ax + (0.893229853513558f + 0.821226666969744f * ax) * x2) /
           (2.44506634652299f + (2.44506634652299f + x2) * std::fabs(x + 0.814642734961073f * x * ax));
}

/// The activation over `n` values in place.
void activate(float* v, int n, Activation a) noexcept {
    for (int i = 0; i < n; ++i) {
        switch (a) {
        case Activation::TANH: v[i] = FAST_TANH ? fast_tanh(v[i]) : std::tanh(v[i]); break;
        case Activation::RELU: v[i] = std::max(v[i], 0.0f); break;
        case Activation::HARDTANH: v[i] = std::clamp(v[i], -1.0f, 1.0f); break;
        }
    }
}

/// out[o][t] (+)= Σ_i w[o][i] · in[i][t], rows of B samples; `bias` may be null.
void mix(const float* w, const float* bias, const float* in, int rows_in, float* out, int rows_out, bool add) noexcept {
    for (int o = 0; o < rows_out; ++o) {
        float* y = out + o * B;
        const float b0 = bias != nullptr ? bias[o] : 0.0f;
        if (!add)
            for (int t = 0; t < B; ++t) y[t] = b0;
        else if (bias != nullptr)
            for (int t = 0; t < B; ++t) y[t] += b0;
        for (int i = 0; i < rows_in; ++i) {
            const float wi = w[o * rows_in + i];
            const float* x = in + i * B;
            for (int t = 0; t < B; ++t) y[t] += wi * x[t];
        }
    }
}
} // namespace

/// Limits we lay out for, the chain from one array to the next, and the weight count.
const char* check(const Model& m) noexcept {
    if (m.num_arrays < 1 || m.num_arrays > MAX_ARRAYS) return "too many or no layer arrays";
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        if (a.gated) return "gated layers are not supported yet";
        if (a.condition_size != 1) return "only the guitar signal can be the condition";
        if (a.channels < 1 || a.channels > MAX_CH || a.head_size < 1 || a.head_size > MAX_CH || a.input_size < 1 || a.input_size > MAX_CH)
            return "too many channels";
        if (a.num_layers < 1 || a.num_layers > MAX_LAYERS || a.kernel_size < 1 || a.kernel_size > MAX_KERNEL) return "unsupported layer count or kernel size";
        for (int l = 0; l < a.num_layers; ++l)
            if (a.dilations[l] < 1 || a.dilations[l] > 4096) return "unsupported dilation";
        if (i == 0 && a.input_size != 1) return "the first array must take the guitar signal";
        if (i > 0 && (a.input_size != m.arrays[i - 1].channels || a.channels != m.arrays[i - 1].head_size)) return "the layer arrays do not chain";
    }
    if (m.arrays[m.num_arrays - 1].head_size != 1) return "the model must have one output";
    std::size_t need = 1; // the head scale is the last weight
    for (int i = 0; i < m.num_arrays; ++i) need += array_weights(m.arrays[i]);
    return m.weights != nullptr && m.num_weights == need ? nullptr : "the weight count does not match the layers";
}

/// Layer table, histories, and the block buffers.
std::size_t memory_floats(const Model& m) noexcept {
    if (check(m) != nullptr) return 0;
    std::size_t n = table_floats(m), ch = 1;
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        for (int l = 0; l < a.num_layers; ++l) n += hist_floats(a, a.dilations[l]);
        ch = std::max({ch, std::size_t(a.channels), std::size_t(a.head_size)});
    }
    return n + 5 * ch * B + B; // x twice, z, head, head out, condition
}

/// Points every layer at its weights and history; the last weight is the head scale.
bool WaveNet::build(const Model& m, float* mem, std::size_t n) noexcept {
    m_ = nullptr;
    const std::size_t need = memory_floats(m);
    if (need == 0 || need > n || mem == nullptr) return false;
    Layer* table = reinterpret_cast<Layer*>(mem);
    float* p = mem + table_floats(m);
    hist_ = p;
    const float* w = m.weights;
    std::size_t ch = 1;
    int li = 0;
    field_ = 1;
    for (int i = 0; i < m.num_arrays; ++i) {
        const ArraySpec& a = m.arrays[i];
        const int c = a.channels, k = a.kernel_size;
        Array& arr = arrays_[i];
        arr.rechannel_w = w;
        w += c * a.input_size;
        arr.layers = table + li;
        for (int l = 0; l < a.num_layers; ++l, ++li) {
            Layer& L = *new (table + li) Layer{};
            L.conv_w = w;
            w += c * c * k;
            L.conv_b = w;
            w += c;
            L.mix_w = w;
            w += c * a.condition_size;
            L.out_w = w;
            w += c * c;
            L.out_b = w;
            w += c;
            L.dilation = a.dilations[l];
            L.size = pow2_at_least((k - 1) * L.dilation + B);
            L.hist = p;
            p += 2 * std::size_t(L.size) * std::size_t(c);
            field_ += std::size_t((k - 1) * L.dilation);
        }
        arr.head_w = w;
        w += a.head_size * c;
        arr.head_b = a.head_bias ? w : nullptr;
        if (a.head_bias) w += a.head_size;
        ch = std::max({ch, std::size_t(a.channels), std::size_t(a.head_size)});
    }
    head_scale_ = *w;
    hist_floats_ = std::size_t(p - hist_);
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

/// Zeroes every history.
void WaveNet::clear() noexcept {
    if (m_ == nullptr) return;
    std::memset(hist_, 0, hist_floats_ * sizeof(float));
    for (int i = 0; i < m_->num_arrays; ++i)
        for (int l = 0; l < m_->arrays[i].num_layers; ++l) arrays_[i].layers[l].pos = 0;
}

/// Each array: rechannel its input, run the layers (each adds its activation to the head and its 1×1 output to the
/// residual), then mix the head; the next array continues from both. The output is the last head times the scale.
void WaveNet::process(const float* in, float* out) noexcept {
    if (m_ == nullptr) return;
    std::memcpy(cond_, in, B * sizeof(float));
    const float* layer_in = cond_;
    int cur = 0;
    for (int i = 0; i < m_->num_arrays; ++i) {
        const ArraySpec& a = m_->arrays[i];
        const Array& arr = arrays_[i];
        const int c = a.channels, k = a.kernel_size;
        float* x = x_[cur];
        mix(arr.rechannel_w, nullptr, layer_in, a.input_size, x, c, false);
        if (i == 0) std::memset(head_, 0, std::size_t(c) * B * sizeof(float));
        else std::memcpy(head_, head_out_, std::size_t(c) * B * sizeof(float));
        for (int l = 0; l < a.num_layers; ++l) {
            Layer& L = arr.layers[l];
            const int mask = L.size - 1;
            for (int ci = 0; ci < c; ++ci) { // write this block into the mirrored ring
                float* h = L.hist + std::size_t(ci) * 2 * std::size_t(L.size);
                for (int t = 0; t < B; ++t) {
                    const int s = (L.pos + t) & mask;
                    h[s] = h[s + L.size] = x[ci * B + t];
                }
            }
            // z = dilated convolution of the history + bias + input mixin of the guitar signal
            const float* taps[MAX_KERNEL]; // each tap's start in channel 0's history; channel ci is ci × 2 × size further
            for (int tap = 0; tap < k; ++tap) taps[tap] = L.hist + ((L.pos - (k - 1 - tap) * L.dilation) & mask);
            const std::size_t stride = 2 * std::size_t(L.size);
            for (int o = 0; o < c; ++o) {
                float acc[B]; // a local sum the compiler keeps in vector registers
                const float b0 = L.conv_b[o], m0 = L.mix_w[o];
                for (int t = 0; t < B; ++t) acc[t] = b0 + m0 * cond_[t];
                const float* wk = L.conv_w + o * c * k;
                for (int ci = 0; ci < c; ++ci, wk += k)
                    for (int tap = 0; tap < k; ++tap) {
                        const float wt = wk[tap];
                        const float* src = taps[tap] + std::size_t(ci) * stride;
                        for (int t = 0; t < B; ++t) acc[t] += wt * src[t];
                    }
                std::memcpy(z_ + o * B, acc, sizeof acc);
            }
            L.pos = (L.pos + B) & mask;
            activate(z_, c * B, a.activation);
            for (int j = 0; j < c * B; ++j) head_[j] += z_[j];
            mix(L.out_w, L.out_b, z_, c, x, c, true); // residual: x += 1×1(z) + bias
        }
        mix(arr.head_w, arr.head_b, head_, c, head_out_, a.head_size, false);
        layer_in = x;
        cur ^= 1;
    }
    for (int t = 0; t < B; ++t) out[t] = head_scale_ * head_out_[t];
}

} // namespace fx::neural_amp
