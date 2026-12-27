#include "core/shown_text.h"

#include <algorithm>
#include <vector>

namespace launcher {
namespace {

constexpr size_t longestLine = 800; // more than the widest panel shows in all its lines
constexpr std::string_view blanks = " \t\r\n\v\f";

std::string shownLine(std::string_view line) {
    line = line.substr(0, line.find_last_not_of(blanks) + 1);
    if (line.size() > longestLine) {
        size_t end = longestLine;
        while (end && (static_cast<unsigned char>(line[end]) & 0xC0) == 0x80)
            --end; // not within a letter
        line = line.substr(0, end);
    }
    std::string shown;
    for (const char c : line)
        c == '\t' ? shown.append(4, ' ') : shown.append(1, c);
    return shown;
}

} // namespace

std::string shownText(std::string_view text, size_t lines) {
    text = text.substr(0, text.find_last_not_of(blanks) + 1);
    const size_t first = text.find_first_not_of(blanks);
    if (first == std::string_view::npos)
        return "";
    // The first line keeps its indentation for now, to compare it with the others.
    if (const size_t before = text.substr(0, first).find_last_of("\r\n"); before != std::string_view::npos)
        text.remove_prefix(before + 1);
    std::vector<std::string> shown;
    size_t indentation = longestLine;
    while (shown.size() <= lines && !text.empty()) {
        const size_t end = std::min(text.find_first_of("\r\n"), text.size());
        shown.push_back(shownLine(text.substr(0, end)));
        if (!shown.back().empty())
            indentation = std::min(indentation, shown.back().find_first_not_of(' '));
        text.remove_prefix(std::min(end + (text.substr(end).starts_with("\r\n") ? 2 : 1), text.size()));
    }
    std::string all;
    for (const std::string& line : shown) {
        if (&line != &shown.front())
            all += '\n';
        all += line.substr(std::min(indentation, line.size()));
    }
    return all;
}

} // namespace launcher
