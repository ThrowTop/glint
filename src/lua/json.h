#pragma once

#include <lua.hpp>

#include <string>
#include <string_view>

namespace launcher {

// Leaves the value on the stack and returns true, or leaves nothing. Objects and lists become tables, null becomes nil.
bool pushJson(lua_State* state, std::string_view text);

// The value at the index. Tables with a first element, and empty ones, are lists. Functions and the like become null.
std::string toJson(lua_State* state, int index);

} // namespace launcher
