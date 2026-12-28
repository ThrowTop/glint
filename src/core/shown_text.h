#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace launcher {

// A text as a row shows it: without the blank lines around it and the indentation that all its lines have. One line more
// than asked for when there are more, so that whoever draws it can see that and end in dots.
std::string shownText(std::string_view text, size_t lines);

// What a program writes to a terminal, without what only a terminal understands. It comes in parts, cut anywhere. The progress
// that it tells the taskbar is a line of its own: an escape character and a number from 0 to 100.
class TerminalText {
public:
    std::string take(std::string_view part);

private:
    enum class State { text, escape, control, command, ending } state_ = State::text;
    std::string command_;
    std::string progress_; // the last one
};

} // namespace launcher
