// SPDX-License-Identifier: GPL-3.0-or-later
// Reads Neural Amp Modeler ".nam" files (WaveNet) for the Neural Amp effect.
#pragma once
#include "effects/neural_amp/wavenet.h"
#include <filesystem>
#include <string>
#include <vector>

namespace spidola::sim {

/// A loaded model: its shape and weights (the model points into `weights`, so keep this object where it is).
struct NamFile {
    fx::neural_amp::Model model;
    std::vector<float> weights;
    std::string name; // the file name without ".nam"
};

/// Reads `path` into `out`; returns an error message, or "" when the model can run.
std::string read_nam(const std::filesystem::path& path, NamFile& out);

} // namespace spidola::sim
