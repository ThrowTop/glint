#include "lua/config_file.h"

#include "core/hotkey.h"
#include "lua/json.h"
#include "lua/state.h"

#include <algorithm>
#include <format>

namespace launcher {
namespace {

using namespace std::chrono_literals;

bool isColor(std::string_view value) {
    return value.size() == 7 && value[0] == '#' &&
           value.substr(1).find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
}

Config& configOf(lua_State* state) { return *static_cast<Config*>(lua_touserdata(state, lua_upvalueindex(1))); }

void readSetting(Config& config, std::string_view name, std::string_view value) {
    bool good = true;
    const bool isNumber = !value.empty() && value.find_first_not_of("0123456789") == std::string_view::npos;
    const int number = isNumber ? std::atoi(std::string(value).c_str()) : -1;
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

void runConfig(Config& config, const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::exists(file, error))
        return;
    LuaState lua(file.parent_path(), [&config](std::string text) { config.problems.push_back(std::move(text)); });
    lua_newtable(lua.get());
    for (const auto& [name, function] : {std::pair<const char*, lua_CFunction>{"settings", settings}, {"alias", alias},
             {"extension", extension}, {"hotkey", hotkey}, {"key", key}}) {
        lua_pushlightuserdata(lua.get(), &config);
        lua_pushcclosure(lua.get(), function, 1);
        lua_setfield(lua.get(), -2, name);
    }
    // The commands in it are the extension host's; anything else of the extensions' API gives an empty text here.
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
    if (const LuaState::Call result = lua.run(file, 1s); result.outcome != LuaState::Outcome::done)
        config.problems.push_back(result.error);
}

} // namespace

Config loadConfig(const std::filesystem::path& file, const Choices& choices) {
    Config config;
    constexpr std::string_view ofExtension = "extension:", ofAlias = "alias:";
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

std::string_view newConfigFile() {
    return R"(-- The launcher's settings. What is written here counts before what the settings window says. It is read again when the
-- launcher opens after a change.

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
