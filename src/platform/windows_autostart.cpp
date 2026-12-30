#include "platform/windows_autostart.h"

#include "platform/windows_apps.h"
#include "platform/windows_text.h"
#include "platform/windows_winrt_thread.h"

#include <knownfolders.h>
#include <shlobj.h>
#include <taskschd.h>
#include <wrl/client.h>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>

#include <algorithm>
#include <ctime>
#include <cwctype>
#include <filesystem>
#include <format>
#include <optional>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;
using Kind = StartupEntry::Kind;

constexpr const wchar_t* approvedKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\";
constexpr const wchar_t* packagesKey =
    L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\SystemAppData";

struct Place {
    HKEY root;
    const wchar_t* key;
    Kind kind;
    const wchar_t* approved; // where Windows keeps which ones are off
};
const Place places[] = {
    {HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", Kind::registry, L"Run"},
    {HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", Kind::registry, L"Run"},
    {HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run", Kind::registry, L"Run32"},
    {HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", Kind::once, nullptr},
    {HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", Kind::once, nullptr},
    {HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\RunOnce", Kind::once, nullptr},
    {HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer\\Run", Kind::policy, nullptr},
    {HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer\\Run", Kind::policy, nullptr},
};

std::wstring shownKey(HKEY root, const std::wstring& key) {
    return (root == HKEY_CURRENT_USER ? L"HKCU\\" : L"HKLM\\") + key;
}

std::wstring expanded(const std::wstring& text) {
    std::wstring result(32768, L'\0');
    const DWORD length = ExpandEnvironmentStringsW(text.c_str(), result.data(), static_cast<DWORD>(result.size()));
    if (!length || length > result.size())
        return text;
    result.resize(length - 1);
    return result;
}

int64_t secondsOf(uint64_t ticks) {
    return ticks ? static_cast<int64_t>(ticks / 10'000'000) - 11'644'473'600 : 0;
}

// As Task Manager writes it: an odd first byte for what is off, and since when in the last eight.
void readState(StartupEntry& entry, HKEY root, const wchar_t* approved, const std::wstring& name) {
    const std::wstring key = std::wstring(approvedKey) + approved;
    entry.stateKey = toUtf8(shownKey(root, key));
    entry.stateValue = toUtf8(name);
    BYTE state[64] = {};
    DWORD bytes = sizeof(state);
    if (RegGetValueW(root, key.c_str(), name.c_str(), RRF_RT_REG_BINARY, nullptr, state, &bytes) || !bytes)
        return;
    entry.on = !(state[0] & 1);
    uint64_t ticks = 0;
    if (!entry.on && bytes >= 12) {
        memcpy(&ticks, state + 4, sizeof(ticks));
        entry.since = secondsOf(ticks);
    }
}

// What the program's file says about itself.
void readProgram(StartupEntry& entry, const std::wstring& given) {
    std::wstring program = given;
    std::error_code error;
    if (!program.empty() && !std::filesystem::path(program).is_absolute()) {
        // Only a name, such as "rundll32.exe".
        std::wstring found(32768, L'\0');
        const DWORD length = SearchPathW(nullptr, program.c_str(), L".exe", static_cast<DWORD>(found.size()), found.data(), nullptr);
        if (length && length < found.size())
            program = found.substr(0, length);
    }
    entry.program = entry.icon = toUtf8(program);
    if (program.empty())
        return;
    entry.missing = !std::filesystem::exists(program, error) && !error;
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(program.c_str(), &ignored);
    std::vector<BYTE> info(size);
    if (!size || !GetFileVersionInfoW(program.c_str(), 0, size, info.data()))
        return;
    struct Language {
        WORD language, page;
    }* language = nullptr;
    UINT length = 0;
    const bool named = VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&language), &length) &&
                       length >= sizeof(Language);
    const auto text = [&](const wchar_t* name) {
        const std::wstring path = std::format(L"\\StringFileInfo\\{:04x}{:04x}\\{}", named ? language->language : 0x409,
            named ? language->page : 1200, name);
        const wchar_t* value = nullptr;
        if (!VerQueryValueW(info.data(), path.c_str(), reinterpret_cast<void**>(const_cast<wchar_t**>(&value)), &length) || !length)
            return std::string();
        return toUtf8(std::wstring_view(value, wcsnlen(value, length)));
    };
    entry.description = text(L"FileDescription");
    entry.publisher = text(L"CompanyName");
    entry.version = text(L"ProductVersion");
    if (entry.version.empty())
        entry.version = text(L"FileVersion");
}

void readRegistry(std::vector<StartupEntry>& entries) {
    for (const Place& place : places) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(place.root, place.key, 0, KEY_READ | KEY_WOW64_64KEY, &key))
            continue;
        std::wstring name(16384, L'\0'), command(32768, L'\0');
        for (DWORD i = 0;; ++i) {
            DWORD length = static_cast<DWORD>(name.size()), type = 0;
            DWORD bytes = static_cast<DWORD>((command.size() - 1) * sizeof(wchar_t));
            const LSTATUS result =
                RegEnumValueW(key, i, name.data(), &length, nullptr, &type, reinterpret_cast<BYTE*>(command.data()), &bytes);
            if (result == ERROR_MORE_DATA)
                continue;
            if (result)
                break;
            if (!length || (type != REG_SZ && type != REG_EXPAND_SZ))
                continue;
            command[bytes / sizeof(wchar_t)] = L'\0';
            const std::wstring value(name.c_str(), length), line(command.c_str());
            if (line.empty())
                continue;
            StartupEntry entry{.kind = place.kind,
                .name = toUtf8(value),
                .place = toUtf8(shownKey(place.root, place.key)),
                .command = toUtf8(line),
                .everyone = place.root == HKEY_LOCAL_MACHINE};
            if (place.approved)
                readState(entry, place.root, place.approved, value);
            readProgram(entry, splitCommand(expanded(line)).program);
            entries.push_back(std::move(entry));
        }
        RegCloseKey(key);
    }
}

void readFolders(std::vector<StartupEntry>& entries) {
    for (const bool everyone : {false, true}) {
        PWSTR found = nullptr;
        const HRESULT result = SHGetKnownFolderPath(everyone ? FOLDERID_CommonStartup : FOLDERID_Startup, 0, nullptr, &found);
        const std::filesystem::path folder = SUCCEEDED(result) ? found : L"";
        CoTaskMemFree(found);
        std::error_code error;
        for (std::filesystem::directory_iterator each(folder, error), end; !error && each != end; each.increment(error)) {
            const std::filesystem::path& file = each->path();
            if (_wcsicmp(file.filename().c_str(), L"desktop.ini") == 0)
                continue;
            StartupEntry entry{.kind = Kind::folder,
                .name = toUtf8(file.stem().wstring()),
                .place = toUtf8(file.wstring()),
                .command = toUtf8(file.wstring()),
                .everyone = everyone};
            readState(entry, everyone ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, L"StartupFolder", file.filename().wstring());
            std::wstring program = file.wstring();
            ComPtr<IShellLinkW> link;
            ComPtr<IPersistFile> stored;
            wchar_t target[MAX_PATH] = {}, arguments[INFOTIPSIZE] = {};
            if (_wcsicmp(file.extension().c_str(), L".lnk") == 0 &&
                SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
                SUCCEEDED(link.As(&stored)) && SUCCEEDED(stored->Load(file.c_str(), STGM_READ)) &&
                link->GetPath(target, MAX_PATH, nullptr, 0) == S_OK && *target) {
                program = target;
                link->GetArguments(arguments, INFOTIPSIZE);
                entry.command = toUtf8(std::format(L"\"{}\"{}{}", target, *arguments ? L" " : L"", arguments));
            }
            readProgram(entry, program);
            // A shortcut can have another icon than its program.
            entry.icon = entry.place;
            entries.push_back(std::move(entry));
        }
    }
}

// Frees itself.
struct Text {
    BSTR text = nullptr;
    Text() = default;
    explicit Text(const wchar_t* from) : text(SysAllocString(from)) {}
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    ~Text() { SysFreeString(text); }
    std::wstring value() const { return text ? std::wstring(text, SysStringLen(text)) : std::wstring(); }
};

VARIANT numbered(LONG number) {
    VARIANT value = {};
    value.vt = VT_I4;
    value.lVal = number;
    return value;
}

// "PT1M30S" as "1 min 30 s"; empty for none.
std::string delayText(const std::wstring& given) {
    std::string shown;
    std::string number;
    for (const wchar_t c : given) {
        if (c >= L'0' && c <= L'9') {
            number += static_cast<char>(c);
        } else if (!number.empty()) {
            if (number != "0")
                shown += std::format("{}{} {}", shown.empty() ? "" : " ", number,
                    c == L'H' ? "h" : c == L'M' ? "min" : c == L'S' ? "s" : "d");
            number.clear();
        }
    }
    return shown;
}

// When it runs, if it does at the start of Windows or at a sign-in.
std::optional<std::string> startOf(ITaskDefinition* definition, bool& everyone) {
    ComPtr<ITriggerCollection> triggers;
    LONG count = 0;
    if (FAILED(definition->get_Triggers(&triggers)) || FAILED(triggers->get_Count(&count)))
        return std::nullopt;
    for (LONG i = 1; i <= count; ++i) {
        ComPtr<ITrigger> trigger;
        TASK_TRIGGER_TYPE2 type = TASK_TRIGGER_EVENT;
        VARIANT_BOOL enabled = VARIANT_FALSE;
        if (FAILED(triggers->get_Item(i, &trigger)) || FAILED(trigger->get_Type(&type)) || FAILED(trigger->get_Enabled(&enabled)) ||
            !enabled)
            continue;
        Text delay, user;
        std::string when;
        if (ComPtr<ILogonTrigger> logon; type == TASK_TRIGGER_LOGON && SUCCEEDED(trigger.As(&logon))) {
            logon->get_Delay(&delay.text);
            logon->get_UserId(&user.text);
            everyone = user.value().empty();
            when = "At sign-in";
        } else if (ComPtr<IBootTrigger> boot; type == TASK_TRIGGER_BOOT && SUCCEEDED(trigger.As(&boot))) {
            boot->get_Delay(&delay.text);
            everyone = true;
            when = "When Windows starts";
        } else {
            continue;
        }
        const std::string later = delayText(delay.value());
        return later.empty() ? when : when + ", after " + later;
    }
    return std::nullopt;
}

void readTask(std::vector<StartupEntry>& entries, IRegisteredTask* task) {
    ComPtr<ITaskDefinition> definition;
    bool everyone = false;
    if (FAILED(task->get_Definition(&definition)))
        return;
    const std::optional<std::string> trigger = startOf(definition.Get(), everyone);
    if (!trigger)
        return;
    StartupEntry entry{.kind = Kind::task, .everyone = everyone, .trigger = *trigger};
    Text name, path;
    task->get_Name(&name.text);
    task->get_Path(&path.text);
    entry.name = toUtf8(name.value());
    entry.place = toUtf8(path.value());
    VARIANT_BOOL enabled = VARIANT_TRUE;
    task->get_Enabled(&enabled);
    entry.on = enabled;
    DATE ran = 0;
    SYSTEMTIME local = {}, utc = {};
    FILETIME time = {};
    LONG result = 0;
    // A task that never ran says 1999.
    if (SUCCEEDED(task->get_LastRunTime(&ran)) && VariantTimeToSystemTime(ran, &local) && local.wYear > 2000 &&
        TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) && SystemTimeToFileTime(&utc, &time)) {
        entry.lastRun = secondsOf(uint64_t(time.dwHighDateTime) << 32 | time.dwLowDateTime);
        if (SUCCEEDED(task->get_LastTaskResult(&result)))
            entry.lastResult = static_cast<uint32_t>(result);
    }
    ComPtr<IPrincipal> principal;
    TASK_RUNLEVEL_TYPE level = TASK_RUNLEVEL_LUA;
    if (SUCCEEDED(definition->get_Principal(&principal)) && SUCCEEDED(principal->get_RunLevel(&level)))
        entry.elevated = level == TASK_RUNLEVEL_HIGHEST;
    ComPtr<IActionCollection> actions;
    LONG count = 0;
    if (SUCCEEDED(definition->get_Actions(&actions)))
        actions->get_Count(&count);
    for (LONG i = 1; i <= count; ++i) {
        ComPtr<IAction> action;
        ComPtr<IExecAction> program;
        if (FAILED(actions->get_Item(i, &action)) || FAILED(action.As(&program)))
            continue;
        Text file, arguments;
        program->get_Path(&file.text);
        program->get_Arguments(&arguments.text);
        std::wstring line = file.value();
        std::erase(line, L'"');
        const std::wstring more = arguments.value();
        entry.command = toUtf8(std::format(L"\"{}\"{}{}", line, more.empty() ? L"" : L" ", more));
        readProgram(entry, expanded(line));
        break;
    }
    entries.push_back(std::move(entry));
}

void readTasks(std::vector<StartupEntry>& entries, ITaskFolder* folder, const std::stop_token& stop) {
    ComPtr<IRegisteredTaskCollection> tasks;
    LONG count = 0;
    // Hidden ones too: a program that hides its task is worth seeing.
    if (SUCCEEDED(folder->GetTasks(TASK_ENUM_HIDDEN, &tasks)) && SUCCEEDED(tasks->get_Count(&count))) {
        for (LONG i = 1; i <= count && !stop.stop_requested(); ++i) {
            ComPtr<IRegisteredTask> task;
            if (SUCCEEDED(tasks->get_Item(numbered(i), &task)))
                readTask(entries, task.Get());
        }
    }
    ComPtr<ITaskFolderCollection> folders;
    if (FAILED(folder->GetFolders(0, &folders)) || FAILED(folders->get_Count(&count)))
        return;
    for (LONG i = 1; i <= count && !stop.stop_requested(); ++i) {
        ComPtr<ITaskFolder> inner;
        Text path;
        // About thirty of Windows' own run then.
        if (SUCCEEDED(folders->get_Item(numbered(i), &inner)) && SUCCEEDED(inner->get_Path(&path.text)) &&
            _wcsicmp(path.value().c_str(), L"\\Microsoft\\Windows") != 0)
            readTasks(entries, inner.Get(), stop);
    }
}

void readTasks(std::vector<StartupEntry>& entries, const std::stop_token& stop) {
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> root;
    const VARIANT none = {};
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&service))) &&
        SUCCEEDED(service->Connect(none, none, none, none)) && SUCCEEDED(service->GetFolder(Text(L"\\").text, &root)))
        readTasks(entries, root.Get(), stop);
}

std::vector<std::wstring> keysIn(HKEY root, const std::wstring& path) {
    std::vector<std::wstring> names;
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key))
        return names;
    wchar_t name[256];
    for (DWORD i = 0, length = 256; !RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr); ++i, length = 256)
        names.emplace_back(name, length);
    RegCloseKey(key);
    return names;
}

// Windows apps say in their package what they start, and Windows keeps whether it does.
void readPackages(std::vector<StartupEntry>& entries, const std::stop_token& stop) {
    for (const std::wstring& family : keysIn(HKEY_CURRENT_USER, packagesKey)) {
        if (stop.stop_requested())
            return;
        const std::wstring all = std::wstring(packagesKey) + L"\\" + family;
        for (const std::wstring& task : keysIn(HKEY_CURRENT_USER, all)) {
            const std::wstring key = all + L"\\" + task;
            DWORD state = 0, bytes = sizeof(state);
            if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"State", RRF_RT_REG_DWORD, nullptr, &state, &bytes))
                continue;
            // As StartupTaskState: off, switched off, on, and off or on by a policy.
            StartupEntry entry{.kind = Kind::package,
                .place = toUtf8(shownKey(HKEY_CURRENT_USER, key)),
                .command = toUtf8(task),
                .on = state == 2 || state == 4};
            if (state <= 2) {
                entry.stateKey = entry.place;
                entry.stateValue = "State";
            }
            onOwnThread([&] {
                for (const auto& package : winrt::Windows::Management::Deployment::PackageManager().FindPackagesForUser(L"", family)) {
                    const auto version = package.Id().Version();
                    entry.name = toUtf8(package.DisplayName());
                    entry.publisher = toUtf8(package.PublisherDisplayName());
                    entry.version = std::format("{}.{}.{}", version.Major, version.Minor, version.Build);
                    if (const auto shown = package.GetAppListEntries(); shown.Size())
                        entry.icon = "shell:AppsFolder\\" + toUtf8(shown.GetAt(0).AppUserModelId());
                }
            });
            // The key stays when the app goes.
            if (!entry.name.empty())
                entries.push_back(std::move(entry));
        }
    }
}

} // namespace

std::vector<StartupEntry> startupEntries(std::stop_token stop) {
    std::vector<StartupEntry> entries;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    readRegistry(entries);
    readFolders(entries);
    readTasks(entries, stop);
    readPackages(entries, stop);
    if (SUCCEEDED(com))
        CoUninitialize();
    // What is on first.
    std::ranges::stable_sort(entries, [](const StartupEntry& a, const StartupEntry& b) {
        return a.on != b.on ? a.on : _stricmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    return entries;
}

} // namespace launcher
