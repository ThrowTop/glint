#include "lua/config_file.h"

#include "core/hotkey.h"
#include "core/store.h"
#include "lua/json.h"
#include "lua/state.h"

#include <algorithm>
#include <format>

namespace launcher {
namespace {

using namespace std::chrono_literals;

constexpr std::string_view ofExtension = "extension:", ofAlias = "alias:";

bool isColor(std::string_view value) {
    return value.size() == 7 && value[0] == '#' &&
           value.substr(1).find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
}

Config& configOf(lua_State* state) { return *static_cast<Config*>(lua_touserdata(state, lua_upvalueindex(1))); }

void readSetting(Config& config, std::string_view name, std::string_view value) {
    bool good = true;
    const bool digits = !value.empty() && value.find_first_not_of("0123456789") == std::string_view::npos;
    const int number = digits ? std::atoi(std::string(value).c_str()) : -1;
    if (name == "hotkey") {
        good = parseHotkey(value).has_value();
        if (good)
            config.hotkey = value;
    } else if (name == "results") {
        good = number >= 1 && number <= 20;
        if (good)
            config.results = number;
    } else if (name == "glass") {
        good = value == "static" || value == "none";
        if (good)
            config.glass = value == "none" ? GlassSetting::none : GlassSetting::fixed;
    } else if (name == "display") {
        good = value == "main" || value == "pointer" || value == "active";
        if (good)
            config.display = value == "main"      ? DisplaySetting::main
                             : value == "pointer" ? DisplaySetting::pointer
                                                  : DisplaySetting::activeWindow;
    } else if (name == "editor") {
        config.editor = value;
    } else if (name == "font") {
        config.font = value;
    } else if (name == "tint") {
        good = value.empty() || isColor(value);
        if (good)
            config.tint = value;
    } else if (name == "highlight") {
        good = value.empty() || isColor(value);
        if (good)
            config.highlight = value;
    } else if (name == "width") {
        good = number >= 480 && number <= 1000;
        if (good)
            config.width = number;
    } else if (name == "radius") {
        good = number >= 0 && number <= 24;
        if (good)
            config.radius = number;
    } else if (name == "remember") {
        good = number >= 0;
        if (good)
            config.remember = number;
    } else if (name == "density") {
        good = value == "compact" || value == "normal" || value == "large";
        if (good)
            config.density = value == "compact" ? DensitySetting::compact
                             : value == "large" ? DensitySetting::large
                                                : DensitySetting::normal;
    } else if (name == "appearance") {
        good = value == "auto" || value == "light" || value == "dark";
        if (good)
            config.appearance = value == "light"  ? AppearanceSetting::light
                                : value == "dark" ? AppearanceSetting::dark
                                                  : AppearanceSetting::automatic;
    } else if (name == "preview") {
        good = value == "true" || value == "false";
        if (good)
            config.preview = value == "true";
    } else {
        config.problems.push_back(std::format("there is no setting \"{}\"", name));
    }
    if (!good)
        config.problems.push_back(std::format("{} cannot be \"{}\"", name, value));
}

int settings(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_settop(state, 1);
    lua_pushnil(state);
    while (lua_next(state, 1)) {
        // A copy of the name, because reading a number as text changes it where it is, which confuses lua_next.
        lua_pushvalue(state, -2);
        const char* const name = lua_tostring(state, -1);
        const char* const value =
            lua_isboolean(state, -2) ? (lua_toboolean(state, -2) ? "true" : "false") : lua_tostring(state, -2);
        readSetting(configOf(state), name ? name : "?", value ? value : luaL_typename(state, -2));
        configOf(state).written.insert(name ? name : "?");
        lua_pop(state, 2);
    }
    return 0;
}

int alias(lua_State* state) {
    const char* const text = luaL_checkstring(state, 1);
    const char* const target = luaL_checkstring(state, 2);
    const char* const title = luaL_optstring(state, 3, "");
    luaL_argcheck(state, *text != 0, 1, "is empty");
    luaL_argcheck(state, *target != 0, 2, "is empty");
    std::vector<Alias>& all = configOf(state).aliases;
    // In place of one from the settings window.
    std::erase_if(all, [&](const Alias& other) { return _stricmp(other.text.c_str(), text) == 0; });
    all.push_back({text, target, title});
    return 0;
}

// In the way the panel names the keys pressed.
std::string plainShortcut(const char* text) {
    std::string plain;
    for (const char* c = text; *c; ++c) {
        if (*c != ' ')
            plain += *c >= 'A' && *c <= 'Z' ? static_cast<char>(*c - 'A' + 'a') : *c;
    }
    return plain;
}

int hotkey(lua_State* state) {
    const char* const shortcut = luaL_checkstring(state, 1);
    luaL_argcheck(state, parseHotkey(shortcut), 1, "is no shortcut");
    if (lua_istable(state, 2)) {
        lua_getfield(state, 2, "run");
        luaL_argcheck(state, lua_isstring(state, -1), 2, "needs the title of what to run");
        configOf(state).hotkeys.push_back({plainShortcut(shortcut), "", lua_tostring(state, -1)});
        return 0;
    }
    const char* const query = luaL_checkstring(state, 2);
    configOf(state).hotkeys.push_back({plainShortcut(shortcut), query, ""});
    return 0;
}

int key(lua_State* state) {
    const char* const shortcut = luaL_checkstring(state, 1);
    if (lua_istable(state, 2)) {
        lua_getfield(state, 2, "query");
        luaL_argcheck(state, lua_isstring(state, -1), 2, "needs a query");
        configOf(state).keys[plainShortcut(shortcut)] = std::string("query ") + lua_tostring(state, -1);
        return 0;
    }
    const char* const command = luaL_checkstring(state, 2);
    luaL_argcheck(state, std::ranges::contains(panelCommands, std::string_view(command)), 2, "is no command");
    configOf(state).keys[plainShortcut(shortcut)] = command;
    return 0;
}

int extension(lua_State* state) {
    const char* const name = luaL_checkstring(state, 1);
    luaL_argcheck(state, lua_istable(state, 2) || lua_isboolean(state, 2), 2, "has to be a table or false");
    configOf(state).extensions[name] = toJson(state, 2);
    // A table says how, and leaves whether to the settings window.
    if (lua_isboolean(state, 2))
        configOf(state).written.insert(std::string("extension:") + name);
    return 0;
}

int get(lua_State* state) { return pushSettings(state, settingsOf(configOf(state))); }

// Gives the file the functions as "launcher", each with the pointer. Anything else in it gives an empty text.
LuaState::Call runFile(LuaState& lua, const std::filesystem::path& file, void* self,
    std::initializer_list<std::pair<const char*, lua_CFunction>> functions) {
    lua_newtable(lua.get());
    for (const auto& [name, function] : functions) {
        lua_pushlightuserdata(lua.get(), self);
        lua_pushcclosure(lua.get(), function, 1);
        lua_setfield(lua.get(), -2, name);
    }
    lua_newtable(lua.get());
    lua_pushcfunction(lua.get(), [](lua_State* state) {
        lua_pushcfunction(state, [](lua_State* state) {
            lua_pushliteral(state, "");
            return 1;
        });
        return 1;
    });
    lua_setfield(lua.get(), -2, "__index");
    lua_setmetatable(lua.get(), -2);
    lua_pushstring(lua.get(), "");
    lua_setfield(lua.get(), -2, "folder");
    lua_pushstring(lua.get(), "");
    lua_setfield(lua.get(), -2, "dataFolder");
    lua_setglobal(lua.get(), "launcher");
    return lua.run(file, 1s);
}

void runConfig(Config& config, const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::exists(file, error))
        return;
    LuaState lua(file.parent_path(), [&config](std::string text) { config.problems.push_back(std::move(text)); });
    // The commands in it are the extension host's.
    const LuaState::Call result = runFile(lua, file, &config,
        {{"settings", settings}, {"get", get}, {"alias", alias}, {"extension", extension}, {"hotkey", hotkey}, {"key", key}});
    if (result.outcome != LuaState::Outcome::done)
        config.problems.push_back(result.error);
}

Choices& choicesOf(lua_State* state) { return *static_cast<Choices*>(lua_touserdata(state, lua_upvalueindex(1))); }

int chosenSettings(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_settop(state, 1);
    lua_pushnil(state);
    while (lua_next(state, 1)) {
        if (lua_type(state, -2) == LUA_TSTRING) {
            const char* const name = lua_tostring(state, -2);
            if (lua_isboolean(state, -1))
                choicesOf(state)[name] = lua_toboolean(state, -1) ? "true" : "false";
            else if (const char* const value = lua_tostring(state, -1))
                choicesOf(state)[name] = value;
        }
        lua_pop(state, 1);
    }
    return 0;
}

int chosenAlias(lua_State* state) {
    const char* const text = luaL_checkstring(state, 1);
    const char* const target = luaL_checkstring(state, 2);
    choicesOf(state)[std::string("alias:") + text] = target;
    return 0;
}

int chosenExtension(lua_State* state) {
    const char* const name = luaL_checkstring(state, 1);
    if (lua_isboolean(state, 2) && !lua_toboolean(state, 2))
        choicesOf(state)[std::string("extension:") + name] = "false";
    return 0;
}

std::string luaText(std::string_view text) {
    std::string result = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            (result += '\\') += c;
        else if (static_cast<unsigned char>(c) < 0x20)
            result += std::format("\\{:03}", static_cast<int>(c));
        else
            result += c;
    }
    return result + '"';
}

bool isNumber(std::string_view value) {
    return !value.empty() && value.size() <= 9 && value.find_first_not_of("0123456789") == std::string_view::npos &&
           (value.size() == 1 || value[0] != '0');
}

std::string written(const std::string& value) {
    return value == "true" || value == "false" || isNumber(value) ? value : luaText(value);
}

} // namespace

Config loadConfig(const std::filesystem::path& file, const Choices& choices) {
    Config config;
    for (const auto& [name, value] : choices) {
        if (name.starts_with(ofAlias))
            config.aliases.push_back({name.substr(ofAlias.size()), value, ""});
        else if (!name.starts_with(ofExtension))
            readSetting(config, name, value);
    }
    // What another version of the launcher knew is no mistake of the owner's.
    config.problems.clear();
    runConfig(config, file);
    for (const auto& [name, value] : choices) {
        if (name.starts_with(ofExtension) && value == "false" && !config.written.contains(name))
            config.extensions[name.substr(ofExtension.size())] = value;
    }
    return config;
}

std::expected<Choices, std::string> loadChoices(const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::exists(file, error))
        return std::unexpected("");
    Choices choices;
    LuaState lua(file.parent_path(), [](const std::string&) {});
    const LuaState::Call result = runFile(lua, file, &choices,
        {{"settings", chosenSettings}, {"alias", chosenAlias}, {"extension", chosenExtension}});
    if (result.outcome != LuaState::Outcome::done)
        return std::unexpected(result.error);
    return choices;
}

bool saveChoices(const std::filesystem::path& file, const Choices& choices) {
    std::string text = "-- What the settings window has chosen. Glint writes this file again after every change there, so what is to stay goes\n"
                       "-- into config.lua: any of these lines can be copied to it, and counts before this file then.\n\n"
                       "launcher.settings {\n";
    std::string more;
    for (const auto& [name, value] : choices) {
        if (name.starts_with(ofAlias))
            more += std::format("launcher.alias({}, {})\n", luaText(name.substr(ofAlias.size())), luaText(value));
        else if (name.starts_with(ofExtension))
            more += std::format("launcher.extension({}, {})\n", luaText(name.substr(ofExtension.size())), written(value));
        else
            text += std::format("    [{}] = {},\n", luaText(name), written(value));
    }
    // The names are plain ones, but the file can come from another version.
    for (const auto& [name, value] : settingsOf({})) {
        const std::string key = std::format("    [{}] = ", luaText(name));
        if (const size_t at = text.find(key); at != std::string::npos)
            text.replace(at, key.size(), std::format("    {} = ", name));
        else
            text += std::format("    -- {} = {},\n", name, written(value));
    }
    text += "}\n";
    if (!more.empty())
        text += "\n" + more;
    return replaceFile(file, text);
}

std::map<std::string, std::string> settingsOf(const Config& config) {
    const auto truth = [](bool value) { return std::string(value ? "true" : "false"); };
    return {
        {"hotkey", config.hotkey},
        {"results", std::to_string(config.results)},
        {"glass", config.glass == GlassSetting::none ? "none" : "static"},
        {"font", config.font},
        {"tint", config.tint},
        {"appearance", config.appearance == AppearanceSetting::light  ? "light"
                       : config.appearance == AppearanceSetting::dark ? "dark"
                                                                      : "auto"},
        {"preview", truth(config.preview)},
        {"display", config.display == DisplaySetting::main      ? "main"
                    : config.display == DisplaySetting::pointer ? "pointer"
                                                                : "active"},
        {"width", std::to_string(config.width)},
        {"density", config.density == DensitySetting::compact ? "compact"
                    : config.density == DensitySetting::large ? "large"
                                                              : "normal"},
        {"radius", std::to_string(config.radius)},
        {"highlight", config.highlight},
        {"remember", std::to_string(config.remember)},
        {"editor", config.editor},
    };
}

void pushSetting(lua_State* state, const std::string& value) {
    if (value.empty())
        lua_pushnil(state);
    else if (value == "true" || value == "false")
        lua_pushboolean(state, value == "true");
    else if (isNumber(value))
        lua_pushinteger(state, std::atoi(value.c_str()));
    else
        lua_pushlstring(state, value.data(), value.size());
}

int pushSettings(lua_State* state, const std::map<std::string, std::string>& settings) {
    if (const char* const name = lua_tostring(state, 1)) {
        const auto setting = settings.find(name);
        pushSetting(state, setting == settings.end() ? "" : setting->second);
        return 1;
    }
    lua_newtable(state);
    for (const auto& [name, value] : settings) {
        pushSetting(state, value);
        lua_setfield(state, -2, name.c_str());
    }
    return 1;
}

std::string_view newConfigFile() {
    return R"(-- The launcher's settings. What is written here counts before what the settings window says, which is in settings.lua
-- beside this file: its lines can be copied here. Both are read again when the launcher opens after a change.

launcher.settings {
    -- hotkey = "alt+space",
    -- results = 8,          -- rows at most, 1 to 20
    -- glass = "static",     -- or "none"
    -- font = "JetBrainsMono NF",  -- any installed font, by the name of its family
    -- tint = "#3050a0",     -- a color for the glass
    -- appearance = "auto",  -- or "light", "dark"
    -- preview = false,      -- true shows the preview at once; F1 shows and hides it
    -- width = 680,          -- of the panel, 480 to 1000
    -- density = "normal",   -- or "compact", "large"
    -- radius = 14,          -- of the corners, 0 to 24
    -- highlight = "#4080ff", -- a color for the selected row
    -- remember = 0,         -- for how many seconds after closing the query is still there
    -- display = "main",     -- or "pointer", "active": where the pointer or the active window is
    -- editor = "code",      -- otherwise the program Windows opens .lua files with
}

-- Short names for programs, addresses and files. They match while they are being typed.
-- launcher.alias("vs", "Visual Studio")
-- launcher.alias("wiki", "https://en.wikipedia.org", "Wikipedia")

-- More shortcuts that work everywhere, and what they type into the launcher. A space at the end calls the extension.
-- launcher.hotkey("alt+v", "c ")
-- Or what they do without opening it: anything the launcher finds, by its title.
-- launcher.hotkey("alt+shift+c", { run = "Pick Color from Screen" })
-- One thing that does several:
-- launcher.item { title = "Start Work", action = function()
--     launcher.start("Visual Studio Code")
--     launcher.open("https://github.com")
-- end }

-- launcher.get reads a setting and launcher.set changes it, so a shortcut can do that too:
-- launcher.item { title = "Preview on or off", action = function() launcher.set("preview", not launcher.get("preview")) end }
-- launcher.hotkey("alt+shift+p", { run = "Preview on or off" })

-- Something at a time of the launcher's own: "open", "close", "choose".
-- launcher.on("open", function()
--     launcher.set("tint", tonumber(os.date("%H")) >= 20 and "#a05020" or nil)
-- end)

-- Keys in the launcher: down, up, page down, page up, actions, back, close, complete, preview, settings,
-- recall (the query before), mark (a file, for what is done with several), open 1 to open 9.
-- launcher.key("ctrl+l", "actions")
-- launcher.key("ctrl+g", { query = "g " })

-- Commands of your own, as in an extension (launcher.d.lua beside the launcher says what they can call).
-- launcher.item { title = "Backup", symbol = "externaldrive", action = function() launcher.run("C:/backup.cmd") end }
-- launcher.command("hi", function(query) return { { title = "Hello " .. query } } end)

-- What an extension is told, or false to switch it off.
-- launcher.extension("youtube", { folder = "D:/Videos" })
-- launcher.extension("emoji", false)
)";
}

} // namespace launcher
