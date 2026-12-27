#pragma once

#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>

namespace launcher {

// Waits for a click anywhere and gives the color that was there, "#rrggbb". Escape and the right button give up.
std::optional<std::string> pickColor(std::stop_token stop);

// Lets the owner choose a part of the screen, as Win+Shift+S. The picture is also on the clipboard. Gives the file it
// was written to in the folder; nothing when the owner gave up.
std::optional<std::string> captureRegion(const std::string& folder, std::stop_token stop);

// The picture on the clipboard, written to the folder.
std::optional<std::string> clipboardPicture(const std::string& folder);

// The text in a picture, line by line, by Windows' own recognition in the languages of the user. Waits.
std::optional<std::string> textInPicture(const std::string& file);

} // namespace launcher
