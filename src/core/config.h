#pragma once

#include "core/item.h"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace launcher {

enum class GlassSetting { fixed, none };
enum class AppearanceSetting { automatic, light, dark };
enum class DisplaySetting { main, pointer, activeWindow };
enum class DensitySetting { compact, normal, large };
// When the preview opens: by its key only, by itself in lists that have something to show, or at once.
enum class PreviewSetting { key, automatic, always };

// As config.lua writes them.
constexpr const char* nameOf(AppearanceSetting value) {
    return value == AppearanceSetting::light ? "light" : value == AppearanceSetting::dark ? "dark" : "auto";
}
constexpr const char* nameOf(DensitySetting value) {
    return value == DensitySetting::compact ? "compact" : value == DensitySetting::large ? "large" : "normal";
}
constexpr const char* nameOf(PreviewSetting value) {
    return value == PreviewSetting::key ? "key" : value == PreviewSetting::always ? "always" : "auto";
}
constexpr const char* nameOf(DisplaySetting value) {
    return value == DisplaySetting::pointer ? "pointer" : value == DisplaySetting::activeWindow ? "active" : "main";
}

// What a key in the panel can do, and what the owner reads for it.
struct PanelCommand {
    std::string_view name, title;
};
inline constexpr PanelCommand panelCommands[] = {{"choose", "Open"}, {"actions", "Actions"},
    {"complete", "Complete, or Actions"}, {"back", "Back"}, {"leave", "Back, or Close"}, {"close", "Close"},
    {"down", "Down"}, {"up", "Up, or What Was Typed Before"}, {"page down", "Page Down"}, {"page up", "Page Up"},
    {"recall", "What Was Typed Before"}, {"preview", "Preview"}, {"refresh", "Refresh"}, {"mark", "Mark a File"}, {"tasks", "What Is Going On"}, {"settings", "Settings"},
    {"open 1", "Open Row 1"}, {"open 2", "Open Row 2"}, {"open 3", "Open Row 3"}, {"open 4", "Open Row 4"},
    {"open 5", "Open Row 5"}, {"open 6", "Open Row 6"}, {"open 7", "Open Row 7"}, {"open 8", "Open Row 8"},
    {"open 9", "Open Row 9"}};

// A key and what it does: one of the panelCommands, "query " and what to put into the field, "run " and the title of an
// item or program, or "action " and the title of an action of the selected row. Empty for nothing at all.
struct UsualKey {
    std::string_view shortcut, use;
};
// Every key of the panel; the owner's own come before these. J, K, N and P as in a shell and in Vim, without leaving
// the letters. Left, right and backspace belong to the text as long as the cursor can go there.
inline constexpr UsualKey usualKeys[] = {{"enter", "choose"}, {"escape", "leave"}, {"tab", "complete"},
    {"right", "actions"}, {"left", "back"}, {"backspace", "back"}, {"down", "down"}, {"up", "up"},
    {"pagedown", "page down"}, {"pageup", "page up"}, {"ctrl+j", "down"}, {"ctrl+n", "down"}, {"ctrl+k", "up"},
    {"ctrl+p", "up"}, {"f1", "preview"}, {"ctrl+y", "preview"}, {"ctrl+space", "mark"}, {"ctrl+t", "tasks"}, {"ctrl+r", "refresh"},
    {"ctrl+enter", "refresh"}, {"ctrl+,", "settings"},
    {"ctrl+1", "open 1"}, {"ctrl+2", "open 2"}, {"ctrl+3", "open 3"}, {"ctrl+4", "open 4"}, {"ctrl+5", "open 5"},
    {"ctrl+6", "open 6"}, {"ctrl+7", "open 7"}, {"ctrl+8", "open 8"}, {"ctrl+9", "open 9"}};
// Those of the launcher's own actions of a row, which come before the ones above. Extensions give theirs with the row.
inline constexpr UsualKey usualActionKeys[] = {{"ctrl+enter", "action Open Another"},
    {"ctrl+shift+enter", "action Run as Administrator"}, {"ctrl+o", "action Show in Folder"},
    {"ctrl+shift+c", "action Copy Path"}, {"ctrl+shift+c", "action Copy Address"}, {"ctrl+w", "action Close Window"},
    {"ctrl+p", "action Keep on Top"}};

struct Alias {
    std::string text;
    // An address, a file, or the title of something in the index.
    std::string target;
    // What to call an address or file; the target itself when empty.
    std::string title;
    bool operator==(const Alias&) const = default;
};

// What the settings window has changed: names and values as in config.lua, "extension:emoji" with "false",
// "option:ask:model" with its value as JSON, "alias:vs" with its target, and "key:ctrl+l" or "hotkey:alt+v" with its use.
using Choices = std::map<std::string, std::string>;

// What an extension's setting is: nothing, a switch, a number, a text or several.
using OptionValue = std::variant<std::monostate, bool, double, std::string, std::vector<std::string>>;

struct Config {
    std::string hotkey = "alt+space";
    int results = 8;
    GlassSetting glass = GlassSetting::fixed;
    std::string font; // a family; empty for the system's
    // Colors, "#rrggbb" or "#rrggbbaa"; empty for the usual ones. Glass has only the tint and the highlighted row's; the
    // others are for the panel without it.
    std::string tint, highlight, highlightText, background, text, secondaryText, border;
    AppearanceSetting appearance = AppearanceSetting::automatic;
    PreviewSetting preview = PreviewSetting::automatic;
    bool previewFiles = true; // for which lists it opens by itself: those of files and folders,
    bool previewText = false; // and those with a text or picture of their own
    bool animations = true;
    bool updates = true;   // looks for a newer version, once a day at most and only when the panel opens
    DisplaySetting display = DisplaySetting::main;
    int position = 20; // of the panel's top, in hundredths of the display's height from above
    int width = 680;
    DensitySetting density = DensitySetting::normal;
    int radius = 14;       // of the highlighted row; the panel's own follows from it
    int blur = 0;          // of what is behind the panel without glass, in points; 0 for a plain background
    int remember = 0;      // for how many seconds after closing the query is still there
    std::string editor;    // a program; empty for the one Windows opens .lua files with
    // The owner's own shortcuts with their uses, as above: everywhere in Windows ("query " and "run " only), and in the panel.
    std::map<std::string, std::string> hotkeys;
    std::map<std::string, std::string> keys;
    std::vector<Alias> aliases;
    std::set<std::string> written; // the settings that config.lua gives, by name; "extension:emoji", "option:ask:model" or "key:f1" for one of those
    std::map<std::string, std::string> extensions; // what each is given, as JSON; "false" for one that is off

    // What is wrong in the file, for the owner to read. The settings it concerns keep their defaults.
    std::vector<std::string> problems;
};

struct ColorSetting {
    const char* name;
    std::string Config::*color;
};
inline constexpr ColorSetting colorSettings[] = {{"tint", &Config::tint}, {"highlight", &Config::highlight},
    {"highlightText", &Config::highlightText}, {"background", &Config::background}, {"text", &Config::text},
    {"secondaryText", &Config::secondaryText}, {"border", &Config::border}};

// Gives the aliases to their items, and adds items for addresses and files. Returns what could not be found.
std::vector<std::string> applyAliases(std::vector<Item>& items, const std::vector<Alias>& aliases);

} // namespace launcher
