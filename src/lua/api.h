#pragma once

// For the files that give functions to Lua.

#include "lua/extension.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace launcher {

using ApiFunction = std::pair<const char*, lua_CFunction>;
// Files, programs, windows and the clipboard: what Windows answers at once.
std::span<const ApiFunction> systemFunctions();
// What takes time. The coroutine that calls one of these goes on when it is done.
std::span<const ApiFunction> waitingFunctions();

// Lua's errors leave a function without its C++ objects being destroyed. So these check what they were given first, and
// make nothing with a destructor before that.

inline Extension& extensionOf(lua_State* state) {
    return *static_cast<Extension*>(lua_touserdata(state, lua_upvalueindex(1)));
}

inline std::string text(lua_State* state, int index) {
    size_t length = 0;
    const char* const value = lua_tolstring(state, index, &length);
    return value ? std::string(value, length) : std::string();
}

inline void push(lua_State* state, std::string_view value) { lua_pushlstring(state, value.data(), value.size()); }

inline void setField(lua_State* state, const char* name, std::string_view value) {
    push(state, value);
    lua_setfield(state, -2, name);
}

inline std::filesystem::path pathOf(const std::string& text) { return std::u8string(text.begin(), text.end()); }

// The texts in the table at the index.
inline std::vector<std::string> texts(lua_State* state, int index) {
    std::vector<std::string> all;
    for (size_t i = 1; i <= lua_objlen(state, index); ++i) {
        lua_rawgeti(state, index, static_cast<int>(i));
        all.push_back(text(state, -1));
        lua_pop(state, 1);
    }
    return all;
}

} // namespace launcher
