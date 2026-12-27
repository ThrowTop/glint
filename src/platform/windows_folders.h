#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace launcher {

struct Folders {
    // The index and the icons, which can be read from Windows again. Always on this PC.
    std::filesystem::path cache;
    // What the owner would miss: configuration, extensions, history, pins. Can be anywhere, also in a synced folder.
    std::filesystem::path data;
    // Came with the launcher.
    std::filesystem::path extensions;
};

// The folders of this user, with the data folder chosen by setDataFolder or else %APPDATA%\launcher.
Folders launcherFolders();

// Where Flow Launcher keeps its settings.
std::filesystem::path flowSettingsFolder();

// Uses another data folder from the next start. When it has no launcher data yet, the present data is copied there; the
// old folder is left as it is. Returns what went wrong.
std::optional<std::string> setDataFolder(const Folders& now, const std::filesystem::path& folder);

} // namespace launcher
