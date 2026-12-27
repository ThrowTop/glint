#include "platform/windows_folders.h"

#include "core/store.h"
#include "platform/windows_program.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <array>
#include <system_error>

namespace launcher {
namespace {

constexpr const wchar_t* locationFile = L"data-folder.txt";
constexpr std::array dataNames = {
    L"config.lua", L"history.tsv", L"pins.tsv", L"settings.lua", L"extensions", L"storage"};

std::filesystem::path knownFolder(const KNOWNFOLDERID& id) {
    PWSTR text = nullptr;
    SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &text);
    std::filesystem::path path = text ? text : L".";
    CoTaskMemFree(text);
    return path;
}

} // namespace

Folders launcherFolders() {
    Folders folders;
    folders.cache = knownFolder(FOLDERID_LocalAppData) / L"glint";
    folders.data = knownFolder(FOLDERID_RoamingAppData) / L"glint";
    if (const auto location = readFile(folders.cache / locationFile); location && !location->empty())
        folders.data = toWide(*location);
    // For trying things out without touching the owner's history.
    if (wchar_t trial[MAX_PATH] = L""; GetEnvironmentVariableW(L"GLINT_DATA", trial, MAX_PATH))
        folders.data = trial;
    folders.clipboard = (GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) ? folders.data : folders.cache) / L"clipboard";
    std::wstring program(32768, L'\0');
    program.resize(GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size())));
    folders.extensions = std::filesystem::path(program).parent_path() / L"extensions";
    return folders;
}

std::filesystem::path windowsEmojiFont() { return knownFolder(FOLDERID_Fonts) / L"seguiemj.ttf"; }

std::filesystem::path flowSettingsFolder() {
    return knownFolder(FOLDERID_RoamingAppData) / L"FlowLauncher" / L"Settings";
}

std::optional<std::string> setDataFolder(const Folders& now, const std::filesystem::path& folder) {
    if (!folder.is_absolute())
        return "The folder has to be a full path.";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (!std::filesystem::is_directory(folder, error))
        return "The folder cannot be made.";
    const bool used = std::ranges::any_of(
        dataNames, [&](const wchar_t* name) { return std::filesystem::exists(folder / name, error); });
    if (!used) {
        for (const wchar_t* name : dataNames) {
            if (!std::filesystem::exists(now.data / name, error))
                continue;
            std::filesystem::copy(now.data / name, folder / name, std::filesystem::copy_options::recursive, error);
            if (error) {
                // What is there already would pass for a folder in use the next time. None of it was there before.
                std::error_code ignored;
                for (const wchar_t* copied : dataNames)
                    std::filesystem::remove_all(folder / copied, ignored);
                return "Not everything could be copied there; the old folder stays in use.";
            }
        }
    }
    if (!replaceFile(now.cache / locationFile, toUtf8(folder.wstring())))
        return "The choice could not be saved.";
    return std::nullopt;
}

std::optional<std::string> exportData(const Folders& now, const std::filesystem::path& file) {
    ProgramCall call{.program = toUtf8((knownFolder(FOLDERID_System) / L"tar.exe").wstring()),
        .arguments = {"--format", "zip", "-c", "-f", "-"},
        // Neither path is an argument: tar knows only the letters of the system's code page in them.
        .folder = toUtf8(now.data.wstring())};
    std::error_code error;
    for (const wchar_t* name : dataNames) {
        if (std::filesystem::exists(now.data / name, error))
            call.arguments.push_back(toUtf8(name));
    }
    const ProgramResult result = runForOutput(call, {});
    if (!result.started)
        return "tar.exe of Windows could not be started.";
    if (result.code != 0)
        return result.errors.empty() ? "tar.exe of Windows failed." : result.errors;
    if (!replaceFile(file, result.output))
        return "The file could not be written.";
    return std::nullopt;
}

} // namespace launcher
