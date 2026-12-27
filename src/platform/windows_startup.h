#pragma once

namespace launcher {

// Whether Windows starts this launcher when the user signs in.
bool startsWithWindows();
bool setStartsWithWindows(bool starts);

// What is started here begins in the user's folder, instead of where the launcher happened to be started from.
void workInHomeFolder();

// Starts this launcher once more, with the environment as Windows has it now, such as another PATH. The new one waits for
// this one to end, which is for the caller to do. False when it could not be started.
bool startAgain();
// At the beginning of the new one: waits for the one before, and ends it when it does not by itself. False otherwise.
bool waitForTheOneBefore();

} // namespace launcher
