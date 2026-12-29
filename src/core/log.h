#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// What went wrong and what extensions print, for the settings window's page and a file. From any thread.
namespace launcher::log {

enum class Level : uint8_t { debug, info, warning, error };

struct Line {
    uint64_t id = 0; // rises
    Level level = Level::info;
    std::string text; // "12:30:05.123 error [shell] what", also over several lines
    bool operator==(const Line&) const = default;
};

// Goes on in this file from now on. One that has become large is kept beside it once, as .old.
void open(const std::filesystem::path& file);
void close();
// The file, or empty without one.
std::filesystem::path path();

// The area is the part it comes from: an extension's name, "config.lua", "open", "aui".
void write(Level level, std::string_view area, std::string_view text);

// The latest of this run, the newest last.
std::vector<Line> lines();
// The warnings and errors among them, each once however often it came, for somebody else to read.
std::string problems();

// Is called after each line, on the thread that wrote it. Empty for nothing.
void onWrite(std::function<void()> function);

} // namespace launcher::log
