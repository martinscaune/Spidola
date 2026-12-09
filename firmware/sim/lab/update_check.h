// SPDX-License-Identifier: GPL-3.0-or-later
// Update notice: at most once a day asks GitHub for the newest release and remembers the answer in a small file.
#pragma once
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace spidola::lab {

constexpr long long UPDATE_EVERY_S = 24 * 3600;   // s: one question to GitHub a day at most
constexpr int UPDATE_TIMEOUT_S = 5;                // s: give up quietly when offline
constexpr bool UPDATE_CHECK_DEFAULT = true;        // a new install checks until the user switches it off
constexpr const char* RELEASES_API = "https://api.github.com/repos/martinscaune/Spidola/releases?per_page=20";
constexpr const char* RELEASES_PAGE = "https://github.com/martinscaune/Spidola/releases/tag/fw-v";
constexpr const char* TAG_PREFIX = "fw-v";         // the lab and plugin's release tags (hardware tags are skipped)

/// The first `fw-vX.Y.Z` tag in GitHub's list of releases (newest first) as "X.Y.Z"; "" if there is none.
std::string newest_version(const std::string& releases_json);
/// True if version "X.Y.Z" is newer than this build's LAB_MAJOR.LAB_MINOR.LAB_PATCH.
bool newer_than_this(const std::string& version);

/// Asks in the background on start when a day has passed; the screen reads the result every frame.
class UpdateCheck {
public:
    /// Reads the state file and, if checking is on and the last check is a day old, starts one.
    explicit UpdateCheck(std::filesystem::path file);
    /// Waits for a running check (at most UPDATE_TIMEOUT_S).
    ~UpdateCheck();
    /// "X.Y.Z" if a newer release exists, else "".
    std::string available();
    bool on();
    /// Switches checking on or off and saves it.
    void set_on(bool on);

private:
    void save();

    std::filesystem::path file_;
    std::mutex mutex_;
    bool on_ = UPDATE_CHECK_DEFAULT;
    long long last_ = 0;  // s since 1970: the last answer from GitHub
    std::string latest_;  // the newest release seen, "X.Y.Z"
    std::thread thread_;
};

} // namespace spidola::lab
