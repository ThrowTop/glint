#pragma once

#include "core/icon_store.h"
#include "core/item.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace launcher {

// Where the icon of an item is in the store: its id, but one icon for all settings pages. Empty when it has none.
std::string iconKey(const Item& item);

// Brings the icons up to date with the items: reads new and changed ones, drops those no longer needed. Returns whether
// anything changed. Slow the first time; needs COM, and is not for the window's thread. Ends early when stop says so.
bool updateIcons(IconStore& store, const std::vector<Item>& items, const std::function<bool()>& stop);

// The icon of a file, folder or program, or of an id as items have. Needs COM and can take a while.
std::optional<IconPixels> readIcon(const std::string& name);

} // namespace launcher
