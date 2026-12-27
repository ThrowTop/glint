#pragma once

#include <lua.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace launcher {

// Leaves the value on the stack and returns true, or leaves nothing. Objects and lists become tables, null becomes nil or
// the value at the index null. When false, failed is the place that is wrong.
bool pushJson(lua_State* state, std::string_view text, int null = 0, size_t* failed = nullptr);

// The value at the index. Tables with a first element, and empty ones, are lists. Functions and the like become null. With an indent every
// value has a line of its own.
std::string toJson(lua_State* state, int index, std::string_view indent = {});

// What require("json") gives: decode, encode and null.
int openJson(lua_State* state);

} // namespace launcher
