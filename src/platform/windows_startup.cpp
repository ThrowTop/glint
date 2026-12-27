#include "platform/windows_startup.h"

#include <windows.h>

#include <userenv.h>

#include <string>
#include <string_view>

namespace launcher {
namespace {

constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t valueName[] = L"Glint";
constexpr std::wstring_view restarted = L" --restarted "; // and the number of the process before

std::wstring command() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return L"\"" + path + L"\"";
}

} // namespace

bool startsWithWindows() {
    std::wstring value(32768, L'\0');
    DWORD bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, runKey, valueName, RRF_RT_REG_SZ, nullptr, value.data(), &bytes))
        return false;
    return command() == value.c_str();
}

bool setStartsWithWindows(bool starts) {
    if (!starts) {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, valueName);
        return !status || status == ERROR_FILE_NOT_FOUND;
    }
    const std::wstring value = command();
    return !RegSetKeyValueW(HKEY_CURRENT_USER, runKey, valueName, REG_SZ, value.c_str(),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

bool startAgain() {
    // What is started normally gets the environment of the one that starts it, which can be days old.
    void* environment = nullptr;
    HANDLE user = nullptr;
    // A trial is one because of its own.
    if (!GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) && OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &user)) {
        CreateEnvironmentBlock(&environment, user, FALSE);
        CloseHandle(user);
    }
    std::wstring line = command() + restarted.data() + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{.cb = sizeof(startup)};
    PROCESS_INFORMATION process{};
    const bool started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE,
        environment ? CREATE_UNICODE_ENVIRONMENT : 0, environment, nullptr, &startup, &process);
    if (environment)
        DestroyEnvironmentBlock(environment);
    if (started) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    return started;
}

bool waitForTheOneBefore() {
    const std::wstring_view line = GetCommandLineW();
    const size_t at = line.rfind(restarted);
    if (at == std::wstring_view::npos)
        return false;
    const auto id = static_cast<DWORD>(wcstoul(line.data() + at + restarted.size(), nullptr, 10));
    if (const HANDLE before = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id)) {
        std::wstring path(32768, L'\0');
        auto size = static_cast<DWORD>(path.size());
        // Not another program that has got its number meanwhile.
        const bool same = QueryFullProcessImageNameW(before, 0, path.data(), &size) && command().contains(path.c_str());
        if (same && WaitForSingleObject(before, 5000) == WAIT_TIMEOUT) {
            TerminateProcess(before, 0);
            WaitForSingleObject(before, 2000);
        }
        CloseHandle(before);
    }
    return true;
}

void workInHomeFolder() {
    wchar_t home[MAX_PATH] = L"";
    if (GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH))
        SetCurrentDirectoryW(home);
}

} // namespace launcher
