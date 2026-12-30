#pragma once

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

namespace launcher {

// Something that starts with Windows, and where that is written.
struct StartupEntry {
    enum class Kind { registry, once, policy, folder, task, package };
    Kind kind = Kind::registry;
    std::string name;
    std::string place;   // the registry key, the file in the startup folder, the task's path, or the key of a Windows app
    std::string command; // as it is written there; empty when a task starts no program
    std::string program; // of the command, a whole path where it is known
    std::string icon;    // whose icon is its own
    bool everyone = false;
    bool on = true;
    int64_t since = 0; // switched off in Windows at this time, in seconds since 1970; 0 when it is not known
    // The key and value where Windows keeps whether it is on. Empty for a task, and for what cannot be switched.
    std::string stateKey, stateValue;
    bool missing = false; // the program is gone
    std::string description, publisher, version;
    // Of a task.
    std::string trigger;
    bool elevated = false;
    int64_t lastRun = 0;
    uint32_t lastResult = 0;
};

// Without the tasks of Windows itself. Not all of them when it is stopped.
std::vector<StartupEntry> startupEntries(std::stop_token stop = {});

} // namespace launcher
