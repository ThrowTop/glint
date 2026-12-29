#pragma once

#include "core/config.h"

#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include <lua.hpp>

namespace launcher {

// Runs config.lua, if there is one, on top of what was chosen in the settings window. A mistake in it is in the problems of the result, never an error.
Config loadConfig(const std::filesystem::path& file, const Choices& choices = {});

// settings.lua, which the settings window writes: the same calls as in config.lua, so its lines can be copied there. The
// error of a file that is not there is empty. It has every setting; those with their usual value are not among the choices.
// Whole tells whether none is missing in it, as in one of an older version.
std::expected<Choices, std::string> loadChoices(const std::filesystem::path& file, bool* whole = nullptr);
bool saveChoices(const std::filesystem::path& file, const Choices& choices);

// Every setting as it is now, by its name in config.lua.
std::map<std::string, std::string> settingsOf(const Config& config);
// true, false and numbers as such, and nil for an empty one.
void pushSetting(lua_State* state, const std::string& value);
// The value at the index, and one as JSON.
OptionValue optionAt(lua_State* state, int index);
void pushOption(lua_State* state, const OptionValue& value);
std::string jsonOf(const OptionValue& value);
// The same for the words an extension is called by, with those that take their place: { ask = "claude" }.
std::string jsonOf(const std::map<std::string, std::string>& texts);
// For glint.settings: one of these by the name at 1, or all of them without one.
int pushSettings(lua_State* state, const std::map<std::string, std::string>& settings);
// The value at the index as such a text; nothing for nil.
std::optional<std::string> settingAt(lua_State* state, int index);
// Why a setting cannot have this value; empty when it can.
std::string settingProblem(std::string_view name, std::string_view value);
// Makes the table on top the global "glint", with "settings": reading a field of it calls get(name), and writing one
// set(name, value), which can return why not. Assigning a table to "settings" writes the fields it has and leaves the
// others. get() gives them all. Both get the pointer as an upvalue. With anyName other fields are functions that do
// nothing.
void setGlint(lua_State* state, void* self, lua_CFunction get, lua_CFunction set, bool anyName = false);

// What a new config.lua says. Nothing that a later version could change: that is in extensions/config.example.lua.
std::string_view newConfigFile();

// Tells an editor's Lua language server what "glint" has, for config.lua and the extensions beside it. One that somebody has
// changed stays as it is.
void writeEditorFile(const std::filesystem::path& file, const std::filesystem::path& declarations);

} // namespace launcher
