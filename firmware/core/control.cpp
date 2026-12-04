// SPDX-License-Identifier: GPL-3.0-or-later
// The USB control protocol: hello, list, get, save, load, delete; every reply ends with "ok" or "error <why>".
#include "core/control.h"
#include <cstdlib>

namespace spidola {

/// Collects lines; after "save" the next bytes are the preset text, counted, not split into lines.
void Control::feed(const char* data, std::size_t n, std::string& out) {
    for (std::size_t i = 0; i < n; ++i) {
        const char c = data[i];
        if (want_ > 0) {
            body_ += c;
            if (--want_ == 0) finish_save(out);
        } else if (c == '\n') {
            if (!line_.empty() && line_.back() == '\r') line_.pop_back();
            command(line_, out);
            line_.clear();
        } else if (line_.size() < 256) {
            line_ += c;
        }
    }
}

/// Saves the received text; a bad name is reported only now, so its text is never read as commands.
void Control::finish_save(std::string& out) {
    if (!valid_preset_name(name_)) out += "error bad name\n";
    else out += store_.write(name_, body_) ? "ok\n" : "error cannot save\n";
}

/// The word before the first space is the command; the rest is its argument (a name may hold spaces).
void Control::command(const std::string& line, std::string& out) {
    const std::size_t sp = line.find(' ');
    const std::string cmd = line.substr(0, sp), arg = sp == std::string::npos ? "" : line.substr(sp + 1);
    std::string text;
    if (cmd == "hello") {
        out += "spidola " + std::to_string(PROTOCOL_VERSION) + "\nok\n";
    } else if (cmd == "list") {
        for (const std::string& name : store_.names()) out += name + "\n";
        out += "ok\n";
    } else if (cmd == "get") {
        if (store_.read(arg, text)) out += "text " + std::to_string(text.size()) + "\n" + text + "ok\n";
        else out += "error no such preset\n";
    } else if (cmd == "save") { // save <bytes> <name>, then the text
        const std::size_t sp2 = arg.find(' ');
        const long bytes = std::strtol(arg.c_str(), nullptr, 10);
        name_ = sp2 == std::string::npos ? "" : arg.substr(sp2 + 1);
        if (bytes < 0 || std::size_t(bytes) > PRESET_MAX_BYTES) {
            out += "error bad size\n"; // the text cannot be told from commands now; the computer must resend
        } else {
            body_.clear();
            want_ = std::size_t(bytes);
            if (want_ == 0) finish_save(out);
        }
    } else if (cmd == "load") {
        if (!store_.read(arg, text)) {
            out += "error no such preset\n";
        } else {
            const std::string err = load_(user_, text);
            out += err.empty() ? "ok\n" : "error " + err + "\n";
        }
    } else if (cmd == "delete") {
        out += store_.remove(arg) ? "ok\n" : "error no such preset\n";
    } else if (!cmd.empty()) {
        out += "error unknown command\n";
    }
}

} // namespace spidola
