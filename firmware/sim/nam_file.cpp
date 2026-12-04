// SPDX-License-Identifier: GPL-3.0-or-later
// Reads Neural Amp Modeler ".nam" files: JSON with the architecture, its config, a flat weight list and metadata.
#include "sim/nam_file.h"
#include <fstream>
#include <nlohmann/json.hpp>

namespace spidola::sim {

namespace {
using nlohmann::json;

/// One activation from a name ("Tanh") or an object ({"type": "LeakyReLU", "negative_slope": 0.01}).
bool activation(const json& j, nam::Activation& a, float& slope) {
    const std::string type = j.is_string() ? j.get<std::string>() : j.is_object() ? j.value("type", "") : "";
    slope = j.is_object() ? j.value("negative_slope", 0.01f) : 0.01f;
    if (type == "Tanh" || type == "Fasttanh") a = nam::Activation::TANH;
    else if (type == "ReLU") a = nam::Activation::RELU;
    else if (type == "Hardtanh") a = nam::Activation::HARDTANH;
    else if (type == "LeakyReLU") a = nam::Activation::LEAKY_RELU;
    else return false;
    return true;
}

/// True if `j[key]` is missing or an object with "active": false.
bool inactive(const json& j, const char* key) { return !j.contains(key) || j[key].is_null() || !j[key].value("active", false); }

/// Fills one layer array from either layout; returns an error or "".
std::string layer_array(const json& l, nam::ArraySpec& a) {
    const json& dil = l.value("dilations", json::array());
    if (!dil.is_array() || dil.empty() || dil.size() > std::size_t(nam::MAX_LAYERS)) return "unsupported number of layers";
    a.num_layers = int(dil.size());
    a.input_size = l.value("input_size", 0);
    a.condition_size = l.value("condition_size", 0);
    a.channels = l.value("channels", 0);
    for (int i = 0; i < a.num_layers; ++i) {
        a.dilations[i] = dil[std::size_t(i)].get<int>();
        a.kernels[i] = l.contains("kernel_sizes") ? l["kernel_sizes"].at(std::size_t(i)).get<int>() : l.value("kernel_size", 0);
        const json& act = l["activation"].is_array() ? l["activation"].at(std::size_t(i)) : l["activation"];
        if (!activation(act, a.activations[i], a.slopes[i])) return "unsupported activation";
    }
    if (l.contains("head") && l["head"].is_object()) { // A2: a head convolution
        a.head_size = l["head"].value("out_channels", 0);
        a.head_kernel = l["head"].value("kernel_size", 0);
        a.head_bias = l["head"].value("bias", false);
        if (l["head"].value("head_dilation", 1) != 1) return "a dilated head is not supported yet";
    } else { // A1: a 1×1 head
        a.head_size = l.value("head_size", 0);
        a.head_bias = l.value("head_bias", false);
    }
    // A2 options we do not run: refuse rather than play something else.
    if (l.value("bottleneck", a.channels) != a.channels || !inactive(l, "head1x1") || l.value("groups_input", 1) != 1 ||
        l.value("groups_input_mixin", 1) != 1 || (l.contains("layer1x1") && (!l["layer1x1"].value("active", true) || l["layer1x1"].value("groups", 1) != 1)) ||
        (l.contains("slimmable") && !l["slimmable"].is_null()) || l.value("gated", false))
        return "this WaveNet variant (bottleneck, groups, gating or slimmable layers) is not supported yet";
    for (const char* film : {"conv_pre_film", "conv_post_film", "input_mixin_pre_film", "input_mixin_post_film", "activation_pre_film",
                             "activation_post_film", "layer1x1_post_film", "head1x1_post_film"})
        if (!inactive(l, film)) return "FiLM layers are not supported yet";
    if (l.contains("gating_mode"))
        for (const json& g : l["gating_mode"].is_array() ? l["gating_mode"] : json::array({l["gating_mode"]}))
            if (!g.is_string() || g.get<std::string>() != "none") return "gated layers are not supported yet";
    if (l.contains("secondary_activation"))
        for (const json& s : l["secondary_activation"].is_array() ? l["secondary_activation"] : json::array({l["secondary_activation"]}))
            if (!s.is_null()) return "gated layers are not supported yet";
    return "";
}

/// Fills `n` from a WaveNet model object; returns an error or "".
std::string wavenet(const json& j, NamFile& n) {
    if (j.value("architecture", "") != "WaveNet") return "architecture \"" + j.value("architecture", std::string("?")) + "\" is not supported yet (only WaveNet)";
    if (j.contains("sample_rate") && j["sample_rate"].is_number() && j["sample_rate"].get<double>() != 48000.0) return "the model is not made for 48 kHz";
    const json& cfg = j.value("config", json::object());
    if (cfg.contains("condition_dsp") || (cfg.contains("head") && !cfg["head"].is_null())) return "this WaveNet variant is not supported yet";
    const json& layers = cfg.value("layers", json::array());
    if (!layers.is_array() || layers.empty() || layers.size() > std::size_t(nam::MAX_ARRAYS)) return "unsupported number of layer arrays";
    nam::Model& m = n.model;
    for (const json& l : layers)
        if (const std::string err = layer_array(l, m.arrays[m.num_arrays++]); !err.empty()) return err;
    n.weights.clear();
    for (const json& v : j.value("weights", json::array())) n.weights.push_back(v.get<float>());
    const json& meta = j.value("metadata", json::object());
    if (meta.is_object() && meta.contains("loudness") && meta["loudness"].is_number()) {
        m.loudness_db = meta["loudness"].get<float>();
        m.has_loudness = true;
    }
    m.weights = n.weights.data();
    m.num_weights = n.weights.size();
    if (const char* why = nam::check(m)) return why;
    const nam::ArraySpec& a = m.arrays[0];
    n.info = std::string(layers[0].contains("kernel_sizes") || layers[0].contains("head") ? "A2" : "A1") + ", " + std::to_string(a.channels) +
             " channels, " + std::to_string(n.weights.size()) + " weights";
    return "";
}
} // namespace

/// Parses the JSON; a slimmable container holds several sizes of one capture, and SLIM picks one.
std::string read_nam(const std::filesystem::path& path, NamFile& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "cannot open the file";
    const json j = json::parse(f, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return "not a .nam file (no valid JSON)";
    NamFile n;
    std::string err;
    if (j.value("architecture", "") == "SlimmableContainer") {
        const json& subs = j.value("config", json::object()).value("submodels", json::array());
        if (!subs.is_array() || subs.empty()) return "the container holds no model";
        std::size_t pick = subs.size() - 1; // the first size whose range reaches past SLIM, else the largest
        for (std::size_t i = 0; i < subs.size(); ++i)
            if (subs[i].value("max_value", 1.0) > SLIM) {
                pick = i;
                break;
            }
        err = wavenet(subs[pick].value("model", json::object()), n);
        n.info += " (size " + std::to_string(pick + 1) + " of " + std::to_string(subs.size()) + ")";
    } else {
        err = wavenet(j, n);
    }
    if (!err.empty()) return err;
    n.name = path.stem().string();
    out = std::move(n);
    out.model.weights = out.weights.data(); // the vector's buffer moves with it; point at it again to be sure
    return "";
}

} // namespace spidola::sim
