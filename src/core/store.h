#pragma once

#include "core/config.h"
#include "core/history.h"
#include "core/item.h"
#include "core/pins.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// Text files, one entry a line with tabs between its fields. Loading gives nothing for a file that is missing, damaged
// or from another version. Saving replaces the file at once, so a crash leaves the old one.

std::optional<std::vector<Item>> loadIndex(const std::filesystem::path& file);
bool saveIndex(const std::filesystem::path& file, const std::vector<Item>& items);

std::optional<History> loadHistory(const std::filesystem::path& file);
bool saveHistory(const std::filesystem::path& file, const History& history);

std::optional<Pins> loadPins(const std::filesystem::path& file);
bool savePins(const std::filesystem::path& file, const Pins& pins);

std::optional<Choices> loadChoices(const std::filesystem::path& file);
bool saveChoices(const std::filesystem::path& file, const Choices& choices);

// The other files of the launcher are replaced the same way.
bool replaceFile(const std::filesystem::path& file, std::string_view content);
std::optional<std::string> readFile(const std::filesystem::path& file);

} // namespace launcher
