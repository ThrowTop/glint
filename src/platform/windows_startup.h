#pragma once

#include <string>
#include <string_view>

namespace launcher {

// Whether Windows starts this launcher when the user signs in.
bool startsWithWindows();
bool setStartsWithWindows(bool starts);

// What is started here begins in the user's folder, instead of where the launcher happened to be started from.
void workInHomeFolder();

// Starts a program that goes on when this one ends, with the environment as Windows has it now. The line begins with its path.
bool startProgram(std::wstring line);
// Starts this launcher once more, with the environment as Windows has it now, such as another PATH. False when it could
// not be started.
bool startLauncher(std::wstring_view arguments);
// The same to take the place of this one, which it waits for. Ending this one is for the caller to do.
bool startAgain();
// At the beginning of the new one: waits for the one before, and ends it when it does not by itself.
void waitForTheOneBefore(unsigned long process);

} // namespace launcher
