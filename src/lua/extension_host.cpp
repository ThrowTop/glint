#include "lua/extension_host.h"

#include "lua/state.h"
#include "platform/windows_actions.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <map>
#include <system_error>
#include <utility>

namespace launcher {

using namespace std::chrono_literals;

// An extension with its Lua state.
class Extension {
public:
    Extension(
        std::string name, const std::filesystem::path& folder, size_t index, const ExtensionHost::Callbacks& callbacks)
        : name(std::move(name)),
          index(index),
          callbacks(callbacks),
          lua(folder, [this](std::string text) { report(text); }) {}

    void report(std::string_view text) const { callbacks.report(std::format("{}: {}", name, text)); }

    bool finished(const LuaState::Call& call) const {
        if (call.outcome == LuaState::Outcome::failed)
            report(call.error);
        return call.outcome == LuaState::Outcome::done;
    }

    // The rows a handler gives for the text. Empty when it fails or is abandoned.
    std::vector<ExtensionRow> ask(
        int handler, std::string_view text, uint64_t query, const std::function<bool()>& abandon);

    std::string name;
    size_t index;
    const ExtensionHost::Callbacks& callbacks;
    LuaState lua;
    std::map<std::string, int> commands; // by keyword
    std::vector<int> queries;

    // The functions of the rows that can still be on the screen, by query.
    struct Shown {
        uint64_t query = 0;
        std::vector<int> functions;
    };
    std::deque<Shown> shown;
};

namespace {

Extension& extensionOf(lua_State* state) {
    return *static_cast<Extension*>(lua_touserdata(state, lua_upvalueindex(1)));
}

std::string lowercase(std::string_view text) {
    std::string result(text);
    for (char& c : result)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    return result;
}

int command(lua_State* state) {
    const char* const keyword = luaL_checkstring(state, 1);
    luaL_argcheck(state, *keyword != 0 && !std::strchr(keyword, ' '), 1, "has to be one word");
    luaL_checktype(state, 2, LUA_TFUNCTION);
    lua_settop(state, 2);
    const int function = luaL_ref(state, LUA_REGISTRYINDEX);
    extensionOf(state).commands[lowercase(keyword)] = function;
    return 0;
}

int query(lua_State* state) {
    luaL_checktype(state, 1, LUA_TFUNCTION);
    lua_settop(state, 1);
    extensionOf(state).queries.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
    return 0;
}

int open(lua_State* state) {
    const char* const target = luaL_checkstring(state, 1);
    lua_pushboolean(state, openItem(target, OpenMode::normal));
    return 1;
}

int run(lua_State* state) {
    const char* const program = luaL_checkstring(state, 1);
    const char* const arguments = luaL_optstring(state, 2, "");
    lua_pushboolean(state, runProgram(program, arguments, lua_toboolean(state, 3)));
    return 1;
}

int copy(lua_State* state) {
    size_t length = 0;
    const char* const text = luaL_checklstring(state, 1, &length);
    lua_pushboolean(state, copyText({text, length}));
    return 1;
}

int processes(lua_State* state) {
    const std::vector<Process> running = runningProcesses();
    lua_createtable(state, static_cast<int>(running.size()), 0);
    int position = 0;
    for (const Process& process : running) {
        lua_createtable(state, 0, 3);
        lua_pushnumber(state, process.id);
        lua_setfield(state, -2, "id");
        lua_pushlstring(state, process.name.data(), process.name.size());
        lua_setfield(state, -2, "name");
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

constexpr std::pair<const char*, lua_CFunction> api[] = {{"command", command}, {"query", query}, {"open", open},
    {"run", run}, {"copy", copy}, {"processes", processes}, {"endProcess", endProcess}};

} // namespace

std::vector<ExtensionRow> Extension::ask(
    int handler, std::string_view text, uint64_t query, const std::function<bool()>& abandon) {
    lua_State* const state = lua.get();
    lua_rawgeti(state, LUA_REGISTRYINDEX, handler);
    lua_pushlstring(state, text.data(), text.size());
    if (!finished(lua.call(1, 1, 1s, abandon)))
        return {};

    std::vector<ExtensionRow> rows;
    std::vector<int> functions;
    // Takes the function off the stack, or whatever else is there.
    const auto keep = [&](std::string title, std::vector<ExtensionAction>& actions) {
        if (!lua_isfunction(state, -1)) {
            lua_pop(state, 1);
            return;
        }
        const int function = luaL_ref(state, LUA_REGISTRYINDEX);
        functions.push_back(function);
        actions.push_back({std::move(title), function});
    };
    const auto rawField = [&](const char* field) {
        lua_pushstring(state, field);
        lua_rawget(state, -2);
    };
    if (lua_istable(state, -1)) {
        const size_t count = std::min<size_t>(lua_objlen(state, -1), 50);
        for (size_t i = 1; i <= count; ++i) {
            lua_rawgeti(state, -1, static_cast<int>(i));
            if (lua_istable(state, -1)) {
                ExtensionRow row;
                row.extension = index;
                row.query = query;
                row.title = stringField(state, "title");
                row.subtitle = stringField(state, "subtitle");
                if (const std::string icon = stringField(state, "icon"); !icon.empty())
                    row.icon = toUtf8Text(lua.folder() / std::u8string(icon.begin(), icon.end()));
                rawField("action");
                keep("Open", row.actions);
                rawField("actions");
                if (lua_istable(state, -1)) {
                    const size_t more = std::min<size_t>(lua_objlen(state, -1), 20);
                    for (size_t j = 1; j <= more; ++j) {
                        lua_rawgeti(state, -1, static_cast<int>(j));
                        if (lua_istable(state, -1)) {
                            std::string title = stringField(state, "title");
                            rawField("action");
                            keep(std::move(title), row.actions);
                        }
                        lua_pop(state, 1);
                    }
                }
                lua_pop(state, 1);
                if (row.title.empty())
                    report("a row without a title");
                else
                    rows.push_back(std::move(row));
            }
            lua_pop(state, 1);
        }
    } else if (!lua_isnil(state, -1)) {
        report("a query has to return a list of rows");
    }
    lua_pop(state, 1);

    if (!functions.empty()) {
        if (shown.empty() || shown.back().query != query)
            shown.push_back({query, {}});
        shown.back().functions.append_range(functions);
        // The rows before these stay on the screen until these arrive, and Enter can come in between.
        while (shown.size() > 2) {
            for (const int function : shown.front().functions)
                luaL_unref(state, LUA_REGISTRYINDEX, function);
            shown.pop_front();
        }
    }
    return rows;
}

ExtensionHost::ExtensionHost(std::vector<std::filesystem::path> folders, Callbacks callbacks)
    : folders_(std::move(folders)), callbacks_(std::move(callbacks)), thread_([this] { work(); }) {}

ExtensionHost::~ExtensionHost() {
    stop_ = true;
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void ExtensionHost::query(uint64_t number, std::string text) {
    newest_ = number;
    {
        const std::lock_guard lock(mutex_);
        next_ = {number, std::move(text)};
    }
    wake_.notify_one();
}

void ExtensionHost::run(const ExtensionRow& row, size_t action) {
    if (action >= row.actions.size())
        return;
    {
        const std::lock_guard lock(mutex_);
        runs_.push_back({row.extension, row.query, row.actions[action].function});
    }
    wake_.notify_one();
}

void ExtensionHost::work() {
    // For opening programs through the shell.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    load();
    while (true) {
        std::optional<Run> run;
        std::optional<Query> query;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || next_ || !runs_.empty(); });
            if (stopping_)
                break;
            if (!runs_.empty()) {
                run = runs_.front();
                runs_.pop_front();
            } else {
                query = std::exchange(next_, std::nullopt);
            }
        }
        if (query)
            answer(*query);
        if (!run)
            continue;
        // A row can be from before the extensions were loaded again.
        if (run->extension >= extensions_.size())
            continue;
        Extension& extension = *extensions_[run->extension];
        const bool known = std::ranges::any_of(extension.shown, [&](const Extension::Shown& shown) {
            return shown.query == run->query && std::ranges::contains(shown.functions, run->function);
        });
        if (known) {
            lua_rawgeti(extension.lua.get(), LUA_REGISTRYINDEX, run->function);
            extension.finished(extension.lua.call(0, 0, 10s, [this] { return stop_.load(); }));
        }
    }
    extensions_.clear();
    if (SUCCEEDED(com))
        CoUninitialize();
}

void ExtensionHost::load() {
    std::map<std::string, std::filesystem::path> found;
    for (const std::filesystem::path& folder : folders_) {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
            if (std::filesystem::exists(entry.path() / "init.lua", error))
                found[toUtf8Text(entry.path().filename())] = entry.path();
        }
    }
    for (const auto& [name, folder] : found) {
        if (stop_)
            return;
        auto extension = std::make_unique<Extension>(name, folder, extensions_.size(), callbacks_);
        lua_State* const state = extension->lua.get();
        lua_newtable(state);
        for (const auto& [function, implementation] : api) {
            lua_pushlightuserdata(state, extension.get());
            lua_pushcclosure(state, implementation, 1);
            lua_setfield(state, -2, function);
        }
        lua_pushstring(state, toUtf8Text(folder).c_str());
        lua_setfield(state, -2, "folder");
        lua_setglobal(state, "launcher");
        if (extension->finished(extension->lua.run(folder / "init.lua", 5s, [this] { return stop_.load(); })))
            extensions_.push_back(std::move(extension));
    }
}

void ExtensionHost::answer(const Query& query) {
    const std::function<bool()> abandon = [&] { return stop_ || newest_ != query.number; };
    std::string_view text = query.text;
    text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
    const size_t end = std::min(text.find(' '), text.size());
    const std::string keyword = lowercase(text.substr(0, end));
    std::string_view rest = text.substr(end);
    rest.remove_prefix(std::min(rest.find_first_not_of(' '), rest.size()));

    std::vector<std::pair<Extension*, int>> handlers;
    for (const auto& extension : extensions_) {
        if (const auto found = extension->commands.find(keyword); found != extension->commands.end())
            handlers.emplace_back(extension.get(), found->second);
    }
    const bool isCommand = !handlers.empty();
    if (!isCommand && !text.empty()) {
        for (const auto& extension : extensions_) {
            for (const int handler : extension->queries)
                handlers.emplace_back(extension.get(), handler);
        }
    }
    for (const auto& [extension, handler] : handlers) {
        std::vector<ExtensionRow> rows = extension->ask(handler, isCommand ? rest : text, query.number, abandon);
        if (abandon())
            return;
        if (!rows.empty())
            callbacks_.rows(query.number, std::move(rows), false);
    }
    callbacks_.rows(query.number, {}, true);
}

} // namespace launcher
