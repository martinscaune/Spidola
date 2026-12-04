// SPDX-License-Identifier: GPL-3.0-or-later
// Presets as text files in a folder, for the PC programs.
#pragma once
#include "core/preset_store.h"
#include <filesystem>

namespace spidola::sim {

/// One "<name>.txt" per preset in `dir`; the folder is made on the first save.
class FolderPresets final : public PresetStore {
public:
    explicit FolderPresets(std::filesystem::path dir) : dir_(std::move(dir)) {}
    /// The folder.
    const std::filesystem::path& dir() const { return dir_; }
    /// True if the preset's file exists.
    bool exists(const std::string& name) const;

    bool read(const std::string& name, std::string& text) override;
    bool write(const std::string& name, const std::string& text) override;
    bool remove(const std::string& name) override;
    std::vector<std::string> names() override;

private:
    std::filesystem::path file(const std::string& name) const { return dir_ / (name + ".txt"); }
    std::filesystem::path dir_;
};

} // namespace spidola::sim
