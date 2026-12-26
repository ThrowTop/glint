#pragma once

#include "core/item.h"

#include <vector>

namespace launcher {

// Everything the launcher finds: Windows' list of apps (Start menu, Windows apps, Steam games) and the settings pages.
// Empty when Windows does not give its list. Needs COM on the calling thread, which is not to be the window's.
std::vector<Item> readWindowsIndex();

// The pages of Windows' settings, by their documented ms-settings: links.
std::vector<Item> settingsPages();

} // namespace launcher
