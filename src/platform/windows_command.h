#pragma once

#include "core/command_line.h"

#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// How a glint.exe started by another program reaches the running one, which hears it in windows_shortcut.cpp.
struct Handover {
    static const wchar_t* const className; // of the window that receives
    static constexpr unsigned showMessage = 0x8001;         // WM_APP + 1
    static constexpr unsigned long long request = 0x676C6E75; // of WM_COPYDATA: the task, then its text in UTF-8
    static constexpr size_t longestText = 64 * 1024;
    // Back to the window that asked, if it gave one: an Answer, and a number with it.
    static constexpr unsigned answerMessage = 0x8001;
};

enum class Answer { done, cancelled, unknown, failed };

// The arguments without the program's name.
std::vector<std::string> argumentsOf(const std::wstring& commandLine);

// True for the only launcher of this user, which then does the task itself. Otherwise the one that runs has got it, and
// this one should end.
bool isOnlyLauncher(const CommandLine& line);

// Has the running Glint do it, or starts one for it, and waits until it has. Says on the standard error what went wrong.
// Returns the exit code.
int runInLauncher(const std::string& name);

// To the standard output or error, or the console of the program that started this one: Glint has none.
void say(std::string_view text, bool error = false);

} // namespace launcher
