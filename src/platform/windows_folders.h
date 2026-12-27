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
    // What was copied. Never in the data folder that the owner chooses, which can be synced. Empty for no history of it.
    std::filesystem::path clipboard{};
};

// The folders of this user, with the data folder chosen by setDataFolder or else %APPDATA%\glint.
Folders launcherFolders();

// The font that Windows draws emoji with. The file, whether it is there or not.
std::filesystem::path windowsEmojiFont();

// Where Flow Launcher keeps its settings.
std::filesystem::path flowSettingsFolder();

// Remembers another data folder for the next start. When it has no launcher data yet, the present data is copied there; the
// old folder is left as it is. Returns what went wrong.
std::optional<std::string> setDataFolder(const Folders& now, const std::filesystem::path& folder);

// Everything of the data folder as one zip file. Waits. Unpacked, it is a folder that can be chosen. Returns why it failed.
std::optional<std::string> exportData(const Folders& now, const std::filesystem::path& file);

} // namespace launcher
