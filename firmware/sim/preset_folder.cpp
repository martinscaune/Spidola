// SPDX-License-Identifier: GPL-3.0-or-later
// Presets as text files in a folder.
#include "sim/preset_folder.h"
#include <algorithm>
#include <fstream>
#include <sstream>

namespace spidola::sim {

/// Checks the file.
bool FolderPresets::exists(const std::string& name) const {
    std::error_code ec;
    return valid_preset_name(name) && std::filesystem::is_regular_file(file(name), ec);
}

/// Reads the whole file.
bool FolderPresets::read(const std::string& name, std::string& text) {
    std::ifstream f(file(name), std::ios::binary);
    if (!valid_preset_name(name) || !f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    text = ss.str();
    return true;
}

/// Writes a temporary file and renames it over the old one, so a crash never leaves half a preset.
bool FolderPresets::write(const std::string& name, const std::string& text) {
    if (!valid_preset_name(name)) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    const std::filesystem::path tmp = dir_ / (name + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!(f << text)) return false;
    }
    std::filesystem::rename(tmp, file(name), ec);
    return !ec;
}

/// Deletes the file.
bool FolderPresets::remove(const std::string& name) {
    std::error_code ec;
    return valid_preset_name(name) && std::filesystem::remove(file(name), ec);
}

/// The ".txt" files, sorted.
std::vector<std::string> FolderPresets::names() {
    std::vector<std::string> list;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(dir_, ec))
        if (f.path().extension() == ".txt" && valid_preset_name(f.path().stem().string())) list.push_back(f.path().stem().string());
    std::sort(list.begin(), list.end());
    return list;
}

} // namespace spidola::sim
