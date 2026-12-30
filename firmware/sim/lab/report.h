// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's part of a bug report, and the web address that starts one on GitHub.
#pragma once
#include <string>

namespace spidola::lab {

constexpr const char* NEW_ISSUE_PAGE = "https://github.com/martinscaune/Spidola/issues/new";
constexpr std::size_t REPORT_URL_MAX = 1900; // characters: Windows documents 2083 as the longest address

/// The operating system in one line, e.g. "Linux Mint 22.1 (based on ubuntu debian, noble), kernel 6.8.0-51-generic x86_64".
std::string os_name();
/// The computer for a bug report: system, processor, memory, desktop, sound hardware and what carries sound. No names of
/// the user or the computer.
std::string computer_words();
/// GitHub's page for a new issue with the title and the start of the report filled in, as much as fits in the address.
std::string issue_url(const std::string& title, const std::string& report);

} // namespace spidola::lab
