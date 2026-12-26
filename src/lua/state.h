#pragma once

#include <lua.hpp>

#include <chrono>
#include <filesystem>
#include <functional>
#include <string>

namespace launcher {

// One Lua state, used by one thread. Every call into it has a time limit and gives errors back as text.
class LuaState {
public:
    // Files of the folder can be loaded with require. Text from print goes to the function.
    LuaState(std::filesystem::path folder, std::function<void(std::string)> print);
    ~LuaState();
    LuaState(const LuaState&) = delete;
    LuaState& operator=(const LuaState&) = delete;

    enum class Outcome { done, failed, abandoned, waiting };

    struct Call {
        Outcome outcome = Outcome::done;
        std::string error;
    };

    // Calls the function under its arguments on the stack. abandon is asked now and then and ends the call when true. A
    // C function that does not return, called through FFI, is the one thing nothing can end.
    Call call(int arguments, int results, std::chrono::milliseconds limit, const std::function<bool()>& abandon = {});

    // Begins or goes on with a coroutine that has the values to give it on top of its stack. Waiting when it has yielded;
    // when done, what it returned is all that is on its stack.
    Call resume(
        lua_State* thread, int arguments, std::chrono::milliseconds limit, const std::function<bool()>& abandon);

    // Runs a file of the folder.
    Call run(
        const std::filesystem::path& file, std::chrono::milliseconds limit, const std::function<bool()>& abandon = {});

    lua_State* get() const { return state_; }
    const std::filesystem::path& folder() const { return folder_; }
    void print(std::string text) const { print_(std::move(text)); }

private:
    void begin(std::chrono::milliseconds limit, const std::function<bool()>& abandon);
    Call end(int status, lua_State* thread);
    static void hook(lua_State* state, lua_Debug*);

    lua_State* state_ = nullptr;
    std::filesystem::path folder_;
    std::function<void(std::string)> print_;
    std::chrono::steady_clock::time_point deadline_;
    const std::function<bool()>* abandon_ = nullptr;
    Outcome stopped_ = Outcome::done;
};

// The fields of the table on the top of the stack, read without calling any Lua code. Leaves the stack as it was.
std::string stringField(lua_State* state, const char* name);

std::string toUtf8Text(const std::filesystem::path& path);

} // namespace launcher
