#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace launcher {

// "2*(3+4)" is "14". Nothing for text that is not a sum, a number alone included, so names of programs stay searches.
// Knows + - * / ^ mod, percent ("15% * 80"), brackets, pi, e and the usual functions, angles in radians.
std::optional<std::string> calculate(std::string_view text);

} // namespace launcher
