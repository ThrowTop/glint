#include "lua/api.h"

#include "core/hotkey.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "lua/json.h"
#include "platform/windows_winrt.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <format>

namespace launcher {
namespace {

std::string lowercase(std::string value) {
    for (char& c : value)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    return value;
}

// "key" and "hotkey" of the table on top.
void readShortcuts(lua_State* state, ExtensionCommand& command) {
    command.key = panelShortcut(stringField(state, "key"));
    command.hotkey = plainShortcut(stringField(state, "hotkey"));
}

// Whether they are any, before anything is made.
void checkShortcuts(lua_State* state, int table) {
    for (const char* const field : {"key", "hotkey"}) {
        lua_getfield(state, table, field);
        const char* const text = lua_tostring(state, -1);
        if (text && !(*field == 'k' ? !panelShortcut(text).empty() : parseHotkey(text).has_value()))
            luaL_error(state, "%s: \"%s\" is no shortcut", field, text);
        if (text) {
            lua_getfield(state, table, "confirm");
            if (lua_toboolean(state, -1))
                luaL_error(state, "%s: an item that asks first can have no shortcut", field);
            lua_pop(state, 1);
        }
        lua_pop(state, 1);
    }
}

int command(lua_State* state) {
    const char* const keyword = luaL_checkstring(state, 1);
    luaL_argcheck(state, *keyword != 0 && !std::strchr(keyword, ' '), 1, "has to be one word");
    const bool described = lua_istable(state, 2);
    luaL_checktype(state, described ? 3 : 2, LUA_TFUNCTION);
    if (described)
        checkShortcuts(state, 2);
    lua_settop(state, described ? 3 : 2);
    Extension::Command command;
    command.function = luaL_ref(state, LUA_REGISTRYINDEX);
    command.shown.keyword = lowercase(keyword);
    if (described) {
        command.shown.title = stringField(state, "title");
        command.shown.subtitle = stringField(state, "subtitle");
        command.shown.symbol = stringField(state, "symbol");
        command.shown.iconOf = stringField(state, "iconOf");
        command.shown.words = stringField(state, "words");
        readShortcuts(state, command.shown);
    }
    Extension& extension = extensionOf(state);
    command.shown.extension = extension.name;
    command.shown.index = extension.index;
    if (const auto word = extension.words.find(command.shown.keyword); word != extension.words.end())
        command.shown.was = std::exchange(command.shown.keyword, word->second);
    if (command.shown.title.empty())
        command.shown.title = extension.name;
    extension.commands[command.shown.keyword] = std::move(command);
    return 0;
}

constexpr char optionsTable[] = "glint.options";

// Declares a setting and gives its value: the owner's, or else the one here.
int option(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checktype(state, 2, LUA_TTABLE);
    static const char* const kinds[] = {"", "folder", "file", "color", nullptr};
    lua_settop(state, 2);
    lua_getfield(state, 2, "kind");
    const int kind = luaL_checkoption(state, 3, "", kinds);
    lua_getfield(state, 2, "action");
    luaL_argcheck(state, lua_isnil(state, 4) || lua_isfunction(state, 4), 2, "action has to be a function");
    lua_getfield(state, 2, "choices");
    luaL_argcheck(state, lua_isnil(state, 5) || lua_istable(state, 5), 2, "choices have to be a table");
    lua_getfield(state, 2, "default");
    lua_getfield(state, LUA_REGISTRYINDEX, optionsTable);
    lua_pushvalue(state, 1);
    lua_rawget(state, 7);
    // At 6 is the usual value, at 8 the owner's.
    using Kind = ExtensionOption::Kind;
    ExtensionOption option;
    option.name = text(state, 1);
    option.usual = optionAt(state, 6);
    option.kind = !lua_isnil(state, 4)                              ? Kind::button
                  : !lua_isnil(state, 5)                            ? Kind::choice
                  : kind == 1                                       ? Kind::folder
                  : kind == 2                                       ? Kind::file
                  : kind == 3                                       ? Kind::color
                  : std::holds_alternative<bool>(option.usual)      ? Kind::toggle
                  : std::holds_alternative<double>(option.usual)    ? Kind::number
                  : lua_istable(state, 6)                           ? Kind::list
                                                                    : Kind::text;
    lua_pushvalue(state, 2);
    const auto number = [&](const char* name) -> std::optional<double> {
        lua_getfield(state, 2, name);
        const auto given = lua_isnumber(state, -1) ? std::optional(lua_tonumber(state, -1)) : std::nullopt;
        lua_pop(state, 1);
        return given;
    };
    option.title = stringField(state, "title");
    if (option.title.empty())
        option.title = option.name;
    option.about = stringField(state, "about");
    option.label = stringField(state, "label");
    option.least = number("min");
    option.most = number("max");
    if (const auto step = number("step"); step && *step > 0)
        option.step = *step;
    lua_pop(state, 1);
    for (size_t i = 1; option.kind == Kind::choice && i <= lua_objlen(state, 5); ++i) {
        lua_rawgeti(state, 5, static_cast<int>(i));
        // { "value", "Title" }, or only the value.
        std::string title;
        if (lua_istable(state, -1)) {
            lua_rawgeti(state, -1, 2);
            title = text(state, -1);
            lua_pop(state, 1);
            lua_rawgeti(state, -1, 1);
            lua_remove(state, -2);
        }
        OptionValue value = optionAt(state, -1);
        if (title.empty())
            title = text(state, -1);
        option.choices.emplace_back(std::move(value), std::move(title));
        lua_pop(state, 1);
    }

    Extension& extension = extensionOf(state);
    option.extension = extension.name;
    option.index = extension.index;
    const bool known = std::ranges::contains(extension.options, option.name, &ExtensionOption::name);
    if (option.kind == Kind::button) {
        if (!known) {
            lua_pushvalue(state, 4);
            option.function = luaL_ref(state, LUA_REGISTRYINDEX);
            extension.options.push_back(std::move(option));
        }
        return 0;
    }
    bool good = true;
    switch (option.kind) {
    case Kind::toggle: good = lua_isboolean(state, 8); break;
    case Kind::number: good = lua_type(state, 8) == LUA_TNUMBER; break;
    case Kind::list: good = lua_istable(state, 8); break;
    case Kind::choice: good = lua_type(state, 8) == LUA_TNUMBER || lua_type(state, 8) == LUA_TSTRING; break;
    default: good = lua_type(state, 8) == LUA_TSTRING; break;
    }
    if (!good && !lua_isnil(state, 8))
        extension.report(std::format("the setting {} cannot be of the type {}", option.name, luaL_typename(state, 8)));
    int result = good ? 8 : 6;
    option.value = optionAt(state, result);
    if (auto* const value = std::get_if<double>(&option.value); value && option.kind == Kind::number) {
        const double inside = std::max(option.least.value_or(*value), std::min(option.most.value_or(*value), *value));
        if (inside != *value) {
            *value = inside;
            lua_pushnumber(state, inside);
            result = lua_gettop(state);
        }
    }
    if (!known)
        extension.options.push_back(std::move(option));
    // glint.options has it from now on too.
    lua_pushvalue(state, 1);
    lua_pushvalue(state, result);
    lua_rawset(state, 7);
    lua_pushvalue(state, result);
    return 1;
}

int item(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_settop(state, 1);
    lua_getfield(state, 1, "title");
    luaL_argcheck(state, lua_isstring(state, -1), 1, "needs a title");
    checkShortcuts(state, 1);
    lua_getfield(state, 1, "action");
    luaL_argcheck(state, lua_isfunction(state, -1), 1, "needs an action");
    const int function = luaL_ref(state, LUA_REGISTRYINDEX);
    lua_getfield(state, 1, "confirm");
    const bool confirm = lua_toboolean(state, -1);
    lua_getfield(state, 1, "keepOpen");
    const bool keepsOpen = lua_toboolean(state, -1);
    lua_settop(state, 1);
    Extension& extension = extensionOf(state);
    extension.items.push_back({.extension = extension.name,
        .function = function,
        .title = stringField(state, "title"),
        .subtitle = stringField(state, "subtitle"),
        .symbol = stringField(state, "symbol"),
        .iconOf = stringField(state, "iconOf"),
        .words = stringField(state, "words"),
        .confirm = confirm,
        .keepsOpen = keepsOpen,
        .index = extension.index});
    readShortcuts(state, extension.items.back());
    return 0;
}

int query(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    if (lua_settop(state, 2); lua_istable(state, 2))
        extensionOf(state).findsFiles |= booleanField(state, "files");
    lua_settop(state, 1);
    extensionOf(state).queries.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

int fileActions(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    lua_settop(state, 1);
    extensionOf(state).fileActions.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

int filesActions(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    lua_settop(state, 1);
    extensionOf(state).filesActions.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

int home(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    lua_settop(state, 1);
    extensionOf(state).homes.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

int pill(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    lua_settop(state, 2);
    double every = 0;
    if (lua_istable(state, 2)) {
        lua_getfield(state, 2, "every");
        // Not so often that it costs something.
        if (lua_isnumber(state, -1))
            every = std::max(lua_tonumber(state, -1), 0.5);
    }
    lua_settop(state, 1);
    extensionOf(state).pills.emplace_back(luaL_ref(state, LUA_REGISTRYINDEX), every);
    return 0;
}

int on(lua_State* state) {
    static const char* const events[] = {"open", "close", "choose", nullptr};
    const char* const event = events[luaL_checkoption(state, 1, nullptr, events)];
    luaL_checktype(state, 2, LUA_TFUNCTION);
    lua_settop(state, 2);
    extensionOf(state).hooks[event].push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

// The rows of the running query, before it ends.
int show(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_settop(state, 1);
    Extension& extension = extensionOf(state);
    if (const ExtensionTask* const task = extension.running; task && task->query)
        extension.callbacks().rows(task->query, task->handler, extension.readRows(state, task->query));
    return 0;
}

int activity(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    if (lua_settop(state, 1); booleanField(state, "gone")) {
        if (ExtensionTask* const task = extensionOf(state).running; task && task->activity) {
            task->activity->state = Activity::State::gone;
            extensionOf(state).callbacks().activity(*std::exchange(task->activity, std::nullopt));
        }
        return 0;
    }
    lua_settop(state, 1);
    Extension& extension = extensionOf(state);
    ExtensionTask* const task = extension.running;
    if (!task || task->query || task->pill)
        return 0;
    if (!task->activity)
        task->activity = Activity{.id = task->id};
    Activity& shown = *task->activity;
    if (std::string title = stringField(state, "title"); !title.empty())
        shown.title = std::move(title);
    if (std::string text = stringField(state, "text"); !text.empty())
        shown.text = std::move(text);
    if (std::string file = stringField(state, "file"); !file.empty())
        shown.file = std::move(file);
    if (std::string copy = stringField(state, "copy"); !copy.empty())
        shown.copy = std::move(copy);
    if (std::string details = stringField(state, "details"); !details.empty())
        shown.details = std::move(details);
    lua_getfield(state, 1, "open");
    if (lua_toboolean(state, -1))
        shown.opens = true;
    lua_getfield(state, 1, "progress");
    if (lua_isnumber(state, -1))
        shown.progress = lua_tonumber(state, -1);
    lua_getfield(state, 1, "failed");
    if (lua_toboolean(state, -1))
        shown.state = Activity::State::failed;
    if (shown.title.empty())
        shown.title = extension.name;
    extension.callbacks().activity(shown);
    return 0;
}

int decode(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!pushJson(state, text(state, 1)))
        lua_pushnil(state);
    return 1;
}

int encode(lua_State* state) {
    luaL_checkany(state, 1);
    push(state, toJson(state, 1));
    return 1;
}

std::filesystem::path storageOf(const Extension& extension, const std::filesystem::path& folder) {
    return folder / std::u8string(extension.name.begin(), extension.name.end()).append(u8".json");
}

int showActionsOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    extensionOf(state).host.chooseFiles(texts(state, 1));
    return 0;
}

int notifyOwner(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_optstring(state, 2, "");
    notify(text(state, 1), text(state, 2));
    return 0;
}

int start(lua_State* state) {
    luaL_checkstring(state, 1);
    extensionOf(state).host.startItem(text(state, 1));
    return 0;
}

// Returns what is wrong, for the Lua function that calls it to raise.
int set(lua_State* state) {
    Extension& extension = extensionOf(state);
    // config.lua says its settings where they are read from.
    if (extension.givesSettings)
        return 0;
    const std::string name = text(state, 1);
    std::optional<std::string> value = settingAt(state, 2);
    if (const std::string problem = settingProblem(name, value.value_or("")); !problem.empty() && (value || !settingsOf({}).contains(name))) {
        push(state, problem);
        return 1;
    }
    extension.host.choose(name, std::move(value));
    return 0;
}

int get(lua_State* state) { return pushSettings(state, extensionOf(state).host.launcherSettings()); }

int edit(lua_State* state) {
    if (!lua_istable(state, 1))
        luaL_checkstring(state, 1);
    std::vector<std::string> paths = lua_istable(state, 1) ? texts(state, 1) : std::vector{text(state, 1)};
    const int line = static_cast<int>(luaL_optinteger(state, 2, 0));
    luaL_optstring(state, 3, "");
    if (const auto& edit = extensionOf(state).callbacks().edit)
        edit(std::move(paths), line, lua_isnoneornil(state, 3) ? "" : text(state, 3));
    return 0;
}

int openWith(lua_State* state) {
    luaL_checkstring(state, 1);
    extensionOf(state).host.openWith(text(state, 1));
    return 0;
}

int restart(lua_State* state) {
    extensionOf(state).host.restart();
    return 0;
}

int lookForUpdate(lua_State* state) {
    extensionOf(state).host.lookForUpdate();
    return 0;
}

int openSettings(lua_State* state) {
    extensionOf(state).host.openSettings();
    return 0;
}

// "850 B", "3.4 MB", "128 GB", as Windows counts them.
int sizeText(lua_State* state) {
    double bytes = std::max(luaL_checknumber(state, 1), 0.0);
    constexpr const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    size_t unit = 0;
    for (; bytes >= 1000 && unit + 1 < std::size(units); ++unit)
        bytes /= 1024;
    push(state, std::format("{:.{}f} {}", bytes, unit && bytes < 100 ? 1 : 0, units[unit]));
    return 1;
}

// "now", "5 min", "3 h", "2 d", and the day for what is older.
int ageText(lua_State* state) {
    const auto time = static_cast<std::time_t>(luaL_checknumber(state, 1));
    const std::time_t now = std::time(nullptr);
    const auto seconds = static_cast<int64_t>(now - time);
    std::tm then{}, today{};
    if (seconds < 60)
        push(state, "now");
    else if (seconds < 3600)
        push(state, std::format("{} min", seconds / 60));
    else if (seconds < 86400)
        push(state, std::format("{} h", seconds / 3600));
    else if (seconds < 14 * 86400)
        push(state, std::format("{} d", seconds / 86400));
    else if (!localtime_s(&then, &time) && !localtime_s(&today, &now)) {
        constexpr const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        const std::string day = std::format("{} {}", then.tm_mday, months[then.tm_mon]);
        push(state, then.tm_year == today.tm_year ? day : std::format("{} {}", day, then.tm_year + 1900));
    } else
        push(state, "");
    return 1;
}

constexpr ApiFunction api[] = {
    {"size", sizeText}, {"age", ageText}, {"command", command}, {"option", option}, {"item", item}, {"query", query},
    {"show", show}, {"activity", activity}, {"edit", edit}, {"decode", decode}, {"encode", encode},
    {"notify", notifyOwner}, {"openSettings", openSettings}, {"restart", restart}, {"checkForUpdates", lookForUpdate}, {"openWith", openWith}, {"start", start},
    {"fileActions", fileActions}, {"filesActions", filesActions}, {"home", home}, {"pill", pill}, {"on", on},
    {"commands", ExtensionApi::commands}, {"keys", ExtensionApi::keys}, {"showActions", showActionsOf}};

// Those that are written in Lua: glint.missing runs a program and waits for it. Given the table of functions.
constexpr char inLua[] = R"(
    local glint = ...

    function glint.choices(titles, usual)
        local all = { chosen = usual or 1 }
        for i, title in ipairs(titles) do
            all[i] = { title = title, action = function() all.chosen = i end }
        end
        glint.on("close", function() all.chosen = usual or 1 end)
        return all
    end

    function glint.missing(program, title, id)
        if glint.hasProgram(program) then return end
        return { {
            title = "Install " .. title,
            subtitle = "Needed for this, and not on this PC yet. Comes with winget.",
            symbol = "square.and.arrow.down",
            actionTitle = "Install",
            keepOpen = true,
            action = function()
                glint.activity { title = title, text = "Installing" }
                local result, problem = glint.execute { program = "winget", arguments = { "install", "--id", id, "--exact",
                    "--source", "winget", "--silent", "--disable-interactivity", "--accept-source-agreements",
                    "--accept-package-agreements" } }
                if glint.hasProgram(program) then
                    glint.activity { text = "Installed" }
                    glint.notify(title, "Installed")
                    return
                end
                problem = problem or result.code == 0 and "Installed, but not found. Start Glint again."
                for line in (result and result.output or ""):gmatch("[^\r\n]+") do
                    if result.code ~= 0 and line:match("%a%a") then problem = line end
                end
                problem = problem or "winget could not install it"
                glint.activity { text = problem, failed = true }
                glint.notify(title .. " was not installed", problem)
            end,
            actions = { { title = "Look at It First", symbol = "globe", shortcut = "ctrl+o",
                action = function() glint.open("https://winget.run/pkg/" .. id:gsub("%.", "/", 1)) end } },
        } }
    end)";

} // namespace

// The keys of the panel as they are now, for the same.
int ExtensionApi::keys(lua_State* state) {
    lua_newtable(state);
    int position = 0;
    for (const auto& [shortcut, title] : extensionOf(state).host.keys()) {
        lua_createtable(state, 0, 2);
        setField(state, "shortcut", shortcut);
        setField(state, "title", title);
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

// What all the extensions have, for an overview.
int ExtensionApi::commands(lua_State* state) {
    lua_newtable(state);
    int position = 0;
    const auto add = [&](const ExtensionCommand& command) {
        lua_createtable(state, 0, 5);
        setField(state, "extension", command.extension);
        if (!command.keyword.empty())
            setField(state, "keyword", command.keyword);
        setField(state, "title", command.title);
        setField(state, "subtitle", command.subtitle);
        setField(state, "symbol", command.symbol);
        lua_rawseti(state, -2, ++position);
    };
    for (const auto& extension : extensionOf(state).host.extensions_) {
        for (const auto& [keyword, command] : extension->commands)
            add(command.shown);
        std::ranges::for_each(extension->items, add);
    }
    return 1;
}

void ExtensionApi::install(Extension& extension) {
    lua_State* const state = extension.lua.get();
    lua_settop(state, 0);
    lua_newtable(state);
    const auto add = [&](const char* name, lua_CFunction function) {
        lua_pushlightuserdata(state, &extension);
        lua_pushcclosure(state, function, 1);
        lua_setfield(state, -2, name);
    };
    for (const std::span<const ApiFunction> functions : {std::span<const ApiFunction>(api), systemFunctions(), waitingFunctions()})
        for (const auto& [name, function] : functions)
            add(name, function);
    if (!luaL_loadbuffer(state, inLua, sizeof(inLua) - 1, "=glint")) {
        lua_pushvalue(state, -2);
        lua_call(state, 1, 0);
    } else
        lua_pop(state, 1);
    // What was saved the last time, as a table; nil the first time.
    add("load", [](lua_State* state) {
        const Extension& extension = extensionOf(state);
        const auto content = readFile(storageOf(extension, extension.host.storage_));
        if (!content || !pushJson(state, *content))
            lua_pushnil(state);
        return 1;
    });
    add("save", [](lua_State* state) {
        luaL_checkany(state, 1);
        const Extension& extension = extensionOf(state);
        std::error_code error;
        std::filesystem::create_directories(extension.host.storage_, error);
        lua_pushboolean(state, replaceFile(storageOf(extension, extension.host.storage_), toJson(state, 1)));
        return 1;
    });
    const ExtensionHost::Settings& settings = extension.settings();
    const auto setting = settings.find(extension.name);
    if (setting == settings.end() || !pushJson(state, setting->second) || !lua_istable(state, -1)) {
        lua_settop(state, 1);
        lua_newtable(state);
    }
    lua_getfield(state, -1, "keywords");
    if (lua_istable(state, -1)) {
        lua_pushnil(state);
        while (lua_next(state, -2)) {
            if (lua_type(state, -2) == LUA_TSTRING && lua_type(state, -1) == LUA_TSTRING) {
                std::string word = lowercase(lua_tostring(state, -1));
                const std::string was = lowercase(lua_tostring(state, -2));
                if (!word.empty() && !word.contains(' ') && word != was)
                    extension.words[was] = std::move(word);
            }
            lua_pop(state, 1);
        }
    }
    lua_pop(state, 1);
    lua_getfield(state, -1, "preview");
    if (lua_isboolean(state, -1))
        extension.opensPreview = lua_toboolean(state, -1);
    lua_pop(state, 1);
    lua_pushvalue(state, -1);
    lua_setfield(state, LUA_REGISTRYINDEX, optionsTable);
    lua_setfield(state, -2, "options");
    push(state, toUtf8Text(extension.lua.folder()));
    lua_setfield(state, -2, "folder");
    push(state, toUtf8Text(extension.host.storage_.parent_path()));
    lua_setfield(state, -2, "dataFolder");
    setGlint(state, &extension, get, set);
}

void ExtensionApi::withoutSettings(Extension& extension) {
    lua_State* const state = extension.lua.get();
    lua_getglobal(state, "glint");
    for (const char* const name : {"alias", "hotkey", "key", "extension"}) {
        lua_pushcfunction(state, [](lua_State*) { return 0; });
        lua_setfield(state, -2, name);
    }
    lua_pop(state, 1);
}

} // namespace launcher
