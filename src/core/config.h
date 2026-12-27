#pragma once

#include "core/item.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace launcher {

enum class GlassSetting { fixed, none };
enum class AppearanceSetting { automatic, light, dark };
enum class DisplaySetting { main, pointer, activeWindow };

// As config.lua writes them.
constexpr const char* nameOf(AppearanceSetting value) {
    return value == AppearanceSetting::light ? "light" : value == AppearanceSetting::dark ? "dark" : "auto";
}
constexpr const char* nameOf(DisplaySetting value) {
    return value == DisplaySetting::pointer ? "pointer" : value == DisplaySetting::activeWindow ? "active" : "main";
}

struct Alias {
    std::string text;
    // An address, a file, or the title of something in the index.
    std::string target;
    // What to call an address or file; the target itself when empty.
    std::string title;
    bool operator==(const Alias&) const = default;
};

// What the settings window has changed: names and values as in config.lua, "extension:emoji" with "false",
// and "alias:vs" with its target.
using Choices = std::map<std::string, std::string>;

struct Config {
    std::string hotkey = "alt+space";
    int results = 8;
    GlassSetting glass = GlassSetting::fixed;
    std::string font; // a family; empty for the system's
    AppearanceSetting appearance = AppearanceSetting::automatic;
    bool preview = false; // shown from the start
    DisplaySetting display = DisplaySetting::main;
    std::vector<Alias> aliases;
    std::set<std::string> written; // the settings that config.lua gives, by name; "extension:emoji" for one of those
    std::map<std::string, std::string> extensions; // what each is given, as JSON; "false" for one that is off

    // What is wrong in the file, for the owner to read. The settings it concerns keep their defaults.
    std::vector<std::string> problems;
};

// Gives the aliases to their items, and adds items for addresses and files. Returns what could not be found.
std::vector<std::string> applyAliases(std::vector<Item>& items, const std::vector<Alias>& aliases);

} // namespace launcher
