#pragma once

#include "aui.h"

#include <optional>
#include <string>

namespace launcher {

// A color as config.lua and the extensions write it: "#rrggbb" or "#rrggbbaa". Nothing for any other text.
std::optional<aui::Color> colorOf(const std::string& text);

// The other way round.
std::string textOf(const aui::Color& color);

} // namespace launcher
