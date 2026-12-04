// SPDX-License-Identifier: GPL-3.0-or-later
// Saved presets by name: one interface, with a littlefs file system in flash for the pedal.
#pragma once
#include "lfs.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace spidola {

constexpr std::size_t PRESET_NAME_MAX = 63; // characters: as the lab's name box; littlefs takes up to 255
constexpr const char* PRESET_DIR = "/presets";

/// Saved presets: each is a name and its text (the preset words, as the lab writes them). Not for the audio thread.
class PresetStore {
public:
    virtual ~PresetStore() = default;
    /// The preset's text into `text`; false if there is no such preset.
    virtual bool read(const std::string& name, std::string& text) = 0;
    /// Saves the preset, replacing one of the same name; false if it could not.
    virtual bool write(const std::string& name, const std::string& text) = 0;
    /// Deletes the preset; false if there was none.
    virtual bool remove(const std::string& name) = 0;
    /// Every preset's name, sorted.
    virtual std::vector<std::string> names() = 0;
};

/// True for a name that is also a safe file name: 1 to PRESET_NAME_MAX characters, no '/', '\\' or leading '.'.
bool valid_preset_name(const std::string& name) noexcept;

/// Presets as files in a littlefs file system: a save replaces the old version in one step, so a power cut leaves
/// either the old or the new preset, never a broken one. Uses no heap; the flash access comes from the platform.
class LfsPresets final : public PresetStore {
public:
    static constexpr std::size_t CACHE = 256;    // bytes: one flash page (W25Q128JV); also the largest inline file
    static constexpr std::size_t LOOKAHEAD = 64; // bytes: finds free space 512 blocks at a time
    static constexpr std::int32_t CYCLES = 500;  // erases before littlefs moves busy metadata: spreads the wear

    /// `flash` gives the device functions, its context and the geometry (read_size, prog_size, block_size,
    /// block_count); the buffers and wear settings are added here.
    explicit LfsPresets(const lfs_config& flash) noexcept;
    ~LfsPresets() override;
    /// Mounts the file system; a blank (or unreadable) flash is formatted first. True when it is ready.
    bool mount() noexcept;
    /// Bytes in use on the flash.
    std::size_t used_bytes() noexcept;

    bool read(const std::string& name, std::string& text) override;
    bool write(const std::string& name, const std::string& text) override;
    bool remove(const std::string& name) override;
    std::vector<std::string> names() override;

private:
    /// "/presets/<name>.txt".
    static std::string path(const std::string& name);

    lfs_config cfg_;
    lfs_t fs_{};
    bool mounted_ = false;
    std::uint8_t read_buf_[CACHE] = {}, prog_buf_[CACHE] = {}, file_buf_[CACHE] = {}, look_buf_[LOOKAHEAD] = {};
};

} // namespace spidola
