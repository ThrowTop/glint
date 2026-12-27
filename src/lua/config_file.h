#pragma once

#include "core/config.h"

#include <filesystem>
#include <string_view>

namespace launcher {

// Runs config.lua, if there is one, on top of what was chosen in the settings window. A mistake in it is in the problems of the result, never an error.
Config loadConfig(const std::filesystem::path& file, const Choices& choices = {});

// What a new config.lua says: every setting with its default, commented out.
std::string_view newConfigFile();

} // namespace launcher
