#pragma once

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

namespace launcher {

// What Windows' settings list as installed.
struct InstalledApp {
    std::string id; // for uninstallApp; of a Windows app its package's full name
    std::string title;
    std::string version;
    std::string publisher;
    std::string folder;  // empty when it is not known
    std::string icon;    // whose icon is its own: a file, or "shell:AppsFolder\..."
    std::string command; // that uninstalls it; empty for a Windows app
    uint64_t size = 0;   // in bytes; 0 when it is not known
    int64_t time = 0;    // when it was installed or updated, in seconds since 1970; 0 when it is not known
    bool package = false;
};

// Not all of them when it is stopped.
std::vector<InstalledApp> installedApps(std::stop_token stop = {});

// Starts the program's own uninstaller, which goes on by itself. Not for a Windows app.
bool uninstallApp(const std::string& id);

// The program and the rest of a command line, which often has a path with spaces and no quotes.
struct SplitCommand {
    std::wstring program, arguments;
};
SplitCommand splitCommand(std::wstring_view command);

} // namespace launcher
