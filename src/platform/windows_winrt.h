#pragma once

#include <string>

namespace launcher {

// A message in the corner of the screen and in Windows' list.
void notify(const std::string& title, const std::string& text);

} // namespace launcher
