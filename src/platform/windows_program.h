#pragma once

#include <functional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

struct ProgramCall {
    std::string program; // a path, or a name to look for as in a command line
    std::vector<std::string> arguments;
    std::string input;
    std::string folder; // to run in; the user's when empty
    // It writes to a terminal, which nobody sees: some programs tell their progress only there. What it writes comes as
    // TerminalText gives it, errors too. Its input does not end by itself.
    bool terminal = false;
};

struct ProgramResult {
    bool started = false;
    int code = 0;
    std::string output; // empty when lines were taken
    std::string errors;
};

// Arguments in one line, as programs take them apart again.
std::string commandLine(const std::vector<std::string>& arguments);

// Runs a program without a window and waits for it. With a function for lines, each line of its output goes there as it
// comes, on this thread or another, one at a time. Stopping ends the program and everything it started.
ProgramResult runForOutput(
    const ProgramCall& call, std::stop_token stop, const std::function<void(std::string)>& line = {});

} // namespace launcher
