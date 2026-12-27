#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// What glint.exe was started for. Also goes to the running one as a byte.
enum class Task : char {
    start = 's', // or, when one runs already, opens its panel
    open = 'o',  // with the text in the field
    toggle = 't',
    run = 'r', // the command of this name, without the panel
    pick = 'p', // from the list on the standard input
    help = 'h',
    wrong = 'w',
};

struct CommandLine {
    Task task = Task::start;
    std::string text;        // the query, the name of the command, or the prompt
    bool json = false, index = false; // of a list: what it is given as, and what is given back
    bool background = false; // started by another glint.exe that has something for it: nothing shows by itself
    unsigned long restarted = 0; // the process before, when this one takes its place
    std::string problem;     // of a wrong one
};

// The arguments without the program's name, in UTF-8.
CommandLine readCommandLine(const std::vector<std::string>& arguments);

// Says how it is used.
extern const std::string_view usage;

// The exit codes of a glint.exe that asks the running one.
enum ExitCode { exitDone = 0, exitCancelled = 1, exitError = 2 };

// Whether a toggle closes the panel, instead of opening it or putting its query in: without a query always when it is open,
// with one only while that is still what is typed, and no page lies on top.
bool toggleCloses(bool shown, std::string_view wanted, std::string_view typed, size_t depth);

} // namespace launcher
