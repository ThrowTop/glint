#pragma once

#include "core/item.h"

#include <vector>

namespace launcher {

// Everything the launcher finds: Windows' list of apps (Start menu, Windows apps, Steam games), the settings pages and
// the Control Panel.
// Empty when Windows does not give its list. Needs COM on the calling thread, which is not to be the window's.
std::vector<Item> readWindowsIndex();

// The pages of Windows' settings, by their documented ms-settings: links.
std::vector<Item> settingsPages();

// The pages and dialogs of the old Control Panel. Needs COM as well.
std::vector<Item> controlPanel();

} // namespace launcher
