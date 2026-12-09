// SPDX-License-Identifier: GPL-3.0-or-later
// Update notice: GitHub's release list over HTTPS (WinHTTP on Windows, the system's curl elsewhere), parsed for fw-v tags.
#include "sim/lab/update_check.h"
#include "sim/lab/lab_ui.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <regex>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace spidola::lab {
namespace {

#ifdef _WIN32
/// The body of an HTTPS GET; "" on any failure.
std::string fetch(const std::string& url) {
    const std::size_t at = url.find('/', 8); // after "https://"
    const std::wstring host(url.begin() + 8, url.begin() + at), path(url.begin() + at, url.end());
    std::string out;
    HINTERNET s = WinHttpOpen(L"Spidola", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s == nullptr) return out;
    const int ms = UPDATE_TIMEOUT_S * 1000;
    WinHttpSetTimeouts(s, ms, ms, ms, ms);
    HINTERNET c = WinHttpConnect(s, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c != nullptr ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                    WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                               : nullptr;
    DWORD code = 0, len = sizeof(code);
    if (r != nullptr && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(r, nullptr) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len,
                            WINHTTP_NO_HEADER_INDEX) &&
        code == 200) {
        char buf[4096];
        DWORD n = 0;
        while (WinHttpReadData(r, buf, sizeof(buf), &n) && n > 0) out.append(buf, n);
    }
    if (r != nullptr) WinHttpCloseHandle(r);
    if (c != nullptr) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return out;
}
#else
/// The body of an HTTPS GET through curl (part of macOS and nearly every Linux); "" on any failure.
std::string fetch(const std::string& url) {
    const std::string cmd = "curl -fsSL --max-time " + std::to_string(UPDATE_TIMEOUT_S) +
                            " -A Spidola -H 'Accept: application/vnd.github+json' '" + url + "' 2>/dev/null";
    std::FILE* p = popen(cmd.c_str(), "r");
    if (p == nullptr) return "";
    std::string out;
    char buf[4096];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof(buf), p)) > 0;) out.append(buf, n);
    pclose(p);
    return out;
}
#endif

} // namespace

std::string newest_version(const std::string& releases_json) {
    static const std::regex tag(std::string("\"tag_name\"\\s*:\\s*\"") + TAG_PREFIX + "([0-9]+\\.[0-9]+\\.[0-9]+)\"");
    std::smatch m;
    return std::regex_search(releases_json, m, tag) ? m[1].str() : "";
}

bool newer_than_this(const std::string& version) {
    int a = 0, b = 0, c = 0;
    if (std::sscanf(version.c_str(), "%d.%d.%d", &a, &b, &c) != 3) return false;
    if (a != LAB_MAJOR) return a > LAB_MAJOR;
    if (b != LAB_MINOR) return b > LAB_MINOR;
    return c > LAB_PATCH;
}

UpdateCheck::UpdateCheck(std::filesystem::path file) : file_(std::move(file)) {
    std::istringstream in(read_file(file_));
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("check=", 0) == 0) on_ = line.compare(6, std::string::npos, "0") != 0;
        else if (line.rfind("last=", 0) == 0) last_ = std::atoll(line.c_str() + 5);
        else if (line.rfind("latest=", 0) == 0) latest_ = line.substr(7);
    }
    const long long now = std::time(nullptr);
    if (!on_ || now - last_ < UPDATE_EVERY_S) return;
    thread_ = std::thread([this, now] {
        const std::string v = newest_version(fetch(RELEASES_API));
        if (v.empty()) return; // offline, or no release yet: ask again on the next start
        std::lock_guard<std::mutex> lock(mutex_);
        latest_ = v;
        last_ = now;
        save();
    });
}

UpdateCheck::~UpdateCheck() {
    if (thread_.joinable()) thread_.join();
}

std::string UpdateCheck::available() {
    std::lock_guard<std::mutex> lock(mutex_);
    return on_ && newer_than_this(latest_) ? latest_ : "";
}

bool UpdateCheck::on() {
    std::lock_guard<std::mutex> lock(mutex_);
    return on_;
}

void UpdateCheck::set_on(bool on) {
    std::lock_guard<std::mutex> lock(mutex_);
    on_ = on;
    save();
}

/// Writes the state file; the caller holds the mutex.
void UpdateCheck::save() {
    write_file(file_, "check=" + std::to_string(on_ ? 1 : 0) + "\nlast=" + std::to_string(last_) + "\nlatest=" + latest_ + "\n");
}

} // namespace spidola::lab
