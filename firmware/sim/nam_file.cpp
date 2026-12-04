// SPDX-License-Identifier: GPL-3.0-or-later
// Reads Neural Amp Modeler ".nam" files: JSON with the architecture, its config, a flat weight list and metadata.
#include "sim/nam_file.h"
#include <fstream>
#include <nlohmann/json.hpp>

namespace spidola::sim {

namespace {
/// Our activation for NAM's name; false if we do not have it.
bool activation(const std::string& name, fx::neural_amp::Activation& a) {
    using fx::neural_amp::Activation;
    if (name == "Tanh" || name == "Fasttanh") a = Activation::TANH;
    else if (name == "ReLU") a = Activation::RELU;
    else if (name == "Hardtanh") a = Activation::HARDTANH;
    else return false;
    return true;
}
} // namespace

/// Parses the JSON, accepts only the classic WaveNet layout at 48 kHz, and checks the weight count.
std::string read_nam(const std::filesystem::path& path, NamFile& out) {
    using nlohmann::json;
    std::ifstream f(path, std::ios::binary);
    if (!f) return "cannot open the file";
    const json j = json::parse(f, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return "not a .nam file (no valid JSON)";
    if (j.value("architecture", "") != "WaveNet") return "architecture \"" + j.value("architecture", std::string("?")) + "\" is not supported yet (only WaveNet)";
    if (j.contains("sample_rate") && j["sample_rate"].is_number() && j["sample_rate"].get<double>() != 48000.0) return "the model is not made for 48 kHz";
    const json& cfg = j.value("config", json::object());
    if (cfg.contains("condition_dsp") || (cfg.contains("head") && !cfg["head"].is_null())) return "this WaveNet variant is not supported yet";
    const json& layers = cfg.value("layers", json::array());
    if (!layers.is_array() || layers.empty() || layers.size() > std::size_t(fx::neural_amp::MAX_ARRAYS)) return "unsupported number of layer arrays";
    NamFile n;
    fx::neural_amp::Model& m = n.model;
    for (const json& l : layers) {
        fx::neural_amp::ArraySpec& a = m.arrays[m.num_arrays++];
        const json& dil = l.value("dilations", json::array());
        if (!dil.is_array() || dil.size() > std::size_t(fx::neural_amp::MAX_LAYERS)) return "unsupported number of layers";
        for (const json& d : dil) a.dilations[a.num_layers++] = d.get<int>();
        a.input_size = l.value("input_size", 0);
        a.condition_size = l.value("condition_size", 0);
        a.head_size = l.value("head_size", 0);
        a.channels = l.value("channels", 0);
        a.kernel_size = l.value("kernel_size", 0);
        a.gated = l.value("gated", false);
        a.head_bias = l.value("head_bias", false);
        if (!l["activation"].is_string() || !activation(l["activation"].get<std::string>(), a.activation)) return "unsupported activation";
    }
    const json& w = j.value("weights", json::array());
    n.weights.reserve(w.size());
    for (const json& v : w) n.weights.push_back(v.get<float>());
    const json& meta = j.value("metadata", json::object());
    if (meta.is_object() && meta.contains("loudness") && meta["loudness"].is_number()) {
        m.loudness_db = meta["loudness"].get<float>();
        m.has_loudness = true;
    }
    m.weights = n.weights.data();
    m.num_weights = n.weights.size();
    if (const char* why = fx::neural_amp::check(m)) return why;
    n.name = path.stem().string();
    out = std::move(n);
    out.model.weights = out.weights.data(); // the vector's buffer moves with it; point at it again to be sure
    return "";
}

} // namespace spidola::sim
