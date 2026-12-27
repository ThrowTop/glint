#include "lua/state.h"

#include "core/store.h"
#include "lua/json.h"
#include "platform/windows_environment.h"

#include <format>
#include <optional>

namespace launcher {
namespace {

LuaState& stateOf(lua_State* state) { return *static_cast<LuaState*>(lua_touserdata(state, lua_upvalueindex(1))); }

// Lua's errors leave a function without its C++ objects being destroyed, so in the functions Lua calls the C++ work is
// in a helper that has returned before lua_error.

void printArguments(lua_State* state) {
    std::string text;
    for (int i = 1; i <= lua_gettop(state); ++i) {
        size_t length = 0;
        const char* part = lua_tolstring(state, i, &length);
        text += i > 1 ? "\t" : "";
        text += part ? std::string(part, length) : std::string(luaL_typename(state, i));
    }
    stateOf(state).print(std::move(text));
}

int print(lua_State* state) {
    printArguments(state);
    return 0;
}

void pushVariable(lua_State* state, const char* name) {
    if (const std::optional<std::string> value = environmentVariable(name))
        lua_pushlstring(state, value->data(), value->size());
    else
        lua_pushnil(state);
}

// Lua's own has the values from the start of the process.
int getVariable(lua_State* state) {
    pushVariable(state, luaL_checkstring(state, 1));
    return 1;
}

// Leaves the loaded file or a message on the stack.
int loadFile(lua_State* state, const std::filesystem::path& file) {
    const std::optional<std::string> content = readFile(file);
    if (!content) {
        lua_pushfstring(state, "%s cannot be read", toUtf8Text(file).c_str());
        return LUA_ERRFILE;
    }
    std::string_view code = *content;
    if (code.starts_with("\xEF\xBB\xBF"))
        code.remove_prefix(3);
    return luaL_loadbuffer(state, code.data(), code.size(), ("@" + toUtf8Text(file)).c_str());
}

int findModule(lua_State* state) {
    std::string name = luaL_checkstring(state, 1);
    for (char& c : name)
        c = c == '.' ? '/' : c;
    const std::u8string wide(name.begin(), name.end());
    const std::filesystem::path file = stateOf(state).folder() / (std::filesystem::path(wide) += ".lua");
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        if (name == "json") {
            lua_pushcfunction(state, openJson);
            return 1;
        }
        lua_pushfstring(state, "\n\tno file '%s'", toUtf8Text(file).c_str());
        return 1;
    }
    return loadFile(state, file) == 0 ? 1 : -1;
}

// Lua's own search opens files by names in the system's code page, which not every folder has.
int moduleLoader(lua_State* state) {
    const int found = findModule(state);
    return found < 0 ? lua_error(state) : found;
}

int describeError(lua_State* state) {
    const char* const message = lua_tostring(state, 1);
    luaL_traceback(state, state, message ? message : "an error that is not text", 1);
    return 1;
}

constexpr char selfKey = 0;

} // namespace

LuaState::LuaState(std::filesystem::path folder, std::function<void(std::string)> print)
    : state_(luaL_newstate()), folder_(std::move(folder)), print_(std::move(print)) {
    luaL_openlibs(state_);

    lua_pushlightuserdata(state_, const_cast<char*>(&selfKey));
    lua_pushlightuserdata(state_, this);
    lua_rawset(state_, LUA_REGISTRYINDEX);

    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, launcher::print, 1);
    lua_setglobal(state_, "print");

    lua_getglobal(state_, "os");
    lua_pushcfunction(state_, getVariable);
    lua_setfield(state_, -2, "getenv");
    lua_pop(state_, 1);

    lua_getglobal(state_, "package");
    lua_getfield(state_, -1, "loaders");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, moduleLoader, 1);
    lua_rawseti(state_, -2, 2);
    lua_pop(state_, 2);
}

LuaState::~LuaState() { lua_close(state_); }

void LuaState::hook(lua_State* state, lua_Debug*) {
    lua_pushlightuserdata(state, const_cast<char*>(&selfKey));
    lua_rawget(state, LUA_REGISTRYINDEX);
    LuaState& self = *static_cast<LuaState*>(lua_touserdata(state, -1));
    lua_pop(state, 1);
    if (self.abandon_ && *self.abandon_ && (*self.abandon_)())
        self.stopped_ = Outcome::abandoned;
    else if (std::chrono::steady_clock::now() >= self.deadline_)
        self.stopped_ = Outcome::failed;
    else
        return;
    // At every instruction from here on: code that catches this error with pcall is stopped as soon as pcall returns,
    // and cannot begin again.
    lua_sethook(state, hook, LUA_MASKCOUNT, 1);
    luaL_error(state, "took too long");
}

void LuaState::begin(std::chrono::milliseconds limit, const std::function<bool()>& abandon) {
    deadline_ = std::chrono::steady_clock::now() + limit;
    abandon_ = &abandon;
    stopped_ = Outcome::done;
    lua_sethook(state_, hook, LUA_MASKCOUNT, 1000);
}

// Takes the message off the stack when there is one.
LuaState::Call LuaState::end(int status, lua_State* thread) {
    lua_sethook(state_, nullptr, 0, 0);
    abandon_ = nullptr;
    if (status == 0)
        return {};
    if (status == LUA_YIELD)
        return {Outcome::waiting, ""};
    const char* const message = lua_tostring(thread, -1);
    Call result = {stopped_ == Outcome::abandoned ? Outcome::abandoned : Outcome::failed,
        message ? message : "an error without a message"};
    lua_pop(thread, 1);
    return result;
}

LuaState::Call LuaState::call(
    int arguments, int results, std::chrono::milliseconds limit, const std::function<bool()>& abandon) {
    const int function = lua_gettop(state_) - arguments;
    lua_pushcfunction(state_, describeError);
    lua_insert(state_, function);
    begin(limit, abandon);
    const Call result = end(lua_pcall(state_, arguments, results, function), state_);
    lua_remove(state_, function);
    return result;
}

LuaState::Call LuaState::resume(
    lua_State* thread, int arguments, std::chrono::milliseconds limit, const std::function<bool()>& abandon) {
    begin(limit, abandon);
    const int status = lua_resume(thread, arguments);
    if (status != 0 && status != LUA_YIELD) {
        // The thread's stack is still as it was at the error.
        const char* const message = lua_tostring(thread, -1);
        luaL_traceback(thread, thread, message ? message : "an error that is not text", 0);
    }
    return end(status, thread);
}

LuaState::Call LuaState::run(
    const std::filesystem::path& file, std::chrono::milliseconds limit, const std::function<bool()>& abandon) {
    if (loadFile(state_, file) != 0) {
        const char* const message = lua_tostring(state_, -1);
        Call result = {Outcome::failed, message ? message : ""};
        lua_pop(state_, 1);
        return result;
    }
    return call(0, 0, limit, abandon);
}

std::string stringField(lua_State* state, const char* name) {
    lua_pushstring(state, name);
    lua_rawget(state, -2);
    std::string result;
    // lua_isstring is also true for numbers.
    if (lua_isstring(state, -1)) {
        size_t length = 0;
        const char* const text = lua_tolstring(state, -1, &length);
        result.assign(text, length);
    }
    lua_pop(state, 1);
    return result;
}

std::string toUtf8Text(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

} // namespace launcher
