// SPDX-License-Identifier: GPL-3.0-or-later
// Reads Neural Amp Modeler ".nam" files (WaveNet A1 and A2, and containers of several sizes) for the amp.
#pragma once
#include "core/wavenet.h"
#include <filesystem>
#include <string>
#include <vector>

namespace spidola::sim {

constexpr double SLIM = 1.0; // which size of a multi-size (slimmable) file to play: 1 = the largest, 0 = the smallest

/// A loaded model: its shape and weights (the model points into `weights`, so keep this object where it is).
struct NamFile {
    nam::Model model;
    std::vector<float> weights;
    std::string name; // the file name without ".nam"
    std::string info; // layout and size, e.g. "A2, 8 channels, 12146 weights (size 2 of 2)"
};

/// Reads `path` into `out`; returns an error message, or "" when the model can run.
std::string read_nam(const std::filesystem::path& path, NamFile& out);

} // namespace spidola::sim
