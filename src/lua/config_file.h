#pragma once

#include "core/config.h"

#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

#include <lua.hpp>

namespace launcher {

// Runs config.lua, if there is one, on top of what was chosen in the settings window. A mistake in it is in the problems of the result, never an error.
Config loadConfig(const std::filesystem::path& file, const Choices& choices = {});

// settings.lua, which the settings window writes: the same calls as in config.lua, so its lines can be copied there. The
// error of a file that is not there is empty.
std::expected<Choices, std::string> loadChoices(const std::filesystem::path& file);
bool saveChoices(const std::filesystem::path& file, const Choices& choices);

// Every setting as it is now, by its name in config.lua.
std::map<std::string, std::string> settingsOf(const Config& config);
// true, false and numbers as such, and nil for an empty one.
void pushSetting(lua_State* state, const std::string& value);
// For launcher.get: one of these by the name at 1, or all of them without one.
int pushSettings(lua_State* state, const std::map<std::string, std::string>& settings);

// What a new config.lua says: every setting with its default, commented out.
std::string_view newConfigFile();

} // namespace launcher
