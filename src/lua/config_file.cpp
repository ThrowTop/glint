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

constexpr std::string_view ofExtension = "extension:", ofOption = "option:", ofAlias = "alias:", ofKey = "key:", ofHotkey = "hotkey:";

bool isColor(std::string_view value) {
    return (value.size() == 7 || value.size() == 9) && value[0] == '#' &&
           value.substr(1).find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
}

// As toJson, with the names in one order, so the same options are the same text.
std::string sortedJson(lua_State* state, int index) {
    if (!lua_istable(state, index) || lua_objlen(state, index))
        return toJson(state, index);
    std::map<std::string, std::string> fields;
    lua_pushnil(state);
    while (lua_next(state, index)) {
        if (lua_type(state, -2) == LUA_TSTRING)
            fields[toJson(state, lua_gettop(state) - 1)] = sortedJson(state, lua_gettop(state));
        lua_pop(state, 1);
    }
    std::string all;
    for (const auto& [name, value] : fields)
        all += (all.empty() ? "" : ",") + name + ":" + value;
    return all.empty() ? "[]" : "{" + all + "}";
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
    } else if (const auto color = std::ranges::find(colorSettings, name, &ColorSetting::name);
               color != std::end(colorSettings)) {
        good = value.empty() || isColor(value);
        if (good)
            config.*color->color = value;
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

// One that is wrong is told with the others, and the rest of the file counts.
int set(lua_State* state) {
    const auto value = settingAt(state, 2);
    if (!value)
        return 0;
    const char* const name = lua_tostring(state, 1);
    readSetting(configOf(state), name ? name : "?", *value);
    configOf(state).written.insert(name ? name : "?");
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

constexpr const char* useKinds[] = {"run", "query", "action"};

bool isShortcut(const char* text, bool everywhere) {
    return everywhere ? parseHotkey(text).has_value() : !panelShortcut(text).empty();
}

// Checks a shortcut and its use before anything is made, because Lua's errors skip destructors. The use is a table with
// one of the useKinds, false for nothing, or a text.
void checkShortcut(lua_State* state, bool everywhere) {
    luaL_argcheck(state, isShortcut(luaL_checkstring(state, 1), everywhere), 1, "is no shortcut");
    if (lua_isboolean(state, 2) && !lua_toboolean(state, 2))
        return;
    if (lua_istable(state, 2)) {
        for (const char* const kind : useKinds) {
            lua_getfield(state, 2, kind);
            const bool given = lua_isstring(state, -1) && (!everywhere || *kind != 'a');
            lua_pop(state, 1);
            if (given)
                return;
        }
        luaL_argerror(state, 2, everywhere ? "needs run or query" : "needs run, query or action");
    }
    const char* const text = luaL_checkstring(state, 2);
    luaL_argcheck(state, everywhere || std::ranges::contains(panelCommands, std::string_view(text), &PanelCommand::name), 2,
        "is no command");
}

// After checkShortcut.
std::string shortcutFor(lua_State* state, bool everywhere) {
    const char* const text = lua_tostring(state, 1);
    return everywhere ? plainShortcut(text) : panelShortcut(text);
}
std::string useOf(lua_State* state, bool everywhere) {
    if (lua_isboolean(state, 2))
        return "";
    if (!lua_istable(state, 2))
        return (everywhere ? "query " : "") + std::string(lua_tostring(state, 2));
    for (const char* const kind : useKinds) {
        lua_getfield(state, 2, kind);
        if (lua_isstring(state, -1) && (!everywhere || *kind != 'a'))
            return std::string(kind) + " " + lua_tostring(state, -1);
        lua_pop(state, 1);
    }
    return "";
}

int hotkey(lua_State* state) {
    checkShortcut(state, true);
    const std::string shortcut = shortcutFor(state, true);
    configOf(state).hotkeys[shortcut] = useOf(state, true);
    configOf(state).written.insert(std::string(ofHotkey) + shortcut);
    return 0;
}

int key(lua_State* state) {
    checkShortcut(state, false);
    const std::string shortcut = shortcutFor(state, false);
    configOf(state).keys[shortcut] = useOf(state, false);
    configOf(state).written.insert(std::string(ofKey) + shortcut);
    return 0;
}

int extension(lua_State* state) {
    const char* const name = luaL_checkstring(state, 1);
    luaL_argcheck(state, lua_istable(state, 2) || lua_isboolean(state, 2), 2, "has to be a table or false");
    std::string& all = configOf(state).extensions[name];
    // A table says how, and leaves whether to the settings window.
    if (lua_isboolean(state, 2)) {
        all = toJson(state, 2);
        configOf(state).written.insert(std::string(ofExtension) + name);
        return 0;
    }
    // A second one adds to the first.
    lua_settop(state, 2);
    if (all.empty() || !pushJson(state, all) || !lua_istable(state, -1)) {
        lua_settop(state, 2);
        lua_newtable(state);
    }
    lua_pushnil(state);
    while (lua_next(state, 2)) {
        if (lua_type(state, -2) == LUA_TSTRING)
            configOf(state).written.insert(std::format("{}{}:{}", ofOption, name, lua_tostring(state, -2)));
        lua_pushvalue(state, -2);
        lua_insert(state, -2);
        lua_rawset(state, 3);
    }
    all = sortedJson(state, 3);
    return 0;
}

int get(lua_State* state) { return pushSettings(state, settingsOf(configOf(state))); }

// Gives the file these functions in "glint", each with the pointer. The others do nothing.
LuaState::Call runFile(LuaState& lua, const std::filesystem::path& file, void* self, lua_CFunction get, lua_CFunction set,
    std::initializer_list<std::pair<const char*, lua_CFunction>> functions) {
    lua_newtable(lua.get());
    for (const auto& [name, function] : functions) {
        lua_pushlightuserdata(lua.get(), self);
        lua_pushcclosure(lua.get(), function, 1);
        lua_setfield(lua.get(), -2, name);
    }
    for (const char* const name : {"folder", "dataFolder"}) {
        lua_pushstring(lua.get(), "");
        lua_setfield(lua.get(), -2, name);
    }
    setGlint(lua.get(), self, get, set, true);
    return lua.run(file, 1s);
}

void runConfig(Config& config, const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::exists(file, error))
        return;
    LuaState lua(file.parent_path(), [&config](std::string text) { config.problems.push_back(std::move(text)); });
    // The commands in it are the extension host's.
    const LuaState::Call result = runFile(lua, file, &config, get, set,
        {{"alias", alias}, {"extension", extension}, {"hotkey", hotkey}, {"key", key}});
    if (result.outcome != LuaState::Outcome::done)
        config.problems.push_back(result.error);
}

Choices& choicesOf(lua_State* state) { return *static_cast<Choices*>(lua_touserdata(state, lua_upvalueindex(1))); }

int choose(lua_State* state) {
    if (lua_type(state, 1) != LUA_TSTRING)
        return 0;
    if (auto value = settingAt(state, 2))
        choicesOf(state)[lua_tostring(state, 1)] = std::move(*value);
    return 0;
}

int getChosen(lua_State* state) { return pushSettings(state, choicesOf(state)); }

int chosenAlias(lua_State* state) {
    const char* const text = luaL_checkstring(state, 1);
    const char* const target = luaL_checkstring(state, 2);
    choicesOf(state)[std::string("alias:") + text] = target;
    return 0;
}

int chosenExtension(lua_State* state) {
    const char* const name = luaL_checkstring(state, 1);
    if (lua_isboolean(state, 2) && !lua_toboolean(state, 2))
        choicesOf(state)[std::string(ofExtension) + name] = "false";
    if (!lua_istable(state, 2))
        return 0;
    lua_pushnil(state);
    while (lua_next(state, 2)) {
        if (lua_type(state, -2) == LUA_TSTRING)
            choicesOf(state)[std::format("{}{}:{}", ofOption, name, lua_tostring(state, -2))] = sortedJson(state, lua_gettop(state));
        lua_pop(state, 1);
    }
    return 0;
}

int chosenHotkey(lua_State* state) {
    checkShortcut(state, true);
    choicesOf(state)[std::string(ofHotkey) + shortcutFor(state, true)] = useOf(state, true);
    return 0;
}

int chosenKey(lua_State* state) {
    checkShortcut(state, false);
    choicesOf(state)[std::string(ofKey) + shortcutFor(state, false)] = useOf(state, false);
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

std::string luaKey(std::string_view name) {
    constexpr std::string_view reserved[] = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function",
        "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"};
    const bool plain = !name.empty() && (name[0] < '0' || name[0] > '9') && !std::ranges::contains(reserved, name) &&
                       std::ranges::all_of(name, [](char c) {
                           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
                       });
    return plain ? std::string(name) : "[" + luaText(name) + "]";
}

// The value on top as Lua writes it, which is not JSON's way.
std::string luaOf(lua_State* state) {
    if (lua_type(state, -1) == LUA_TSTRING) {
        size_t length = 0;
        const char* const text = lua_tolstring(state, -1, &length);
        return luaText({text, length});
    }
    if (!lua_istable(state, -1))
        return toJson(state, lua_gettop(state)) == "null" ? "nil" : toJson(state, lua_gettop(state));
    std::string list;
    const size_t count = lua_objlen(state, -1);
    const auto add = [&](const std::string& each) { list += (list.empty() ? "" : ", ") + each; };
    for (size_t i = 1; i <= count; ++i) {
        lua_rawgeti(state, -1, static_cast<int>(i));
        add(luaOf(state));
        lua_pop(state, 1);
    }
    std::map<std::string, std::string> fields; // in one order
    lua_pushnil(state);
    while (lua_next(state, -2)) {
        if (lua_type(state, -2) == LUA_TSTRING)
            fields[lua_tostring(state, -2)] = luaOf(state);
        lua_pop(state, 1);
    }
    for (const auto& [name, value] : fields)
        add(luaKey(name) + " = " + value);
    return list.empty() ? "{}" : "{ " + list + " }";
}

// "option:ask:model" as the extension and the name.
std::pair<std::string, std::string> optionOf(std::string_view choice) {
    choice.remove_prefix(ofOption.size());
    const size_t end = std::min(choice.find(':'), choice.size());
    return {std::string(choice.substr(0, end)), std::string(choice.substr(std::min(end + 1, choice.size())))};
}

bool isNumber(std::string_view value) {
    return !value.empty() && value.size() <= 9 && value.find_first_not_of("0123456789") == std::string_view::npos &&
           (value.size() == 1 || value[0] != '0');
}

std::string written(const std::string& value) {
    return value == "true" || value == "false" || isNumber(value) ? value : luaText(value);
}

// The other way round of useOf.
std::string writtenUse(const std::string& use) {
    if (use.empty())
        return "false";
    for (const std::string_view kind : useKinds) {
        if (use.starts_with(std::string(kind) + " "))
            return std::format("{{ {} = {} }}", kind, luaText(std::string_view(use).substr(kind.size() + 1)));
    }
    return luaText(use);
}

} // namespace

Config loadConfig(const std::filesystem::path& file, const Choices& choices) {
    Config config;
    for (const auto& [name, value] : choices) {
        if (name.starts_with(ofAlias))
            config.aliases.push_back({name.substr(ofAlias.size()), value, ""});
        else if (name.starts_with(ofKey))
            config.keys[name.substr(ofKey.size())] = value;
        else if (name.starts_with(ofHotkey))
            config.hotkeys[name.substr(ofHotkey.size())] = value;
        else if (!name.starts_with(ofExtension) && !name.starts_with(ofOption))
            readSetting(config, name, value);
    }
    // What another version of the launcher knew is no mistake of the owner's.
    config.problems.clear();
    runConfig(config, file);
    LuaState lua({}, [](const std::string&) {});
    for (const auto& [name, value] : choices) {
        if (!name.starts_with(ofOption) || config.written.contains(name))
            continue;
        const auto [extension, option] = optionOf(name);
        std::string& all = config.extensions[extension];
        if (all == "false")
            continue;
        lua_settop(lua.get(), 0);
        if (all.empty() || !pushJson(lua.get(), all) || !lua_istable(lua.get(), -1)) {
            lua_settop(lua.get(), 0);
            lua_newtable(lua.get());
        }
        if (pushJson(lua.get(), value))
            lua_setfield(lua.get(), 1, option.c_str());
        all = sortedJson(lua.get(), 1);
    }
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
    const LuaState::Call result = runFile(lua, file, &choices, getChosen, choose,
        {{"alias", chosenAlias}, {"extension", chosenExtension}, {"key", chosenKey}, {"hotkey", chosenHotkey}});
    if (result.outcome != LuaState::Outcome::done)
        return std::unexpected(result.error);
    return choices;
}

bool saveChoices(const std::filesystem::path& file, const Choices& choices) {
    std::string text = "-- What the settings window has chosen. Glint writes this file again after every change there, so what is to stay goes\n"
                       "-- into config.lua: any of these lines can be copied to it, and counts before this file then.\n\n"
                       "glint.settings = {\n";
    std::string more;
    std::map<std::string, std::string> options; // by extension, as one JSON object
    LuaState lua({}, [](const std::string&) {});
    for (const auto& [name, value] : choices) {
        if (!name.starts_with(ofOption) || !pushJson(lua.get(), value))
            continue;
        const auto [extension, option] = optionOf(name);
        std::string& all = options[extension];
        all += (all.empty() ? "" : ", ") + luaKey(option) + " = " + luaOf(lua.get());
        lua_settop(lua.get(), 0);
    }
    // Before those that switch one off, which then count in config.lua too.
    for (const auto& [extension, all] : options)
        more += std::format("glint.extension({}, {{ {} }})\n", luaText(extension), all);
    for (const auto& [name, value] : choices) {
        if (name.starts_with(ofOption))
            continue;
        if (name.starts_with(ofAlias))
            more += std::format("glint.alias({}, {})\n", luaText(name.substr(ofAlias.size())), luaText(value));
        else if (name.starts_with(ofKey))
            more += std::format("glint.key({}, {})\n", luaText(name.substr(ofKey.size())), writtenUse(value));
        else if (name.starts_with(ofHotkey))
            more += std::format("glint.hotkey({}, {})\n", luaText(name.substr(ofHotkey.size())), writtenUse(value));
        else if (name.starts_with(ofExtension))
            more += std::format("glint.extension({}, {})\n", luaText(name.substr(ofExtension.size())), written(value));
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
    std::map<std::string, std::string> all{
        {"hotkey", config.hotkey},
        {"results", std::to_string(config.results)},
        {"glass", config.glass == GlassSetting::none ? "none" : "static"},
        {"font", config.font},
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
        {"remember", std::to_string(config.remember)},
        {"editor", config.editor},
    };
    for (const auto& [name, color] : colorSettings)
        all[name] = config.*color;
    return all;
}

std::optional<std::string> settingAt(lua_State* state, int index) {
    if (lua_isnoneornil(state, index))
        return std::nullopt;
    if (lua_isboolean(state, index))
        return lua_toboolean(state, index) ? "true" : "false";
    const char* const value = lua_tostring(state, index);
    return value ? value : luaL_typename(state, index);
}

OptionValue optionAt(lua_State* state, int index) {
    switch (lua_type(state, index)) {
    case LUA_TBOOLEAN: return static_cast<bool>(lua_toboolean(state, index));
    case LUA_TNUMBER: return lua_tonumber(state, index);
    case LUA_TSTRING: return std::string(lua_tostring(state, index));
    case LUA_TTABLE: break;
    default: return {};
    }
    std::vector<std::string> list;
    for (size_t i = 1; i <= lua_objlen(state, index); ++i) {
        lua_rawgeti(state, index, static_cast<int>(i));
        // A copy, as a number in the table would become a text.
        if (const char* const text = lua_tostring(state, -1))
            list.push_back(text);
        lua_pop(state, 1);
    }
    return list;
}

void pushOption(lua_State* state, const OptionValue& value) {
    if (const auto on = std::get_if<bool>(&value))
        lua_pushboolean(state, *on);
    else if (const auto number = std::get_if<double>(&value))
        lua_pushnumber(state, *number);
    else if (const auto text = std::get_if<std::string>(&value))
        lua_pushlstring(state, text->data(), text->size());
    else if (const auto list = std::get_if<std::vector<std::string>>(&value)) {
        lua_createtable(state, static_cast<int>(list->size()), 0);
        for (int i = 0; const std::string& each : *list) {
            lua_pushlstring(state, each.data(), each.size());
            lua_rawseti(state, -2, ++i);
        }
    } else
        lua_pushnil(state);
}

std::string jsonOf(const OptionValue& value) {
    LuaState lua({}, [](const std::string&) {});
    pushOption(lua.get(), value);
    return toJson(lua.get(), 1);
}

std::string jsonOf(const std::map<std::string, std::string>& texts) {
    LuaState lua({}, [](const std::string&) {});
    lua_newtable(lua.get());
    for (const auto& [name, text] : texts) {
        lua_pushlstring(lua.get(), text.data(), text.size());
        lua_setfield(lua.get(), 1, name.c_str());
    }
    return sortedJson(lua.get(), 1);
}

std::string settingProblem(std::string_view name, std::string_view value) {
    Config config;
    readSetting(config, name, value);
    return config.problems.empty() ? "" : config.problems.front();
}

void setGlint(lua_State* state, void* self, lua_CFunction get, lua_CFunction set, bool anyName) {
    constexpr const char* code = R"(
        local glint, get, set, anyName = ...
        local function write(name, value, level)
            local problem = set(name, value)
            if problem then error(problem, level + 1) end
        end
        local function writeAll(given)
            if type(given) ~= "table" then error("the settings are a table", 3) end
            for name, value in pairs(given) do write(name, value, 3) end
        end
        local settings = setmetatable({}, {
            __index = function(_, name) return get(name) end,
            __newindex = function(_, name, value) write(name, value, 2) end,
            __call = function(_, given)
                if given == nil then return get() end
                writeAll(given)
            end,
        })
        return setmetatable(glint, {
            __index = function(_, name)
                if name == "settings" then return settings end
                if anyName then return function() return "" end end
            end,
            __newindex = function(_, name, value)
                if name == "settings" then writeAll(value) else rawset(glint, name, value) end
            end,
        }))";
    luaL_loadbuffer(state, code, std::char_traits<char>::length(code), "=glint");
    lua_insert(state, -2);
    for (const lua_CFunction function : {get, set}) {
        lua_pushlightuserdata(state, self);
        lua_pushcclosure(state, function, 1);
    }
    lua_pushboolean(state, anyName);
    lua_call(state, 4, 1);
    // Files from before it was called Glint.
    lua_pushvalue(state, -1);
    lua_setglobal(state, "launcher");
    lua_setglobal(state, "glint");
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
-- Only what is written here counts; glint.settings.width = 720 does the same for a single one.

glint.settings = {
    -- hotkey = "alt+space",
    -- results = 8,          -- rows at most, 1 to 20
    -- glass = "static",     -- or "none"
    -- font = "JetBrainsMono NF",  -- any installed font, by the name of its family
    -- tint = "#3050a073",   -- a color for the glass; the last two digits say how much of it
    -- appearance = "auto",  -- or "light", "dark"
    -- preview = false,      -- true shows the preview at once; a key (F1) shows and hides it
    -- width = 680,          -- of the panel, 480 to 1000
    -- density = "normal",   -- or "compact", "large"
    -- radius = 14,          -- of the corners, 0 to 24
    -- highlight = "#4080ff99",  -- a color for the selected row
    -- background = "#101014",   -- this one and those below count with glass = "none"
    -- text = "#ffffff",
    -- secondaryText = "#a0a0a8",
    -- highlightText = "#ffffff",
    -- border = "#ffffff20",
    -- remember = 0,         -- for how many seconds after closing the query is still there
    -- display = "main",     -- or "pointer", "active": where the pointer or the active window is
    -- editor = "code",      -- otherwise the program Windows opens .lua files with
}

-- Short names for programs, addresses and files. They match while they are being typed.
-- glint.alias("vs", "Visual Studio")
-- glint.alias("wiki", "https://en.wikipedia.org", "Wikipedia")

-- More shortcuts that work everywhere, and what they type into the launcher. A space at the end calls the extension.
-- glint.hotkey("alt+v", "c ")
-- Or what they do without opening it: anything the launcher finds, by its title.
-- glint.hotkey("alt+shift+c", { run = "Pick Color from Screen" })
-- Or nothing, for one that an extension has:
-- glint.hotkey("alt+shift+c", false)
-- One thing that does several:
-- glint.item { title = "Start Work", action = function()
--     glint.start("Visual Studio Code")
--     glint.open("https://github.com")
-- end }

-- glint.settings can be read and written at any time, so a shortcut can do that too; nil takes back what was changed:
-- glint.item { title = "Preview on or off", hotkey = "alt+shift+p", action = function()
--     glint.settings.preview = not glint.settings.preview
-- end }

-- Something at a time of the launcher's own: "open", "close", "choose".
-- glint.on("open", function()
--     glint.settings.tint = tonumber(os.date("%H")) >= 20 and "#a0502073" or nil
-- end)

-- Keys in the launcher, any of them: choose (Enter), actions, complete (Tab), back, leave (Escape), close, down, up,
-- page down, page up, recall (the query before), preview, mark (a file, for what is done with several), settings,
-- open 1 to open 9. The settings window lists them all, on its page Shortcuts.
-- glint.key("ctrl+l", "actions")
-- glint.key("f1", false)                             -- does nothing
-- glint.key("ctrl+g", { query = "g " })
-- glint.key("ctrl+t", { run = "Task Manager" })
-- glint.key("ctrl+d", { action = "Show in Folder" }) -- of the selected row

-- Commands of your own, as in an extension (glint.d.lua beside the launcher says what they can call).
-- glint.item { title = "Backup", symbol = "externaldrive", action = function() glint.run("C:/backup.cmd") end }
-- glint.command("hi", function(query) return { { title = "Hello " .. query } } end)

-- What an extension is told, or false to switch it off. The settings window lists what each one knows. "keywords" gives
-- the words that call it other ones.
-- glint.extension("youtube", { folder = "D:/Videos" })
-- glint.extension("ask", { keywords = { ask = "claude" } })
-- glint.extension("emoji", false)
)";
}

} // namespace launcher
