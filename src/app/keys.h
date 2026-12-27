#pragma once

#include "aui.h"

#include <string>

namespace launcher {

// The keys as config.lua and the extensions write them: "ctrl+shift+c". Empty for a key that is only typed.
std::string shortcutOf(const aui::KeyPress& press);

// "Ctrl+Shift+C", for the owner to read.
std::string shownShortcut(const std::string& shortcut);

} // namespace launcher
