// SPDX-License-Identifier: GPL-3.0-or-later
// Presets in a littlefs file system.
#include "core/preset_store.h"
#include <algorithm>

namespace spidola {

/// Checks length and the characters that would leave the presets folder.
bool valid_preset_name(const std::string& name) noexcept {
    return !name.empty() && name.size() <= PRESET_NAME_MAX && name[0] != '.' && name.find_first_of("/\\") == std::string::npos;
}

/// Copies the platform's device and geometry, then adds our buffers.
LfsPresets::LfsPresets(const lfs_config& flash) noexcept : cfg_(flash) {
    cfg_.cache_size = CACHE;
    cfg_.lookahead_size = LOOKAHEAD;
    cfg_.block_cycles = CYCLES;
    cfg_.read_buffer = read_buf_;
    cfg_.prog_buffer = prog_buf_;
    cfg_.lookahead_buffer = look_buf_;
}

/// Unmounts, so the last state is on the flash.
LfsPresets::~LfsPresets() {
    if (mounted_) lfs_unmount(&fs_);
}

/// Formats only if the flash holds no presets file system (first start); a bus error must not erase the presets.
bool LfsPresets::mount() noexcept {
    if (mounted_) return true;
    const int err = lfs_mount(&fs_, &cfg_);
    if (err == LFS_ERR_IO || (err != 0 && (lfs_format(&fs_, &cfg_) != 0 || lfs_mount(&fs_, &cfg_) != 0))) return false;
    const int dir = lfs_mkdir(&fs_, PRESET_DIR);
    mounted_ = dir == 0 || dir == LFS_ERR_EXIST;
    if (!mounted_) lfs_unmount(&fs_);
    return mounted_;
}

/// Blocks in use times the block size.
std::size_t LfsPresets::used_bytes() noexcept {
    const lfs_ssize_t blocks = mounted_ ? lfs_fs_size(&fs_) : 0;
    return blocks > 0 ? std::size_t(blocks) * cfg_.block_size : 0;
}

/// The file of a preset.
std::string LfsPresets::path(const std::string& name) { return std::string(PRESET_DIR) + "/" + name + ".txt"; }

/// Reads the whole file.
bool LfsPresets::read(const std::string& name, std::string& text) {
    if (!mounted_ || !valid_preset_name(name)) return false;
    lfs_file_t f{};
    lfs_file_config fc{};
    fc.buffer = file_buf_;
    if (lfs_file_opencfg(&fs_, &f, path(name).c_str(), LFS_O_RDONLY, &fc) != 0) return false;
    const lfs_soff_t size = lfs_file_size(&fs_, &f);
    text.resize(size > 0 ? std::size_t(size) : 0);
    const lfs_ssize_t got = text.empty() ? 0 : lfs_file_read(&fs_, &f, &text[0], lfs_size_t(text.size()));
    lfs_file_close(&fs_, &f);
    return got == lfs_ssize_t(text.size());
}

/// Writes the file; littlefs makes the new contents visible only when the file is closed.
bool LfsPresets::write(const std::string& name, const std::string& text) {
    if (!mounted_ || !valid_preset_name(name)) return false;
    lfs_file_t f{};
    lfs_file_config fc{};
    fc.buffer = file_buf_;
    if (lfs_file_opencfg(&fs_, &f, path(name).c_str(), LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, &fc) != 0) return false;
    const lfs_ssize_t put = text.empty() ? 0 : lfs_file_write(&fs_, &f, text.data(), lfs_size_t(text.size()));
    return lfs_file_close(&fs_, &f) == 0 && put == lfs_ssize_t(text.size());
}

/// Removes the file.
bool LfsPresets::remove(const std::string& name) { return mounted_ && valid_preset_name(name) && lfs_remove(&fs_, path(name).c_str()) == 0; }

/// The ".txt" files in the presets folder.
std::vector<std::string> LfsPresets::names() {
    std::vector<std::string> list;
    lfs_dir_t dir{};
    if (!mounted_ || lfs_dir_open(&fs_, &dir, PRESET_DIR) != 0) return list;
    lfs_info info{};
    while (lfs_dir_read(&fs_, &dir, &info) > 0) {
        const std::string file = info.name;
        if (info.type == LFS_TYPE_REG && file.size() > 4 && file.compare(file.size() - 4, 4, ".txt") == 0) list.push_back(file.substr(0, file.size() - 4));
    }
    lfs_dir_close(&fs_, &dir);
    std::sort(list.begin(), list.end());
    return list;
}

} // namespace spidola
