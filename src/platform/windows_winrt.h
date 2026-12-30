#pragma once

#include <string>

namespace launcher {

// A message in the corner of the screen and in Windows' list. A click opens the address, if there is one.
void notify(const std::string& title, const std::string& text, const std::string& address = {});

} // namespace launcher
