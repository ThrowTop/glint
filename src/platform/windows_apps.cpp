#include "platform/windows_apps.h"

#include "platform/windows_actions.h"
#include "platform/windows_text.h"
#include "platform/windows_winrt_thread.h"

#include <msi.h>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>
#include <winrt/Windows.Storage.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>

namespace launcher {
namespace {

constexpr const wchar_t* uninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

struct Place {
    const char* name; // begins the id
    HKEY root;
    REGSAM view;
};
const Place places[] = {{"machine", HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY}, {"machine32", HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY},
    {"user", HKEY_CURRENT_USER, KEY_WOW64_64KEY}};

std::wstring textValue(HKEY key, const wchar_t* name) {
    DWORD bytes = 0;
    // Also replaces %ProgramFiles% and the like.
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes))
        return {};
    std::wstring value(bytes / sizeof(wchar_t) + 1, L'\0');
    bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, value.data(), &bytes))
        return {};
    value.resize(wcslen(value.c_str()));
    return value;
}

DWORD numberValue(HKEY key, const wchar_t* name) {
    DWORD value = 0, bytes = sizeof(value);
    return RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &bytes) ? 0 : value;
}

std::wstring lowercase(std::wstring text) {
    std::ranges::transform(text, text.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return text;
}

std::wstring withoutQuotes(std::wstring text) {
    std::erase(text, L'"');
    return text;
}

std::wstring existingFolder(std::wstring path) {
    std::ranges::replace(path, L'/', L'\\');
    while (path.size() > 3 && path.ends_with(L'\\'))
        path.pop_back();
    std::error_code error;
    return path.size() > 3 && path[1] == L':' && std::filesystem::is_directory(path, error) ? path : L"";
}

// Where Windows and installers keep what they need to uninstall: not the program's own folder.
bool isShared(const std::wstring& folder) {
    const std::wstring name = lowercase(folder);
    wchar_t windows[MAX_PATH];
    const UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
    return name.starts_with(lowercase({windows, length})) || name.contains(L"\\package cache") ||
           name.contains(L"installshield installation information") || name.contains(L"\\microsoft visual studio\\installer");
}

std::wstring folderOf(const std::wstring& file) {
    const std::filesystem::path path(file);
    const std::wstring folder = path.is_absolute() ? existingFolder(path.parent_path().wstring()) : L"";
    return isShared(folder) ? L"" : folder;
}

int64_t secondsOf(FILETIME time) {
    const auto ticks = static_cast<int64_t>(uint64_t(time.dwHighDateTime) << 32 | time.dwLowDateTime);
    return ticks / 10'000'000 - 11'644'473'600;
}

// "20261227" in this PC's time. Many programs give none; then it is when their entry was last written, as in Windows.
int64_t installedAt(HKEY key) {
    const std::wstring date = textValue(key, L"InstallDate");
    if (date.size() == 8 && date.find_first_not_of(L"0123456789") == date.npos) {
        const int day = std::stoi(date);
        SYSTEMTIME local = {.wYear = WORD(day / 10000), .wMonth = WORD(day / 100 % 100), .wDay = WORD(day % 100), .wHour = 12}, utc;
        FILETIME time;
        if (TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) && SystemTimeToFileTime(&utc, &time))
            return secondsOf(time);
    }
    FILETIME written;
    return RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &written)
               ? 0 : secondsOf(written);
}

// Installer packages keep it apart from the entry.
std::wstring productIcon(const wchar_t* product) {
    wchar_t file[MAX_PATH];
    DWORD length = MAX_PATH;
    return *product == L'{' && !MsiGetProductInfoW(product, INSTALLPROPERTY_PRODUCTICON, file, &length) ? file : L"";
}

// For an entry without an icon: the folder's own, or its program with a name of the title.
std::wstring iconIn(const std::wstring& folder, const std::wstring& title) {
    std::wstring program;
    std::error_code error;
    for (std::filesystem::directory_iterator each(folder, error), end; !error && each != end; each.increment(error)) {
        const std::wstring ending = lowercase(each->path().extension().wstring());
        if (ending == L".ico")
            return each->path().wstring();
        if (ending == L".exe" && lowercase(title).contains(lowercase(each->path().stem().wstring())))
            program = each->path().wstring();
    }
    return program;
}

std::optional<InstalledApp> readProgram(HKEY key, const wchar_t* name) {
    const std::wstring title = textValue(key, L"DisplayName"), command = textValue(key, L"UninstallString");
    // As Windows' settings do.
    if (title.empty() || command.empty() || numberValue(key, L"SystemComponent") || !textValue(key, L"ParentKeyName").empty())
        return std::nullopt;
    InstalledApp app;
    app.title = toUtf8(title);
    app.version = toUtf8(textValue(key, L"DisplayVersion"));
    app.publisher = toUtf8(textValue(key, L"Publisher"));
    app.size = uint64_t(numberValue(key, L"EstimatedSize")) * 1024;
    app.command = toUtf8(command);
    app.time = installedAt(key);
    // "C:\x.exe,0"
    std::wstring icon = withoutQuotes(textValue(key, L"DisplayIcon"));
    if (icon.empty())
        icon = productIcon(name);
    if (const size_t comma = icon.rfind(L','); comma != icon.npos && icon.find_first_not_of(L"-0123456789 ", comma + 1) == icon.npos)
        icon.resize(comma);
    std::ranges::replace(icon, L'/', L'\\');
    std::error_code error;
    if (!std::filesystem::is_regular_file(icon, error))
        icon.clear();
    std::wstring folder = existingFolder(withoutQuotes(textValue(key, L"InstallLocation")));
    if (folder.empty() || isShared(folder))
        folder = folderOf(icon);
    if (folder.empty())
        folder = folderOf(splitCommand(command).program);
    app.folder = toUtf8(folder);
    app.icon = toUtf8(icon.empty() && !folder.empty() ? iconIn(folder, title) : icon);
    return app;
}

void readPrograms(std::vector<InstalledApp>& apps, const std::stop_token& stop) {
    for (const Place& place : places) {
        HKEY all = nullptr;
        if (RegOpenKeyExW(place.root, uninstallKey, 0, KEY_READ | place.view, &all))
            continue;
        wchar_t name[256];
        DWORD length = 256;
        for (DWORD i = 0; !stop.stop_requested() && !RegEnumKeyExW(all, i, name, &length, nullptr, nullptr, nullptr, nullptr); ++i, length = 256) {
            HKEY key = nullptr;
            if (RegOpenKeyExW(all, name, 0, KEY_READ | place.view, &key))
                continue;
            if (std::optional<InstalledApp> app = readProgram(key, name)) {
                app->id = std::format("{}\\{}", place.name, toUtf8(name));
                // Some write several entries, all the same.
                if (std::ranges::none_of(apps, [&](const InstalledApp& other) {
                        return other.title == app->title && other.version == app->version && other.command == app->command;
                    }))
                    apps.push_back(std::move(*app));
            }
            RegCloseKey(key);
        }
        RegCloseKey(all);
    }
}

void readPackages(std::vector<InstalledApp>& apps, const std::stop_token& stop) {
    using namespace winrt::Windows::ApplicationModel;
    onOwnThread([&] {
        for (const Package& package : winrt::Windows::Management::Deployment::PackageManager().FindPackagesForUser(L"")) {
            if (stop.stop_requested())
                break;
            try {
                if (package.IsFramework() || package.IsResourcePackage() || package.SignatureKind() == PackageSignatureKind::System)
                    continue;
                // Codecs, context menus and the like cannot be opened, and nobody installed them by themselves.
                const auto entries = package.GetAppListEntries();
                if (!entries.Size())
                    continue;
                InstalledApp app;
                const PackageVersion version = package.Id().Version();
                app.package = true;
                app.id = toUtf8(package.Id().FullName());
                app.title = toUtf8(package.DisplayName());
                app.version = std::format("{}.{}.{}", version.Major, version.Minor, version.Build);
                app.publisher = toUtf8(package.PublisherDisplayName());
                app.folder = toUtf8(package.InstalledPath());
                app.time = winrt::clock::to_time_t(package.InstalledDate());
                app.icon = "shell:AppsFolder\\" + toUtf8(entries.GetAt(0).AppUserModelId());
                if (!app.title.empty())
                    apps.push_back(std::move(app));
            } catch (const winrt::hresult_error&) {
                // One that is just being updated.
            }
        }
    });
}

} // namespace

SplitCommand splitCommand(std::wstring_view command) {
    const auto rest = [](std::wstring_view text) {
        const size_t start = text.find_first_not_of(L' ');
        return std::wstring(start == text.npos ? L"" : text.substr(start));
    };
    command = command.substr(std::min(command.find_first_not_of(L' '), command.size()));
    if (command.starts_with(L'"')) {
        const size_t end = command.find(L'"', 1);
        if (end == command.npos)
            return {std::wstring(command.substr(1)), L""};
        return {std::wstring(command.substr(1, end - 1)), rest(command.substr(end + 1))};
    }
    // The first place where it can end and is a file; "C:\Program Files\x.exe /S".
    for (size_t end = command.find(L' ');; end = command.find(L' ', end + 1)) {
        const std::wstring program(command.substr(0, end));
        std::error_code error;
        if (std::filesystem::path(program).is_absolute() && std::filesystem::is_regular_file(program, error))
            return {program, end == command.npos ? L"" : rest(command.substr(end))};
        if (end == command.npos)
            break;
    }
    // Only a name, "MsiExec.exe /X{...}", or a file that is gone.
    const std::wstring lower = lowercase(std::wstring(command));
    const size_t dot = lower.find(L".exe ");
    const size_t end = dot == lower.npos ? command.find(L' ') : dot + 4;
    return {std::wstring(command.substr(0, end)), end >= command.size() ? L"" : rest(command.substr(end))};
}

std::vector<InstalledApp> installedApps(std::stop_token stop) {
    std::vector<InstalledApp> apps;
    readPrograms(apps, stop);
    if (!stop.stop_requested())
        readPackages(apps, stop);
    std::ranges::stable_sort(apps, std::greater(), &InstalledApp::time);
    return apps;
}

bool uninstallApp(const std::string& id) {
    const size_t slash = id.find('\\');
    const auto place = std::ranges::find(places, id.substr(0, slash), [](const Place& each) { return std::string(each.name); });
    HKEY key = nullptr;
    if (slash == id.npos || place == std::end(places) ||
        RegOpenKeyExW(place->root, (std::wstring(uninstallKey) + toWide(id.substr(slash))).c_str(), 0, KEY_READ | place->view, &key))
        return false;
    SplitCommand command = splitCommand(textValue(key, L"UninstallString"));
    RegCloseKey(key);
    // "/I" of an installer package would offer to change or repair it.
    if (lowercase(command.program).ends_with(L"msiexec.exe") || lowercase(command.program) == L"msiexec") {
        if (const size_t change = lowercase(command.arguments).find(L"/i{"); change != std::wstring::npos)
            command.arguments[change + 1] = L'X';
    }
    return !command.program.empty() && runProgram(toUtf8(command.program), toUtf8(command.arguments), false);
}

} // namespace launcher
