// SPDX-License-Identifier: GPL-3.0-or-later
// What a bug report says about the computer, read from the system's own files (Linux), registry (Windows) or sysctl (macOS).
#include "sim/lab/report.h"
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#else
#include <cerrno>
#include <gnu/libc-version.h>
#include <sys/utsname.h>
#endif

namespace spidola::lab {
namespace {

constexpr const char* PASTE_HERE = "**Click here, press Ctrl+V (Cmd+V on a Mac) to paste the full report, then press Create.**\n\n\n\n";

#ifdef _WIN32
/// A text value under HKEY_LOCAL_MACHINE; "?" if it is missing.
std::string registry(const char* key, const char* name) {
    char text[256] = "";
    DWORD size = sizeof text;
    return RegGetValueA(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : "?";
}
#elif defined(__APPLE__)
/// A text value from sysctl; "?" if it is missing.
std::string sysctl_text(const char* name) {
    char text[256] = "";
    std::size_t size = sizeof text - 1;
    return sysctlbyname(name, text, &size, nullptr, 0) == 0 ? text : "?";
}
#else
namespace fs = std::filesystem;

/// The rest of the first line in `file` that starts with `key`, without spaces, colons and quotes around it; "" if there is none.
std::string value(const char* file, const std::string& key) {
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind(key, 0) != 0) continue;
        const std::size_t a = line.find_first_not_of(" \t:\"", key.size()), b = line.find_last_not_of(" \t\"");
        return a == std::string::npos || b < a ? "" : line.substr(a, b - a + 1);
    }
    return "";
}

/// An environment variable; "-" if it is not set.
std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v != nullptr && *v ? v : "-";
}

/// The sound servers that run now, by program name.
std::string sound_servers() {
    static const std::set<std::string> KNOWN = {"pipewire", "pipewire-pulse", "wireplumber", "pipewire-media-", "pulseaudio", "jackd", "jackdbus"}; // Linux keeps 15 letters
    std::set<std::string> found;
    std::error_code ec;
    for (fs::directory_iterator it("/proc", ec), end; !ec && it != end; it.increment(ec)) {
        std::string name;
        std::ifstream in(it->path() / "comm");
        if (std::getline(in, name) && KNOWN.count(name) != 0) found.insert(name);
    }
    std::string list;
    for (const std::string& n : found) list += (list.empty() ? "" : ", ") + n;
    return list.empty() ? "none found" : list;
}

/// Every JACK library in the usual places and the file behind it: JACK2's or PipeWire's.
std::string jack_libraries() {
    std::string list;
    for (const char* dir : {"/usr/lib64", "/usr/lib/x86_64-linux-gnu", "/usr/lib", "/usr/local/lib"})
        for (const char* sub : {"", "/pipewire-0.3/jack"}) {
            const fs::path p = fs::path(std::string(dir) + sub) / "libjack.so.0";
            std::error_code ec;
            const fs::path real = fs::canonical(p, ec);
            if (!ec) list += "\n  " + p.string() + (real == p ? "" : " -> " + real.string());
        }
    return list.empty() ? " none found" : list;
}
#endif

/// Percent-encodes text for a web address.
std::string encoded(const std::string& text) {
    static constexpr char HEX[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_') out += char(c);
        else out += {'%', HEX[c >> 4], HEX[c & 15]};
    }
    return out;
}

/// The first `n` bytes of UTF-8 text, less if that would cut a letter in half.
std::string start_of(const std::string& text, std::size_t n) {
    if (n >= text.size()) return text;
    while (n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
    return text.substr(0, n);
}

} // namespace

std::string os_name() {
#ifdef _WIN32
    const char* key = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    const std::string build = registry(key, "CurrentBuildNumber");
    std::string name = registry(key, "ProductName");
    if (std::atoi(build.c_str()) >= 22000 && name.rfind("Windows 10", 0) == 0) name.replace(0, 10, "Windows 11"); // Windows 11 still calls itself 10 here
    return name + " " + registry(key, "DisplayVersion") + ", build " + build;
#elif defined(__APPLE__)
    return "macOS " + sysctl_text("kern.osproductversion") + " (" + sysctl_text("kern.osversion") + ")";
#else
    const char* file = fs::exists("/run/host/os-release") ? "/run/host/os-release" : "/etc/os-release"; // the first: seen from inside a Flatpak
    const std::string name = value(file, "PRETTY_NAME="), like = value(file, "ID_LIKE="), base = value(file, "UBUNTU_CODENAME=");
    utsname u{};
    uname(&u);
    return (name.empty() ? "Linux" : name) + (like.empty() ? "" : " (based on " + like + (base.empty() ? "" : ", " + base) + ")") + ", kernel " + u.release + " " + u.machine;
#endif
}

std::string computer_words() {
    std::ostringstream r;
    std::string cpu;
    std::uint64_t memory = 0; // bytes
#ifdef _WIN32
    cpu = registry("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString");
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) memory = m.ullTotalPhys;
#elif defined(__APPLE__)
    cpu = sysctl_text("machdep.cpu.brand_string") + ", " + sysctl_text("hw.model");
    std::size_t size = sizeof memory;
    sysctlbyname("hw.memsize", &memory, &size, nullptr, 0);
#else
    cpu = value("/proc/cpuinfo", "model name");
    memory = std::strtoull(value("/proc/meminfo", "MemTotal").c_str(), nullptr, 10) * 1024;
#endif
    r << "system: " << os_name() << "\nprocessor: " << cpu << ", " << std::thread::hardware_concurrency() << " threads, " << (memory >> 20) << " MB memory\n";
#ifdef _WIN32
    r << "ASIO drivers installed:";
    HKEY asio = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\ASIO", 0, KEY_READ, &asio) == ERROR_SUCCESS) {
        char name[256];
        for (DWORD i = 0, size = sizeof name; RegEnumKeyExA(asio, i, name, &size, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; ++i, size = sizeof name)
            r << " [" << name << "]";
        RegCloseKey(asio);
    }
    r << "\n";
#elif defined(__APPLE__)
    int translated = 0;
    size = sizeof translated;
    if (sysctlbyname("sysctl.proc_translated", &translated, &size, nullptr, 0) == 0 && translated == 1) r << "runs through Rosetta\n";
#else
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    std::error_code ec;
    std::ifstream cards("/proc/asound/cards");
    r << "program: " << program_invocation_short_name << ", C library " << gnu_get_libc_version() << "\n"
      << "desktop: " << env("XDG_CURRENT_DESKTOP") << ", session " << env("XDG_SESSION_TYPE") << ", language " << env("LANG") << "\n"
      << "started inside: Flatpak " << env("FLATPAK_ID") << ", Snap " << env("SNAP_NAME") << "\n"
      << "sound servers running: " << sound_servers() << "\n"
      << "PipeWire's socket: " << (runtime != nullptr && fs::exists(fs::path(runtime) / "pipewire-0", ec) ? "there" : "missing") << ", LD_LIBRARY_PATH " << env("LD_LIBRARY_PATH") << "\n"
      << "JACK libraries:" << jack_libraries() << "\n"
      << "sound cards:\n";
    for (std::string line; std::getline(cards, line);) r << line << "\n";
#endif
    return r.str();
}

std::string issue_url(const std::string& title, const std::string& report) {
    const std::string start = std::string(NEW_ISSUE_PAGE) + "?title=" + encoded(start_of(title, 80)) + "&body=" + encoded(PASTE_HERE);
    std::size_t n = report.size();
    std::string body;
    do body = encoded("The start of the report:\n```\n" + start_of(report, n) + "\n```\n"), n = n * 9 / 10;
    while (start.size() + body.size() > REPORT_URL_MAX && n > 0);
    return start + body;
}

} // namespace spidola::lab
