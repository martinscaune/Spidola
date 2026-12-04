// SPDX-License-Identifier: GPL-3.0-or-later
// Serial port access for the control protocol: POSIX termios on Linux and macOS, the Win32 API on Windows.
#include "sim/lab/pedal_link.h"
#include <chrono>
#include <filesystem>
#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace spidola::lab {

namespace {
constexpr int HELLO_MS = 400;  // ms: how long a port may take to answer "hello"
constexpr int REPLY_MS = 2000; // ms: how long the pedal may take to save to flash and load a preset

/// One open serial port, raw bytes in and out.
class Port {
public:
    /// Opens `path` raw; check ok().
    explicit Port(const std::string& path) {
#if defined(_WIN32)
        h_ = CreateFileA(("\\\\.\\" + path).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h_ == INVALID_HANDLE_VALUE) return;
        DCB dcb{};
        dcb.DCBlength = sizeof dcb;
        GetCommState(h_, &dcb);
        dcb.BaudRate = CBR_115200; // ignored by USB serial; set for completeness
        dcb.ByteSize = 8, dcb.Parity = NOPARITY, dcb.StopBits = ONESTOPBIT, dcb.fBinary = TRUE;
        SetCommState(h_, &dcb);
#else
        fd_ = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd_ < 0) return;
        termios t{};
        tcgetattr(fd_, &t);
        cfmakeraw(&t);
        tcsetattr(fd_, TCSANOW, &t);
#endif
    }
    ~Port() {
#if defined(_WIN32)
        if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
#else
        if (fd_ >= 0) ::close(fd_);
#endif
    }
    Port(const Port&) = delete;
    Port& operator=(const Port&) = delete;

    /// True if the port is open.
    bool ok() const {
#if defined(_WIN32)
        return h_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }
    /// Writes all of `s`; false on an error.
    bool write(const std::string& s) {
        std::size_t done = 0;
        while (done < s.size()) {
#if defined(_WIN32)
            DWORD n = 0;
            if (!WriteFile(h_, s.data() + done, DWORD(s.size() - done), &n, nullptr)) return false;
#else
            pollfd p{fd_, POLLOUT, 0};
            if (poll(&p, 1, REPLY_MS) <= 0) return false;
            const ssize_t n = ::write(fd_, s.data() + done, s.size() - done);
            if (n < 0) return false;
#endif
            done += std::size_t(n);
        }
        return true;
    }
    /// Reads until a line "ok" or "error …" ends the reply, or `ms` pass; returns everything read.
    std::string reply(int ms) {
        std::string in;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < until) {
            char buf[256];
            long n = 0;
#if defined(_WIN32)
            COMMTIMEOUTS to{};
            to.ReadIntervalTimeout = MAXDWORD, to.ReadTotalTimeoutMultiplier = MAXDWORD, to.ReadTotalTimeoutConstant = 50;
            SetCommTimeouts(h_, &to);
            DWORD got = 0;
            if (!ReadFile(h_, buf, sizeof buf, &got, nullptr)) break;
            n = long(got);
#else
            pollfd p{fd_, POLLIN, 0};
            if (poll(&p, 1, 50) < 0) break;
            if (p.revents & POLLIN) n = long(::read(fd_, buf, sizeof buf));
            if (n < 0) break;
#endif
            in.append(buf, std::size_t(n));
            const std::size_t last = in.rfind('\n', in.empty() ? 0 : in.size() - 2);
            const std::string tail = in.substr(last == std::string::npos ? 0 : last + 1);
            if (!in.empty() && in.back() == '\n' && (tail == "ok\n" || tail.rfind("error", 0) == 0)) break;
        }
        return in;
    }

private:
#if defined(_WIN32)
    HANDLE h_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

/// The reply's last line without "error ", or "" for "ok".
std::string verdict(const std::string& reply) {
    if (reply.size() >= 3 && reply.compare(reply.size() - 3, 3, "ok\n") == 0) return "";
    const std::size_t e = reply.rfind("error ");
    return e == std::string::npos ? "the pedal did not answer" : reply.substr(e + 6, reply.size() - e - 7);
}
} // namespace

/// Ports by name, per system; "hello" decides.
std::vector<std::string> pedal_candidates() {
    std::vector<std::string> list;
#if defined(_WIN32)
    char target[512];
    for (int i = 1; i <= 64; ++i) { // the USB serial driver (usbser.sys) names its devices \Device\USBSER000…
        const std::string com = "COM" + std::to_string(i);
        if (QueryDosDeviceA(com.c_str(), target, sizeof target) != 0 && std::string(target).find("USBSER") != std::string::npos) list.push_back(com);
    }
#else
    std::error_code ec;
#if defined(__APPLE__)
    for (const auto& f : std::filesystem::directory_iterator("/dev", ec))
        if (f.path().filename().string().rfind("cu.usbmodem", 0) == 0) list.push_back(f.path().string());
#else
    for (const auto& f : std::filesystem::directory_iterator("/dev/serial/by-id", ec))
        if (f.path().filename().string().find("Spidola") != std::string::npos) list.push_back(f.path().string());
#endif
#endif
    return list;
}

/// Asks each candidate "hello".
std::string find_pedal() {
    for (const std::string& path : pedal_candidates()) {
        Port p(path);
        if (p.ok() && p.write("hello\n") && p.reply(HELLO_MS).rfind("spidola ", 0) == 0) return path;
    }
    return "";
}

/// "save <bytes> <name>", the text, then "load <name>".
std::string send_preset(const std::string& port, const std::string& name, const std::string& text) {
    Port p(port);
    if (!p.ok()) return "cannot open " + port;
    if (!p.write("save " + std::to_string(text.size()) + " " + name + "\n" + text)) return "cannot write to " + port;
    if (const std::string err = verdict(p.reply(REPLY_MS)); !err.empty()) return err;
    if (!p.write("load " + name + "\n")) return "cannot write to " + port;
    return verdict(p.reply(REPLY_MS));
}

} // namespace spidola::lab
