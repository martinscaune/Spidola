// SPDX-License-Identifier: GPL-3.0-or-later
// A WaveNet amp model in the layout of Neural Amp Modeler's ".nam" files: the classic layout (A1) and the newer one (A2).
#pragma once
#include "core/config.h"
#include <cstddef>
#include <cstdint>

namespace spidola::nam {

constexpr int MAX_ARRAYS = 4;    // layer arrays per model: NAM's models have 1 or 2
constexpr int MAX_LAYERS = 32;   // dilated layers per array: A1 standard 10, A2 23
constexpr int MAX_CH = 32;       // channels per array: A1 standard 16, A2 8
constexpr int MAX_KERNEL = 32;   // taps per convolution: A1 3, A2 6 and 15, A2 head 16
constexpr bool FAST_TANH = false; // NAM's rational tanh: saves ~10 % here but is off by up to -39 dB; exact tanh matches the model

enum class Activation : std::uint8_t { TANH, RELU, HARDTANH, LEAKY_RELU };

/// One layer array as the ".nam" file describes it (A1 files: one kernel size, one activation, a 1-tap head).
struct ArraySpec {
    int input_size = 1, condition_size = 1, channels = 1;
    int head_size = 1, head_kernel = 1; // the head convolution's outputs and taps
    bool head_bias = false;
    int num_layers = 0;
    int dilations[MAX_LAYERS] = {}, kernels[MAX_LAYERS] = {};
    Activation activations[MAX_LAYERS] = {};
    float slopes[MAX_LAYERS] = {}; // LeakyReLU's slope below zero
};

/// A model: its shape, and its weights in the file's order (not copied: they must outlive every user).
struct Model {
    ArraySpec arrays[MAX_ARRAYS];
    int num_arrays = 0;
    const float* weights = nullptr;
    std::size_t num_weights = 0;
    float loudness_db = 0.0f; // the model's output loudness from the file's metadata, if it has one
    bool has_loudness = false;
};

/// Why this model cannot run here (nullptr if it can): shape limits and the weight count.
const char* check(const Model& m) noexcept;
/// Floats of working memory the model needs.
std::size_t memory_floats(const Model& m) noexcept;

/// Runs a model block by block. All memory comes from the caller; nothing is allocated.
class WaveNet {
public:
    /// Lays the model out in `mem` (`n` floats) and clears it; false if it does not fit or check() fails.
    bool build(const Model& m, float* mem, std::size_t n) noexcept;
    /// Clears the history, as after build().
    void clear() noexcept;
    /// One block of BLOCK samples; `in` and `out` may be the same buffer.
    void process(const float* in, float* out) noexcept;
    /// Samples of input history the output depends on.
    std::size_t receptive_field() const noexcept { return field_; }

    /// A causal convolution's input history, kept twice over (a mirrored ring) so every tap reads one contiguous run.
    struct Ring {
        float* buf;
        int rows, size, pos; // size: a power of two ≥ the longest look-back + BLOCK
    };
    /// One dilated layer: weights in the file's order and its input history.
    struct Layer {
        const float *conv_w, *conv_b, *mix_w, *out_w, *out_b;
        Ring hist;
        int dilation, kernel;
        Activation act;
        float slope;
    };
    /// One layer array: the 1×1 into it, its layers, and the head convolution with its history.
    struct Array {
        const float *rechannel_w, *head_w, *head_b;
        Layer* layers;
        Ring head_hist;
    };

private:
    const Model* m_ = nullptr;
    Array arrays_[MAX_ARRAYS] = {};
    float *x_[2] = {}, *z_ = nullptr, *head_ = nullptr, *head_out_ = nullptr, *cond_ = nullptr;
    float *rings_ = nullptr, head_scale_ = 1.0f;
    std::size_t ring_floats_ = 0, field_ = 0;
};

} // namespace spidola::nam
