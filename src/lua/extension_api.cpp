#include "lua/extension.h"

#include "core/hotkey.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "lua/json.h"
#include "platform/windows_actions.h"
#include "platform/windows_apps.h"
#include "platform/windows_database.h"
#include "platform/windows_desktop.h"
#include "platform/windows_media.h"
#include "platform/windows_program.h"
#include "platform/windows_screen.h"
#include "platform/windows_web.h"
#include "platform/windows_winrt.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <format>
#include <mutex>

namespace launcher {
namespace {

// Lua's errors leave a function without its C++ objects being destroyed. So these check what they were given first, and
// make nothing with a destructor before that.

Extension& extensionOf(lua_State* state) {
    return *static_cast<Extension*>(lua_touserdata(state, lua_upvalueindex(1)));
}

std::string text(lua_State* state, int index) {
    size_t length = 0;
    const char* const value = lua_tolstring(state, index, &length);
    return value ? std::string(value, length) : std::string();
}

void push(lua_State* state, std::string_view value) { lua_pushlstring(state, value.data(), value.size()); }

void setField(lua_State* state, const char* name, std::string_view value) {
    push(state, value);
    lua_setfield(state, -2, name);
}

std::filesystem::path pathOf(const std::string& text) { return std::u8string(text.begin(), text.end()); }

// The texts in the table at the index.
std::vector<std::string> texts(lua_State* state, int index) {
    std::vector<std::string> all;
    for (size_t i = 1; i <= lua_objlen(state, index); ++i) {
        lua_rawgeti(state, index, static_cast<int>(i));
        all.push_back(text(state, -1));
        lua_pop(state, 1);
    }
    return all;
}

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
        .index = extension.index});
    readShortcuts(state, extension.items.back());
    return 0;
}

int query(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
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
    if (!task || task->query)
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

int open(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, openItem(text(state, 1), OpenMode::normal));
    return 1;
}

int run(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!lua_istable(state, 2))
        luaL_optstring(state, 2, "");
    const bool hidden = lua_toboolean(state, 3);
    const std::string arguments = lua_istable(state, 2) ? commandLine(texts(state, 2)) : text(state, 2);
    lua_pushboolean(state, runProgram(text(state, 1), arguments, hidden));
    return 1;
}

// The whole file, or nil and why not: "missing" when there is none.
int readWhole(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::filesystem::path file = pathOf(text(state, 1));
    if (const auto content = readFile(file)) {
        push(state, *content);
        return 1;
    }
    std::error_code error;
    const bool missing = !std::filesystem::exists(file, error) && !error;
    lua_pushnil(state);
    push(state, missing ? "missing" : "it cannot be opened");
    return 2;
}

int writeWhole(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    lua_pushboolean(state, replaceFile(pathOf(text(state, 1)), text(state, 2)));
    return 1;
}

int showFile(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, showInFolder(text(state, 1)));
    return 1;
}

int copy(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, copyText(text(state, 1)));
    return 1;
}

int clipboard(lua_State* state) {
    push(state, clipboardText());
    return 1;
}

int processes(lua_State* state) {
    const std::vector<Process> running = runningProcesses();
    lua_createtable(state, static_cast<int>(running.size()), 0);
    int position = 0;
    for (const Process& process : running) {
        lua_createtable(state, 0, 4);
        lua_pushnumber(state, process.id);
        lua_setfield(state, -2, "id");
        setField(state, "name", process.name);
        setField(state, "path", process.path);
        lua_pushnumber(state, static_cast<double>(process.memory));
        lua_setfield(state, -2, "memory");
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int endProcess(lua_State* state) {
    const auto id = static_cast<uint32_t>(luaL_checknumber(state, 1));
    const char* const name = luaL_checkstring(state, 2);
    lua_pushboolean(state, launcher::endProcess(id, name));
    return 1;
}

int apps(lua_State* state) {
    const std::vector<InstalledApp> all = installedApps();
    lua_createtable(state, static_cast<int>(all.size()), 0);
    int position = 0;
    for (const InstalledApp& app : all) {
        lua_createtable(state, 0, 9);
        setField(state, "id", app.id);
        setField(state, "title", app.title);
        setField(state, "version", app.version);
        setField(state, "publisher", app.publisher);
        setField(state, "folder", app.folder);
        setField(state, "icon", app.icon);
        setField(state, "command", app.command);
        lua_pushnumber(state, static_cast<double>(app.size));
        lua_setfield(state, -2, "size");
        lua_pushnumber(state, static_cast<double>(app.time));
        lua_setfield(state, -2, "time");
        lua_pushboolean(state, app.package);
        lua_setfield(state, -2, "package");
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int uninstall(lua_State* state) {
    lua_pushboolean(state, uninstallApp(luaL_checkstring(state, 1)));
    return 1;
}

int windows(lua_State* state) {
    const std::vector<OpenWindow> open = openWindows();
    lua_createtable(state, static_cast<int>(open.size()), 0);
    int position = 0;
    for (const OpenWindow& window : open) {
        lua_createtable(state, 0, 4);
        lua_pushnumber(state, static_cast<double>(window.id));
        lua_setfield(state, -2, "id");
        setField(state, "title", window.title);
        setField(state, "program", window.program);
        lua_pushboolean(state, window.minimized);
        lua_setfield(state, -2, "minimized");
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int showWindow(lua_State* state) {
    lua_pushboolean(state, launcher::showWindow(static_cast<uint64_t>(luaL_checknumber(state, 1))));
    return 1;
}

int closeWindow(lua_State* state) {
    lua_pushboolean(state, launcher::closeWindow(static_cast<uint64_t>(luaL_checknumber(state, 1))));
    return 1;
}

int userFolder(lua_State* state) {
    const std::string folder = knownFolder(luaL_checkstring(state, 1));
    if (folder.empty())
        lua_pushnil(state);
    else
        push(state, folder);
    return 1;
}

void pushEntry(lua_State* state, const std::filesystem::directory_entry& entry) {
    lua_createtable(state, 0, 5);
    setField(state, "name", toUtf8Text(entry.path().filename()));
    setField(state, "path", toUtf8Text(entry.path()));
    std::error_code ignored;
    const bool isFolder = entry.is_directory(ignored);
    lua_pushboolean(state, isFolder);
    lua_setfield(state, -2, "folder");
    const uintmax_t size = isFolder ? 0 : entry.file_size(ignored);
    lua_pushnumber(state, ignored ? 0 : static_cast<double>(size));
    lua_setfield(state, -2, "size");
    const auto changed = entry.last_write_time(ignored);
    // Of what is gone already or may not be asked.
    const auto time = ignored ? std::chrono::system_clock::time_point()
                              : std::chrono::clock_cast<std::chrono::system_clock>(changed);
    lua_pushnumber(state, static_cast<double>(std::chrono::system_clock::to_time_t(time)));
    lua_setfield(state, -2, "time");
}

int info(lua_State* state) {
    luaL_checkstring(state, 1);
    std::error_code error;
    const std::filesystem::directory_entry entry(pathOf(text(state, 1)), error);
    if (error || !entry.exists(error))
        return 0;
    pushEntry(state, entry);
    return 1;
}

int makeFolder(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::filesystem::path folder = pathOf(text(state, 1));
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    lua_pushboolean(state, std::filesystem::is_directory(folder, error));
    return 1;
}

// The files and folders in a folder, or nothing when it cannot be read.
int list(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::string folder = text(state, 1);
    std::error_code error;
    std::filesystem::directory_iterator entries(
        std::u8string(folder.begin(), folder.end()), std::filesystem::directory_options::skip_permission_denied, error);
    if (error)
        return 0;
    lua_newtable(state);
    int position = 0;
    for (; entries != std::filesystem::directory_iterator() && position < 20000; entries.increment(error)) {
        if (error)
            break;
        pushEntry(state, *entries);
        lua_rawseti(state, -2, ++position);
    }
    return 1;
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

// What waits yields, and its results come from the thread that did the work. Not possible while init.lua runs.
bool canWait(lua_State* state) {
    const bool main = lua_pushthread(state);
    lua_pop(state, 1);
    const Extension& extension = extensionOf(state);
    return !main && extension.running && extension.running->thread == state;
}

int waiting(lua_State* state, LuaWait wait) {
    extensionOf(state).wait = std::move(wait);
    return 0;
}

constexpr char onlyInHandlers[] = "can only be used in a query or an action";

int wait(lua_State* state) {
    const double seconds = luaL_checknumber(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [seconds](std::stop_token stop, const auto&) -> LuaResults {
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        wake.wait_for(lock, stop, std::chrono::duration<double>(seconds), [] { return false; });
        return [](lua_State*) { return 0; };
    });
    return lua_yield(state, 0);
}

int paste(lua_State* state) {
    luaL_optstring(state, 1, "");
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    if (!lua_isnoneornil(state, 1) && !copyText(text(state, 1))) {
        lua_pushboolean(state, false);
        return 1;
    }
    waiting(state, [](std::stop_token stop, const auto&) -> LuaResults {
        return [done = pasteIntoFront(stop)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

WebRequest readRequest(lua_State* state) {
    WebRequest request{.address = text(state, 1)};
    if (!lua_istable(state, 2))
        return request;
    lua_settop(state, 2);
    if (std::string method = stringField(state, "method"); !method.empty())
        request.method = std::move(method);
    request.body = stringField(state, "body");
    lua_pushstring(state, "headers");
    lua_rawget(state, 2);
    if (lua_istable(state, -1)) {
        lua_pushnil(state);
        while (lua_next(state, -2)) {
            if (lua_type(state, -2) == LUA_TSTRING && lua_isstring(state, -1))
                request.headers.emplace_back(lua_tostring(state, -2), lua_tostring(state, -1));
            lua_pop(state, 1);
        }
    }
    return request;
}

int fetch(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [request = readRequest(state)](std::stop_token stop, const auto&) -> LuaResults {
        return [answer = launcher::fetch(request, stop)](lua_State* state) {
            if (!answer.status) {
                lua_pushnil(state);
                push(state, answer.error);
                return 2;
            }
            lua_createtable(state, 0, 3);
            lua_pushnumber(state, answer.status);
            lua_setfield(state, -2, "status");
            lua_pushboolean(state, answer.status >= 200 && answer.status < 300);
            lua_setfield(state, -2, "ok");
            setField(state, "body", answer.body);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// Rows as tables by the names of the columns, or nil and why not.
int database(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state,
        [file = text(state, 1), question = text(state, 2),
            values = lua_istable(state, 3) ? texts(state, 3) : std::vector<std::string>()](
            std::stop_token stop, const auto&) -> LuaResults {
            return [answer = askDatabase(file, question, values, stop)](lua_State* state) {
                if (!answer.error.empty()) {
                    lua_pushnil(state);
                    push(state, answer.error);
                    return 2;
                }
                lua_createtable(state, static_cast<int>(answer.rows.size()), 0);
                for (size_t i = 0; i < answer.rows.size(); ++i) {
                    lua_createtable(state, 0, static_cast<int>(answer.columns.size()));
                    for (size_t j = 0; j < answer.columns.size(); ++j) {
                        push(state, answer.columns[j]);
                        if (const auto number = std::get_if<double>(&answer.rows[i][j]))
                            lua_pushnumber(state, *number);
                        else if (const auto words = std::get_if<std::string>(&answer.rows[i][j]))
                            push(state, *words);
                        else
                            lua_pushnil(state);
                        lua_rawset(state, -3);
                    }
                    lua_rawseti(state, -2, static_cast<int>(i) + 1);
                }
                return 1;
            };
        });
    return lua_yield(state, 0);
}

ProgramCall readCall(lua_State* state) {
    ProgramCall call;
    lua_settop(state, 1);
    call.program = stringField(state, "program");
    call.input = stringField(state, "input");
    call.folder = stringField(state, "folder");
    lua_pushstring(state, "arguments");
    lua_rawget(state, 1);
    if (lua_istable(state, -1)) {
        call.arguments = texts(state, lua_gettop(state));
    }
    lua_pushstring(state, "line");
    lua_rawget(state, 1);
    if (lua_isfunction(state, -1))
        extensionOf(state).running->lineFunction = luaL_ref(state, LUA_REGISTRYINDEX);
    return call;
}

int execute(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    ProgramCall call = readCall(state);
    const bool lines = extensionOf(state).running->lineFunction != 0;
    waiting(state, [call = std::move(call), lines](std::stop_token stop, const auto& line) -> LuaResults {
        const ProgramResult result = runForOutput(call, stop, lines ? line : std::function<void(std::string)>());
        return [result](lua_State* state) {
            if (!result.started) {
                lua_pushnil(state);
                push(state, result.errors);
                return 2;
            }
            lua_createtable(state, 0, 3);
            lua_pushnumber(state, result.code);
            lua_setfield(state, -2, "code");
            setField(state, "output", result.output);
            setField(state, "errors", result.errors);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

void pushFiles(lua_State* state, const std::vector<FoundFile>& files) {
    lua_createtable(state, static_cast<int>(files.size()), 0);
    int position = 0;
    for (const FoundFile& file : files) {
        lua_createtable(state, 0, 4);
        setField(state, "path", file.path);
        lua_pushboolean(state, file.folder);
        lua_setfield(state, -2, "folder");
        lua_pushnumber(state, static_cast<double>(file.size));
        lua_setfield(state, -2, "size");
        lua_pushnumber(state, static_cast<double>(file.time));
        lua_setfield(state, -2, "time");
        lua_rawseti(state, -2, ++position);
    }
}

int findFiles(lua_State* state) {
    luaL_checkstring(state, 1);
    const double count = luaL_optnumber(state, 2, 50);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    std::vector<std::string> folders;
    if (lua_istable(state, 3))
        folders = texts(state, 3);
    waiting(state,
        [&files = extensionOf(state).files(), wanted = text(state, 1), folders = std::move(folders),
            count = static_cast<size_t>(std::clamp(count, 1.0, 1000.0))](
            std::stop_token stop, const auto&) -> LuaResults {
            return [found = files.find(wanted, folders, count, stop)](lua_State* state) {
                pushFiles(state, found);
                return 1;
            };
        });
    return lua_yield(state, 0);
}

// Gives nothing while Windows keeps no history.
int clipboardHistoryOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    std::error_code error;
    const std::string folder = toUtf8Text(std::filesystem::temp_directory_path(error) / "launcher-clipboard");
    waiting(state, [folder](std::stop_token, const auto&) -> LuaResults {
        return [history = clipboardHistory(folder)](lua_State* state) {
            if (!history.enabled)
                return 0;
            lua_createtable(state, static_cast<int>(history.entries.size()), 0);
            int position = 0;
            for (const ClipboardEntry& entry : history.entries) {
                lua_createtable(state, 0, 4);
                setField(state, "id", entry.id);
                if (!entry.text.empty())
                    setField(state, "text", entry.text);
                else
                    setField(state, "image", entry.image);
                lua_pushnumber(state, static_cast<double>(entry.time));
                lua_setfield(state, -2, "time");
                lua_rawseti(state, -2, ++position);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// For pictures that are only looked at.
std::string temporaryFolder(const char* name) {
    std::error_code error;
    return toUtf8Text(std::filesystem::temp_directory_path(error) / name);
}

int mediaOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token, const auto&) -> LuaResults {
        return [sessions = mediaSessions(temporaryFolder("launcher-media"))](lua_State* state) {
            lua_createtable(state, static_cast<int>(sessions.size()), 0);
            int position = 0;
            for (const MediaSession& session : sessions) {
                lua_createtable(state, 0, 9);
                setField(state, "app", session.app);
                setField(state, "title", session.title);
                setField(state, "artist", session.artist);
                setField(state, "album", session.album);
                if (!session.picture.empty())
                    setField(state, "picture", session.picture);
                lua_pushboolean(state, session.playing);
                lua_setfield(state, -2, "playing");
                lua_pushboolean(state, session.current);
                lua_setfield(state, -2, "current");
                lua_pushnumber(state, session.position);
                lua_setfield(state, -2, "position");
                lua_pushnumber(state, session.duration);
                lua_setfield(state, -2, "duration");
                lua_rawseti(state, -2, ++position);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int controlMediaOf(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    const double value = luaL_optnumber(state, 3, 0);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [app = text(state, 1), action = text(state, 2), value](std::stop_token, const auto&) -> LuaResults {
        return [done = controlMedia(app, action, value)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// Waits for work that gives a text or nothing.
int waitForText(lua_State* state, std::function<std::optional<std::string>(std::stop_token)> work) {
    waiting(state, [work = std::move(work)](std::stop_token stop, const auto&) -> LuaResults {
        return [found = work(stop)](lua_State* state) {
            if (found)
                push(state, *found);
            else
                lua_pushnil(state);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int pickColorOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, pickColor);
}

int captureRegionOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(
        state, [](std::stop_token stop) { return captureRegion(temporaryFolder("launcher-screen"), stop); });
}

int clipboardPictureOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [](std::stop_token) { return clipboardPicture(temporaryFolder("launcher-screen")); });
}

int textInPictureOf(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [file = text(state, 1)](std::stop_token) { return textInPicture(file); });
}

int selectedTextOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [](std::stop_token stop) -> std::optional<std::string> {
        std::string found = selectedText(stop);
        return found.empty() ? std::nullopt : std::optional(std::move(found));
    });
}

int selectedFilesOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token stop, const auto&) -> LuaResults {
        return [files = selectedFiles(stop)](lua_State* state) {
            lua_createtable(state, static_cast<int>(files.size()), 0);
            for (int i = 0; const std::string& file : files) {
                push(state, file);
                lua_rawseti(state, -2, ++i);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int showActionsOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    extensionOf(state).host.chooseFiles(texts(state, 1));
    return 0;
}

int recycleOf(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, recycle(text(state, 1)));
    return 1;
}

int move(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    lua_pushboolean(state, moveFile(text(state, 1), text(state, 2)));
    return 1;
}

int copyFilesOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_pushboolean(state, copyFiles(texts(state, 1)));
    return 1;
}

int copyPictureOf(lua_State* state) {
    lua_pushboolean(state, copyPicture(luaL_checkstring(state, 1)));
    return 1;
}

int restoreClipboard(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, restoreClipboardEntry(text(state, 1)));
    return 1;
}

int deleteClipboard(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, deleteClipboardEntry(text(state, 1)));
    return 1;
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

constexpr std::pair<const char*, lua_CFunction> api[] = {{"size", sizeText}, {"age", ageText}, {"command", command}, {"option", option}, {"item", item}, {"query", query},
    {"show", show}, {"activity", activity}, {"open", open}, {"edit", edit}, {"run", run}, {"readFile", readWhole},
    {"writeFile", writeWhole}, {"showFile", showFile}, {"copy", copy}, {"paste", paste}, {"clipboard", clipboard},
    {"processes", processes}, {"endProcess", endProcess}, {"apps", apps}, {"uninstall", uninstall}, {"windows", windows}, {"showWindow", showWindow},
    {"closeWindow", closeWindow}, {"userFolder", userFolder}, {"list", list}, {"decode", decode}, {"encode", encode},
    {"wait", wait}, {"fetch", fetch}, {"database", database}, {"execute", execute}, {"findFiles", findFiles},
    {"clipboardHistory", clipboardHistoryOf}, {"restoreClipboard", restoreClipboard},
    {"deleteClipboard", deleteClipboard}, {"notify", notifyOwner}, {"openSettings", openSettings},
    {"openWith", openWith}, {"start", start}, {"fileActions", fileActions}, {"filesActions", filesActions}, {"home", home}, {"on", on}, {"commands", ExtensionApi::commands}, {"keys", ExtensionApi::keys}, {"media", mediaOf}, {"controlMedia", controlMediaOf},
    {"pickColor", pickColorOf}, {"captureRegion", captureRegionOf}, {"clipboardPicture", clipboardPictureOf},
    {"textInPicture", textInPictureOf}, {"selectedText", selectedTextOf}, {"selectedFiles", selectedFilesOf}, {"showActions", showActionsOf}, {"copyFiles", copyFilesOf}, {"copyPicture", copyPictureOf},
    {"recycle", recycleOf}, {"move", move}, {"info", info}, {"makeFolder", makeFolder}};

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
    for (const auto& [name, function] : api)
        add(name, function);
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
