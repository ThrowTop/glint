#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace launcher {

// A text as a row shows it: without the blank lines around it and the indentation that all its lines have. One line more
// than asked for when there are more, so that whoever draws it can see that and end in dots.
std::string shownText(std::string_view text, size_t lines);

} // namespace launcher
