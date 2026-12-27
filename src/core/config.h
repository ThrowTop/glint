#pragma once

#include "core/item.h"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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

// What a key in the panel can do.
inline constexpr std::string_view panelCommands[] = {"down", "up", "page down", "page up", "actions", "back", "close",
    "complete", "preview", "settings", "open 1", "open 2", "open 3", "open 4", "open 5", "open 6", "open 7", "open 8",
    "open 9"};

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
    std::string tint; // of the glass, "#rrggbb"; empty for none
    AppearanceSetting appearance = AppearanceSetting::automatic;
    bool preview = false; // shown from the start
    DisplaySetting display = DisplaySetting::main;
    // More shortcuts everywhere in Windows, and what each puts into the field.
    std::vector<std::pair<std::string, std::string>> hotkeys;
    // Keys in the panel, each with the name of a command, or "query " and what to put into the field.
    std::map<std::string, std::string> keys;
    std::vector<Alias> aliases;
    std::set<std::string> written; // the settings that config.lua gives, by name; "extension:emoji" for one of those
    std::map<std::string, std::string> extensions; // what each is given, as JSON; "false" for one that is off

    // What is wrong in the file, for the owner to read. The settings it concerns keep their defaults.
    std::vector<std::string> problems;
};

// Gives the aliases to their items, and adds items for addresses and files. Returns what could not be found.
std::vector<std::string> applyAliases(std::vector<Item>& items, const std::vector<Alias>& aliases);

} // namespace launcher
