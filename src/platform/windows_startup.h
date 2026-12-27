#pragma once

namespace launcher {

// Whether Windows starts this launcher when the user signs in.
bool startsWithWindows();
bool setStartsWithWindows(bool starts);

// What is started here begins in the user's folder, instead of where the launcher happened to be started from.
void workInHomeFolder();

} // namespace launcher
